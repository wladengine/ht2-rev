"""Check the parked Bukhta driver names and the controlled finish notice in native client PNGs."""
import argparse
from pathlib import Path

from PIL import Image


def crop(folder, name, size, box):
    with Image.open(folder / (name + ".png")) as frame:
        if frame.size != size:
            raise ValueError(f"{folder}/{name}.png: expected {size}, got {frame.size}")
        return frame.convert("RGB").crop(box)


def check(folder, width):
    size = width, width * 3 // 4
    vertical = (size[1] - 600) // 2
    for name, panel, x, y in (("АНЯ", "orders", 62, 315), ("ВЛАД", "orders", 74, 183),
                              ("ДАНИЭЛЬ", "company", 31, 312)):
        y += vertical
        glyph = crop(folder, panel, size, (x, y, x+5, y+9))
        def level(col, row):
            return min(glyph.getpixel((col, row)))

        if min(level(2, 0), level(0, 8), level(4, 8)) < 210:
            raise ValueError(f"{name}: missing apex or foot of the nine-pixel А")
        if max(level(2, 3), level(2, 4)) > 70 or min(level(1, 3), level(3, 3)) < 190:
            raise ValueError(f"{name}: closed or broken А counter")
        if min(level(col, 5) for col in (1, 2, 3)) < 190:
            raise ValueError(f"{name}: broken А crossbar")
        if not 80 <= level(1, 1) <= 200:
            raise ValueError(f"{name}: missing sloped edge coverage")

    # The native notice is centred on a black field. Use the actual opening
    # capital as a reference for the top and baseline of both groups of !!!.
    x = (width - 800) // 2
    y = 556 + size[1] - 600
    def ink_rows(left, span):
        ink = crop(folder, "notice", size, (left+x, y, left+x+span, y+15))
        return [row for row in range(ink.height)
                if any(min(ink.getpixel((col, row))) > 96 for col in range(span))]

    capital = ink_rows(295, 5)
    if len(capital) != 9:
        raise ValueError(f"unexpected cap height in the finish notice: {capital}")
    for start in (365, 495):
        for offset in (0, 3, 6):
            rows = ink_rows(start + offset, 2)
            expected = capital[:6] + capital[7:]
            if rows != expected or ink_rows(start + offset + 2, 1):
                raise ValueError(f"unaligned or joined ! at column {start+offset}: {rows}")
    print(f"{width} x {size[1]}: three open А counters, six aligned marks with separate dots")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture800", type=Path)
    parser.add_argument("capture1600", type=Path)
    args = parser.parse_args()
    check(args.capture800, 800)
    check(args.capture1600, 1600)
