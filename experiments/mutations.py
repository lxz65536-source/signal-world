"""Change exactly one occupied or adjacent site; look for exact inheritance."""
from inspect_field import ROOT, evolve, hits, offsets
import csv
from collections import Counter


def connected(p,diagonal=False):
    open_set={next(iter(p))}
    seen=set(open_set)
    while open_set:
        x,y=open_set.pop()
        for i in (-1,0,1):
            for j in (-1,0,1):
                if i*j and not diagonal:
                    continue
                pos=x+i,y+j
                if pos in p and pos not in seen:
                    seen.add(pos)
                    open_set.add(pos)
    return len(p)==len(seen)


def controls(p):
    halo={(x+i,y+j) for x,y in p for i in (-1,0,1) for j in (-1,0,1)}
    for pos in sorted(halo):
        for v in (-1,0,1):
            if p.get(pos,0)==v:
                continue
            q=p.copy()
            if not v:
                del q[pos]
            else:
                q[pos]=v
            if len(q)>=4 and len(set(q.values()))==2 and connected(q,True):
                yield pos,v,q


def main():
    known=set()
    tested=0
    found=[]
    counter=Counter()
    for rule,seed,t,dt,p,k in hits():
        if len(set(p.values()))!=2:
            continue
        key=rule,tuple(sorted(p.items())),dt
        if key in known:
            continue
        known.add(key)
        a=p
        for _ in range(dt):
            a=evolve(a,rule)
        expected=offsets(p,a)
        assert len(expected)==k
        for (x,y),v,q in controls(p):
            tested+=1
            b=q
            for _ in range(dt):
                b=evolve(b,rule)
                if not b:
                    break
            if len(b)<2*len(q):
                continue
            shifts=offsets(q,b)
            if len(shifts)<2:
                continue
            same=int(shifts==expected)
            wire=int(connected(p) and connected(q))
            counter[same,wire]+=1
            found.append([*rule,seed,t,dt,len(p),x,y,v,len(q),len(shifts),same,wire])
    with (ROOT/'results/mutations.csv').open('w',newline='',encoding='utf8') as f:
        w=csv.writer(f)
        w.writerow('diagonal,self,low,high,hold,seed,tick,period,n,x,y,value,variant_n,copies,same_shift,both_wired'.split(','))
        w.writerows(found)
    print(len(known),'parent states',tested,'one-site changes, matched',len(found),counter)
    for row in sorted(found,key=lambda a:(-a[-1],-a[-2],-a[-4]))[:10]:
        print(*row)


if __name__=='__main__':
    main()
