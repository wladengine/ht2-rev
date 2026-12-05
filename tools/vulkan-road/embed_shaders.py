"""Embed DXC's little-endian SPIR-V words in the isolated renderer DLL."""

from pathlib import Path
import struct
import sys

directory = Path(sys.argv[1])
with (directory / "shaders.inc").open("w", encoding="ascii") as output:
    for stage, name in (("baseVs", "baseVertexCode"), ("basePs", "basePixelCode"), ("colors", "colorCode"), ("vs", "vertexCode"), ("ps", "pixelCode"), ("shadowVs", "shadowVertexCode")):
        data = (directory / f"{stage}.spv").read_bytes()
        if data[:4] != b"\x03\x02\x23\x07" or len(data) % 4:
            raise ValueError(f"Invalid SPIR-V for {stage}")
        output.write(f"static const uint32_t {name}[] = {{\n")
        for (word,) in struct.iter_unpack("<I", data):
            output.write(f"0x{word:08x},\n")
        output.write("};\n")
