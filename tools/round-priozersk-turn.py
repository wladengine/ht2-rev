"""Optional shared surface on the flat bend upstream of the rounded descent."""
from pathlib import Path
import runpy
import numpy as np

api=runpy.run_path(str(Path(__file__).with_name('bake-road-regions.py')))
pack=api['pack']


def banks(d, road):
    """Share the first three metres. Preserve each distant terrain boundary."""
    import struct
    centre=np.array([-2300.,-650.])
    theta=np.arange(49)*np.pi/96
    unit=np.stack([np.cos(theta),np.sin(theta)],axis=1)
    lo=d.index(pack(333)+b'hit_road_ak_096\0')
    hi=d.index(pack(333)+b'hit_obj_ak_096\0',lo)
    edits=[]
    def contact(kind,count,build):
        tag=pack(333)+b'empty name'.ljust(32,bytes(1))+struct.pack('<5I',23,1,kind,0,count)
        assert d.count(tag,lo,hi)==1
        pos=d.index(tag,lo,hi)+len(tag)
        old=[]
        for i in range(count):
            at=pos+40*i
            assert d[at:at+4]==pack(3)
            old.append(np.frombuffer(d,'<f4',9,at+4).reshape(3,3).astype(float))
        assert d[pos+40*count:pos+40*count+4]==pack(555)
        tris=build(old)
        payload=b''.join(pack(3)+np.asarray(t,dtype='<f4').tobytes() for t in tris)
        edits.append((pos-4,pos+40*count,pack(len(tris))+payload))
    contact(1,12,lambda _:road)
    group,=[g for name,_,gs in api['sections'](d) if name==b'road_ak_096'
            for g in gs if g[1]==8]
    start,stride,n,lists=group
    vertices=list(np.frombuffer(d,'<f4',n*stride,4*(start+24)).reshape(n,stride))
    lookup={p.tobytes():i for i,p in enumerate(vertices)}
    def vertex(pt):
        pt=pt.astype('<f4')
        key=pt.tobytes()
        if key not in lookup:
            lookup[key]=len(vertices)
            vertices.append(pt)
        return lookup[key]
    for radius,count,original in [(44,6,18),(56,15,33)]:
        j,k,_=next(item for item in lists if item[1:]==(original,b'mat_grass4'))
        rows=np.frombuffer(d,'<u4',8*k,4*(j+17)).reshape(k,8)
        assert np.all(rows[:,:5]==rows[0,:5])
        source=np.asarray(vertices,dtype=float)[rows[:,5:]]
        near=np.column_stack([centre+radius*unit,np.full(49,30)]).astype('<f4')
        outer=radius+(3 if radius==56 else -3)
        z=30-3*6/14*(1-np.arange(49)/48) if radius==56 else np.full(49,30)
        far=np.column_stack([centre+outer*unit,z]).astype('<f4')
        def section(i):
            # Taper to the original end sections. Leave the last 1.4 m
            # at its original grade and respect the 341-face batch limit.
            yield near[i]
            if radius==56 and 4<=i<=42:
                t=min(1.,(i-3)/5,(43-i)/5)
                # Reduce the first grade by 30%, recover over 1.2 m.
                lift=.12*t*t*(3-2*t)
                for width,drop in ((.4,.4-lift),(1.6,1.6)):
                    yield np.array([*(centre+(radius+width)*unit[i]),
                                    30+(z[i]-30)*drop/3],dtype='<f4')
            yield far[i]
        def index(p):
            x,y=p[:2]-centre
            if abs(np.hypot(x,y)-radius)>.002:
                return None
            h=round(np.arctan2(y,x)*96/np.pi)
            assert np.array_equal(p[:3],near[h])
            return h
        # Preserve grass UV phase, extrapolating its planar mapping across
        # the new strip. Original UV discontinuities stay independent.
        def rebuild(tris):
            result=[]
            seen=[]
            def emit(a,b,c):
                tri=np.asarray([a,b,c],dtype='<f4')
                assert np.cross(tri[1,:3]-tri[0,:3],tri[2,:3]-tri[0,:3])[2]>0
                result.append(tri)
            for t in tris:
                ids=[index(p) for p in t]
                def point(xyz):
                    if len(t[0])==3:
                        return xyz
                    weights=(xyz[:2]-t[0,:2])@np.linalg.inv(t[1:,:2]-t[0,:2])
                    pt=t[0]+weights@(t[1:]-t[0])
                    pt[:3]=xyz
                    pt[-3:]/=np.linalg.norm(pt[-3:])
                    return pt
                if ids.count(None)>=2:
                    emit(*(p if h is None else point(far[h]) for p,h in zip(t,ids)))
                    continue
                assert ids.count(None)==1
                top=ids.index(None)
                a,b=ids[(top+1)%3],ids[(top+2)%3]
                step=1 if b>a else -1
                for h in range(a,b,step):
                    seen.append(min(h,h+step))
                    l,r=point(far[h]),point(far[h+step])
                    p,q=point(near[h]),point(near[h+step])
                    emit(l,r,t[top])
                    left=list(map(point,section(h)))
                    right=list(map(point,section(h+step)))
                    if len(left)==len(right):
                        for u,v,x,y in zip(left,right,left[1:],right[1:]):
                            emit(u,v,x)
                            emit(v,y,x)
                    elif len(left)>len(right):
                        for u,x in zip(left,left[1:]):
                            emit(u,q,x)
                        emit(q,r,l)
                    else:
                        emit(p,q,l)
                        for v,y in zip(right,right[1:]):
                            emit(v,y,l)
            assert sorted(seen)==list(range(48))
            return result
        faces=[[vertex(p) for p in t] for t in rebuild(source)]
        assert len(faces)<=341
        payload=np.asarray([(*rows[0,:5],*f) for f in faces],dtype='<u4')
        edits.append((4*(j+16),4*(j+17+8*k),pack(len(faces))+payload.tobytes()))
        contact(2,count,rebuild)
    assert len(vertices)<=1024
    edits.append((4*(start+23),4*(start+24+n*stride),
                  pack(len(vertices))+np.asarray(vertices,dtype='<f4').tobytes()))
    return edits


