"""Audit a private staged ENV/RNV pair. Requires NumPy."""
import hashlib
import json
from pathlib import Path
import runpy
import sys

import numpy as np

bake = runpy.run_path(str(Path(__file__).resolve().parents[2]/'tools/bake-road-regions.py'))


def audit(source, output):
    sections = bake['sections']
    restore = [(1, 2, source[4:8]), (5, 6, source[20:24])]
    for (name, mats, before), (other, after_mats, after) in zip(
            sections(source), sections(output), strict=True):
        assert (name, mats) == (other, after_mats)
        protected = any(bake['STRUCTURE'].search(m) for m in mats)
        for (s, stride, n, lists), (t, fmt, k, converted) in zip(before, after, strict=True):
            assert stride == fmt and n <= k
            if k != n:
                assert not protected and k <= 1024
                restore.extend([(t+23, t+24, bake['pack'](n)),
                                (t+24+n*stride, t+24+k*stride, b'')])
            for (i, a, mat), (j, c, other) in zip(lists, converted, strict=True):
                assert mat == other
                if a == c:
                    continue
                assert mat in bake['GROUND'] and not protected and a < c <= 341
                original = np.frombuffer(source, '<u4', 8*a, 4*(i+17)).reshape(a,8)
                emitted = np.frombuffer(output, '<u4', 8*c, 4*(j+17)).reshape(c,8)
                assert emitted[:,5:].max() < k
                pos = 0
                for row in original:
                    if np.array_equal(emitted[pos], row):
                        pos += 1
                        continue
                    block = emitted[pos:pos+4]
                    assert len(block)==4 and np.all(block[:,:5]==row[:5])
                    h,l,m = block[3,5:]
                    x,y,z = row[5:]
                    assert min(h,l,m)>=n
                    assert np.array_equal(block[:3,5:], [[x,h,m],[h,y,l],[m,l,z]])
                    pos += 4
                assert pos==c
                restore.append((j+16,j+17+8*c,source[(i+16)*4:(i+17+8*a)*4]))
    rebuilt = bytearray(output)
    for a,b,raw in sorted(restore,reverse=True):
        rebuilt[4*a:4*b] = raw
    assert rebuilt == source


if __name__ == '__main__':
    folder = Path(sys.argv[1])
    manifest = json.loads((folder/'RNV/manifest.json').read_text())
    for name, record in manifest.items():
        source = (folder/'ENV'/name).read_bytes()
        output = (folder/'RNV'/name).read_bytes() if record['growth'] else source
        assert hashlib.sha256(source).hexdigest()==record['source']
        assert hashlib.sha256(output).hexdigest()==record['output']
        audit(source, output)
    print(len(manifest), 'regional reverse audits passed')
