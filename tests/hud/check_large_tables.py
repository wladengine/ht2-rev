"""Check the F2/F4 cell fit, edge coverage and the F3 diagram in native Bukhta captures."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops


def frame(folder, name, size):
    with Image.open(folder / (name + ".png")) as image:
        if image.size != size:
            raise ValueError(f"{folder}/{name}: expected {size}, got {image.size}")
        return image.convert("RGB")


def check(prior, current, icon_control, size):
    dy = (size[1] - 600) // 2
    cells = [("ВЛАД", "orders", (57, 177, 122, 196)),
             ("АНЯ", "orders", (57, 309, 122, 328)),
             ("ДАНИЭЛЬ", "company", (19, 305, 88, 324))]
    for name, panel, (x0, y0, x1, y1) in cells:
        box = (x0, y0 + dy, x1, y1 + dy)
        a, b = [frame(folder, panel, size).crop(box) for folder in (prior, current)]
        if size[0] == 800:
            if ImageChops.difference(a, b).getbbox():
                raise ValueError(f"800 x 600: {name} changed")
            continue

        def ink(image):
            mask = Image.new("L", image.size)
            mask.putdata([255 if min(image.getpixel((x, y))) > 90 else 0
                          for y in range(image.height) for x in range(image.width)])
            return mask.getbbox()

        before, after = ink(a), ink(b)
        if not before or not after:
            raise ValueError(f"missing {name}")
        l, t, r, bottom = after
        if r-l < before[2]-before[0]+8 or bottom-t < before[3]-before[1]+3:
            raise ValueError(f"{name} did not grow: {before}, {after}")
        if name == "ДАНИЭЛЬ" and not (59 <= r-l <= 63 and r <= b.width-2 and bottom < b.height):
            raise ValueError(f"{name} touches the next cell or lost a letter: {after}")
        red = b.getchannel("R").histogram()
        tones = sum(count > 0 for count in red[36:230])
        if tones < 36:
            raise ValueError(f"too few intermediate intensities in {name}: {tones}")
        print(f"{name}: {before[2]-before[0]}x{before[3]-before[1]} -> {r-l}x{bottom-t}, "
              f"{tones} intermediate red-channel values")

    # The F1 key symbols and the previous round's aligned bottom message
    # still use the small font. Compare the same fixture at native size.
    w, h = size
    for panel, region in (("controls", (131, 157+dy, 149, 234+dy)),
                          ("notice", (w//2-112, h-46, w//2+112, h-25))):
        a, b = [frame(folder, panel, size).crop(region) for folder in (prior, current)]
        if ImageChops.difference(a, b).getbbox():
            raise ValueError(f"{size}: unexpected change in {panel}")

    box = (18, 420 + dy, 173, 539 + dy)
    data = frame(current, "info", size).crop(box)
    for folder in (prior, icon_control):
        control = frame(folder, "info", size).crop(box)
        if ImageChops.difference(data, control).getbbox():
            raise ValueError(f"{size}: changed F3 truck or indicator block against {folder}")
    print(f"{size[0]}x{size[1]}: F3 diagram matches both controls")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("prior800", "current800", "original800", "prior1600", "current1600", "original1600"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    check(args.prior800, args.current800, args.original800, (800, 600))
    check(args.prior1600, args.current1600, args.original1600, (1600, 1200))
