"""Bake optional visual road meshes from a private campaign ENV copy (Python + NumPy)."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import os
from pathlib import Path
import re
import struct

import numpy as np

ROAD = {b'mat_road', *(b'mat_road%d' % i for i in range(5)), b'mat_roadgrn'}
GROUND = ROAD | {b'mat_gravel', b'mat_slope1', b'mat_slope2', b'mat_grass',
                 b'mat_grass1', b'mat_grass2', b'mat_grass3'}
STRUCTURE = re.compile(rb'bridge|mat_tun|barrier|benzo|gas|sto_|repair|most_|ograj|rail|bshadow', re.I)
NODE = re.compile(rb'M\x01\0\0((show|road)_[a-z]{2}_?\d+)\0', re.I)


def word(d, i):
    return struct.unpack_from('<I', d, i*4)[0]


def pack(i):
    return struct.pack('<I', i)


def sections(d):
    u = lambda i: word(d, i)
    if d[:4] != b'b3d\0' or u(4)+u(5) != u(1) or 7+8*u(6) != u(4):
        raise ValueError('Unsupported scene header')
    names = [d[28+i*32:60+i*32].split(b'\0')[0] for i in range(u(6))]
    for m in NODE.finditer(d):
        s = m.start()//4
        if m.start()%4 or u(s+9) not in (5,37):
            continue
        if m[2].lower()==b'road' and d[4*s+56:4*s+88].split(b'\0')[0].lower()!=b'hit_'+m[1].lower():
            continue
        direct = u(s+9)==37
        stop = re.compile(rb'M\x01\0\0(?:room_|hit_|obj_|road_|show_)', re.I).search(d,m.end())
        end = stop.start() if stop else len(d)
        groups = []
        materials = set()
        mesh = re.compile(rb'M\x01\0\0\x00{32}%\0\0\0')
        candidates = [s] if direct else [g.start()//4 for g in mesh.finditer(d,m.end(),end) if g.start()%4==0]
        for i in candidates:
            if u(i+22) not in (2,258):
                continue
            start = i
            stride = 8 if u(i+22)==2 else 10
            nv = u(i+23)
            i+=24+nv*stride
            lists=[]
            def read_children(pos, depth):
                if depth > 6:
                    return None
                children=u(pos)
                pos+=1
                for _ in range(children):
                    if u(pos)==444:
                        pos+=1  # separator between authored alternatives
                    if pos*4>=end or u(pos)!=333:
                        return None
                    kind=u(pos+9)
                    if kind in (5,10):
                        pos=read_children(pos+(22 if kind==5 else 18),depth+1)
                        if pos is None:
                            return None
                    elif kind==8:
                        n=u(pos+14)
                        pos+=15
                        for _ in range(n):
                            materials.add(names[u(pos+3)])
                            pos+=5+u(pos+4)
                    elif kind==35:
                        n=u(pos+16)
                        mat=names[u(pos+15)]
                        materials.add(mat)
                        lists.append((pos,n,mat))
                        pos+=17+8*n
                    else:
                        return None
                    if pos*4>=end or u(pos)!=555:
                        return None
                    pos+=1
                return pos

            finish=read_children(i,0)
            if finish is not None and finish*4<end and u(finish)==555:
                groups.append((start,stride,nv,lists))
        # Recognise bridge and facility materials even inside unsupported nodes.
        for tag in re.compile(rb'M\x01\0\0.{32}#\0\0\0',re.S).finditer(d,m.end(),end):
            if tag.start()%4==0 and tag.start()+64<=end:
                index=u(tag.start()//4+15)
                if index<len(names) and STRUCTURE.search(names[index]):
                    materials.add(names[index])
        yield m[1],materials,groups


def limit_creases(extra, mid, offset, x, good, edges, road):
    """Compare squared gradient jumps, including the three new edges per face.
    UV directions are unoriented because the original texture often mirrors."""
    index=np.cumsum(good)-1
    pairs=[]
    for (j,k),adj in edges.items():
        if len(adj)!=2 or not all(good[f] for f,_,_ in adj):
            continue
        pair=[]
        for f,l,start in adj:
            other=(l+1)%3
            pair.append((index[f],l if start==j else other,other if start==j else l))
        pairs.append(pair)
    if not pairs:
        return
    (a,k,l),(b,m,n)=np.asarray(pairs).transpose(1,2,0)
    ids=mid[good]-offset
    corners=x[good]
    flat=(corners+np.roll(corners,-1,axis=1))*.5
    target=extra[ids].astype(float)

    def gradients(z):
        a=z[:,1]-z[:,0]
        b=z[:,2]-z[:,0]
        det=a[:,0]*b[:,1]-a[:,1]*b[:,0]
        g=np.stack((a[:,2:5]*b[:,1,None]-b[:,2:5]*a[:,1,None],
                    b[:,2:5]*a[:,0,None]-a[:,2:5]*b[:,0,None]),axis=-1)
        g/=np.where(det==0,1,det)[:,None,None]
        g[:,1:]/=np.maximum(1.e-12,np.linalg.norm(g[:,1:],axis=-1,keepdims=True))
        return g

    def error(u,v):
        d=((u-v)**2).sum(axis=-1)
        d[:,1:]=np.minimum(d[:,1:],((u[:,1:]+v[:,1:])**2).sum(axis=-1))
        return d

    original=gradients(corners)
    baseline=error(original[a],original[b])
    pending={0,1,2} if road else {0}
    for scale in (1,.5,.25,.125,0):
        pts=target.copy()
        pts[:,:,2:5]=(flat[:,:,2:5]+scale*(target[:,:,2:5]-flat[:,:,2:5])).astype('<f4')
        children=np.stack([gradients(np.stack((corners[:,i],pts[:,i],pts[:,i-1]),axis=1))
                           for i in range(3)],axis=1)
        center=gradients(pts)
        seams=np.concatenate([error(children[a,k],children[b,m]),error(children[a,l],children[b,n])])
        new=np.concatenate([error(children[:,i],center) for i in range(3)])
        improved=((seams.sum(0)+new.sum(0)<2*baseline.sum(0)) &
                  (np.sqrt(seams).sum(0)<=2*np.sqrt(baseline).sum(0)) &
                  (np.maximum(seams.max(0),new.max(0))<=baseline.max(0)+1.e-10))
        for col in tuple(pending):
            if improved[col] or not scale:
                extra[ids,col+2]=pts[:,:,col+2]
                pending.remove(col)
        if not pending:
            break


def subdivide(v, rec, road, offset, stats):
    """Four children. Only bend interior edges with two opposite incidences."""
    t=rec[:,5:8].astype(int)
    if not np.all(rec[:,4]==3) or t.max()>=len(v):
        raise ValueError('Invalid indexed list')
    x=v[t].astype(float)
    if not np.isfinite(x).all():
        stats['nonfinite_lists']+=1
        return None
    a,b=x[:,1]-x[:,0],x[:,2]-x[:,0]
    det=a[:,0]*b[:,1]-a[:,1]*b[:,0]
    good=np.abs(det)>.02
    # Gradients of Z and primary UV in world XY.
    grad=np.stack((a[:,2:5]*b[:,1,None]-b[:,2:5]*a[:,1,None],
                   b[:,2:5]*a[:,0,None]-a[:,2:5]*b[:,0,None]),axis=2)
    grad/=np.where(good,det,1)[:,None,None]
    good &= np.linalg.norm(grad[:,0],axis=1)<(.36 if road else .85)
    # Exclude walls, degenerate faces and downward-facing geometry.
    good &= np.all(x[:,:,-1]>.55,axis=1)
    # Rn_DrawIndexedStrided and the projected texture scratch buffer.
    limit=max(0,min((341-len(t))//3,(1024-offset)//3))
    if good.sum()>limit:
        stats['limited_faces']+=int(good.sum())-limit
        good[np.flatnonzero(good)[limit:]]=False
    if not good.any():
        return None
    edges=defaultdict(list)
    fan=defaultdict(list)
    for f,ids in enumerate(t):
        for k,j in enumerate(ids):
            other=ids[(k+1)%3]
            edges[min(j,other),max(j,other)].append((f,k,j))
            fan[j].append(f)
    avg={}
    for j,ids in fan.items():
        g=grad[ids]
        if good[ids].all() and np.linalg.norm(np.ptp(g[:,0],axis=0))<.22:
            avg[j]=g.mean(axis=0)
    mid=np.zeros_like(t)
    extra=[]
    for (j,k),adj in edges.items():
        if not any(good[f] for f,_,_ in adj):
            continue
        p,q=v[[j,k]].astype(float)
        r=(p+q)*.5
        if len(adj)==2 and adj[0][2]!=adj[1][2] and j in avg and k in avg:
            # Cubic Hermite midpoint. Limit each perturbation by the narrowest
            # adjacent altitude, including skinny triangles at junctions.
            faces=[a[0] for a in adj]
            width=min(abs(det[f])/max(np.linalg.norm(x[f,l,:2]-x[f,l-1,:2]) for l in range(3)) for f in faces)
            delta=(avg[j]-avg[k])@(q[:2]-p[:2])*.125
            cap=min(.009,width*.01)
            r[2]+=np.clip(delta[0],-cap,cap)
            if road:
                # Bound the equivalent lateral remap in BOTH adjacent UV bases.
                basis=grad[faces,1:,:]
                signs=np.linalg.det(basis)
                if signs.prod()>1.e-12:
                    # Check every corner of the independent U/V damping range.
                    options=np.column_stack((delta[1:],np.diag(delta[1:])))
                    shift=np.linalg.solve(basis,np.broadcast_to(options,(2,2,3)))
                    scale=min(1,min(.18,width*.06)/max(1.e-12,np.linalg.norm(shift,axis=1).max()))
                    r[3:5]+=delta[1:]*scale
        r[-3:]/=max(1.e-12,np.linalg.norm(r[-3:]))
        for f,l,_ in adj:
            mid[f,l]=offset+len(extra)
        extra.append(r)
    extra=np.asarray(extra,dtype='<f4')
    limit_creases(extra,mid,offset,x,good,edges,road)
    rows=[]
    for f,(a,b,c) in enumerate(t):
        if not good[f]:
            rows.append(rec[f])
            continue
        h,i,j=mid[f]
        rows.extend([(*rec[f,:5],*ids) for ids in ((a,h,j),(h,b,i),(j,i,c),(h,i,j))])
    # Validate emitted float32 midpoints against the original plane.
    pts=extra[mid[good]-offset].astype(float)
    orig=x[good]
    linear=(orig+np.roll(orig,-1,axis=1))*.5
    diff=pts-linear
    err=np.abs(diff[:,:,2]-np.einsum('fkj,fj->fk',diff[:,:,:2],grad[good,0]))
    if err.max()>.01 or offset+len(extra)>1024 or len(rows)*3>1023:
        stats['budget_skips']+=1
        return None
    for tri in (pts,*(np.stack((orig[:,k],pts[:,k],pts[:,k-1]),axis=1) for k in range(3))):
        for col in (0,3):
            def area(z):
                a,b=z[:,1]-z[:,0],z[:,2]-z[:,0]
                return a[:,col]*b[:,col+1]-a[:,col+1]*b[:,col]
            base=area(orig)
            if np.any((abs(base)>1.e-9)&(area(tri)*base<=0)):
                stats['orientation_skips']+=1
                return None
    stats['max_error_um']=max(stats['max_error_um'],int(np.ceil(err.max()*1.e6)))
    stats['road' if road else 'shoulder']+=int(good.sum())
    stats['height_faces']+=int((err.max(axis=1)>.001).sum())
    stats['uv_faces']+=int((abs(diff[:,:,3:5]).max(axis=(1,2))>.0001).sum())
    return extra,np.asarray(rows,dtype='<u4')


def convert(d):
    changes=[]
    stats=Counter()
    for name,mats,groups in sections(d):
        if any(STRUCTURE.search(m) for m in mats):
            stats['protected_sections']+=1
            continue
        for start,stride,nv,lists in groups:
            v=np.frombuffer(d,'<f4',nv*stride,4*(start+24)).reshape(nv,stride)
            parts=[v]
            count=nv
            for i,n,mat in lists:
                if mat not in GROUND or not n:
                    continue
                rec=np.frombuffer(d,'<u4',8*n,4*(i+17)).reshape(n,8)
                if not np.all(rec[:,3]==word(d,i+15)):
                    raise ValueError('Mixed material')
                result=subdivide(v,rec,mat in ROAD,count,stats)
                if result is None:
                    continue
                extra,rows=result
                parts.append(extra)
                count+=len(extra)
                changes.append((i+16,i+17+8*n,pack(len(rows))+rows.tobytes()))
            if count!=nv:
                changes.append((start+23,start+24+stride*nv,pack(count)+b''.join(p.tobytes() for p in parts)))
    result=bytearray()
    pos=0
    for a,b,data in sorted(changes):
        if a<pos or b*4>len(d):
            raise ValueError('Overlapping mesh records')
        result+=d[pos*4:a*4]+data
        pos=b
    result+=d[pos*4:]
    delta=(len(result)-len(d))//4
    for i in (1,5):
        result[4*i:4*i+4]=pack(word(d,i)+delta)
    def census(data):
        return [(name,m,len(g),sum(n for *_,lists in g for _,n,_ in lists)) for name,m,g in sections(data)]
    before,after=census(d),census(bytes(result))
    if ([x[:3] for x in before]!=[x[:3] for x in after] or
        sum(x[3] for x in after)-sum(x[3] for x in before)!=3*(stats['road']+stats['shoulder'])):
        raise ValueError('Scene round trip failed')
    return result,stats


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('source',type=Path)
    ap.add_argument('output',type=Path)
    args=ap.parse_args()
    if not any(args.source.glob('*.b3d')):
        ap.error('No regional scenes found')
    args.output.mkdir()
    report={}
    for f in sorted(args.source.glob('*.b3d')):
        d=f.read_bytes()
        out,stats=convert(d)
        if out!=d:
            (args.output/f.name).write_bytes(out)
        print(f.name,dict(stats),flush=True)
        report[f.name]=dict(stats,source=hashlib.sha256(d).hexdigest(),
                            output=hashlib.sha256(out).hexdigest(),growth=len(out)-len(d))
    # Same-volume private staging only. Texture and overlay names must resolve
    # relative to the selected scene folder at every detail setting.
    for asset in args.source.iterdir():
        if asset.is_file() and asset.suffix.lower() in ('.res','.ovl'):
            os.link(asset, args.output/asset.name)
    (args.output/'manifest.json').write_text(json.dumps(report,indent=2))


if __name__=='__main__':
    main()
