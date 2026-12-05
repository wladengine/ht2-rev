"""Audit both prepared verge seams, render batches and native hit polygons."""
from collections import Counter
from pathlib import Path
import re
import sys

import numpy as np
from check_priozersk_descent import bake, mesh


def surfaces(d):
    gs, = [gs for name,_,gs in bake['api']['sections'](d) if name==b'road_ak_095']
    u=lambda i:bake['api']['word'](d,i)
    road=bank=None
    for i,l,n,ls in gs:
        v=np.frombuffer(d,'<f4',n*l,(i+24)*4).reshape(n,l)[:,:3]
        j,k,m=ls[-1]
        if m==b'mat_road2':
            ids=np.frombuffer(d,'<u4',8*k,4*(j+17)).reshape(k,8)[:,5:]
            road=v[ids]
        elif l==8:
            batches=[(j,k) for j,k,m in ls if m==b'mat_grass4']
            if batches:
                assert len(batches)==2 and all(0<k<=341 for _,k in batches)
                ids=np.concatenate([np.frombuffer(d,'<u4',8*k,4*(j+17)).reshape(k,8)[:,5:]
                                    for j,k in batches])
                bank=v[ids]
                uv=np.frombuffer(d,'<f4',n*l,(i+24)*4).reshape(n,l)[ids,3:5]
                # Each authored chart has the same scale but its own origin.
                phase=uv.astype(float)-.045*bank[:,:,:2].astype(float)
                assert np.max(np.ptp(phase,axis=1))<.00003
                assert len(bank)==408
                continue
            node=j+18+8*k
            assert u(node+9)==8
            pos=node+15
            tris=[]
            for _ in range(u(node+14)):
                assert u(pos)==144
                count=u(pos+4)
                ids=[u(pos+5+h) for h in range(count)]
                assert count in (3,4)
                tris.append(v[ids[:3]])
                if count==4:
                    tris.append(v[[ids[2],ids[1],ids[3]]])
                pos+=5+count
            assert u(pos)==555
            bank=np.asarray(tris)
    return road,bank


def audit(stage):
    mesh(stage)
    d=(stage/'PNV/ak.b3d').read_bytes()
    road,bank=surfaces(d)
    pack=bake['pack']
    payload=d[d.index(pack(333)+b'hit_road_ak_095\0'):d.index(pack(333)+b'hit_obj_ak_095\0')]
    hits=Counter()
    for m in re.finditer(re.escape(pack(333)+bytes(32)+pack(23)+pack(1)+pack(2)+pack(0)),payload):
        pos=m.end()
        count=int.from_bytes(payload[pos:pos+4],'little')
        pos+=4
        for _ in range(count):
            assert payload[pos:pos+4]==pack(3)
            hits[payload[pos+4:pos+40]]+=1
            pos+=40
        assert payload[pos:pos+4]==pack(555)
    assert not Counter(t.tobytes() for t in bank)-hits
    print(len(bank),'matching verge triangles')
    def edges(tris):
        return Counter(tuple(sorted((tuple(t[i]),tuple(t[i-1]))))
                       for t in tris for i in range(3))
    a,b=edges(road),edges(bank)
    for x in (-2256,-2244):
        seam=lambda e:{k for k,n in e.items() if n==1 and k[0][0]==k[1][0]==x}
        assert seam(a)==seam(b) and len(seam(a))==56
        print(x,len(seam(a)),'identical segments')
    for (p,q),n in (a+b).items():
        assert n==2 or (n==1 and ((p[0]==q[0] and p[0] in (-2270,-2230))
                                    or (p[1]==q[1] and p[1] in (-650,-750))))


def contact_check(stage,prefix):
    from report_descent_contacts import load, wheels, end
    _,s,_,feet=load(prefix)
    tris=np.concatenate(surfaces((stage/'PNV/ak.b3d').read_bytes())).astype(float)
    surface=np.full(feet.shape[:2],np.nan)
    for t in tris:
        uv=(feet[:,:,3:5]-t[0,:2])@np.linalg.inv(t[1:,:2]-t[0,:2])
        hit=(uv.min(2)>=-1e-6)&(uv.sum(2)<=1.000001)
        surface[hit]=(t[0,2]+uv@(t[1:,2]-t[0,2]))[hit]
    for i,name in enumerate(wheels):
        up,_,_,x,y,z=feet[:,i].T
        valid=(up==0)&(y<=-650)&(y>=-650-end)&(x>=-2270)&(x<=-2230)
        assert valid.any() and np.isfinite(surface[valid,i]).all()
        residual=(z-surface[:,i])*1000
        print(name,'peak absolute solver residual mm',max(abs(residual[valid])))
        for edge in (-2256,-2244):
            for k in np.where(np.diff(x<edge)&valid[1:]&valid[:-1])[0]:
                print(name,'crossing at tick',k+1,'residual mm',residual[k:k+2])


if __name__=='__main__':
    stage=Path(sys.argv[1])
    audit(stage)
    for prefix in sys.argv[2:]:
        contact_check(stage,Path(prefix))
