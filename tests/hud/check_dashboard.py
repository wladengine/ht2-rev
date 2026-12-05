"""Check native client captures of the parked bukhta_lights truck (Pillow)."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageStat


def capture(folder, camera, size):
    with Image.open(folder / (camera + ".png")) as image:
        if image.size != size:
            raise ValueError(f"{folder}/{camera}: expected client {size}, got {image.size}")
        return image.convert("RGB")


def speed_digit(image, box):
    # Separate the dark ink of the stationary zero from the green LCD background.
    ink = image.crop(box).convert("L").point(lambda gray: 255 if gray < 35 else 0)
    bounds = ink.getbbox()
    if not bounds:
        raise ValueError("Missing speed digit")
    left, top, right, bottom = bounds
    return right - left, bottom - top


def check_camera(args, camera):
    low = capture(args.base800, camera, (800, 600))
    trial_low = capture(args.trial800, camera, (800, 600))
    speed_cell = (302, 0, 405, 50)
    if ImageChops.difference(low.crop(speed_cell), trial_low.crop(speed_cell)).getbbox():
        raise ValueError(f"{camera}: speed cell changed at 800 x 600")

    base = capture(args.base1600, camera, (1600, 1200))
    trial = capture(args.trial1600, camera, (1600, 1200))
    before = speed_digit(base, (719, 11, 757, 39))
    after = speed_digit(trial, (391, 16, 448, 58))
    if before != (16, 25) or after != (24, 37):
        raise ValueError(f"{camera}: unexpected speed digit bounds {before} -> {after}")

    # Compare native instrument artwork against the enlarged crop at the same size.
    # The radio bezel is stationary even while the message text scrolls.
    for label, (left, top, right, bottom) in [
        ("speed and gear", (240, 4, 445, 46)),
        ("lamp", (451, 4, 510, 46)),
        ("radio bezel", (684, 11, 706, 40)),
    ]:
        ref = base.crop((469 + left, top, 469 + right, bottom))
        box = (11 + left, top, 11 + right, bottom)
        crop = trial.crop(tuple(value * 3 // 2 for value in box))
        restored = crop.resize(ref.size, Image.Resampling.BOX)
        error = ImageStat.Stat(ImageChops.difference(ref, restored)).mean
        if max(error) > 8:
            raise ValueError(f"{camera}: {label} differs, mean RGB errors {error}")
    print(f"{camera}: 800 x 600 speed cell matches; 1600 x 1200 digit {before} -> {after}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("base800", "trial800", "base1600", "trial1600"):
        parser.add_argument(name, type=Path, help="directory containing cabin.png and outside.png")
    args = parser.parse_args()
    for camera in ("cabin", "outside"):
        check_camera(args, camera)
