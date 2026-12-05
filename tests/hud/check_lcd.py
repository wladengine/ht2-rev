"""Compare parked bukhta_lights client PNGs from stock-size and LCD playtests."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageFilter


def frame(folder, name, size):
    with Image.open(folder / (name + ".png")) as image:
        if image.size != size:
            raise ValueError(f"{folder}/{name}: expected native client size {size}, got {image.size}")
        return image.convert("RGB")


def ink(image, x):
    # The stationary zero is painted over a horizontal LCD colour band.
    # Estimate coverage from the red channel (zero in the original dark ink).
    mask = Image.new("L", (18, 30))
    partial = 0
    for dy in range(mask.height):
        y = dy + 10
        background = image.getpixel((x-2, y))[0]
        for dx in range(mask.width):
            red = image.getpixel((x-1+dx, y))[0]
            alpha = 1 - red / max(1, background)
            if alpha > 0.12:
                mask.putpixel((dx, dy), 255)
            if 0.12 < alpha < 0.90:
                partial += 1
    return mask.getbbox(), partial


def road(image):
    w, h = image.size
    # Clear stretch east of the player in the local view, away from icons.
    box = (int(.20*w), int(.30*h), int(.28*w), int(.70*h))
    crop = image.crop(box)
    colors = [crop.getpixel((x, y)) for y in range(crop.height) for x in range(crop.width)]
    bits = [255 if g-r > 70 and g-b > 40 else 0 for r,g,b in colors]
    mask = Image.new("L", crop.size)
    mask.putdata(bits)
    return mask, len({pixel for pixel, bit in zip(colors, bits) if bit})


def check(base, trial, width):
    size = (width, width*3//4)
    before, after = [frame(folder, "hud", size) for folder in (base, trial)]
    x = {800:340, 1600:739}[width]
    bounds, old_edges = ink(before, x)
    new_bounds, new_edges = ink(after, x)
    if bounds != (1, 2, 17, 27) or new_bounds != bounds or old_edges or new_edges < 16:
        raise ValueError(f"{width}: speed contour or coverage differs: {bounds}/{new_bounds}, {old_edges}/{new_edges}")
    # A static piece of the driving strip and the original INFO artwork.
    offset = (size[1]-600)//2
    for name, box in [("hud",(0,0,65,50)), ("info",(21,198+offset,111,226+offset)),
                      ("controls",(131,157+offset,149,234+offset))]:
        a,b = [frame(folder, name, size).crop(box) for folder in (base, trial)]
        if ImageChops.difference(a,b).getbbox():
            raise ValueError(f"{width}: changed bezel, baked heading or F1 arrow in {name}")
    # The mirror frame scales with the window. Use its solid lower rim, so
    # traffic moving inside the mirror cannot make the comparison flaky.
    rim = (600, 118, 760, 125) if width == 800 else (1170, 210, 1540, 218)
    heading = (22, 105 + offset, 150, 140 + offset)
    for name in ("controls", "orders", "info", "company"):
        original, candidate = [frame(folder, name, size) for folder in (base, trial)]
        for box in (rim, heading):
            if ImageChops.difference(original.crop(box), candidate.crop(box)).getbbox():
                raise ValueError(f"{width}: panel or mirror moved in {name}")
            if not ImageChops.difference(original.crop(box), before.crop(box)).getbbox():
                raise ValueError(f"{width}: missing panel or mirror in control {name}")
    label = (18,230+offset,110,244+offset)
    a,b = [frame(folder, "info", size).crop(label) for folder in (base, trial)]
    if not ImageChops.difference(a,b).getbbox():
        raise ValueError(f"{width}: cargo lettering did not change")
    (old, old_colors), (new, new_colors) = [road(frame(folder, "zoom", size)) for folder in (base, trial)]
    if not old.getbbox() or not new.getbbox() or new_colors < old_colors+16:
        raise ValueError(f"{width}: absent or unsmoothed map road")
    for a,b in ((old,new),(new,old)):
        matched = ImageChops.multiply(a,b.filter(ImageFilter.MaxFilter(5)))
        if matched.histogram()[255] < .97 * a.histogram()[255]:
            raise ValueError(f"{width}: road shifted beyond two pixels")
    print(f"{width} x {size[1]}: speed {old_edges} -> {new_edges} partial pixels; "
          f"road {old_colors} -> {new_colors} colours")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("base800","trial800","base1600","trial1600"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    check(args.base800,args.trial800,800)
    check(args.base1600,args.trial1600,1600)
