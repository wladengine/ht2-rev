"""Verify the shared AK turn and optional per-wheel crossing traces."""
import csv
from pathlib import Path
import sys

import numpy as np
from check_turn_edges import centre, visual, contacts, edges


def radius(xyz):
    return np.linalg.norm(xyz[...,:2]-centre,axis=-1)


def audit(d):
    road,grass=visual(d)
    asphalt,ground=contacts(d)
    assert np.array_equal(road,asphalt) and len(road)==288
    def band(tris):
        return [t for t in tris if np.all((radius(t)>40.999)&(radius(t)<59.001))]
    strip=band(grass)
    assert len(strip)==348 and sorted(t.tobytes() for t in strip)==sorted(t.tobytes() for t in band(ground))
    points=np.unique(np.asarray(strip).reshape(-1,3),axis=0)
    for i in range(4,43):
        direction=np.array([np.cos(i*np.pi/96),np.sin(i*np.pi/96)])
        def level(offset):
            p,=points[np.linalg.norm(points[:,:2]-centre-(56+offset)*direction,axis=1)<.001]
            return float(p[2])
        z0,z1,z2,z3=map(level,(0,.4,1.6,3))
        grade=6/14*(1-i/48)
        assert z0==30 and z0>z1>z2>z3
        assert abs(z2-(30-grade*1.6))<.00001 and abs(z3-(30-grade*3))<.00001
        assert (z0-z1)/.4<grade and (z1-z2)/1.2<1.101*grade
        if 8<=i<=38:
            assert abs((z0-z1)/.4-.7*grade)<.00001
    for r in (44,56):
        def seam(tris):
            return {pair for pair,n in edges(tris).items()
                    if n==1 and np.all(abs(radius(np.array(pair))-r)<.001)}
        assert seam(road)==seam(strip) and len(seam(road))==48
    for r in (41,59):
        rim=[pair for pair,n in edges(strip).items()
             if n==1 and np.all(abs(radius(np.array(pair))-r)<.001)]
        assert len(rim)==48
        for tris in (grass,ground):
            counts=edges(tris)
            assert all(counts[pair]==2 for pair in rim)
    for (a,b),n in edges(road+strip).items():
        if n==2:
            continue
        assert n==1 and (a[0]==b[0]==-2300 or a[1]==b[1]==-650 or
                         any(np.all(abs(radius(np.array([a,b]))-r)<.001) for r in (41,59)))
    print('288 road and 348 verge triangles, 96 matching seam edges')
    return np.array(road+strip,dtype=float)


def trace(tris,prefix):
    rows=[line.split() for line in Path(str(prefix)+'.feet').read_text().splitlines()]
    assert [int(row[1]) for row in rows]==list(range(len(rows)))
    raw=np.array([[int(x,16) for x in row[2:]] for row in rows],dtype='<u4').reshape(-1,4,11)
    f=raw.view('<f4').astype(float)
    f[:,:,[0,6]]=raw[:,:,[0,6]]
    xyz=f[:,:,3:6]
    height=np.full(f.shape[:2],np.nan)
    material=np.zeros(f.shape[:2],int)
    for i,t in enumerate(tris):
        uv=(xyz[:,:,:2]-t[0,:2])@np.linalg.inv(t[1:,:2]-t[0,:2])
        inside=(uv.min(2)>=-1.e-7)&(uv.sum(2)<=1.0000001)
        height[inside]=(t[0,2]+uv@(t[1:,2]-t[0,2]))[inside]
        material[inside]=1 if i<288 else 2
    residual=1000*(xyz[:,:,2]-height)
    wheels=['FL','FR','RL','RR']
    with Path(str(prefix)+'.csv').open('w',newline='') as file:
        writer=csv.writer(file)
        writer.writerow(['tick','wheel','up','travel','force','x','y','z','kind','grip','surface_x','surface_y','surface_z','mesh_kind','residual_mm'])
        for k,row in enumerate(f):
            for i,w in enumerate(wheels):
                writer.writerow([k,w,*row[i],material[k,i],residual[k,i]])
    for i,w in enumerate(wheels):
        r=radius(xyz[:,i])
        m=material[:,i]
        valid=(m>0)&(np.arange(len(f))>2)
        changes=np.where(valid[1:]&valid[:-1]&(m[1:]!=m[:-1]))[0]+1
        print(prefix.name,w,'range',r[valid].min(),r[valid].max(),'up',sum(f[valid,i,0]),
              'material mismatches',sum(m[valid]!=f[valid,i,6]),'max residual mm',max(abs(residual[valid,i])))
        for k in changes:
            print(k,round(r[k],3),f[k-1:k+1,i,6:8].round(3).tolist(),residual[k-1:k+1,i].round(4))
        assert len(changes)==2 and sorted(round(r[k]) for k in changes)==[44,56]
        assert np.all(f[valid,i,0]==0) and np.array_equal(m[valid],f[valid,i,6])
        assert np.allclose(f[valid,i,7],np.where(m[valid]==1,.896,.672),atol=.0005)
        assert max(abs(residual[valid,i]))<1  # millimetres


if __name__=='__main__':
    tris=audit((Path(sys.argv[1])/'PNV/ak.b3d').read_bytes())
    for name in sys.argv[2:]:
        trace(tris,Path(name))
