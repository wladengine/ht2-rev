"""Synthetic visual road conversion checks. Requires NumPy."""
import runpy
from pathlib import Path
from collections import Counter
import numpy as np

bake = runpy.run_path(str(Path(__file__).resolve().parents[2]/'tools/bake-road-regions.py'))
split = bake['subdivide']
v = np.array([[0,0,0,0,0,0,0,1], [10,0,0,1,0,0,0,1],
              [0,10,0,0,1,0,0,1], [10,10,1,1,1,0,0,1]],dtype='<f4')
rows = np.array([[16,0,0,1,3,0,1,2],[16,0,0,1,3,2,1,3]],dtype='<u4')
stats = Counter()
extra,out = split(v,rows,True,4,stats)
assert len(extra)==5 and len(out)==8 and stats['max_error_um']<=10000
assert np.count_nonzero((extra[:,:2]==[5,5]).all(axis=1))==1
assert split(v,np.tile(rows,(170,1)),True,4,stats) is None
assert split(v,rows,True,1023,stats) is None
for name in (b'mat_bridge_side',b'mat_gas_fence',b'mat_tun_rd'):
    assert bake['STRUCTURE'].search(name)
    assert name not in bake['GROUND']
print('Road conversion checks passed')
