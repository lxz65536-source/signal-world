"""Explore bounded returns after removing one constituent.

This scores geometry/phase recovery in an observer. No target state or
perturbation is present in the field rule. Replication and travel are not
counted as convergence. Discovery rows are not a confirmation sample.
"""
import csv
from inspect_field import ROOT, draw, evolve


def observe(rule, source, cycle):
    normal = [source]
    for _ in range(cycle):
        normal.append(evolve(normal[-1],rule))
    assert normal[0]==normal.pop()
    times = []
    for position in sorted(source):
        p = source.copy()
        del p[position]
        for t in range(1,2*cycle+1):
            p = evolve(p,rule)
            if p==normal[t%cycle]:
                times.append(t)
                break
            if not p or len(p)>160:
                times.append(0)
                break
        else:
            times.append(0)
    return times


def main():
    seen = set()
    records = []
    with (ROOT/'results/field-returns.csv').open(encoding='utf8') as f:
        for row in csv.reader(f):
            if row[0]!='return':
                continue
            d,w,lo,hi,h,seed,t,u,n,dx,dy=map(int,row[1:12])
            if n<6 or dx or dy:
                continue
            p={(i,j):s for i,j,s in (map(int,a.split(':')) for a in row[-1].split())}
            rule=(d,w,lo,hi,h)
            key=(rule,draw(p))
            if len(set(p.values()))<2 or key in seen:
                continue
            seen.add(key)
            times=observe(rule,p,u-t)
            delayed=sum(x>=2 for x in times)
            records.append([delayed/n,delayed,n,*rule,seed,t,u-t,' '.join(map(str,times))])
    records.sort(reverse=True)
    with (ROOT/'results/recovery-scan.csv').open('w',newline='',encoding='utf8') as f:
        out=csv.writer(f)
        out.writerow('fraction,delayed,size,diag,self,lo,hi,hold,seed,tick,period,times'.split(','))
        out.writerows(records)
    print(len(records),'patterns. First 8 by delayed return fraction')
    for v in records[:8]:
        print(*v)


if __name__=='__main__':
    main()
