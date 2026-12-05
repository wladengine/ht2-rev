"""Read paired private DRIVE and FEET logs at player control entry."""
from contextlib import redirect_stdout
import csv
import io
from pathlib import Path
import sys

import numpy as np
from check_priozersk_descent import read, end

wheels = ('FL','FR','RL','RR')


def load(prefix):
    with redirect_stdout(io.StringIO()):
        a,s,pitch,acc,mid = read(str(prefix)+'.cut.trace')
    raw=[line.split() for line in Path(str(prefix)+'.feet').read_text().splitlines()]
    assert [int(r[1]) for r in raw]==list(range(len(a)))
    bits=np.array([[int(v,16) for v in r[2:]] for r in raw],dtype='<u4').reshape(-1,4,6)
    feet=bits.view('<f4').astype(float)
    feet[:,:,0]=bits[:,:,0]  # native wheel-up flag, then travel, force and solver XYZ
    f=a.view('<f4').astype(float)
    roll=np.degrees(np.arctan2(f[:,5],f[:,11]))
    time=a[:,23:25].copy().view('<f8').ravel()
    keep=(s>=0)&(s<=end)
    ix=np.where(keep)[0]
    sl=slice(ix[0]-1,ix[-1]+2)
    elapsed=np.diff(np.interp([0,end],s[sl],time[sl]))[0]
    peak=ix[np.argmax(abs(roll[ix]))]
    mask=(mid>=0)&(mid<=end)
    print(prefix.name,'time / roll / peak distance / p95 roll / p95 az / peak pitch rate',
          np.round([elapsed,roll[peak],s[peak],np.percentile(abs(roll[ix]),95),
                    np.percentile(abs(acc[mask]),95),max(abs(np.diff(pitch)[mask[1:]]))/.02],5))
    for i,name in enumerate(wheels):
        up,travel,force,x,y,z=feet[ix,i].T
        valid=(up==0)&(-y>=650)&(-y<=750)
        edge=x[valid]+2256
        print(name,'up',sum(up!=0),'edge clearance',edge.min(),edge.max(),
              'taper',sum((edge>=0)&(edge<1)),'outside',sum(edge<0))
    with Path(str(prefix)+'.csv').open('w',newline='') as out:
        writer=csv.writer(out)
        writer.writerow(['tick','seconds','distance','pitch','roll','az']+
                        [w+'_'+k for w in wheels for k in ('up','travel','force','x','y','z')])
        for i,row in enumerate(feet):
            writer.writerow([i,time[i],s[i],pitch[i],roll[i],acc[i],*row.ravel()])
    return a,s,roll,feet


if __name__=='__main__':
    directory=Path(sys.argv[1])
    for name in sys.argv[2:]:
        runs=[load(directory/(name+str(k))) for k in range(3)]
        for a,*_ in runs[1:]:
            assert np.array_equal(a[0],runs[0][0][0])
            assert np.array_equal(a[:, :3],runs[0][0][:, :3])
            assert np.array_equal(a[:,18:21],runs[0][0][:,18:21])
        change=np.where((runs[1][0][:,3:15]!=runs[2][0][:,3:15]).any(axis=1))[0]
        print('first taper-related pose difference',change[:1])
