"""Add a wider company ledger grid to private ESC archives."""
import argparse
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageDraw
from build_save_panels import texture_records, unpack, pack


def ledger(pixels):
    stock = Image.fromarray(pixels.astype("uint8"))
    art = stock.copy()
    # Raise the company title to make room for two pairs of full-width amounts.
    title = stock.crop((93, 418, 294, 437))
    mask = np.clip((np.asarray(title).min(axis=2).astype(float)-80)*2.8, 0, 255).astype("uint8")
    art.paste(title, (93, 368), Image.fromarray(mask))
    glass = stock.crop((229, 546, 336, 563)).point(lambda v: max(9, int(v*0.72)))
    grid = ImageDraw.Draw(art)
    for i, (a, b) in enumerate(((30, 78), (148, 207), (226, 266), (286, 360))):
        x = 31 + (i % 2)*164
        y = 406 + (i // 2)*46
        art.paste(glass.resize((164, 46), Image.Resampling.BILINEAR), (x, y))
        grid.rectangle((x, y, x+164, y+45), outline=(155, 171, 167))
        art.paste(stock.crop((a, 457, b, 476)), (x+(164-b+a)//2, y+1))
    # Keep the scroll control and its hit targets at their original coordinates.
    for x, end, a, b in ((89, 137, 102, 147), (138, 248, 162, 223), (249, 339, 252, 311)):
        art.paste(glass.resize((end-x, 221), Image.Resampling.BILINEAR), (x, 524))
        art.paste(stock.crop((a, 525, b, 543)), (x+(end-x-b+a)//2, 525))
        grid.line((x-1, 524, x-1, 744), fill="white")
    for y in range(524, 745, 20):
        grid.line((88, y, 338, y), fill="white")
    return np.asarray(art)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("common", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    for depth in (15, 16):
        archive = f"esc{depth}.RES"
        prefix, records, tail = texture_records((args.common/archive).read_bytes())
        textures = {name.split()[0].lower(): data for name, data in records}
        directory = f"m_{depth}\\".encode()
        original = textures[directory+b"backmy.txr"]
        name = directory+b"f4ledger.txr"
        if name in textures:
            raise ValueError("Archive already contains the company ledger")
        records.append((name, pack(original, ledger(unpack(original, depth)), depth)))
        with (args.output/archive).open("xb") as out:
            out.write(prefix + f"TEXTUREFILES {len(records)}\0".encode())
            for name, data in records:
                out.write(name + b"\0" + struct.pack("<I", len(data)) + data)
            out.write(tail)


if __name__ == "__main__":
    main()
