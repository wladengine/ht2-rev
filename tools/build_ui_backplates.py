"""Prepare UHD panel art and prefiltered levels from the copied ESC/IND archives."""
import argparse
import os
import re
import struct
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageFont

from build_save_panels import texture_records, unpack


def mask_records(data):
    pos = data.index(b"MASKFILES ")
    end = data.index(0,pos)
    count = int(data[pos:end].split()[1])
    pos = end+1
    for _ in range(count):
        end = data.index(0,pos)
        name = data[pos:end]
        size, = struct.unpack_from("<I",data,end+1)
        pos = end+5
        yield name,data[pos:pos+size]
        pos += size


def mask_pixels(blob, depth):
    if blob[:4]!=b"MS16":
        raise ValueError("Expected an MS16 sprite")
    w,h=struct.unpack_from("<HH",blob,4)
    words=np.zeros((h,w),np.uint16)
    alpha=np.zeros((h,w),np.uint8)
    pos=776
    for y in range(h):
        x=0
        while x<w:
            tag=blob[pos]
            pos+=1
            count=tag&127
            if count==0 or x+count>w:
                raise ValueError("Invalid sprite run")
            if tag<128:
                words[y,x:x+count]=np.frombuffer(blob,"<u2",count,pos)
                alpha[y,x:x+count]=255
                pos+=count*2
            x+=count
    gmax=63 if depth==16 else 31
    rgb=np.stack(((words>>(11 if depth==16 else 10)&31)*255//31,
                  (words>>5&gmax)*255//gmax,(words&31)*255//31),axis=-1).astype(np.uint8)
    return rgb, alpha


def make_levels(blob, depth, out, name, digit_font=None):
    if name.suffix==".msk":
        pixels,alpha=mask_pixels(blob,depth)
    else:
        pixels=unpack(blob,depth).astype(np.uint8)
        alpha=np.full(pixels.shape[:2],255,dtype=np.uint8)
    h,w=pixels.shape[:2]
    source = Image.fromarray(np.dstack((pixels, alpha))).convert("RGBa")
    def extent(size, height):
        return max(1, (size*height+384)//768)
    master = source.resize((extent(w,2160), extent(h,2160)), Image.Resampling.BICUBIC)
    if digit_font and (re.fullmatch(r"big[0-9]", name.stem) or name.stem=="colon"):
        char = ":" if name.stem=="colon" else name.stem[-1]
        mask = digit_font.getmask(char,mode="L")
        outline = Image.frombytes("L",mask.size,bytes(mask))
        bounds = Image.fromarray(alpha).getbbox()
        if bounds and outline.getbbox():
            left,top,right,bottom = (round(edge*2160/768) for edge in bounds)
            ink = outline.crop(outline.getbbox()).resize((right-left,bottom-top),Image.Resampling.LANCZOS)
            # Use the lit segment colour, preserving the original per-digit placement.
            lit = pixels[alpha!=0]
            color = tuple(int(v) for v in lit[lit.sum(axis=1).argmax()])
            digit = Image.new("RGBA",ink.size,color+(255,))
            digit.putalpha(ink)
            master = Image.new("RGBa",master.size)
            master.paste(digit.convert("RGBa"),(left,top))
    for height in (600,1080,1200,1440,1600,2160):
        size = (extent(w,height),extent(h,height))
        level = master if height==2160 else master.resize(size,Image.Resampling.LANCZOS)
        rgba = np.asarray(level.convert("RGBA"))
        rgb = rgba[:,:,:3].astype(np.uint16)
        green_bits = 63 if depth==16 else 31
        words = ((rgb[:,:,0]*31+127)//255 << (11 if depth==16 else 10))
        words |= ((rgb[:,:,1]*green_bits+127)//255 << 5) | ((rgb[:,:,2]*31+127)//255)
        if name.suffix==".msk":
            words = np.where(rgba[:,:,3]>=128,np.maximum(1,words),0)
        words = words.astype("<u2")
        target = out/str(height)/name
        target.parent.mkdir(exist_ok=True,parents=True)
        with tempfile.NamedTemporaryFile(dir=target.parent,delete=False) as temp:
            temp.write(struct.pack("<4s5H", b"UIP1", w,h,*size,depth))
            temp.write(words.tobytes())
        try:
            os.replace(temp.name,target)
        finally:
            Path(temp.name).unlink(missing_ok=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game",type=Path)
    parser.add_argument("--digit-typeface",type=Path,help="segment outline for separate BIG0–BIG9 and COLON sprites")
    args=parser.parse_args()
    digits=ImageFont.truetype(str(args.digit_typeface),256) if args.digit_typeface else None
    for depth in (15,16):
        for archive in ("esc","ind"):
            data=(args.game/"COMMON"/f"{archive}{depth}.RES").read_bytes()
            _,textures,_=texture_records(data)
            for header,blob in [*textures,*mask_records(data)]:
                name=header.split()[0].decode("ascii").lower().replace(chr(92),"/")
                path=Path(name)
                if path.is_absolute() or ".." in path.parts or path.suffix not in (".msk",".txr"):
                    raise ValueError(name)
                make_levels(blob,depth,args.game/"lcd"/"art",path,digits)
