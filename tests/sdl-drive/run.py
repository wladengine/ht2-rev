"""Compare fixed-step driving in disposable Steam, canonical and SDL Windows game copies."""
import argparse
import ctypes as ct
from ctypes import wintypes as wt
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/tanker_queue_test"))
from run import copy_game
from run_assets import retire_runs
from drive import load_from_title

STOCK = "31fbd1dbbe7706183f09a3688482791255db2bfb557c02675374b96796ce2ebd"
STEAM_HELPER = "25a13c1d33bd4d6e3a85c48f70a79c42bf67a53ca26f50ff667097e771b05ca0"
PROFILE = os.environ.get("HT2_TEST_PROFILE_SHA256", "").lower()
COUNT = 256

# Half-open intervals in a 2,048-step cycle. Steering is the raw signed SDL
# stick value. Pedals use the two endpoints of a virtual joystick trigger.
def drive_sample(tick, keyboard):
    t = tick % 2048
    steer = next((v for a, b, v in ((96, 136, 16384), (136, 176, -16384),
                 (450, 480, 8192), (540, 570, -8192), (1100, 1136, -4096),
                 (1170, 1206, 4096)) if a <= t < b), 0)
    gas = any(a <= t < b for a,b in ((8,180), (300,650), (830,1330), (1660,1880)))
    brake = any(a <= t < b for a,b in ((200,240), (670,800), (1390,1510), (1900,2000)))
    left = (96 <= t < 120 or 540 <= t < 570 or 1100 <= t < 1136)
    right = (136 <= t < 160 or 450 <= t < 480 or 1170 <= t < 1206)
    keys = int(gas) | (left << 1) | (right << 2) | (brake << 3) | ((144 <= t < 156) << 4)
    return 0 if keyboard else steer, 32767 if brake else -32768, 32767 if gas else -32768, keys

def axis_words(sample):
    steer, brake, gas, _ = sample
    def word(v):
        return struct.pack(">f", v).hex()
    return [word(-steer / (32768. if steer < 0 else 32767.) if steer else 0.),
            word(1. if brake > 0 else -1.), word(1. if gas > 0 else -1.)]

def extended_commands(axes, bss_offset, keyboard):
    cycle = [drive_sample(i, keyboard) for i in range(2048)]
    commands = []
    channels = [(f"ed {axes+12*i:x}", [axis_words(s)[i] for s in cycle],
                 "00000000" if i == 0 else "bf800000") for i in range(3)]
    if keyboard:
        for action in (1, 2, 4):
            command = f"eb poi({0x6d1ec0+bss_offset+action*4:x})"
            channels.append((command, [str((s[3] >> action) & 1) for s in cycle], "0"))
    for command, values, rest in channels:
        commands.append(f"{command} {rest}")
        start = 0
        for value, run in itertools.groupby(values):
            end = start + sum(1 for _ in run)
            if value != rest:
                commands.append(f".if ((@$t0 & 7ff) >= 0n{start} & (@$t0 & 7ff) < 0n{end}) "
                                f"{{ {command} {value} }}")
            start = end
    return commands

def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()

def symbols(mapping, exe):
    text = mapping.read_text()
    image = exe.read_bytes()
    pe = struct.unpack_from("<I", image, 0x3c)[0]
    signature, machine, _, stamp = struct.unpack_from("<4sHHI", image, pe)
    if signature != b"PE\0\0" or machine != 0x14c or f"Timestamp is {stamp:08x}" not in text:
        raise ValueError("Expected a matching map for the x86 game executable")
    def address(name):
        return int(re.search(r"^\s*\w+:\w+\s+" + re.escape(name) + r"\s+(\w+)", text, re.M)[1], 16)
    return address("@Player_Controls@8"), address("_KingBss"), address("@Game_StartWorld@8"), address("_Copter_LoadStreams")

