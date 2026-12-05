"""Build optional F3 one-, two- and three-order textures from the copied game's ESC archives."""
import argparse
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageDraw

from build_save_panels import pack, texture_records, unpack
from build_f3_panel_trial import extend


def layout(original, slots):
    wide = Image.fromarray(extend(original))
    stock = Image.fromarray(original.astype("uint8"))
    plate = Image.new("RGB", (267, 1200))
    orders = 582 - 44 * slots
    portrait = orders - 126

    # Locate the black gutter immediately inside the steel lip. Keep the outer
    # casing continuous even where rows of the interior form repeat.
    source = np.asarray(wide)
    inside = np.max(source[:, :259], axis=2) < 12
    gutter = np.where(inside, np.arange(259), 0).max(axis=1)
    old_edge = np.zeros(1200)

    def band(source, destination):
        top, bottom = source
        y, end = destination
        old_edge[y:end] = np.interp(np.linspace(top, bottom-1, end-y), np.arange(1200), gutter)
        plate.paste(wide.crop((0, top, 267, bottom)).resize(
            (267, end-y), Image.Resampling.BILINEAR), (0, y))

    band((0, 389), (0, portrait))
    band((389, 477), (portrait, orders-38))
    band((477, 515), (orders-38, orders))
    band((515, 556), (orders, 604))
    band((556, 566), (604, 612))
    band((515, 556), (612, 704))
    band((606, 705), (704, 803))
    band((705, 723), (803, 831))
    band((723, 846), (831, 954))
    band((846, 1200), (954, 1200))

    draw = ImageDraw.Draw(plate)
    # Use the unlettered recess as the writing surface. All baked titles are
    # taken from the original texture at their original pixel pitch.
    glass = stock.crop((18, 532, 114, 555))
    # One writing surface for the heading, consignments, bonus gauge and
    # account. Draw shared rules once, so adjacent rows have a single edge.
    left, right = 16, 225
    top, bottom = orders-38, 704
    lip = (122, 146, 139)
    plate.paste(glass.resize((right-left+1, bottom-top+1), Image.Resampling.BILINEAR), (left, top))
    draw.rectangle((left, top, right, bottom), outline=lip)
    for y in [orders+i*44 for i in range(slots+1)] + [612, 658]:
        draw.line((left, y, right, y), fill=lip)
    # The printed labels come from the same localized source texture.
    plate.paste(stock.crop((45, 503, 91, 523)), (21, top+9))
    plate.paste(stock.crop((117, 494, 172, 529)).resize((42, 26), Image.Resampling.LANCZOS), (21, 584))
    draw.rectangle((69, 593, 221, 601), outline=lip)
    for y, (start, end) in zip((612, 658), ((18, 70), (115, 174))):
        plate.paste(stock.crop((start, 567, end, 586)), (21, y+2))
    # Clear the model strip for a taller baseline above the existing icons.
    plate.paste(glass.resize((158, 26), Image.Resampling.BILINEAR), (43, 804))
    result = np.array(plate)
    knots = [0, portrait, orders, 604, 704, 831, 954, 1200]
    old_y = np.interp(np.arange(1200), knots, [0, 389, 515, 584, 637, 723, 846, 1200])
    for y, sample in enumerate(old_y):
        sy = min(1199, round(sample))
        old, new = round(old_edge[y]), int(gutter[sy])
        result[y, old+1:new+1] = 0
        result[y, new+1:] = source[sy, new+1:]
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("common", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    for depth in (15, 16):
        archive = f"esc{depth}.RES"
        prefix, records, tail = texture_records((args.common / archive).read_bytes())
        directory = f"m_{depth}\\".encode()
        textures = {name.split()[0].lower(): data for name, data in records}
        original = textures[directory + b"backf3.txr"]
        pixels = unpack(original, depth)
        for slots in (1, 2, 3):
            name = directory + f"f3grid{slots}.txr".encode()
            if name in textures:
                raise ValueError(f"{name!r} already exists")
            records.append((name, pack(original, layout(pixels, slots), depth)))
        with (args.output / archive).open("xb") as out:
            out.write(prefix + f"TEXTUREFILES {len(records)}\0".encode())
            for name, data in records:
                out.write(name + b"\0" + struct.pack("<I", len(data)) + data)
            out.write(tail)


if __name__ == "__main__":
    main()