def convert(d):
    group,=[g for name,_,gs in api['sections'](d) if name==b'road_ak_096'
            for g in gs if any(m==b'mat_road2' for _,_,m in g[-1])]
    i,l,n,lists=group
    (j,k,_),=lists
    assert l==10 and k==128 and api['word'](d,i+24+l*n)==1
    v=np.frombuffer(d,'<f4',l*n,4*(i+24)).reshape(n,l)[:50].astype(float)
    assert np.all(v[:,2]==30)
    rec=np.frombuffer(d,'<u4',8*k,4*(j+17)).reshape(k,8)
    assert np.all(rec[:,:5]==rec[0,:5])
    centre=np.array([-2300,-650])
    points=[]
    faces=[]
    for a in range(16):
        # Recover each original quad from its eight regional children.
        ids=np.unique(rec[8*a:8*a+8,5:])
        q=v[ids[ids<50]]
        assert len(q)==4
        order=np.lexsort((q[:,3],q[:,4]))
        q=q[order].reshape(2,2,l)
        theta=np.arange(a,a+2)*np.pi/32
        radial=np.stack([np.cos(theta),np.sin(theta)],axis=1)
        expected=centre+radial[:,None,:]*np.array([56,44])[None,:,None]
        assert np.max(abs(q[:,:,:2]-expected))<.001
        base=len(points)
        for h in range(4):
            f=h/3
            left,right=q[0]+(q[1]-q[0])*f
            angle=(a+f)*np.pi/32
            unit=np.array([np.cos(angle),np.sin(angle)])
            for dx in (0,.35,11.65,12):
                pt=left+(right-left)*(dx/12)
                if h in (1,2):
                    pt[:2]=centre+unit*(56-dx)
                points.append(pt)
        for r in range(3):
            for col in range(3):
                u=base+4*r+col
                faces.extend([(u,u+4,u+1),(u+4,u+5,u+1)])
    pts=np.asarray(points,dtype='<f4')
    ids=np.asarray(faces)
    tri=pts[ids,:3]
    assert np.all(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])[:,2]>0)
    rows=np.asarray([(*rec[0,:5],*f) for f in faces],dtype='<u4')
    out=bytearray(d)
    edits=banks(d,tri)
    edits.extend([(4*(j+16),4*(j+17+k*8),pack(len(rows))+rows.tobytes()),
                  (4*(i+23),4*(i+24+n*l),pack(len(pts))+pts.tobytes())])
    for a,b,raw in sorted(edits,reverse=True):
        out[a:b]=raw
    for k in (1,5):
        out[4*k:4*k+4]=pack(api['word'](d,k)+(len(out)-len(d))//4)
    return bytes(out)
