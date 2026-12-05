"""Build the private LCD glyph atlases and the larger F2/F4 coverage atlas."""
import argparse
import struct
import sys
from array import array
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def rounded_mask(mask):
    # Scale2x reconstructs diagonal corners from neighbours without blurring
    # straight segments. The native blit samples four texels per output pixel.
    w, h = mask.size
    pad = Image.new("L", (w + 2, h + 2))
    pad.paste(mask, (1, 1))
    p = pad.load()
    hi = Image.new("L", (2 * w, 2 * h))
    out = hi.load()
    for y in range(h):
        for x in range(w):
            up, down = p[x+1, y], p[x+1, y+2]
            left, right = p[x, y+1], p[x+2, y+1]
            center = p[x+1, y+1]
            for j, vertical in enumerate((up, down)):
                for i, horizontal in enumerate((left, right)):
                    corner = up != down and left != right and vertical == horizontal
                    out[2*x+i, 2*y+j] = vertical if corner else center
    return hi


BRIGHT_LEVELS = (0, 16, 63, 143, 255)
DARK_LEVELS = (0, 64, 128, 191, 255)


def keyed_coverage(mask, bright_ink):
    # A 2:1 colour-keyed blit can represent five coverage levels. Round the
    # *total* ink per output pixel, then keep the most covered subpixels.
    # Thresholding each subpixel separately loses fine diagonal strokes.
    # On the Windows playtest blitter a bright texel fades toward the zero
    # key during filtering, then blends by coverage again. Measured in a
    # white-on-black notice, 0..4 texels produce 0, 16, 63, 143 and 255.
    # For dark ink the fading background is the dominant, linear term.
    levels = BRIGHT_LEVELS if bright_ink else DARK_LEVELS
    pixels = mask.load()
    output = Image.new("L", mask.size)
    bits = output.load()
    for y in range(0, mask.height, 2):
        for x in range(0, mask.width, 2):
            samples = [(x, y), (x+1, y+1), (x+1, y), (x, y+1)]
            total = sum(pixels[pos] for pos in samples)
            count = min(range(5), key=lambda n: abs(4*levels[n] - total))
            for pos in sorted(samples, key=pixels.__getitem__, reverse=True)[:count]:
                bits[pos] = 255
    return output


# Optical hints at the native matrix size. Each digit is the number of
# covered texels in a 2x2 output pixel. Keep an open counter above the A
# crossbar and one empty row between the exclamation stem and its dot.
A_HINT = ("01410", "03430", "04240", "14041", "23032", "34443", "41114", "41014", "41014")
BANG_HINT = ("44", "44", "43", "43", "42", "32", "00", "44", "43")
MATRIX_HINTS = {"A": A_HINT, "А": A_HINT, "!": BANG_HINT}


