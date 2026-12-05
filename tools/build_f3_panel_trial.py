"""Generate a private wide F3 panel art trial from a copied game's two ESC archives."""
import argparse
from pathlib import Path
import struct

import numpy as np
from PIL import Image

from build_save_panels import pack, texture_records, unpack


def extend(a):
    if a.shape != (1200, 215, 3):
        raise ValueError("Expected the 215 by 1200 BackF3 texture")
    # Model the outer steel shell as a single continuous piece in screen space.
    x=np.arange(267)
    rows=[]
    for y in range(1200):
        arow=a[y].astype(float)
        # The portrait, lower labels, gauges and vehicle diagram retain their pixel pitch.
        # Stretch only the margins. Fade back to proportional sampling outside the dashboard.
        t=np.clip(min((y-290)/99,(958-y)/100),0,1)
        u=np.interp(x,[0,42,201,248,266],[0,16,175,197,214])*t+x*214/266*(1-t)
        def row(source,coords):
            return np.column_stack([np.interp(coords,np.arange(215),source[:,i]) for i in range(3)])
        v=row(arow,u)
        # Preserve the metal wall unbroken through the taller consignment area.
        # Move only the content of the glass. Build its headings and inset on one surface.
        if 375<=y<556:
            sy=y+round(16*np.clip((y-375)/13,0,1)) if y<515 else 531+(y-515)*24/40
            sy=min(555,sy)
            part=a[int(sy)]*(1-sy%1)+a[min(555,int(sy)+1)]*(sy%1)
            p=np.array([0,16,17,86,115,116,169,175,193,214])
            q=np.array([0,16,17,111,166,167,220,226,244,266])
            if y<476: # 52-pixel portrait and the INFO masthead stay at native size.
                q=np.array([0,42,43,112,141,142,195,201,244,266])
            samp=np.interp(x,q,p)
            if 477<=y<515:
                # Keep both baked headings at native size.
                samp=np.interp(x,[0,16,50,96,166,167,220,226,244,266],[0,16,42,88,115,116,169,175,193,214])
            if y>=515:
                # One recess for the two dynamic lines. The vertical divider belongs only to the heading.
                samp=np.interp(x,[0,16,17,224,225,226,244,266],[0,16,17,114,171,175,193,214])
            glass=row(part,samp)
            # Preserve the bodywork and its specular seam from the same source row.
            def gutter(row):
                dark=np.where(row[150:202].max(axis=1)==0)[0]
                return 150+dark[-1]
            glass[samp>gutter(a[int(sy)])]=0
            k=(u<=gutter(arow)).astype(float)*min(1,(y-375)/13)
            v=v*(1-k[:,None])+glass*k[:,None]
        rows.append(v)
    return np.rint(np.stack(rows)).astype('uint8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("common", type=Path, help="copied COMMON directory")
    parser.add_argument("output", type=Path, help="new directory for private trial resources")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    for depth in (15, 16):
        archive = f"esc{depth}.RES"
        prefix, records, tail = texture_records((args.common/archive).read_bytes())
        selected = [i for i, (name, _) in enumerate(records)
                    if name.split()[0].lower() == f"m_{depth}\\backf3.txr".encode()]
        if len(selected) != 1:
            raise ValueError(f"Expected exactly one BackF3 texture in {archive}")
        index, = selected
        name, original = records[index]
        pixels = unpack(original, depth)
        wide = pack(original, extend(pixels), depth)
        records[index] = (name, wide)
        Image.fromarray(pixels.astype("uint8")).save(args.output/f"backf3-{depth}.png")
        Image.fromarray(unpack(wide, depth).astype("uint8")).save(args.output/f"wide-{depth}.png")
        with (args.output/archive).open("xb") as f:
            f.write(prefix + f"TEXTUREFILES {len(records)}\0".encode())
            for name, blob in records:
                f.write(name + b"\0" + struct.pack("<I", len(blob)) + blob)
            f.write(tail)


if __name__ == "__main__":
    main()