def trace_commands(folder, legacy_input, entry, bss, world_start, load_streams, keyboard=False,
                   ticks=COUNT, rng_store=None):
    # CDB runs only the child it launches. Snapshot at control entry N also observes
    # the completed world update for input N-1. The extended replay also sets a
    # debugger breakpoint at the CRT seed store to locate the thread's RNG state.
    offset = bss - 0x68a820
    bindings, axes = 0x6d2038 + offset, 0x6d1bb0 + offset
    gameview = 0x6974c4 + offset
    lines = [
        "r @$t1 = poi(@ecx+0n616)", "r @$t2 = poi(@$t1+0n21600)",
        "r @$t3 = @$t1+0n16+0n500",
        ".if (poi(@$t1+0n16+0n1440)) { r @$t3 = @$t1+0n16+0n1792 }",
        r'.if (@$t0 == 0) { .printf "SEAT_Z %08x %08x\n", poi(@ecx+0n564), poi(@ecx+0n612) }',
    ]
    for tick, label, offsets in [(0, "SPRING_RATES", (8124, 8128, 8132, 8136)),
                                 (58, "TRACTION", (9840, 9844, 9848, 9852, 8364, 8368, 8376, 8380)),
                                 (84, "WHEEL_SHAKE", (3644, 3648, 3652, 3656))]:
        words = " ".join(["%08x"] * len(offsets))
        fields = ", ".join(f"poi(@$t2+0n{offset})" for offset in offsets)
        lines.append(f'.if (@$t0 == 0n{tick}) {{ .printf "{label} {words}\\n", {fields} }}')
    # The start action uses the player's configured key and the normal engine sequencer.
    start_key = 0x6d1ec0 + offset + 41*4
    lines += [f".if (@$t0 == 0 & poi(@$t2+0n6948) == 0) {{ eb poi({start_key:x}) 1 }}",
              f".if (@$t0 == 1) {{ eb poi({start_key:x}) 0 }}"]
    if legacy_input and ticks != COUNT:
        lines += [f"ed {bindings:x} {axes:x} {axes+12:x} {axes+24:x} 0 0 0",
                  f"ed {0x6d2068+offset:x} 1", f"ew @$t2+0n9988 1 {int(not keyboard)}"]
        lines.extend(extended_commands(axes, offset, keyboard))
    elif legacy_input:
        # The legacy user's separate-pedal control layout. Bind existing joystick
        # value slots, then supply the three IEEE-754 samples before their readers.
        lines += [f"ed {bindings:x} {axes:x} {axes+12:x} {axes+24:x} 0 0 0",
              f"ed {0x6d2068+offset:x} 1", f"ew @$t2+0n9988 1 {int(not keyboard)}",
                  f"ed {axes:x} 0", f"ed {axes+12:x} bf800000", f"ed {axes+24:x} bf800000",
                  f".if (@$t0 >= 0n8 & @$t0 < 0n180) {{ ed {axes+24:x} 3f800000 }}",
                  f".if (@$t0 >= 0n200 & @$t0 < 0n240) {{ ed {axes+12:x} 3f800000 }}"]
        if keyboard:
            # Supply the native bound actions at the same player-control boundary.
            for action, start, end in [(1, 96, 120), (2, 136, 160), (4, 144, 156)]:
                binding = 0x6d1ec0 + offset + action*4
                lines.append(f"eb poi({binding:x}) 0")
                lines.append(f".if (@$t0 >= 0n{start} & @$t0 < 0n{end}) {{ eb poi({binding:x}) 1 }}")
        else:
            lines += [f".if (@$t0 >= 0n96 & @$t0 < 0n136) {{ ed {axes:x} bf000100 }}",
                      f".if (@$t0 >= 0n136 & @$t0 < 0n176) {{ ed {axes:x} 3f000000 }}"]
    if keyboard:
        lines.append(r'.printf "STEER %d %08x %08x\n", @$t0, poi(@$t2+0n10720), poi(@$t2+0n6688)')
    fields = ([f"poi(poi({bindings + 4*i:x}))" for i in range(3)] +
              [f"poi(@$t3+0n{4*i})" for i in range(12)] +
              [f"poi(@$t1+0n{3316+4*i})" for i in range(3)] +
              [f"poi(@$t2+0n{i})" for i in [9996, 10000, 10012]] +
              [f"poi(poi({gameview:x})+0n{i})" for i in [2960,2964,2968,2972]] +
              [f"poi(@$t2+0n{i})" for i in [6948,7196,10712,10716,10720,9988,10100]])
    lines += [r'.printf "DRIVE %d ' + " ".join(["%08x"] * len(fields)) +
              r'\n", @$t0, ' + ", ".join(fields),
              f".if (@$t0 == 0n{ticks}) {{ q }}", "r @$t0 = @$t0 + 1", "gc"]
    capture = '$><drive-tick.cdb'
    setup = ''
    if ticks != COUNT:
        low, high = (f"poi(poi({gameview:x})+0n{i})" for i in (2968, 2972))
        capture = (f".if ((@$t0 == 0) | ({low} != @$t18) | ({high} != @$t19)) "
                   "{ $><drive-tick.cdb } .else { .echo SAME_WORLD_CLOCK; gc }")
        address, displacement = rng_store
        # Both pinned CRTs store ECX at [EAX+disp8] in srand. Keep only
        # the calling thread's slot and verify ownership on every sample.
        setup = (f".if ((dwo({address:x}) & ffffff) != {displacement:02x}4889) "
                 "{ .echo UNEXPECTED_CRT; q }\n"
                 f'ba e 1 {address:x} ".if ((@$t0 == 0) | (@$tid == @$t10)) '
                 f'{{ r @$t9 = @eax+{displacement:x}; r @$t10 = @$tid }}; gc"\n')
        lines[:0] = [f"r @$t18 = {low}", f"r @$t19 = {high}",
                     ".if ((@$t9 == 0) | (@$tid != @$t10)) { .echo MISSING_THREAD_RNG; q }",
                     r'.printf "RNG_STATE %d %08x\n", @$t0, poi(@$t9)']
    (folder / "drive-tick.cdb").write_text("\n".join(lines)+"\n", encoding="ascii")
    # Set the normal selected-slot name before Game_StartWorld opens its storage.
    slot = " ".join(f"{v:02x}" for v in "Б.СОХР\0".encode("cp1251"))
    start = (f'r @$t0 = 0\nba e 1 {world_start:x} "eb {0x6f2d18+offset:x} {slot}; gc"\n'
             f'ba e 1 {load_streams:x} ".echo OPENED_QUICK_SLOT; gc"\n'
             + setup + f'ba e 1 {entry:x} "{capture}"\ng\n')
    (folder / "start.cdb").write_text(start, encoding="ascii")

