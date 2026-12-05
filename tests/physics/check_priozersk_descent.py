"""Check prepared B3D contact triangles and optional fixed-clock DRIVE logs."""
from pathlib import Path
import runpy
import json
import struct
import sys

import numpy as np

root = Path(__file__).resolve().parents[2]
bake = runpy.run_path(str(root/'tools/bake-priozersk-descent.py'))
end = 75.95751953125


def mesh(stage):
    d=(stage/'PNV/ak.b3d').read_bytes()
    info=json.loads((stage/'PNV/manifest.json').read_text())['ak.b3d']
    assert bake['convert']((stage/'RNV/ak.b3d').read_bytes(),info.get('turn',False))==d
    i,stride,n,lists=next(g for name,_,groups in bake['api']['sections'](d)
                          if name==b'road_ak_095' for g in groups if g[3][0][2]==b'mat_road2')
    j,k,_=lists[0]
    v=np.frombuffer(d,'<f4',stride*n,4*(i+24)).reshape(n,stride)
    ids=np.frombuffer(d,'<u4',8*k,4*(j+17)).reshape(k,8)[:,5:]
    tag=bake['pack'](333)+bytes(32)+struct.pack('<5I',23,1,1,0,k)
    pos=d.index(tag,d.index(bake['pack'](333)+b'hit_road_ak_095'))+len(tag)
    for tri in v[ids,:3]:
        assert d[pos:pos+40]==bake['pack'](3)+tri.tobytes()
        pos+=40
    assert d[pos:pos+4]==bake['pack'](555)
    print(k,'matching visual/contact triangles')


def read(path):
    rows=[r.split() for r in Path(path).read_text().splitlines() if r.startswith('DRIVE ')]
    assert [int(r[1]) for r in rows]==list(range(len(rows)))
    a=np.array([[int(v,16) for v in r[2:]] for r in rows],dtype='<u4')
    time=a[:,23:25].copy().view('<f8').ravel()
    f=a.view('<f4').astype(float)
    assert np.allclose(np.diff(time),.02)
    s=-f[:,13]-650
    pitch=np.degrees(np.arcsin(f[:,8]))
    roll=np.degrees(np.arctan2(f[:,5],f[:,11]))
    vz=f[:,17]
    acc=np.r_[0,np.diff(vz)/np.diff(time)]
    rate=np.r_[0,np.diff(pitch)/np.diff(time)]
    active=(s>=0)&(s<=end)
    assert active.any() and s.min()<0 and s.max()>end
    start=np.flatnonzero(active)[0]-1
    stop=np.flatnonzero(active)[-1]+2
    assert np.all(np.diff(s[start:stop])>0)
    times=np.interp([0,end],s[start:stop],time[start:stop])
    print(path,'time',times,times[1]-times[0],'entry/exit m/s',
          np.interp([0,end],s[start:stop],-f[start:stop,16]))
    mid=(s+np.r_[s[0],s[:-1]])/2
    for name,data,pos in [('az',acc,mid),('pitch',pitch,s),('pitch rate',rate,mid),('roll',roll,s)]:
        window=(pos>=0)&(pos<=end)
        peak=np.argmax(np.where(window,abs(data),-1))
        print(name,'peak',data[peak],'at',pos[peak],'p95 abs',np.percentile(abs(data[window]),95))
    return a,s,pitch,acc,mid


if __name__=='__main__':
    mesh(Path(sys.argv[1]))
    if len(sys.argv)>2:
        x,y=map(read,sys.argv[2:])
        assert np.array_equal(x[0][:,:3],y[0][:,:3])
        assert np.array_equal(x[0][:,18:21],y[0][:,18:21])
        assert np.array_equal(x[0][0],y[0][0])
        print('first changed pose',np.flatnonzero((x[0][:,3:15]!=y[0][:,3:15]).any(axis=1))[0])
