"""Compare private ride.csv copies and Dd_Present QPC logs from the AK replay."""
import json
from pathlib import Path
import sys

import numpy as np


def report(root,prefix=''):
    names=[prefix+name for name in ('a16','b48','c48','d16')]+['filmArc16','filmArc48']
    records={'16':[], '48':[]}
    reference=(root/'a16.csv').read_bytes()
    a=np.loadtxt(root/'a16.csv',delimiter=',',skiprows=1)
    assert len(a)==650 and np.array_equal(a[:,0],np.arange(len(a)))
    assert np.all(a[:,1]==.02)
    x,y=a[:,5]+2300,a[:,6]+650
    active=np.flatnonzero((x>=0)&(y>=0))
    first,last=active[0],active[-1]
    assert np.array_equal(active,np.arange(first,last+1))
    assert first>0 and last<len(a)-1 and x[first-1]<0 and y[last+1]<0
    angles=np.arctan2(y[active],x[active])
    assert np.all(np.diff(angles)<0)
    start=first-x[first]/(x[first]-x[first-1])
    finish=last+y[last]/(y[last]-y[last+1])
    print('ticks',first,last,'elapsed seconds',.02*(finish-start))
    feet=a[:,11:].reshape(-1,4,5)
    assert np.all(feet[active,:,0]==1)
    hashes=[]
    for name in names:
        assert (root/(name+'.csv')).read_bytes()==reference, name
        info=json.loads((root/(name+'.json')).read_text())
        hashes.append(tuple(info[k] for k in ('exe','profile','cfg','wrapper')))
        if name.startswith('film'):
            continue
        q=np.loadtxt(root/name/'qpc.csv',delimiter=',',dtype=np.int64)
        # Interval ending at presentation k. Exclude approach and exit.
        take=np.isin(q[1:,0],active)&(np.diff(q[:,0])==1)
        assert np.array_equal(q[1:,0][take],active)
        assert (q[:,2]==q[0,2]).all()
        dt=1000*np.diff(q[:,1])[take]/q[0,2]
        print(name,len(dt),dt.mean(),np.percentile(dt,[50,95]))
        records[name[-2:]].extend(dt)
    assert len(set(hashes))==1
    for name,dt in records.items():
        print(name,len(dt),np.mean(dt),np.percentile(dt,[50,95]))


if __name__=='__main__':
    report(Path(sys.argv[1]),sys.argv[2] if len(sys.argv)>2 else '')
