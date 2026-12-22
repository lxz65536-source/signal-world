"""Supplementary controls for the wired structure and perturbation response."""
import csv
import json
from collections import Counter
from itertools import combinations

from inspect_field import first, offsets
from verify_field import BRIDGE, RESULTS, check, job, replay, translate

CYCLE=(-2,1,5,8,0)


def canon(cells):
    ax,ay=min(cells)
    return tuple(sorted((x-ax,y-ay,s) for (x,y),s in cells.items()))


def symmetries(cells):
    for flip in (-1,1):
        for reflect in (-1,1):
            q={(x*reflect,y):s*flip for (x,y),s in cells.items()}
            for _ in range(4):
                yield canon(q)
                q={(-y,x):s for (x,y),s in q.items()}


def stable(seq, normal, tick):
    first_match=next((f.tick-tick for f in seq[tick+1:]
                      if f.cells==normal[f.tick].cells),0)
    if first_match:
        assert all(f.cells==normal[f.tick].cells and f.edges==normal[f.tick].edges
                   for f in seq[tick+first_match:])
    return first_match


def recovery():
    baseline=next(replay(CYCLE,[job(205,604)]))
    check(baseline,CYCLE,first(205))
    assert all(baseline[t].cells==baseline[t+6].cells for t in range(4,599))
    assert len({canon(f.cells) for f in baseline[4:10]})==6
    cases=[]
    for i in range(4,10):
        for n in (1,2,3):
            for positions in combinations(sorted(baseline[i].cells),n):
                cases.append((i,[(x,y,0) for x,y in positions]))
    jobs=[job(205,t+36,when=t,edits=e) for t,e in cases]
    summary=[]
    snapshots=None
    stats=Counter()
    with (RESULTS/'recovery-interventions.csv').open('w',newline='',encoding='utf8') as f:
        w=csv.writer(f)
        w.writerow(['tick','removed','sites','rejoin_after','cells_after_36','same_id_at_reoccupied_site'])
        for (t,e),seq in zip(cases,replay(CYCLE,jobs),strict=True):
            join=stable(seq,baseline,t)
            stats[t,len(e),'all']+=1
            stats[t,len(e),str(join)]+=1
            restored=0
            for x,y,_ in e:
                if (x,y) in seq[t+6].ids:
                    restored+=int(seq[t+6].ids[x,y]==baseline[t].ids[x,y])
            assert not restored
            if e==[(2,1,0)] and t==4:
                assert join==2 and (2,1) in seq[6].cells
                snapshots=[f.export() for f in seq[:17]]
            w.writerow([t,len(e),' '.join(f'{x}/{y}' for x,y,_ in e),join,len(seq[-1].cells),restored])
    for t in range(4,10):
        for n in (1,2,3):
            total=stats[t,n,'all']
            summary.append(dict(t=t,count=n,total=total,immediate=stats[t,n,'1'],
                                delayed=total-stats[t,n,'0']-stats[t,n,'1'],
                                failed=stats[t,n,'0']))
    assert snapshots
    return dict(rule=CYCLE,seed=205,perturbed=snapshots,tests=summary,
                frames=[f.export() for f in baseline[:23]]),baseline


def holdouts(normal):
    h=next(replay(BRIDGE,[job(144,10)]))[6].cells
    forms=set(symmetries(h))
    cycle_forms={v for p in normal[4:10] for v in symmetries(p.cells)}
    found={}
    with (RESULTS/'additional-holdout.csv').open('w',newline='',encoding='utf8') as f:
        writer=csv.writer(f)
        writer.writerow(['study','seed','initial_count','match_tick','single_edits','immediate','delayed'])
        for name,start,rule in [('bridge',80001,BRIDGE),('cycle',90001,CYCLE)]:
            matches=[]
            immediate=delayed=tests=0
            for base in range(start,start+4096,64):
                jobs=[job(i,18) for i in range(base,base+64)]
                for i,seq in enumerate(replay(rule,jobs),base):
                    assert seq[0].cells==first(i)
                    t=total=n1=n2=0
                    if name=='bridge':
                        for j in range(1,13):
                            p=seq[j].cells
                            if len(p)==8 and canon(p) in forms and len(offsets(p,seq[j+4].cells))==2:
                                assert seq[j].edges==7 and seq[j+4].edges==14
                                t=j
                                break
                    elif len(seq[12].cells) in (9,10,11) and canon(seq[12].cells) in cycle_forms:
                        assert seq[12].cells==seq[18].cells
                        t=12
                        ref=next(replay(rule,[job(i,53)]))
                        edits=[job(i,k+36,when=k,edits=[(x,y,0)])
                               for k in range(12,18) for x,y in ref[k].cells]
                        for response in replay(rule,edits):
                            join=stable(response,ref,len(response)-37)
                            total+=1
                            n1+=int(join==1)
                            n2+=int(join>=2)
                        tests+=total
                        immediate+=n1
                        delayed+=n2
                    if t:
                        check(seq,rule,first(i))
                        matches.append(i)
                    writer.writerow([name,i,len(seq[0].cells),t,total,n1,n2])
            found[name]=dict(first_seed=start,count=4096,hits=len(matches),examples=matches[:8],
                             single_edits=tests,immediate=immediate,delayed=delayed)
    return found


def common_rule_motion():
    ref=next(replay(BRIDGE,[job(391,803)]))
    check(ref,BRIDGE,first(391))
    for t in range(3,len(ref)-8):
        assert translate(ref[t].cells,-8,0)==ref[t+8].cells
    # A time-dependent perturbation seen during exploration. Its full
    # space-time evolution can be checked against the unperturbed branch.
    cut=next(replay(BRIDGE,[job(391,43,when=3,edits=[(1,0,0)])]))
    join=stable(cut,ref,3)
    assert join==8
    return dict(rule=BRIDGE,seed=391,frames=[f.export() for f in ref[:36]],
                perturbed=[f.export() for f in cut[:36]],join=join)


if __name__=='__main__':
    if not __debug__:
        raise RuntimeError('Run with Python assertions enabled')
    result,normal=recovery()
    print(result['tests'])
    output={'recovery':result,'fast':common_rule_motion(),'holdout':holdouts(normal)}
    print(output['holdout'])
    (RESULTS/'supplement.json').write_text(json.dumps(output,separators=(',',':')),encoding='utf8')
