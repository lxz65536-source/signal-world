"""Post hoc phase sweeps for the small geometries found during discovery.

For each candidate geometry, keep the offsets and time fixed. Enumerate the
2^n binary assignments in independent arrays. Recheck matches against the
sparse solver; the search says nothing about arbitrary untested geometries.
"""
from inspect_field import ROOT, hits, offsets, evolve
import numpy as np
import csv


def variants(rule,p,dt,shifts):
    diag,self,lo,hi,hold=rule
    support=sorted(p)
    n=len(support)
    coord=np.array(support)
    coord=coord-coord.min(0)+dt+1
    size=coord.max(0)+dt+2
    success=[]
    for k in range(0,1<<(n-1),512):
        # Global inversion commutes with the field. Fix the last sign and
        # check the conjugate of every match separately below.
        codes=np.arange(k,min(k+512,1<<(n-1)))
        signs=((codes[:,None]>>np.arange(n))&1)*2-1
        a=np.zeros((len(codes),*size),dtype=np.int16)
        a[:,coord[:,0],coord[:,1]]=signs
        for _ in range(dt):
            u=a[:,:-2,:]+a[:,2:,:]
            v=a[:,1:-1,1:-1]
            q=2*(u[:,:,1:-1]+a[:,1:-1,:-2]+a[:,1:-1,2:])+diag*(u[:,:,:-2]+u[:,:,2:])+self*v
            amp=np.abs(q)
            v[:]=np.sign(q)*((amp>=lo-hold*(v!=0))&(amp<=hi))
        mask=np.count_nonzero(a,axis=(1,2))==n*len(shifts)
        for dx,dy in shifts:
            mask&=np.all(a[:,coord[:,0]+dx,coord[:,1]+dy]==signs,axis=1)
        for code in codes[mask]:
            for value in (int(code),int(code)^((1<<n)-1)):
                initial={loc:1 if value>>i&1 else -1 for i,loc in enumerate(support)}
                world=initial
                for _ in range(dt):
                    world=evolve(world,rule)
                assert set(offsets(initial,world))==set(shifts)
                success.append(value)
    return sorted(success)


def main():
    known=set()
    rows=[]
    for rule,seed,t,dt,p,k in hits():
        if len(p)>12:
            continue
        q=p
        for _ in range(dt):
            q=evolve(q,rule)
        shifts=offsets(p,q)
        assert len(shifts)==k
        key=rule,tuple(sorted(p)),dt,tuple(shifts)
        if key in known:
            continue
        known.add(key)
        found=variants(rule,p,dt,shifts)
        assert len(found)>=2
        distance=min((i^j).bit_count() for i in found for j in found if i!=j)
        rows.append([*rule,seed,t,dt,len(p),k,len(found),distance,' '.join(map(str,found))])
    rows.sort(key=lambda v:(-v[10],v[11]))
    with (ROOT/'results/variants.csv').open('w',newline='',encoding='utf8') as f:
        w=csv.writer(f)
        w.writerow('diagonal,self,low,high,hold,seed,tick,period,n,copies,variants,min_distance,patterns'.split(','))
        w.writerows(rows)
    print(len(rows),'families;',sum(1<<a[8] for a in rows),'assignments including global inversions')
    print('phase count distribution',np.unique([a[10] for a in rows],return_counts=True))
    for r in rows[:8]:
        print(*r[:-1],r[-1][:80])


if __name__=='__main__':
    main()
