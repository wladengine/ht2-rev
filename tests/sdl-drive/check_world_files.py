"""Check that loading an actual slot releases its three terrain height files on Windows."""
import argparse
import ctypes
from ctypes import wintypes
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
import time

DRIVE = runpy.run_path(str(Path(__file__).with_name("run.py")))


def exclusive_read(path):
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    open_file = kernel.CreateFileW
    open_file.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
                          wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    open_file.restype = wintypes.HANDLE
    handle = open_file(str(path), 0x80000000, 0, None, 3, 0, None)
    if handle == wintypes.HANDLE(-1).value:
        return ctypes.get_last_error()
    kernel.CloseHandle(wintypes.HANDLE(handle))
    return 0


def check(args):
    root = DRIVE["ROOT"]
    base = root / ".local/regressions"
    base.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="world-files-", dir=base))
    game = out / "game"
    DRIVE["copy_game"](args.game, game)
    if (args.game / "lcd").is_dir():
        shutil.copytree(args.game / "lcd", game / "lcd")
    shutil.copyfile(args.profile, game / args.profile.name)
    exe = game / "king.exe"
    if DRIVE["digest"](exe) == DRIVE["STOCK"]:
        bss, world = 0x68a820, 0x571f20
    else:
        if args.map is None:
            raise ValueError("A rebuilt executable needs its matching --map")
        _, bss, world, _ = DRIVE["symbols"](args.map, exe)
    files = [game / "ENV" / f"terrain{i}.raw" for i in range(3)]
    if any(exclusive_read(path) for path in files):
        raise RuntimeError("A copied RAW file is missing or already locked before launch")

    name = args.slot.encode("cp1251")
    if not name or len(name) > 31 or b"\0" in name:
        raise ValueError("Expected a slot name of 1 to 31 encoded bytes")
    slot_address = 0x6f2d18 + bss - 0x68a820
    encoded = " ".join(f"{value:02x}" for value in name + b"\0")
    (game / "entry.cdb").write_text(
        f'eb {slot_address:x} {encoded}\nbp /1 poi(@esp) ".echo WORLD_CONSTRUCTED; gc"\ngc\n',
        encoding="ascii")
    (game / "start.cdb").write_text(f'ba e 1 {world:x} "$><entry.cdb"\ng\n', encoding="ascii")
    transcript = out / "load.log"
    with transcript.open("wb") as log:
        process = subprocess.Popen([args.cdb.resolve(), "-G", "-cf", "start.cdb", exe],
                                   cwd=game, stdout=log, stderr=subprocess.STDOUT)
        try:
            DRIVE["load_from_menu"](process, exe, bss)
            until = time.monotonic() + 60
            while "WORLD_CONSTRUCTED" not in transcript.read_text(errors="replace").splitlines():
                if process.poll() is not None or time.monotonic() >= until:
                    raise RuntimeError(f"World constructor did not return. See {transcript}")
                time.sleep(0.1)
            errors = {path.name: exclusive_read(path) for path in files}
        finally:
            if process.poll() is None:
                process.kill()
            process.wait()
    report = dict(exe=DRIVE["digest"](exe), slot=args.slot, win32_errors=errors)
    (out / "result.json").write_text(json.dumps(report, indent=2))
    print(out, errors)
    return int(any(errors.values()))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", required=True, type=Path, help="staged game directory to copy")
    parser.add_argument("--profile", required=True, type=Path, help="active profile with its game filename")
    parser.add_argument("--slot", required=True)
    parser.add_argument("--map", type=Path, help="matching linker map for a rebuilt game")
    parser.add_argument("--cdb", required=True, type=Path, help="x86 CDB")
    raise SystemExit(check(parser.parse_args()))
