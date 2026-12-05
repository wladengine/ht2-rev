"""Private single-section experiment. Run with the staged game directory."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import struct
import sys

import numpy as np

api = runpy.run_path(str(Path(__file__).with_name('bake-road-regions.py')))
pack = api['pack']


def shoulders(d, knots, correction, height):
    """Slice authored bank triangles along profile rows. Keep their diagonals."""
    u=lambda i: api['word'](d,i)
    group, = [g for name,_,gs in api['sections'](d) if name==b'road_ak_095'
              for g in gs if g[1]==8]
    start,_,n,lists=group
    v=np.frombuffer(d,'<f4',n*8,4*(start+24)).reshape(n,8)
    j,k,_=lists[-1]
    node=j+18+8*k
    assert u(node)==333 and u(node+9)==8 and u(node+14)==8
    pos=node+15
    charts=[]
    header=None
    for _ in range(8):
        flags=d[4*pos:4*(pos+4)]
        assert u(pos)==144 and (header is None or flags==header)
        header=flags
        length=u(pos+4)
        attributes={}
        for index in range(length):
            pt=v[u(pos+5+index)].astype(float)
            attributes[tuple(pt[:3])]=pt
        charts.append(attributes)
        pos+=5+length
    assert u(pos)==555
    vertices=list(v)
    lookup={}
    batches=[]
    patches=[]
    lo=d.index(pack(333)+b'hit_road_ak_095\0')
    hi=d.index(pack(333)+b'hit_obj_ak_095\0',lo)
    for edge,num in [(-2244,20),(-2256,26)]:
        tag=pack(333)+bytes(32)+struct.pack('<5I',23,1,2,0,num)
        assert d.count(tag,lo,hi)==1
        h=d.index(tag,lo,hi)+len(tag)
        hits=[]
        faces=[]
        processed=0
        for off in range(h,h+num*40,40):
            assert d[off:off+4]==pack(3)
            xyz=np.frombuffer(d,'<f4',9,off+4).reshape(3,3)
            if edge not in xyz[:,0]:
                hits.append(d[off:off+40])
                continue
            processed+=1
            # Shared XYZ can carry different texture coordinates at a strip
            # boundary. Interpolate only within the original texture chart.
            chart,=[c for c in charts if all(tuple(q) in c for q in xyz)]
            original=[chart[tuple(q)] for q in xyz]
            rows=-650-xyz[:,1].astype(float)
            active=knots[(knots>=min(rows)) & (knots<=max(rows))]
            assert active[0]==min(rows) and active[-1]==max(rows)
            for low,high in zip(active,active[1:]):
                polygon=[]
                for a,b in zip(original,original[1:]+original[:1]):
                    sa,sb=-650-a[1],-650-b[1]
                    if low<=sa<=high:
                        polygon.append((a.copy(),sa))
                    for s in ((low,high) if sa<sb else (high,low)):
                        if min(sa,sb)<s<max(sa,sb):
                            # Canonical interpolation on both sides of shared edges.
                            left,right=(a,b) if sa<sb else (b,a)
                            polygon.append((left+(right-left)*((s-min(sa,sb))/abs(sb-sa)),s))
                ids=[]
                for pt,s in polygon:
                    dist=abs(pt[0]-edge)
                    assert dist<=14
                    pt[1]=-650-s
                    pt[2]=height(s) if not dist else pt[2]+correction(s)*(1-dist/14)
                    pt[-3:]/=np.linalg.norm(pt[-3:])
                    pt=pt.astype('<f4')
                    key=pt.tobytes()
                    if key not in lookup:
                        lookup[key]=len(vertices)
                        vertices.append(pt)
                    ids.append(lookup[key])
                assert len(ids) in (3,4)
                # Strip 0,1,3,2 shares diagonal 1--3.
                if len(ids)==4:
                    ids[2],ids[3]=ids[3],ids[2]
                for idx in ([ids[:3]] if len(ids)==3 else [ids[:3],[ids[2],ids[1],ids[3]]]):
                    faces.append(pack(16)+header[4:]+pack(3)+b''.join(map(pack,idx)))
                    tri=np.array([vertices[q][:3] for q in idx],dtype='<f4')
                    assert np.cross(tri[1]-tri[0],tri[2]-tri[0])[2]>0
                    hits.append(pack(3)+tri.tobytes())
        assert processed==20 and d[h+num*40:h+num*40+4]==pack(555)
        patches.append((h-4,h+num*40,pack(len(hits))+b''.join(hits)))
        # Indexed triangle list per bank. Keep the enclosing sphere,
        # material and original strip winding, removing only the strip bit.
        assert 0<len(faces)<=341
        batches.append(d[node*4:(node+9)*4]+pack(35)+d[(node+10)*4:(node+14)*4]+
                       pack(3)+header[12:16]+pack(len(faces))+b''.join(faces)+pack(555))
    assert len(vertices)<=1024
    patches.extend([(4*(start+23),4*(start+24+8*n),pack(len(vertices))+np.asarray(vertices,dtype='<f4').tobytes()),
                    (4*(start+24+8*n),4*(start+25+8*n),pack(u(start+24+8*n)+1)),
                    (4*node,4*(pos+1),b''.join(batches))])
    return patches


def convert(d, turn=False):
    group, = [g for name, _, gs in api['sections'](d) if name == b'road_ak_095'
              for g in gs if any(m == b'mat_road2' for _, _, m in g[-1])]
    i, stride, count, lists = group
    (j, faces, _), = lists
    assert stride == 10 and faces == 80 and api['word'](d,i+24+stride*count)==1
    v = np.frombuffer(d,'<f4',400,(i+24)*4).reshape(10,4,10).astype(float)
    v = v[np.argsort(-v[:,0,1])]
    assert np.all(v[:,:,0] == [-2256,-2256,-2244,-2244])
    assert np.array_equal(v[:-1,1,:3],v[1:,0,:3])
    t = -np.r_[v[:,0,1],v[-1,1,1]]-650
    z = np.r_[v[:,0,2],v[-1,1,2]]
    assert t[0]==0 and t[-1]==100 and np.all(np.diff(t)>8)
    grade = np.diff(z)/np.diff(t)
    jumps = np.diff(grade)
    knots = np.unique(np.r_[t,1,2,3,4,np.concatenate([
        np.linspace(a-4,a+4,7) for a,g in zip(t[1:-1],jumps) if abs(g)>1.e-5])])

    def correction(s):
        # First seam borders a curved section. Match its flat tangent without
        # moving the seam. Interior breaks use a symmetric quadratic fillet.
        return (-grade[0]*s*max(0,1-s/8)**2 +
                np.dot(jumps,np.maximum(0,4-abs(s-t[1:-1]))**2)/16)

    def height(s):
        return np.interp(s,t,z)+correction(s)

    vertices=[]
    indices=[]
    for n,(a,b,c,e) in enumerate(v):
        start=len(vertices)
        rows=knots[(knots>=t[n]) & (knots<=t[n+1])]
        for s in rows:
            f=(s-t[n])/(t[n+1]-t[n])
            left,right=a+(b-a)*f,e+(c-e)*f
            for dx in (0,1,11,12):
                pt=left+(right-left)*(dx/12)
                pt[2]=height(s)
                slope=(height(s+.001)-height(max(0,s-.001)))/.002
                pt[-3:]=np.array([0,slope,1])/np.hypot(1,slope)
                vertices.append(pt)
        for row in range(len(rows)-1):
            for col in range(3):
                k=start+4*row+col
                indices.extend([(k,k+4,k+1),(k+4,k+5,k+1)])
    vertices=np.asarray(vertices,dtype='<f4')
    assert len(indices)<=341 and len(vertices)<=1024
    rec=np.frombuffer(d,'<u4',8*faces,(j+17)*4).reshape(faces,8)
    assert np.all(rec[:,:5]==rec[0,:5])
    emitted=np.asarray([(*rec[0,:5],*tri) for tri in indices],dtype='<u4')
    # Locate the road-only type 23 polygon list. Verify every original quad.
    lo=d.index(pack(333)+b'hit_road_ak_095\0')
    hi=d.index(pack(333)+b'hit_obj_ak_095\0',lo)
    tag=pack(333)+bytes(32)+struct.pack('<5I',23,1,1,0,10)
    assert d.count(tag,lo,hi)==1
    h=d.index(tag,lo,hi)+len(tag)
    old={q[:,:3].astype('<f4').tobytes() for q in v}
    for k in range(h,h+520,52):
        assert d[k:k+4]==pack(4)
        old.remove(d[k+4:k+52])
    assert not old and d[h+520:h+524]==pack(555)
    tris=vertices[emitted[:,5:],:3]
    assert np.all(np.cross(tris[:,1]-tris[:,0],tris[:,2]-tris[:,0])[:,2]>0)
    hit=b''.join(pack(3)+tri.tobytes() for tri in tris)
    patches=[(4*(i+23),4*(i+24+count*stride),pack(len(vertices))+vertices.tobytes()),
             (4*(j+16),4*(j+17+8*faces),pack(len(indices))+emitted.tobytes()),
             (h-4,h+520,pack(len(indices))+hit)]
    patches.extend(shoulders(d,knots,correction,height))
    result=bytearray(d)
    for x,y,raw in sorted(patches,reverse=True):
        result[x:y]=raw
    for k in (1,5):
        result[4*k:4*k+4]=pack(api['word'](d,k)+(len(result)-len(d))//4)
    print(len(vertices),len(indices),max(abs(correction(s)) for s in knots))
    if turn:
        pilot=runpy.run_path(str(Path(__file__).with_name('round-priozersk-turn.py')))
        return pilot['convert'](bytes(result))
    return result


if __name__=='__main__':
    root=Path(sys.argv[1])
    src=root/'RNV'
    out=root/'PNV'
    d=(src/'ak.b3d').read_bytes()
    turn='--turn' in sys.argv[2:]
    result=convert(d,turn)
    out.mkdir()
    (out/'ak.b3d').write_bytes(result)
    for f in src.glob('ak*'):
        if f.suffix.lower() in ('.res','.ovl'):
            os.link(f,out/f.name)
    info=dict(source=hashlib.sha256(d).hexdigest(),output=hashlib.sha256(result).hexdigest(),
              growth=len(result)-len(d),turn=turn)
    (out/'manifest.json').write_text(json.dumps({'ak.b3d':info},indent=2))