def letter(font, character, cell, left, right, bright_ink, use_hints=True):
    # Common baseline for accents, uppercase letters and descenders. Fit wide
    # letters horizontally within their original advance, preserving their height.
    scale = 8
    w, h = cell
    baseline = 10 * scale
    hint = MATRIX_HINTS.get(character) if use_hints else None
    if hint and right - left == len(hint[0]):
        ink = bytes(round(int(level)*255/4) for row in hint for level in row)
        hinted = Image.frombytes("L", (right-left, len(hint)), ink)
        mask = Image.new("L", (2*w, 2*h))
        mask.paste(hinted.resize((2*hinted.width, 2*hinted.height), Image.Resampling.NEAREST),
                   (2*left, 2*(baseline//scale - hinted.height)))
        return keyed_coverage(mask, False)
    # Fit accents and descenders on each side of the shared baseline.
    ascent = 20*scale
    glyph = Image.new("L", (32*scale, 32*scale))
    ImageDraw.Draw(glyph).text((2*scale, ascent), character, 255, font=font, anchor="ls")
    box = glyph.getbbox()
    mask = Image.new("L", (2*w, 2*h))
    if box and right > left:
        line = Image.new("L", (box[2]-box[0], h*scale))
        for lo, hi, inset, room in ((box[1], min(ascent, box[3]), baseline, baseline),
                                    (max(box[1],ascent), box[3], baseline, h*scale-baseline)):
            if hi <= lo:
                continue
            span = glyph.crop((box[0], lo, box[2], hi))
            if hi <= ascent:
                offset = ascent-hi
                dest = max(0, inset-offset-span.height)
                height = inset-offset-dest
            else:
                dest = inset+lo-ascent
                height = min(room-(lo-ascent), span.height)
            if height > 0:
                line.paste(span.resize((span.width, height), Image.Resampling.LANCZOS), (0,dest))
        width = min(2*(right-left), max(1, round(2*line.width / scale)))
        reduced = line.resize((width, 2*h), Image.Resampling.LANCZOS)
        mask.paste(reduced, (2*left + (2*(right-left)-width)//2, 0))
    return keyed_coverage(mask, bright_ink)


def generate(path, output, font=None, use_hints=True, digit_font=None):
    data = path.read_bytes()
    if len(data) < 18 or data[1:3] != b"\x00\x02" or data[16:18] != b"\x10\x20":
        raise ValueError(f"Expected a top-down 16-bit game font at {path}")
    size = struct.unpack_from("<HH", data, 12)
    count = size[0]*size[1]
    offset = 18 + data[0]
    if len(data) < offset + 2*count:
        raise ValueError(f"Truncated font at {path}")
    words = array("H", data[offset:offset+2*count])
    if sys.byteorder != "little":
        words.byteswap()
    # The game stores native 16-bit colour words. Decoding as standard TGA
    # RGB555 discards bit 15 and turns white panel labels cyan in RGB565.
    palette = sorted(set(words) | {0})
    indices = {word: i for i, word in enumerate(palette)}
    atlas = Image.frombytes("L", size, bytes(indices[word] for word in words))
    cell = (7, 12) if font else (25, 30)
    w, h = cell
    if atlas.size != (16*w, 16*(h+1)):
        raise ValueError(f"Unexpected atlas size for {path}")
    detail = atlas.resize((atlas.width*2, atlas.height*2), Image.Resampling.NEAREST)
    for c in range(256):
        x, y = c % 16 * w, c // 16 * (h+1)
        image = atlas.crop((x, y+1, x+w, y+h+1))
        character = bytes([c]).decode("cp1251", errors="replace")
        # Bytes in the extended range double as game symbols, including the
        # arrow keys on F1. Replace only ordinary text and its common punctuation.
        text_cell = ((character.isascii() and character.isalnum()) or
                     0xC0 <= c <= 0xFF or c in (0xA8, 0xB8) or character in "!?.,:;")
        if font and text_cell:
            # All three matrix variants share glyph positions. Some variants
            # omit the metric stripe, so the visible ink supplies its bounds.
            bounds = image.getbbox()
            if not bounds:
                continue
            mask = letter(font, character, cell, bounds[0], bounds[2], path.stem.lower() != "matrix", use_hints)
        elif not font and 48 <= c <= 57:
            if digit_font:
                bounds = image.getbbox()
                if not bounds:
                    continue
                left, top, right, bottom = bounds
                shape = digit_font.getmask(character, mode="L")
                outline = Image.frombytes("L", shape.size, bytes(shape))
                mask = Image.new("L", (2*w, 2*h))
                tile = outline.crop(outline.getbbox()).resize(
                    (2*(right-left), 2*(bottom-top)), Image.Resampling.LANCZOS)
                mask.paste(tile.point(lambda a: 255 if a >= 128 else 0), (2*left, 2*top))
            else:
                mask = rounded_mask(image.point(lambda v: 255 if v else 0))
        else:
            continue
        ink = max(image.getcolors(), key=lambda item: item[0] if item[1] else -1)[1]
        glyph = Image.new("L", mask.size)
        glyph.paste(ink, (0, 0, *mask.size), mask)
        detail.paste(glyph, (x*2, 2*(y+1)))
    header = struct.pack("<BBB9xHHBB", 0, 0, 2, detail.width, detail.height, 16, 0x20)
    pixels = array("H", (palette[i] for i in detail.tobytes()))
    if sys.byteorder != "little":
        pixels.byteswap()
    output.write_bytes(header + pixels.tobytes())



def panel_atlas(typeface, output, density=1):
    # Twelve pixels of cap height in each 16-pixel table row. Fit the family
    # to the narrow company columns once, keeping each glyph proportional.
    scale = 8
    probe = ImageFont.truetype(str(typeface), 100)
    cap = probe.getbbox("H", anchor="ls")
    font = ImageFont.truetype(str(typeface), round(12*scale*100/(cap[3]-cap[1])))
    atlas = Image.new("L", (256*density, 256*density))
    advances = bytearray(256)
    advances[32] = 4
    for code in range(33, 256):
        if code >= 127 and code < 192 and code not in (168, 184):
            continue
        char = bytes([code]).decode("cp1251")
        left, top, right, bottom = font.getbbox(char, anchor="ls")
        if right <= left or bottom <= top:
            continue
        ink = Image.new("L", (right-left, 16*scale))
        ImageDraw.Draw(ink).text((-left, 13*scale), char, font=font, fill=255, anchor="ls")
        w = min(15, max(1, round(0.84*ink.width/scale)))
        tile = ink.resize((w*density, 16*density), Image.Resampling.LANCZOS)
        atlas.paste(tile, (16*density*(code % 16), 16*density*(code // 16)))
        advances[code] = w+1
    # Fixed-size header, 256 one-byte advances, then one coverage byte per texel.
    header = b"HT2PANEL" if density == 1 else b"HT2PAN4X"
    output.write_bytes(header + advances + atlas.tobytes())


@lru_cache(maxsize=16)
def small_strikes(typeface):
    """Square monochrome embedded sizes supported by the atlas renderer."""
    data = Path(typeface).read_bytes()
    count, = struct.unpack_from(">H", data, 4)
    for tag, _, offset, length in struct.iter_unpack(">4sIII", data[12:12+count*16]):
        if tag != b"EBLC":
            continue
        table = data[offset:offset+length]
        records, = struct.unpack_from(">I", table, 4)
        sizes = set()
        for i in range(records):
            x, y, depth = struct.unpack_from("3B", table, 8+48*i+44)
            if x == y and depth == 1 and 1 <= y <= 16:
                sizes.add(y)
        return tuple(sorted(sizes))
    return ()


@lru_cache(maxsize=128)
def bitmap_face(typeface, height):
    if height > 16:
        return None
    sizes = small_strikes(typeface)
    if not sizes:
        return None
    size = max((s for s in sizes if s <= height), default=sizes[0])
    return ImageFont.truetype(str(typeface), size)


@lru_cache(maxsize=4096)
def bitmap_ink(face, char):
    mask = face.getmask(char, mode="L")
    if not all(mask.size):
        return None
    image = Image.frombytes("L", mask.size, bytes(mask))
    box = image.getbbox()
    if not box:
        return None
    # Keep one baseline for letters, digits, accents and descenders.
    offset = face.getbbox(char, anchor="ls")[1] + box[1]
    return image.crop(box), offset


def strike_tile(face, char, width, height, baseline, scale):
    glyph = bitmap_ink(face, char)
    missing = bitmap_ink(face, chr(0x10ffff))
    if not glyph or glyph == missing:
        return None
    image, offset = glyph
    # A narrow '1' keeps its own ink width inside the legacy advance.
    size = (min(width, max(1, round(image.width*scale))),
            min(height, max(1, round(image.height*scale))))
    tile = Image.new("L", (width, height))
    top = min(height-size[1], max(0, baseline+round(offset*scale)))
    tile.paste(image.resize(size, Image.Resampling.NEAREST), ((width-size[0])//2, top))
    return tile


def encode_pixel_coverage(tile, bright):
    levels = BRIGHT_LEVELS if bright else DARK_LEVELS
    cuts = [(a+b)//2 for a, b in zip(levels, levels[1:])]
    # Four subpixels in the same order used by keyed_coverage.
    planes = [tile.point(lambda value, limit=cut: 255 if value > limit else 0)
              for cut in cuts]
    data = bytearray(4*tile.width*tile.height)
    stride = 2*tile.width
    for plane, (x, y) in zip(planes, ((0, 0), (1, 1), (1, 0), (0, 1))):
        raw = plane.tobytes()
        for row in range(tile.height):
            offset = (row*2+y)*stride+x
            data[offset:offset+stride:2] = raw[row*tile.width:(row+1)*tile.width]
    return Image.frombytes("L", (stride, 2*tile.height), bytes(data))


class TargetRaster:
    """Rasterize the outline at the destination x/y ppem, before mask encoding."""

    def __init__(self, path):
        import freetype
        self.ft = freetype
        self.face = freetype.Face(str(path))
        self.em = self.face.units_per_EM

    @lru_cache(maxsize=512)
    def dimensions(self, char):
        if not self.face.get_char_index(ord(char)):
            return 0, 0
        self.face.load_char(char, self.ft.FT_LOAD_NO_SCALE | self.ft.FT_LOAD_NO_BITMAP)
        m = self.face.glyph.metrics
        return m.width, m.height

    def tile(self, char, width, height, cap, baseline, digit_cell=True):
        ft, face = self.ft, self.face
        design_width, _ = self.dimensions(char)
        if not design_width:
            return None
        cap_width, cap_height = self.dimensions("0")
        y_size = max(1, round(cap * self.em / cap_height))
        # Keep the narrow '1' in the same design scale as the other digits.
        reference = max(cap_width, design_width) if digit_cell and char.isdecimal() else design_width
        x_size = max(1, min(y_size, round(width * self.em / reference)))
        face.set_pixel_sizes(x_size, y_size)
        # A fractional reference baseline positions the outline before rasterization.
        y = round(baseline)
        face.set_transform(ft.Matrix(65536, 0, 0, 65536), ft.Vector(0, round(64*(y-baseline))))
        face.load_char(char, ft.FT_LOAD_RENDER | ft.FT_LOAD_NO_BITMAP | ft.FT_LOAD_TARGET_NORMAL)
        slot = face.glyph
        bitmap = slot.bitmap
        if not bitmap.width or not bitmap.rows:
            return None
        ink = Image.frombytes("L", (bitmap.width, bitmap.rows), bytes(bitmap.buffer),
                              "raw", "L", bitmap.pitch)
        tile = Image.new("L", (width, height))
        tile.paste(ink, ((width - ink.width)//2, y - slot.bitmap_top))
        return tile


@lru_cache(maxsize=16)
def direct_face(path):
    if ImageFont.truetype(str(path), 16).getname()[0] == "Classic Console Neue":
        return TargetRaster(path)
    return None


def panel_sizes(typeface, output):
    # The legacy advances define the layout even in proportionally fitted fields.
    base = (output / "panel.alpha").read_bytes()
    advances = base[8:264]
    probe = ImageFont.truetype(str(typeface), 100)
    cap = probe.getbbox("H", anchor="ls")
    font = ImageFont.truetype(str(typeface), round(96 * 100 / (cap[3] - cap[1])))
    outlines = {}
    for code, advance in enumerate(advances):
        if code == 32 or advance == 0:
            continue
        char = bytes([code]).decode("cp1251")
        left, _, right, _ = font.getbbox(char, anchor="ls")
        ink = Image.new("L", (max(1, right-left), 128))
        ImageDraw.Draw(ink).text((-left, 104), char, font=font, fill=255, anchor="ls")
        outlines[code] = ink
    direct = direct_face(typeface)
    for height in range(8, 65):
        atlas = Image.new("L", (16*height, 16*height))
        face = bitmap_face(typeface, height)
        for code, ink in outlines.items():
            width = max(1, ((advances[code]-1)*height+8)//16)
            tile = None
            if direct:
                # Preserve the old side bearings as well as pen advances. The
                # reference mask supplies geometry only, not the output pixels.
                reference = ink.resize((width, height), Image.Resampling.LANCZOS)
                bounds = reference.point(lambda value: 255 if value >= 128 else 0).getbbox()
                bounds = bounds or reference.getbbox()
                if bounds:
                    left, _, right, _ = bounds
                    glyph = direct.tile(bytes([code]).decode("cp1251"), right-left, height,
                                        max(1, round(12*height/16)), 13*height/16, digit_cell=False)
                    if glyph is not None:
                        tile = Image.new("L", (width, height))
                        tile.paste(glyph, (left, 0))
            elif face:
                tile = strike_tile(face, bytes([code]).decode("cp1251"), width, height,
                                   round(13*height/16), min(1., height/face.size))
            if tile is None:
                tile = ink.resize((width, height), Image.Resampling.LANCZOS)
            atlas.paste(tile, (code%16*height, code//16*height))
        (output / f"panel-{height}.alpha").write_bytes(b"HT2SIZE1" + advances + atlas.tobytes())


@lru_cache(maxsize=1024)
def glyph_outline(font, char):
    shape = font.getmask(char,mode="L")
    if not shape.size[0] or not shape.size[1]:
        return None
    image = Image.frombytes("L",shape.size,bytes(shape))
    bounds = image.getbbox()
    return image.crop(bounds) if bounds else None


def glyph_sheet(path, output, font, density, target_height=None, native_size=None):
    """Keep the original cell bounds, palette and marker rows at each density."""
    data = path.read_bytes()
    width, height = struct.unpack_from("<HH", data, 12)
    indexed = data[1:3] == bytes((1, 1)) and data[16] == 8
    if indexed:
        palette_size = struct.unpack_from("<H", data, 5)[0]
        offset = 18 + data[0] + palette_size * ((data[7]+7)//8)
        colors = None
        image = Image.frombytes("L", (width,height), data[offset:offset+width*height])
    else:
        if data[1:3] != bytes((0,2)) or data[16] != 16:
            raise ValueError(f"Unsupported font image {path}")
        offset = 18 + data[0]
        words = struct.unpack_from(f"<{width*height}H", data, offset)
        colors = sorted(set(words) | {0})
        indices = {v:i for i,v in enumerate(colors)}
        image = Image.frombytes("L", (width,height), bytes(indices[v] for v in words))
    bottom_up = not (data[17] & 32)
    if bottom_up:
        image = image.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    cell_w, cell_h = width//16, height//16
    step_x = cell_w*density if target_height is None else max(2,round(cell_w*target_height/(cell_h-1))*2)
    ink_h = (cell_h-1)*density if target_height is None else target_height*2
    step_y = ink_h+density
    sheet = Image.new("L",(16*step_x,16*step_y))
    def edge(value, span, logical):
        return (value*span+logical//2)//logical
    for code in range(256):
        x,y = code%16*cell_w,code//16*cell_h
        dx,dy = code%16*step_x,code//16*step_y
        stripe = image.crop((x,y,x+cell_w,y+1))
        sheet.paste(stripe.resize((step_x,density),Image.Resampling.NEAREST),(dx,dy))
        original = image.crop((x,y+1,x+cell_w,y+cell_h))
        sheet.paste(original.resize((step_x,ink_h),Image.Resampling.NEAREST),(dx,dy+density))
    face = bitmap_face(font.path, target_height) if target_height and path.stem.lower() != "icon" else None
    direct = direct_face(font.path) if target_height and path.stem.lower() != "icon" else None
    # Desktop LCD sheets use the face's 8x16 grid as a common stroke model.
    # Measure one horizontal scale from zero rather than stretching each glyph
    # (especially '1') to the width of the corresponding legacy drawing.
    grid = None
    if (target_height and target_height >= 17 and path.stem.lower() in ("matrix", "matrix1", "matrix2")
            and font.getname()[0] in ("Classic Console Neue", "Terminus (TTF)")):
        grid = ImageFont.truetype(font.path, 16)
    if face or direct or grid:
        # The zero in the source font supplies the baseline for all digits.
        zero = image.crop((0, 3*cell_h+1, cell_w, 4*cell_h)).getbbox()
        if not zero:
            face = direct = grid = None
    if face or direct:
        baseline = edge(zero[3], target_height, cell_h-1)
        cap = max(1, baseline-edge(zero[1], target_height, cell_h-1))
    if grid:
        zero_ink, zero_offset = bitmap_ink(grid, "0")
        grid_width = max(1, round((zero[2]-zero[0])*step_x/(2*cell_w)))
        grid_cap = max(1, round((zero[3]-zero[1])*target_height/(cell_h-1)))
        grid_base = round(zero[1]*target_height/(cell_h-1))-round(zero_offset*grid_cap/zero_ink.height)
    if native_size:
        native_face = ImageFont.truetype(font.path, native_size)
        native_scale = {17:1080/768, 23:1440/768, 34:2160/768}[target_height]
        # Preserve the old lower edge of the capitals, reserving room above
        # and below it for the Russian capitals with accents and descenders.
        metrics = [bitmap_ink(native_face, char) for char in "ИЙЁЦД"]
        native_baseline = min(target_height-max(y+g.height for g,y in metrics),
                              max(-min(y for g,y in metrics), edge(zero[3],target_height,cell_h-1)))
    if face:
        scale = min(1., cap / bitmap_ink(face, "0")[0].height)
    for code in range(32,256):
        char = bytes([code]).decode("cp1251", errors="replace")
        if path.stem.lower() == "icon":
            if not 48 <= code <= 57:
                continue
        # 80–8F contain device icons. Several CP1251 slots in the original
        # are solid blocks. Keep their original shapes and marker rows.
        elif not (32 <= code < 127 or code >= 192 or code in (
                0x91,0x92,0x93,0x94,0x95,0x96,0x97,0x9b,
                0xa1,0xa2,0xa3,0xa4,0xa5,0xa6,0xa8,0xaa,0xaf,0xb0,
                0xb2,0xb3,0xb4,0xb7,0xb8,0xb9,0xba,0xbc,0xbd,0xbe,0xbf)):
            continue
        x, y = code%16*cell_w, code//16*cell_h+1
        old = image.crop((x,y,x+cell_w,y+cell_h-1))
        box = old.getbbox()
        outline = glyph_outline(font,char)
        if not box or outline is None or outline == glyph_outline(font,chr(0x10ffff)):
            continue
        l,t,r,b = box
        dx,dy = code%16*step_x,code//16*step_y+density
        l,r = edge(l,step_x,cell_w),edge(r,step_x,cell_w)
        t,b = edge(t,ink_h,cell_h-1),edge(b,ink_h,cell_h-1)
        if r<=l or b<=t:
            continue
        ink = max((item for item in old.getcolors() if item[1]),key=lambda item:item[0])[1]
        sheet.paste(0,(dx,dy,dx+step_x,dy+ink_h))
        if native_size:
            marker = image.crop((x,y-1,x+cell_w,y)).getbbox()
            source = bitmap_ink(native_face, char)
            if marker and source and source != bitmap_ink(native_face, chr(0x10ffff)):
                glyph, bearing = source
                width = max(1, int(marker[2]*native_scale + .5))
                if glyph.width <= width and glyph.height <= target_height:
                    tile = Image.new("L", (step_x//2,target_height))
                    top = min(target_height-glyph.height,max(0,native_baseline+bearing))
                    tile.paste(glyph, ((width-glyph.width)//2, top))
                    coverage = encode_pixel_coverage(tile, path.stem.lower() != "matrix")
                    sheet.paste(ink,(dx,dy,dx+step_x,dy+ink_h),coverage)
                    continue
        if grid:
            source = bitmap_ink(grid, char)
            if source and source != bitmap_ink(grid, chr(0x10ffff)):
                glyph, glyph_offset = source
                marker = image.crop((x, y-1, x+cell_w, y)).getbbox()
                if marker:
                    left = round(marker[0]*step_x/(2*cell_w))
                    right = round(marker[2]*step_x/(2*cell_w))
                    # Integer output pixels preserve whole stems; pixel edges
                    # with symmetric source coverage stay symmetric on resize.
                    gw = max(1, min(right-left, round(glyph.width*grid_width/zero_ink.width)))
                    # Map both ink edges against the common baseline. An accent
                    # can reach above the cell: fit that ink above its original
                    # bottom edge instead of pushing the whole letter down.
                    top = max(0, min(target_height-1, grid_base+round(glyph_offset*grid_cap/zero_ink.height)))
                    bottom = grid_base+round((glyph_offset+glyph.height)*grid_cap/zero_ink.height)
                    gh = max(1, min(target_height, bottom)-top)
                    glyph = glyph.resize((glyph.width*8, glyph.height*8), Image.Resampling.NEAREST)
                    glyph = glyph.resize((gw, gh), Image.Resampling.BOX)
                    tile = Image.new("L", (step_x//2, target_height))
                    tile.paste(glyph, (left+(right-left-gw)//2, top))
                    coverage = encode_pixel_coverage(tile, path.stem.lower() != "matrix")
                    sheet.paste(ink, (dx, dy, dx+step_x, dy+ink_h), coverage)
                    continue
        if direct:
            left, right = l//2, (r+1)//2
            tile = direct.tile(char, right-left, target_height, cap, baseline)
            if tile is not None:
                mask = encode_pixel_coverage(tile, path.stem.lower() not in ("matrix", "menublk"))
                sheet.paste(ink, (dx+2*left, dy, dx+2*right, dy+ink_h), mask)
                continue
        if face:
            # Keep the struck bitmap whole at native sizes. In smaller cells
            # preserve subpixel coverage of stems too narrow for a full pixel.
            source = bitmap_ink(face, char)
            if source and source != bitmap_ink(face, chr(0x10ffff)):
                if target_height >= face.size:
                    # Align both edges to destination pixels. An odd subpixel origin
                    # made full-width digits grey beside the narrower, solid '1'.
                    left = l//2
                    span = max(1, (r+1)//2-left)
                    tile = strike_tile(face, char, span, target_height, baseline, scale)
                    sheet.paste(ink, (dx+2*left, dy, dx+2*(left+span), dy+ink_h),
                                tile.resize((2*span, ink_h), Image.Resampling.NEAREST))
                    continue
                glyph, offset_y = source
                cap_scale = target_height/face.size
                glyph_w = min(r-l, max(1, round(2*glyph.width*cap_scale)))
                glyph_h = min(ink_h, max(1, round(2*glyph.height*cap_scale)))
                left = l + (r-l-glyph_w)//2
                top = max(0, min(ink_h-glyph_h, 2*baseline+round(2*offset_y*cap_scale)))
                mask = Image.new("L", (step_x, ink_h))
                mask.paste(glyph.resize((glyph_w, glyph_h), Image.Resampling.BOX), (left, top))
                sheet.paste(ink, (dx, dy, dx+step_x, dy+ink_h),
                            keyed_coverage(mask, path.stem.lower() not in ("matrix", "menublk")))
                continue
        mask = outline.resize((r-l,b-t),Image.Resampling.LANCZOS)
        sheet.paste(ink,(dx+l,dy+t,dx+r,dy+b),
                    mask.point(lambda v: 255 if v>=128 else 0))
    if bottom_up:
        sheet = sheet.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    header = bytearray(data[:offset])
    struct.pack_into("<HH",header,12,*sheet.size)
    payload = sheet.tobytes()
    if colors is not None:
        words = array("H",(colors[v] for v in payload))
        if sys.byteorder != "little":
            words.byteswap()
        payload = words.tobytes()
    trailer = data[offset+width*height*(1 if indexed else 2):]
    if header[18:22] == b"LOFF":
        struct.pack_into("<I",header,26,len(header)+len(payload))
    output.write_bytes(header+payload+trailer)


def output_sizes(resources, output, name, font):
    path = resources/(name+".fon")
    height = struct.unpack_from("<H",path.read_bytes(),14)[0]//16-1
    for size in range(1, (height*2160+384)//768 + 1):
        glyph_sheet(path,output/f"{name}-h{size}.tga",font,2,size)
    family = font.getname()[0]
    sizes = {"Classic Console Neue": (16,18,32), "Terminus (TTF)": (16,20,32)}.get(family)
    if name in ("matrix","matrix1","matrix2") and sizes:
        for cell, size in zip((17,23,34),sizes):
            glyph_sheet(path,output/f"{name}-native-h{cell}.tga",font,2,cell,native_size=size)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("resources", type=Path)
    parser.add_argument("typeface", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--family-pack", action="store_true", help="preserve the chosen face for all letters and use shared HUD icons")
    parser.add_argument("--digit-typeface", type=Path, help="outline for digits in the shared icon atlas")
    args = parser.parse_args()
    # Size the outline by its cap height, independent of the font's em square.
    sample = ImageFont.truetype(str(args.typeface), 100)
    cap = sample.getbbox("H", anchor="ls")
    font = ImageFont.truetype(str(args.typeface), round(9*8*100/(cap[3]-cap[1])))
    args.output.mkdir(exist_ok=True, parents=True)
    panel_atlas(args.typeface, args.output/"panel.alpha")
    panel_atlas(args.typeface, args.output/"panel4.alpha", density=4)
    panel_sizes(args.typeface, args.output)
    for name in ("matrix", "matrix1", "matrix2"):
        generate(args.resources/(name+".fon"), args.output/(name+".tga"), font, not args.family_pack)
    font = ImageFont.truetype(str(args.typeface), 256)
    for name in ("menu", "menublk", "large", "matrix", "matrix1", "matrix2"):
        output_sizes(args.resources,args.output,name,font)
        for density in (1, 2, 4):
            glyph_sheet(args.resources/(name+".fon"),args.output/f"{name}-{density}.tga",font,density)
    if not args.family_pack and args.digit_typeface:
        digits = ImageFont.truetype(str(args.digit_typeface),256)
        output_sizes(args.resources,args.output,"icon",digits)
        for density in (1,2,4):
            glyph_sheet(args.resources/"icon.fon",args.output/f"icon-{density}.tga",digits,density)
    if not args.family_pack:
        generate(args.resources/"icon.fon", args.output/"icon.tga",
                 digit_font=ImageFont.truetype(str(args.digit_typeface), 256) if args.digit_typeface else None)


if __name__ == "__main__":
    main()
