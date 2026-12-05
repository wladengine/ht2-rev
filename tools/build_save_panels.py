"""Build widened Load/Save artwork from a copied Steam RES and a private cover image."""
import argparse
from pathlib import Path
import struct

import numpy as np
from PIL import Image, ImageFilter


def smooth(x):
    t = np.clip(x, 0, 1)
    return t * t * (3 - 2*t)


def texture_records(data):
    start = data.index(b"TEXTUREFILES ")
    pos = data.index(0, start)
    count = int(data[start:pos].split()[1])
    pos += 1
    records = []
    for _ in range(count):
        end = data.index(0, pos)
        header = data[pos:end]
        size, = struct.unpack_from("<I", data, end+1)
        pos = end+5
        records.append((header, data[pos:pos+size]))
        pos += size
    if not data.startswith(b"COLORS ", pos):
        raise ValueError("Unexpected end of texture table")
    return data[:start], records, data[pos:]


def unpack(blob, mode):
    w, h = struct.unpack_from("<HH", blob, 12)
    end = 30 + 2*w*h
    if (blob[:3] != b"\x0c\x00\x02" or blob[16:18] != b"\x10\x20" or
            blob[end:end+4] != b"PFRM" or struct.unpack_from("<I", blob, 26)[0] != end):
        raise ValueError("Expected a top-down 16-bit TXR with local format record")
    v = np.frombuffer(blob, "<u2", w*h, 30).reshape(h, w).astype(int)
    green = 31 if mode == 15 else 63
    return np.stack(((v >> (10 if mode == 15 else 11) & 31)*255//31,
                     (v >> 5 & green)*255//green, (v & 31)*255//31), axis=-1)


def pack(template, pixels, mode):
    w, h = struct.unpack_from("<HH", template, 12)
    header = bytearray(template[:30])
    height, width, _ = pixels.shape
    struct.pack_into("<HH", header, 12, width, height)
    struct.pack_into("<I", header, 26, 30 + 2*width*height)
    r, g, b = np.clip(np.rint(pixels), 0, 255).astype(int).transpose(2, 0, 1)
    green = 31 if mode == 15 else 63
    bits = (((r*31+127)//255 << (10 if mode == 15 else 11)) |
            ((g*green+127)//255 << 5) | (b*31+127)//255)
    return header + bits.astype("<u2").tobytes() + template[30+2*w*h:]


def make_panel(old, cover, dialog):
    if old.shape != (1200, 215, 3):
        raise ValueError("Expected the original 215 by 1200 backplate")
    y, x = np.indices((1200, 307))
    rows = y[:, 0]
    cut = np.maximum(0, (173-183*((rows-600)/600)**2).astype(int))
    # Trace the original right border of each engraved field. Save has
    # a separate edit box above the list.
    fields = [(467, 663)] if dialog == "load" else [(467, 487), (507, 663)]
    rules = [443, 803]
    for top, bottom in fields:
        band = old[top+1:bottom, 149:164]
        brightness = band.min(axis=2) + band.max(axis=2)
        cut[top+1:bottom] = 147 + brightness.argmax(axis=1)
        cut[top], cut[bottom] = cut[top+1], cut[bottom-1]
        rules.extend((top, bottom))
    offset = x-cut[:, None]
    t = np.clip((offset+.5)/92, 0, 1)
    source_x = np.clip(np.where(offset<0, x, x-92), 0, 214)
    base = old[y, source_x].copy().astype(float)
    # Muted glass ramp sampled from the accepted cover mock-up.
    keys = [0,185,265,335,390,443,466,467,468,505,553,600,638,662,663,664,695,730,773,820,875,940,1200]
    colors = [0,0,0x040808,0x112021,0x2b3d3b,0x405551,0x475750,0x75847e,0x232923,
              0x202821,0x141b18,0x121312,0x171212,0x1a1a15,0x7b827c,0x252320,
              0x25221d,0x312b25,0x26201d,0x171211,0x080708,0,0]
    ramp = np.stack([np.interp(rows, keys, [(c >> shift) & 255 for c in colors])
                     for shift in (16, 8, 0)], axis=1)[:, None, :]
    edge = old[rows, np.maximum(0, cut-1)][:, None, :]
    fade = smooth(np.minimum(offset+.5, 92-offset-.5)/6)[:, :, None]
    fill = edge + (ramp-edge)*fade
    for row in rules:
        fill[row] = old[row, 100]
    inside = (offset>=0) & (offset<92)
    base[inside] = fill[inside]
    sx, sy = (x-52)/1.62+44, (y-462)/1.62+162
    if cover.width < 184 or cover.height < 384:
        raise ValueError("Provide the cover at its original 322 by 460 framing")
    pixels = np.asarray(cover.convert("RGB"), dtype=float)
    ix = np.clip(sx.astype(int), 0, pixels.shape[1]-2)
    iy = np.clip(sy.astype(int), 0, pixels.shape[0]-2)
    fx, fy = (sx-ix)[:, :, None], (sy-iy)[:, :, None]
    upper = pixels[iy,ix]*(1-fx) + pixels[iy,ix+1]*fx
    lower = pixels[iy+1,ix]*(1-fx) + pixels[iy+1,ix+1]*fx
    luma = np.clip(((upper*(1-fy)+lower*fy) @ [.33,.51,.16])/255, 0, 1)**.83
    hi = [97,124,113] + smooth((iy-240)/92)[:, :, None]*[8,-28,-32]
    tint = [6,12,11] + (hi-[6,12,11])*luma[:, :, None]
    alpha = (smooth((x-38)/29)*smooth((sx-29)/18)*smooth((182-sx)/20)*
             smooth((sy-161)/20)*smooth((382-sy)/22)*smooth((92-offset)/50))
    alpha[rules] = 0
    return np.clip(base + alpha[:, :, None]*(.59*tint-.12*base), 0, 255)


def button_ink(sprite, lit, pressed, state, background):
    # Lit and idle use different ink over the same photographic rectangle.
    # That difference isolates the real glyphs, including their thin edges.
    coverage = np.abs(lit-pressed).max(axis=2)
    if state == "ap":  # the shifted lettering and underline live in this image
        coverage = np.minimum(sprite[:,:,0], sprite[:,:,1]) - sprite[:,:,2]
    alpha = np.clip((coverage-6)/40, 0, 1)[:, :, None]
    mask = Image.fromarray(np.uint8(alpha[:,:,0]*255))
    shadow = np.asarray(mask.filter(ImageFilter.GaussianBlur(1.1)))/255
    background = background*(1-.46*shadow[:, :, None])
    return background*(1-alpha) + sprite*alpha


def build(source, target, cover, mode):
    prefix, records, tail = texture_records(source.read_bytes())
    lookup = {name.split()[0].lower(): blob for name, blob in records}
    folder = f"m_{mode}\\".encode()
    replacements, additions = {}, []
    for dialog in ("load", "save"):
        key = folder + f"backesc{dialog}.txr".encode()
        original = lookup[key]
        plate = make_panel(unpack(original, mode), cover, dialog)
        replacements[key] = pack(original, plate, mode)
        for button, y in ((dialog,679), ("delgame",724), ("nsave",769)):
            def state_key(state):
                return folder + f"{button}_{state}.txr".encode()
            lit, pressed = [unpack(lookup[state_key(s)], mode) for s in ("a","p")]
            for state in ("p","a","ap","f"):
                blob = lookup.get(state_key(state))
                if blob is None:
                    continue
                sprite = unpack(blob, mode)
                h, w = sprite.shape[:2]
                pixels = button_ink(sprite, lit, pressed, state, plate[y:y+h,24:24+w])
                alias = folder + f"wide_{dialog}_{button}_{state}.txr".encode()
                additions.append((alias, pack(blob, pixels, mode)))
    with target.open("xb") as out:
        out.write(prefix)
        out.write(f"TEXTUREFILES {len(records)+len(additions)}\0".encode())
        for name, blob in records+additions:
            payload = replacements.get(name.split()[0].lower(), blob)
            out.write(name + b"\0" + struct.pack("<I", len(payload)))
            out.write(payload)
        out.write(tail)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("common", type=Path, help="source COMMON directory")
    parser.add_argument("cover", type=Path, help="private reference image")
    parser.add_argument("output", type=Path, help="directory for two new RES files")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with Image.open(args.cover) as image:
        for depth in (15,16):
            name = f"esc{depth}.RES"
            build(args.common/name, args.output/name, image, depth)
