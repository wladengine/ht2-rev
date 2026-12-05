"""Record one staged Windows game. Each session owns its MKV, trace and fatal logs."""
import csv
import ctypes
from ctypes import wintypes
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


def encoder(folder):
    configured = folder / "ffmpeg-path.txt"
    path = configured.read_text(encoding="utf-8-sig").strip() if configured.is_file() else shutil.which("ffmpeg")
    if not path or not Path(path).is_file():
        raise OSError("FFmpeg не найден. Укажите путь к ffmpeg.exe в ffmpeg-path.txt рядом с игрой.")
    return path


def game_window(pid):
    user = ctypes.windll.user32
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def visit(hwnd, unused):
        owner, rect = wintypes.DWORD(), wintypes.RECT()
        user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user.IsWindowVisible(hwnd) and user.GetClientRect(hwnd, ctypes.byref(rect)):
            if rect.right >= 640 and rect.bottom >= 480:
                found.append((rect.right * rect.bottom, hwnd))
        return True

    user.EnumWindows(visit, 0)
    return max(found)[1] if found else None


def snapshot_profile(folder, out):
    name = ctypes.create_unicode_buffer(256)
    ctypes.windll.kernel32.GetPrivateProfileStringW("EFFECTS", "lastp", "", name, len(name),
                                                   str(folder / "TRUCK.INI"))
    for profile in folder.glob("*.pl1"):
        if profile.stem.casefold() == name.value.casefold():
            dest = out / "saves-before" / profile.name
            dest.parent.mkdir()
            shutil.copyfile(profile, dest)
            return {"path": dest.relative_to(out).as_posix(),
                    "sha256": hashlib.sha256(dest.read_bytes()).hexdigest()}
    return None


def count_controls(path):
    with path.open(encoding="ascii", newline="") as stream:
        rows = csv.DictReader(stream)
        count = 0
        for row in rows:
            if (row.get("sample") != str(count) or not row.get("z") or
                    not all(row.get(k) for k in ("steer", "gas", "brake", "dt_s"))):
                raise OSError(f"Неполная строка ввода {count} в {path}")
            count += 1
        return count


def record(folder):
    exe = folder / "king.exe"
    ffmpeg = encoder(folder)
    sessions = folder / "sessions"
    sessions.mkdir(exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix=datetime.now().strftime("%Y%m%d-%H%M%S-"), dir=sessions))
    info = {"start": datetime.now().astimezone().isoformat(), "exe_sha256": hashlib.sha256(exe.read_bytes()).hexdigest()}
    # These launcher choices live in the environment, outside TRUCK.INI.
    # They describe the request. The renderer can still fall back at runtime.
    info["renderer_requested"] = {key: os.environ.get(key) == "1"
                                  for key in ("HT2_VULKAN_ROAD", "HT2_VK_SHADOW_MAPS")}
    info["renderer_files_sha256"] = {
        name: hashlib.sha256((folder / name).read_bytes()).hexdigest()
        for name in ("ddraw.dll", "d3d9.dll", "ht2-road-vulkan.dll")
        if (folder / name).is_file()
    }
    meta = out / "session.json"

    def save():
        tmp = meta.with_suffix(".tmp")
        tmp.write_text(json.dumps(info, indent=2), encoding="utf-8")
        tmp.replace(meta)

    save()
    shutil.copy2(folder / "TRUCK.INI", out)
    if (folder / "d2gi.ini").is_file():
        shutil.copy2(folder / "d2gi.ini", out)
    logs = [folder / name for name in ("warn.log", "d2gi.log")]
    previous = {p: p.stat().st_mtime_ns if p.exists() else None for p in logs}
    controls = out / "controls.csv"
    info["controls_format"] = 1
    info["profile_before"] = snapshot_profile(folder, out)
    env = dict(os.environ, HT2_PLAYTEST_TRACE=str(out / "telemetry.csv"),
               HT2_PLAYTEST_FRAME_TIMES=str(out / "frame-times.csv"),
               HT2_PLAYTEST_CONTROLS=str(controls))
    game = subprocess.Popen([exe], cwd=folder, env=env)
    info["pid"] = game.pid
    save()
    video = None
    error = None
    with (out / "ffmpeg.log").open("wb") as log:
        try:
            while game.poll() is None:
                hwnd = game_window(game.pid)
                if hwnd:
                    graph = (f"gfxcapture=hwnd={hwnd}:width=1600:height=1200:capture_border=1:capture_cursor=0:"
                             "max_framerate=30:resize_mode=scale_aspect,setpts=PTS-STARTPTS,hwdownload,format=bgra,format=yuv420p")
                    info["video_request_uptime_ms"] = ctypes.windll.kernel32.GetTickCount() & 0xffffffff
                    video = subprocess.Popen([ffmpeg, "-hide_banner", "-loglevel", "warning", "-filter_complex", graph,
                                              "-an", "-r", "30", "-c:v", "mpeg4", "-q:v", "4",
                                              "-cluster_time_limit", "1000", str(out / "video.mkv")],
                                             stdin=subprocess.PIPE, stdout=log, stderr=log,
                                             creationflags=subprocess.CREATE_NO_WINDOW)
                    save()
                    break
                time.sleep(.1)
            while game.poll() is None:
                if (video and video.poll() is not None and not error and
                        (video.returncode or game_window(game.pid))):
                    error = f"FFmpeg завершился до выхода из игры. Подробности: {out / 'ffmpeg.log'}"
                    info["video_error"] = error
                    save()
                time.sleep(.2)
        finally:
            if video and video.poll() is None:
                try:
                    video.communicate(b"q\n", timeout=12)
                except subprocess.TimeoutExpired:
                    video.kill()
                    video.wait()
            info.update(game_exit=game.poll(), video_exit=video.returncode if video else None)
            for p in logs:
                if p.exists() and p.stat().st_mtime_ns != previous[p]:
                    shutil.copy2(p, out)
            save()
    if info["game_exit"]:
        code = info["game_exit"] & 0xffffffff
        raise OSError(f"Игра завершилась с кодом 0x{code:08X}. Файлы записи: {out}")
    info["controls_samples"] = count_controls(controls) if controls.exists() else 0
    save()
    if not info["controls_samples"]:
        raise OSError(f"Нет записи управления игрока. Проверьте {out}")
    outputs = (out / "video.mkv", out / "telemetry.csv")
    if error or not video or video.returncode or not all(p.is_file() and p.stat().st_size for p in outputs):
        raise OSError(error or f"Запись неполна. Проверьте {out}")
    return out


if __name__ == "__main__":
    try:
        record(Path(sys.argv[1]).resolve())
    except (OSError, subprocess.SubprocessError) as exc:
        ctypes.windll.user32.MessageBoxW(None, str(exc), "Запись плейтеста", 16)
        sys.exit(1)
