"""Check the dashboard seam in native SDL3 frames of a parked truck (Pillow)."""

import argparse
from pathlib import Path

from PIL import Image, ImageChops


def load_frame(path):
    with Image.open(path) as image:
        return image.convert("RGB")


def changed_fraction(control, panel, box):
    difference = ImageChops.difference(control.crop(box), panel.crop(box))
    red, green, blue = difference.split()
    histogram = ImageChops.lighter(ImageChops.lighter(red, green), blue).histogram()
    return sum(histogram[15:]) / ((box[2] - box[0]) * (box[3] - box[1]))


def check(live_path, panel_paths):
    live = load_frame(live_path)
    width, height = live.size
    field = height * 4 // 3
    if field > width:
        raise ValueError(f"Expected a centered 4:3 playfield, got {live.size}")
    left = (width - field) // 2
    top = max(50, (50 * height + 384) // 768)
    # Sample the bottom bezel, away from the moving digits. The strip below it
    # must change substantially: a closed or missing panel is an invalid test.
    bezel = left + 12, top - 6, left + field // 7, top
    road = left + 12, top, left + field // 7, top + 12
    failed = False
    for path in panel_paths:
        panel = load_frame(path)
        if panel.size != live.size:
            raise ValueError(f"{path}: expected {live.size}, got {panel.size}")
        above = changed_fraction(live, panel, bezel)
        below = changed_fraction(live, panel, road)
        print(f"{path.name}: bezel changed {above:.1%}, panel band changed {below:.1%}")
        failed |= above > 0.02 or below < 0.20
    if failed:
        raise SystemExit("Dashboard overlap or missing panel in the captured frames")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("live", type=Path)
    parser.add_argument("panels", nargs=3, type=Path, metavar="PANEL")
    args = parser.parse_args()
    check(args.live, args.panels)