def load_from_menu(process, game, bss):
    # Route mouse messages only to the window belonging to this copied executable.
    ui = ct.windll.user32
    callback = ct.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    kernel = ct.windll.kernel32
    kernel.OpenProcess.restype = wt.HANDLE
    kernel.CloseHandle.argtypes = [wt.HANDLE]
    kernel.QueryFullProcessImageNameW.argtypes = [wt.HANDLE, wt.DWORD, wt.LPWSTR, ct.POINTER(wt.DWORD)]
    windows = []
    @callback
    def visit(hwnd, unused):
        rect = wt.RECT()
        if not ui.IsWindowVisible(hwnd) or not ui.GetClientRect(hwnd, ct.byref(rect)) or rect.right < 640:
            return True
        pid = wt.DWORD()
        ui.GetWindowThreadProcessId(hwnd, ct.byref(pid))
        handle = kernel.OpenProcess(0x1000, False, pid.value)
        if handle:
            try:
                name, size = ct.create_unicode_buffer(1024), wt.DWORD(1024)
                if kernel.QueryFullProcessImageNameW(handle, 0, name, ct.byref(size)) and Path(name.value) == game:
                    windows.append((hwnd, pid.value))
            finally:
                kernel.CloseHandle(handle)
        return True
    stop = time.monotonic() + 45
    while not windows and process.poll() is None and time.monotonic() < stop:
        ui.EnumWindows(visit, 0)
        time.sleep(0.1)
    if not windows:
        raise RuntimeError("Game window did not open")
    hwnd, pid = windows[0]
    handle = kernel.OpenProcess(0x10, False, pid)  # PROCESS_VM_READ
    if not handle:
        raise RuntimeError("Cannot read the copied game's menu state")
    try:
        load_from_title(hwnd, handle, bss - 0x68A820)
    finally:
        kernel.CloseHandle(handle)

