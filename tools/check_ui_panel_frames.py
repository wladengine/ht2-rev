"""Compare ESC button shadows and the F4 bevel against a native 1024x768 frame."""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image


MODES = ("800x600", "1024x768", "1600x1200", "1920x1080", "1920x1200",
         "2560x1440", "2560x1600", "3840x2160")


def region(folder, mode, label, box):
    with Image.open(folder / f"{mode}-3-{label}.png") as image:
        scale = image.height / 768
        if image.height != int(mode.split("x")[1]) or image.width != image.height * 4 // 3:
            raise ValueError(f"{mode} expected a native 4:3 capture")
        cropped = image.crop(tuple(round(x * scale) for x in box))
        size = (2 * (box[2] - box[0]), 2 * (box[3] - box[1]))
        return np.asarray(cropped.convert("RGB").resize(size, Image.Resampling.LANCZOS),
                          dtype=np.float32)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="directory with the original 1024x768 captures")
    parser.add_argument("candidate", type=Path, help="directory with native playfield captures")
    args = parser.parse_args()
    # Both ESC buttons contain baked black lettering shadows. The silver vertical
    # F4 frame is outside the ledger contents and shared by both panel designs.
    shadow_box = (10, 226, 167, 313)
    bevel_box = (396, 322, 414, 444)
    shadow = region(args.reference, "1024x768", "pause", shadow_box).max(axis=2) < 10
    bevel = region(args.reference, "1024x768", "f4", bevel_box)
    if not shadow.any():
        raise ValueError("Reference buttons have no dark pixels")
    failed = []
    for mode in MODES:
        black = float(region(args.candidate, mode, "pause", shadow_box)[shadow].mean())
        edge = float(np.abs(region(args.candidate, mode, "f4", bevel_box) - bevel).mean())
        print(f"{mode}   ESC black {black:.2f}   F4 frame error {edge:.2f}")
        # Allow resampling of narrow strokes at 600 rows and RGB565 quantization.
        if black > 15 or edge > 22:
            failed.append(mode)
    if failed:
        raise SystemExit("Outside reference tolerance: " + ", ".join(failed))


if __name__ == "__main__":
    main()
