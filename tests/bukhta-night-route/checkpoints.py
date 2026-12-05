"""Locate the Bukhta night-lighting checkpoints in a recorded player trace."""
import argparse
import csv
import os
import hashlib
import json
import math
from pathlib import Path

# Seconds on the reference video clock. Keep the window as well as its anchor:
# several faults change shape as the vehicle crosses the material boundary.
CASES = (
    ("city", 14, 16, 18, "control"),
    ("asphalt", 27, 29, 30, "control"),
    ("grass-entry", 35.65, 36, 37.1, "inspect"),
    ("open-ground", 37.4, 38, 38.8, "control"),
    ("low-bank", 41.55, 42, 42.55, "inspect"),
    ("rejoin", 42.8, 43.9, 44.7, "inspect"),
    ("verge-wedge", 55.5, 58, 59.2, "inspect"),
    ("verge-step", 60.4, 61, 61.8, "inspect"),
    ("grass", 62.2, 63, 63.8, "control"),
    ("fuel-approach", 79.8, 81, 82.5, "inspect"),
    ("sign", 82.8, 85, 85.5, "control"),
    ("highway-entry", 112.8, 114.5, 115.4, "inspect"),
    ("service", 127.8, 128.5, 130.2, "inspect"),
    ("layby", 135.2, 136, 137.1, "inspect"),
)

REFERENCE_VIDEO = os.environ.get("HT2_TEST_VIDEO_SHA256", "").lower()


def trace(folder):
    meta = json.loads((folder / "session.json").read_text())
    origin = meta["video_request_uptime_ms"]
    with (folder / "telemetry.csv").open(newline="") as f:
        return [(((int(r["uptime_ms"]) - origin) % 2**32) / 1000,
                  *(float(r[k]) for k in ("x", "y", "z", "forward_x", "forward_y")),
                  int(r["beam_mode"]))
                for r in csv.DictReader(f) if r["frame"] == "player"]


def match(anchor, candidates, after):
    _, x, y, z, fx, fy, beam = anchor
    best = None
    for t, cx, cy, cz, dx, dy, mode in candidates:
        if t <= after or mode != beam:
            continue
        distance = math.dist((x, y, z), (cx, cy, cz))
        if distance > 2:
            continue
        angle = abs(math.degrees(math.atan2(fx*dy-fy*dx, fx*dx+fy*dy)))
        if angle <= 2 and (best is None or (distance, angle) < best[:2]):
            best = distance, angle, t
    return best


def main():
    # Identify both the images and the poses that index them.
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path, nargs="?")
    args = parser.parse_args()
    inputs = {
        "video.mkv": REFERENCE_VIDEO,
        "telemetry.csv": os.environ.get("HT2_TEST_TRACE_SHA256", "").lower(),
    }
    for filename, expected in inputs.items():
        digest = hashlib.sha256()
        with (args.reference / filename).open("rb") as f:
            for block in iter(lambda: f.read(1024*1024), b""):
                digest.update(block)
        if digest.hexdigest() != expected:
            parser.error(f"{filename} differs from the reference recording")
    baseline = trace(args.reference)
    comparison = trace(args.candidate) if args.candidate else None
    previous = -1
    rows = []
    for name, start, t, end, category in CASES:
        pose = min(baseline, key=lambda p: abs(p[0]-t))
        if abs(pose[0]-t) > .1:
            parser.error(f"no reference pose near {name}")
        row = dict(name=name, category=category, window=[start,end], video_s=t,
                   sample_s=pose[0], xyz=pose[1:4], forward_xy=pose[4:6], beam=pose[6])
        if comparison is not None:
            result = match(pose, comparison, previous)
            row["match"] = None
            if result is not None:
                distance, angle, previous = result
                row["match"] = dict(video_s=previous, distance_m=distance, yaw_error_deg=angle)
        rows.append(row)
    print(json.dumps(rows, indent=2))


if __name__ == "__main__":
    main()