def collect(out, side, source, profile, cdb, keyboard=False, ticks=COUNT):
    folder = out / side
    copy_game(source, folder)
    exe = folder / "king.exe"
    addresses = (0x53b4c0, 0x68a820, 0x571f20, 0x571d20)
    rng_store = (0x61edda, 0x14)
    if side != "stock":
        drive = side == "sdl"
        build = ROOT / ".local" / ("build-sdl-fixture" if drive else "build")
        stem = "king-drive" if drive else "king"
        shutil.copyfile(build / (stem + ".exe"), exe)
        addresses = symbols(build / (stem + ".map"), exe)
        if ticks != COUNT:
            mapping = (build / (stem + ".map")).read_text()
            srand = int(re.search(r"^\s*\w+:\w+\s+_srand\s+(\w+)", mapping, re.M)[1], 16)
            rng_store = (srand + 13, 0x18)
        if drive:
            if not json.loads((build / "build-config.json").read_text("utf-8-sig"))["fixture"]:
                raise ValueError("Expected the SDL virtual-controller configuration")
            shutil.copyfile(build / "SDL3.dll", folder / "SDL3.dll")
    ini = folder / "TRUCK.INI"
    config = ini.read_text("cp1251")
    player = re.search(r"(?im)^lastp=(.+)$", config)[1].strip()
    if not player or Path(player).name != player:
        raise ValueError("Invalid player profile name")
    shutil.copyfile(profile, folder / (player+".pl1"))
    config = re.sub(r"(?im)^debugtime=.*\n?", "", config)
    ini.write_text(config.replace("[ENV]", "[ENV]\ndebugtime=20", 1), "cp1251")
    trace_commands(folder, side != "sdl", *addresses, keyboard=keyboard, ticks=ticks, rng_store=rng_store)
    manifest = {"exe": digest(exe), "ini": digest(ini), "profile": digest(folder / (player + ".pl1")),
                "debugger": digest(cdb), "slot": "Б.СОХР", "ticks": ticks, "debug_heap": ticks == COUNT}
    if ticks != COUNT:
        cycle = folder / "drive-cycle.bin"
        cycle.write_bytes(b"".join(struct.pack("<hhhH", *drive_sample(i, keyboard)) for i in range(2048)))
        manifest["input_cycle_sha256"] = digest(cycle)
    if side == "stock":
        manifest["steam_helper"] = digest(folder / "ht2ach.dll")
        if manifest["steam_helper"] != STEAM_HELPER:
            raise ValueError("Expected the Steam 8.1 helper with the cabin-camera fix")
    if side == "sdl":
        manifest["sdl_dll"] = digest(folder / "SDL3.dll")
    (folder / "inputs.json").write_text(json.dumps(manifest, indent=2) + "\n")
    with (folder / "debug.log").open("w") as log:
        env = os.environ.copy()
        env.pop("HT2_FIXTURE_KEYBOARD", None)
        env.pop("HT2_FIXTURE_LONG", None)
        if ticks != COUNT:
            env["HT2_FIXTURE_LONG"] = "1"
        if keyboard:
            env["HT2_FIXTURE_KEYBOARD"] = "1"
        heap_options = ["-hd"] if ticks != COUNT else []
        proc = subprocess.Popen([str(cdb), *heap_options, "-y", str(folder), "-cf", "start.cdb", str(exe)], env=env,
                                cwd=folder, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        try:
            load_from_menu(proc, exe, addresses[1])
            proc.wait(timeout=max(100, ticks // 8))
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    rows = []
    transcript = (folder / "debug.log").read_text(errors="replace")
    transcript = re.sub(r"^\d+:\d+> ", "", transcript, flags=re.M)
    if transcript.splitlines().count("OPENED_QUICK_SLOT") != 1:
        raise ValueError(f"{side}: expected exactly one saved-world stream load")
    for tick, frame in re.findall(r"^DRIVE (\d+) ((?:[\da-f]{8} ?)+)$", transcript, re.M):
        if int(tick) != len(rows):
            raise ValueError(f"{side}: non-contiguous samples")
        rows.append(frame.split())
    if len(rows) != ticks+1:
        raise ValueError(f"{side}: {len(rows)} of {ticks+1} samples in {folder}")
    validate(rows, keyboard, ticks != COUNT)
    (folder / "ticks.txt").write_text("\n".join(" ".join(r) for r in rows) + "\n", encoding="ascii")
    def snapshot(label, count):
        values = re.findall(rf"^{label} ((?:[\da-f]{{8}} ){{{count-1}}}[\da-f]{{8}})$", transcript, re.M)
        if len(values) != 1:
            raise ValueError(f"{side}: expected one {label} snapshot with {count} words")
        return values[0].split()
    suspension = {"spring_rates_at_load": snapshot("SPRING_RATES", 4), "tick_2_velocity_z": rows[2][17]}
    forces = snapshot("TRACTION", 8)
    traction = {"wheel_grip": forces[:4], "rear_wheel_force_xy": forces[4:], "velocity_xy": rows[58][15:17]}
    seat = snapshot("SEAT_Z", 2)
    if side == "stock" and seat != ["3fd9999a", "3f39c549"]:
        raise ValueError(f"Unexpected Steam quick-slot seat heights {seat}")
    camera = {"seat_z_at_load": seat, "wheel_shake_at_84": snapshot("WHEEL_SHAKE", 4)}
    if keyboard:
        angles = re.findall(r"^STEER (\d+) ([0-9a-f]{8}) ([0-9a-f]{8})$", transcript, re.M)
        if [int(t) for t, _, _ in angles] != list(range(ticks+1)):
            raise ValueError(f"{side}: incomplete keyboard steering trace")
        wheel = [floats([angle])[0] for _, _, angle in angles]
        if not (0 < wheel[97] < wheel[103] and 0 < wheel[124] < wheel[120]
                and wheel[150] < wheel[142] < 0 and wheel[160] < wheel[164] < 0):
            raise ValueError(f"{side}: wrong steering direction, buildup or release")
        (folder / "steering.txt").write_text("\n".join(" ".join(v) for v in angles) + "\n")
    if ticks != COUNT:
        rng = re.findall(r"^RNG_STATE (\d+) ([0-9a-f]{8})$", transcript, re.M)
        if [int(t) for t, _ in rng] != list(range(ticks+1)):
            raise ValueError(f"{side}: incomplete player-thread CRT state")
        (folder / "rng.txt").write_text("\n".join(value for _, value in rng) + "\n")
        manifest["repeated_control_callbacks"] = transcript.splitlines().count("SAME_WORLD_CLOCK")
        (folder / "inputs.json").write_text(json.dumps(manifest, indent=2) + "\n")
    return rows, suspension, traction, camera

def floats(words):
    return [struct.unpack(">f", bytes.fromhex(w))[0] for w in words]

def validate(rows, keyboard, extended=False):
    origin = floats(rows[0][12:15])
    # The physical cab is offset from the AI actor saved at this depot.
    if math.dist(origin, (-2365.2363, -9.8176, 31.1194)) > .01:
        raise ValueError(f"Unexpected quick-slot vehicle spawn {origin}")
    elapsed = 0.
    for i, row in enumerate(rows):
        if len(row) != 32 or not all(math.isfinite(v) for v in floats(row[3:21])):
            raise ValueError(f"Incomplete or non-finite vehicle frame {i}")
        steering = "00000000"
        if not keyboard:
            steering = "bf000100" if 96 <= i < 136 else "3f000000" if 136 <= i < 176 else "00000000"
        brake = "3f800000" if 200 <= i < 240 else "bf800000"
        gas = "3f800000" if 8 <= i < 180 else "bf800000"
        expected = axis_words(drive_sample(i, keyboard)) if extended else [steering, brake, gas]
        if row[:3] != expected:
            raise ValueError(f"Unexpected steering/brake/throttle sample at {i}: {row[:3]}")
        step, clock = struct.unpack("<dd", struct.pack("<4I", *(int(w,16) for w in row[21:25])))
        if i:
            elapsed += .02
        if clock != elapsed or (i and step != .02):
            raise ValueError(f"Unexpected game clock at {i}: {step}, {clock}")
    speed = lambda i: math.hypot(*floats(rows[i][15:18]))
    if math.dist(origin[:2], floats(rows[COUNT][12:14])) < 1 or speed(200) <= speed(240):
        raise ValueError("Expected the vehicle to travel and slow down under braking")
    if not keyboard and not (floats(rows[128][20:21])[0] < 0 and floats(rows[160][20:21])[0] > 0):
        raise ValueError("Expected both steering directions at the cab")

def describe(rows):
    def xyz(i):
        return floats(rows[i][12:15])
    return {"start_xyz": xyz(0), "end_xyz": xyz(-1), "displacement": math.dist(xyz(0), xyz(-1)),
            "speed_at_brake": math.hypot(*floats(rows[200][15:18])),
            "speed_at_release": math.hypot(*floats(rows[240][15:18]))}

def compare(a, b):
    groups = {"input":(0,3), "orientation":(3,12), "xyz":(12,15),
              "velocity":(15,18), "applied":(18,21), "step":(21,23), "time":(23,25),
              "engine_and_gear":(25,27), "drive_demand":(27,30), "axis_mode_and_power":(30,32)}
    result = {}
    for name,(lo,hi) in groups.items():
        different = [i for i in range(len(a)) if a[i][lo:hi] != b[i][lo:hi]]
        result[name] = {"different":len(different),"first":different[0] if different else None}
    for name, lo, hi in [("xyz",12,15), ("velocity",15,18)]:
        error = [math.dist(floats(r[lo:hi]), floats(s[lo:hi])) for r,s in zip(a,b)]
        result[name].update(max_distance=max(error), tick_of_max=error.index(max(error)))
    return result

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game-dir",type=Path,required=True)
    p.add_argument("--profile",type=Path,required=True)
    p.add_argument("--cdb",type=Path,required=True)
    p.add_argument("--keyboard", action="store_true", help="Replay SDL arrows and Ctrl against native steering actions")
    p.add_argument("--ticks", type=int, choices=(256, 2048, 8192), default=COUNT,
                   help="Use the original 256-tick regression, or the repeating 2,048-tick driving sequence")
    p.add_argument("--keep-run-assets", action="store_true", help="Keep runnable copies after a passing comparison")
    args=p.parse_args()
    src, profile, cdb = (x.resolve() for x in [args.game_dir,args.profile,args.cdb])
    if digest(src/"king.exe") != STOCK or digest(profile) != PROFILE:
        sys.exit("Expected Steam 8.1 and the private respawn profile")
    reports = ROOT / ".local/regressions"
    reports.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="driving-", dir=reports))
    print(out,flush=True)
    runs = {side: collect(out, side, src, profile, cdb, args.keyboard, args.ticks)
            for side in ("stock", "reference", "sdl")}
    samples = {side: run[0] for side, run in runs.items()}
    suspension = {side: run[1] for side, run in runs.items()}
    traction = {side: run[2] for side, run in runs.items()}
    camera = {side: run[3] for side, run in runs.items()}
    camera_matches = all(state == camera["stock"] for state in camera.values())
    suspension_matches = all(state == suspension["stock"] for state in suspension.values())
    traction_matches = all(state == traction["stock"] for state in traction.values())
    result = {"ticks": args.ticks, "seconds_per_tick": .02,
              "device": "keyboard" if args.keyboard else "gamepad",
              "suspension": suspension, "suspension_matches_stock": suspension_matches,
              "tick_58_traction": traction, "traction_matches_stock": traction_matches,
              "tick_84_camera_and_shake": camera, "camera_and_shake_match_stock": camera_matches,
              "hosts": {side: describe(rows) for side, rows in samples.items()},
              "stock_vs_sdl": compare(samples["stock"], samples["sdl"]),
              "reference_vs_sdl": compare(samples["reference"], samples["sdl"])}
    if args.ticks != COUNT:
        rng = {side: (out / side / "rng.txt").read_text().splitlines() for side in runs}
        for left, right in (("stock", "sdl"), ("reference", "sdl"), ("stock", "reference")):
            group = left + "_vs_" + right
            if group not in result:
                result[group] = compare(samples[left], samples[right])
            changes = [i for i, (a,b) in enumerate(zip(rng[left], rng[right])) if a != b]
            result[group]["player_thread_rng"] = {"different": len(changes), "first": changes[0] if changes else None}
    if args.keyboard:
        traces = [digest(out / side / "steering.txt") for side in runs]
        result["steering_trace_matches"] = len(set(traces)) == 1
    print(json.dumps(result, indent=2))
    (out / "comparison.json").write_text(json.dumps(result, indent=2) + "\n")
    motion_differs = any(row["different"] for key in ("stock_vs_sdl", "reference_vs_sdl")
                         for row in result[key].values())
    passed = (suspension_matches and traction_matches and camera_matches and not motion_differs
              and result.get("steering_trace_matches", True))
    if passed and not args.keep_run_assets:
        retire_runs(src, [out / side for side in runs], ROOT / ".local/asset-store/steam81")
    return int(not passed)


if __name__ == "__main__":
    sys.exit(main())
