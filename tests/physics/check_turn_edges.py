"""Offline 48-section edge feasibility test on the original private AK scene."""
from collections import Counter
from pathlib import Path
import re
import runpy
import struct
import sys

import numpy as np

api=runpy.run_path(str(Path(__file__).resolve().parents[2]/'tools/bake-road-regions.py'))
centre=np.array([-2300.,-650.])


def visual(d):
    groups,=[g for name,_,g in api['sections'](d) if name==b'road_ak_096']
    u=lambda i:api['word'](d,i)
    for i,stride,n,_ in groups:
        v=np.frombuffer(d,'<f4',stride*n,4*(i+24)).reshape(n,stride)[:,:3]
        j=i+25+n*stride
        tris=[]
        for _ in range(u(j-1)):
            if u(j+9)==35:
                count=u(j+16)
                ids=np.frombuffer(d,'<u4',8*count,4*(j+17)).reshape(count,8)[:,5:]
                tris.extend(v[ids])
                j+=18+8*count
            else:
                assert u(j+9)==8
                count=u(j+14)
                j+=15
                for _ in range(count):
                    strip=u(j)&128
                    length=u(j+4)
                    ids=[u(j+5+h) for h in range(length)]
                    for h in range(2,length):
                        tris.append(v[[ids[h-2 if strip else 0],ids[h-1],ids[h]]])
                    j+=5+length
                j+=1
        yield tris


def contacts(d):
    lo=d.index(api['pack'](333)+b'hit_road_ak_096\0')
    hi=d.index(api['pack'](333)+b'hit_obj_ak_096\0',lo)
    groups={1:[],2:[]}
    for match in re.finditer(rb'M\x01\0\0.{32}\x17\0\0\0',d[lo:hi],re.S):
        pos=lo+match.end()
        _,material,_,count=struct.unpack_from('<4I',d,pos)
        pos+=16
        if material not in groups:
            continue
        for _ in range(count):
            k=api['word'](d,pos//4)
            groups[material].append(np.frombuffer(d,'<f4',3*k,pos+4).reshape(k,3))
            pos+=4+12*k
        assert api['word'](d,pos//4)==555
    return groups[1],groups[2]


def edges(tris):
    return Counter(tuple(sorted((tuple(t[i]),tuple(t[i-1]))))
                   for t in tris for i in range(len(t)))


def audit(d):
    angles=np.linspace(0,np.pi/2,49)
    unit=np.column_stack([np.cos(angles),np.sin(angles)])
    for radius in (44,56):
        arc=np.column_stack([centre+radius*unit,np.full(49,30)]).astype('<f4').astype(float)
        def index(p):
            x,y=p[:2]-centre
            return round(np.arctan2(y,x)*96/np.pi)
        for label,(road,bank) in [('visual',list(visual(d))),('contact',contacts(d))]:
            seam=[k for k,n in edges(road).items() if n==1 and
                  all(abs(np.linalg.norm(p[:2]-centre)-radius)<.002 for p in k)]
            seen=[]
            shift=offset=0.
            for key in seam:
                p,q=sorted(key,key=index)
                tri,=[t for t in bank if key in edges([t])]
                top,=[v for v in tri if tuple(v) not in key]
                p,q,top=map(lambda v:np.asarray(v,dtype=float),(p,q,top))
                seg=arc[index(p):index(q)+1]
                assert np.array_equal(seg[[0,-1]],[p,q])
                normal=np.cross(q-p,top-p)
                offset=max(offset,max(abs((seg-p)@normal/normal[2])))
                shift=max(shift,max(np.linalg.norm(seg-np.linspace(p,q,len(seg)),axis=1)))
                for a,b in zip(seg,seg[1:]):
                    assert np.cross(b-a,top-a)[2]*normal[2]>0
                    seen.append(index(a))
            assert sorted(seen)==list(range(48))
            print(label,radius,len(seam),'shift / old plane discrepancy (m)',shift,offset)


if __name__=='__main__':
    audit((Path(sys.argv[1])/'ENV/ak.b3d').read_bytes())
