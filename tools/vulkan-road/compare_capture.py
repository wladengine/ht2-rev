"""Report same-pose lamp deltas or the full-frame intervals of a Bukhta capture."""
import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path

import numpy as np


def read_luma(path, roi):
    from PIL import Image

    with Image.open(path) as image:
        x0, y0, x1, y1 = roi
        if not (0 <= x0 < x1 <= image.width and 0 <= y0 < y1 <= image.height):
            raise ValueError(f"{path}: ROI outside captured frame")
        rgb = np.asarray(image.crop(roi).convert("RGB"), dtype=float)
    return rgb @ np.array([0.2126, 0.7152, 0.0722])


def optical(args):
    control = read_luma(args.muted, args.roi)
    cpu = (read_luma(args.cpu, args.roi) - control).ravel()
    native = (read_luma(args.vulkan, args.roi) - control).ravel()
    corr = np.corrcoef(cpu, native)[0, 1] if cpu.std() and native.std() else None
    return dict(cpu_mean=cpu.mean(), vulkan_mean=native.mean(), correlation=corr,
                absolute_difference_p95=np.percentile(abs(cpu - native), 95))


def timings(args):
    poses = json.loads((args.run / "poses.json").read_text())
    blocks = defaultdict(list)
    with (args.run / "game/timing.csv").open(newline="") as stream:
        for index, mode, milliseconds in csv.reader(stream):
            idx = int(index) - 1
            if idx < 0 or idx >= len(poses):
                raise ValueError(f"Unknown pose {index}")
            if args.start <= poses[idx][0] <= args.end:
                blocks[idx, int(mode)].append(float(milliseconds))
    result = {}
    for mode, name in [(1, args.reference_label), (3, args.candidate_label)]:
        values = [dt for (_, key), times in blocks.items() if key == mode
                  for dt in times[3:-1]]
        if not values:
            raise ValueError(f"No {name} intervals in this window")
        result[name] = dict(frames=len(values), mean_ms=np.mean(values),
                            p95_ms=np.percentile(values, 95))
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    opt = commands.add_parser("optics")
    for role in ("cpu", "muted", "vulkan"):
        opt.add_argument(role, type=Path)
    opt.add_argument("--roi", nargs=4, type=int, required=True,
                     metavar=("LEFT", "TOP", "RIGHT", "BOTTOM"))
    time = commands.add_parser("time")
    time.add_argument("run", type=Path)
    time.add_argument("start", type=float)
    time.add_argument("end", type=float)
    time.add_argument("--reference-label", default="cpu")
    time.add_argument("--candidate-label", default="vulkan")
    args = parser.parse_args()
    print(json.dumps(optical(args) if args.command == "optics" else timings(args),
                     indent=2, allow_nan=False))
