"""Validate sparse search hits with real C++ World devices and independent math."""
import csv
import json
import subprocess
from collections import Counter
from dataclasses import dataclass
from itertools import product
import sys

from inspect_field import ROOT, evolve, first, offsets

RESULTS = ROOT / 'results'
PROGRAM = ROOT / 'build' / ('phase_run.exe' if sys.platform == 'win32' else 'phase_run')
RING = (-1, 0, 3, 3, 1)
WALK = (-2, -4, 5, 8, 0)
BRIDGE = (-1, 4, 3, 4, 1)


@dataclass
class Frame:
    tick: int
    births: int
    gone: int
    edges: int
    cells: dict
    ids: dict
    born: dict

    def export(self):
        return dict(t=self.tick, birth=self.births, gone=self.gone, links=self.edges,
                    cells=[[x, y, s, self.ids[x,y], self.born[x,y]]
                           for (x,y),s in sorted(self.cells.items())])


def job(seed, steps, initial=None, when=-1, edits=()):
    initial_values = [] if initial is None else [(x,y,s) for (x,y),s in initial.items()]
    head = (seed, steps, -1 if initial is None else len(initial), when, len(edits))
    return ' '.join(map(str, head)) + ' ' + ' '.join(
        str(v) for row in [*initial_values,*edits] for v in row) + '\n'


def replay(rule, jobs):
    output = subprocess.run([str(PROGRAM), *map(str,rule)], input=''.join(jobs).encode(),
                            capture_output=True, check=True).stdout.splitlines()
    rows = iter(output)
    for line in jobs:
        frames = []
        for t in range(1+int(line.split()[1])):
            it = iter(map(int,next(rows).split()))
            tick,births,gone,edges,n = (next(it) for _ in range(5))
            cells,ids,born = {},{},{}
            for x,y,s,i,b in zip(it,it,it,it,it,strict=True):
                cells[x,y],ids[x,y],born[x,y] = s,i,b
            assert tick == t and n == len(cells) == len(set(ids.values()))
            frames.append(Frame(t,births,gone,edges,cells,ids,born))
        yield frames
    assert next(rows,None) is None


def check(frames,rule,initial):
    expected = initial
    known = {}
    for f in frames:
        assert f.cells == expected, (f.tick,'field mismatch')
        assert f.edges == sum(((x+1,y) in expected)+((x,y+1) in expected)
                              for x,y in expected)
        for pos, i in f.ids.items():
            if i in known:
                assert known[i] == (pos,f.born[pos])
            else:
                assert f.born[pos]==f.tick
                known[i] = (pos,f.tick)
        expected = evolve(expected, rule)


def translate(p,dx,dy,sign=1):
    return {(x+dx,y+dy):v*sign for (x,y),v in p.items()}


def verify_replication(name,rule,start,period,multiplicity,links):
    endpoint=start+period
    frames = next(replay(rule, [job(144,start+32*period)]))
    check(frames,rule,first(144))
    p=frames[start].cells
    assert len(p)==8 and set(p.values())=={-1,1} and frames[start].edges==links
    counts=[]
    with (RESULTS/(name+'-generations.csv')).open('w',newline='',encoding='utf8') as f:
        out=csv.writer(f)
        out.writerow(['generation','tick','copies','devices','edges','ids_from_previous','births','gone'])
        prior=set()
        for frame in frames[start::period]:
            shifts=offsets(p,frame.cells)
            assert shifts and len(shifts)*links==frame.edges
            ids=set(frame.ids.values())
            overlap=len(prior & ids)
            out.writerow([len(counts),frame.tick,len(shifts),len(ids),frame.edges,
                          overlap,frame.births,frame.gone])
            counts.append(len(shifts))
            prior=ids
    assert counts[:4]==[1,multiplicity,multiplicity,multiplicity**2]
    original_shifts=offsets(p,frames[endpoint].cells)
    assert set(frames[start].ids.values()).isdisjoint(frames[endpoint].ids.values())
    assert all(b>start for b in frames[endpoint].born.values())

    # Isolate each actual daughter by removing its siblings, without resetting
    # the clock or any of the retained devices. Check IDs as well as signs.
    daughter_jobs=[]
    for dx,dy in original_shifts:
        keep=translate(p,dx,dy)
        edit=[(x,y,0) for x,y in frames[endpoint].cells if (x,y) not in keep]
        daughter_jobs.append(job(144,endpoint+period,when=endpoint,edits=edit))
    isolated=[]
    for shift,branch in zip(original_shifts,replay(rule,daughter_jobs),strict=True):
        child=branch[endpoint]
        assert child.cells==translate(p,*shift)
        assert all(v==frames[endpoint].ids[k] for k,v in child.ids.items())
        for f in branch[endpoint:]:
            assert f.cells==translate(frames[f.tick-period].cells,*shift)
        clones=offsets(child.cells,branch[-1].cells)
        assert len(clones)==multiplicity
        assert set(child.ids.values()).isdisjoint(branch[-1].ids.values())
        isolated.append(dict(shift=shift,ids=sorted(child.ids.values()),copies=clones))
    # All phase assignments at fixed material sites. No re-scattering.
    edits=[('remove_all',[(x,y,0) for x,y in p])]
    edits.extend((f'delete_{x}_{y}',[(x,y,0)]) for x,y in p)
    for assignment in product((-1,1),repeat=len(p)):
        flips=[(x,y,1) for (x,y),v in zip(sorted(p),assignment) if p[x,y]!=v]
        edits.append((''.join('+' if v>0 else '-' for v in assignment),flips))
    tests=[job(144,endpoint,when=start,edits=e) for _,e in edits]
    passed=[]
    with (RESULTS/(name+'-interventions.csv')).open('w',newline='',encoding='utf8') as f:
        out=csv.writer(f)
        out.writerow(['perturbation','changes','before_count','after_count','copies_of_modified','copies_of_original'])
        for (label,e),turn in zip(edits,replay(rule,tests),strict=True):
            src=turn[start].cells
            q=turn[endpoint].cells
            expected=src
            for _ in range(period):
                expected=evolve(expected,rule)
            assert q==expected
            own,old=offsets(src,q),offsets(p,q)
            out.writerow([label,len(e),len(src),len(q),len(own),len(old)])
            if label=='remove_all':
                assert not q
            elif label.startswith('delete_'):
                assert not old
            elif len(own)==multiplicity:
                passed.append(label)
                assert set(own)==set(original_shifts)
    assert len(passed)==2
    return dict(rule=rule,seed=144,start=start,period=period,signs=passed,generations=counts,
                isolated=isolated,frames=[f.export() for f in frames[:47]]),p


def verify_motion():
    frames=next(replay(WALK,[job(56,2002)]))
    check(frames,WALK,first(56))
    for i in range(2,len(frames)-10):
        assert frames[i+10].cells==translate(frames[i].cells,0,1,-1)
    for i in range(2,len(frames)-20):
        assert frames[i+20].cells==translate(frames[i].cells,0,2)
    common=set(frames[2].ids.values()) & set(frames[22].ids.values())
    assert not common
    # Reflections and 90 degree turns of the random input, not of a stored
    # moving pattern. Both the position and handedness must follow the input.
    def transform(cells,j):
        def map_xy(x,y):
            if j>=4:
                x=-x
            for _ in range(j%4):
                x,y=-y,x
            return x,y
        return {map_xy(*k):s for k,s in cells.items()}
    trials=[job(56,42,initial=transform(first(56),j)) for j in range(8)]
    for j,seq in enumerate(replay(WALK,trials)):
        assert all(f.cells==transform(frames[f.tick].cells,j) for f in seq)
    moves=[]
    for t in range(2,22):
        for x,y in sorted(frames[t].cells):
            for flip in (0,1):
                moves.append((t,x,y,flip))
    tasks=[job(56,t+40,when=t,edits=[(x,y,v)]) for t,x,y,v in moves]
    outcomes=Counter()
    with (RESULTS/'motion-interventions.csv').open('w',newline='',encoding='utf8') as f:
        out=csv.writer(f)
        out.writerow(['tick','x','y','flip','rejoin','after40','outcome'])
        for (t,x,y,v),seq in zip(moves,replay(WALK,tasks),strict=True):
            join=next((q.tick-t for q in seq[t:] if q.cells==frames[q.tick].cells),0)
            result='rejoin' if join else 'other' if seq[-1].cells else 'empty'
            outcomes[result]+=1
            out.writerow([t,x,y,v,join,len(seq[-1].cells),result])
    return dict(rule=WALK,seed=56,transforms=len(trials),interventions=outcomes,
                final=frames[-1].export(),frames=[f.export() for f in frames[:83]])


def confirmation(name,rule,start,p=None,count=4096):
    hit_seeds=[]
    outcomes=Counter()
    limit=18 if p else 32
    with (RESULTS/(name+'-holdout.csv')).open('w',newline='',encoding='utf8') as f:
        out=csv.writer(f)
        out.writerow(['seed','initial','final','match','lead_tick','dx','dy','sign'])
        for base in range(start,start+count,64):
            jobs=[job(i,limit) for i in range(base,min(start+count,base+64))]
            for i,seq in enumerate(replay(rule,jobs),base):
                assert seq[0].cells==first(i)
                matched=t=dx=dy=sign=0
                if p:
                    for tick in range(1,13):
                        src=seq[tick].cells
                        if len(src)!=8:
                            continue
                        sign=1 if offsets(p,src) else -1 if offsets(translate(p,0,0,-1),src) else 0
                        if sign and len(offsets(src,seq[tick+6].cells))==4:
                            t=tick
                            break
                    matched=int(bool(t))
                else:
                    src=seq[12].cells
                    if len(src)>=5 and len(src)==len(seq[32].cells) and len(set(src.values()))==2:
                        shifts=offsets(src,seq[32].cells)
                        if shifts and sorted(map(abs,shifts[0]))==[0,2]:
                            dx,dy=shifts[0]
                            sign=-1 if translate(src,dx//2,dy//2,-1)==seq[22].cells else 0
                            t=12
                            matched=1
                if matched:
                    check(seq,rule,first(i))
                    hit_seeds.append(i)
                    outcomes[str(sign) if p else f'{dx},{dy},{sign}']+=1
                out.writerow([i,len(seq[0].cells),len(seq[-1].cells),matched,t,dx,dy,sign])
    return dict(first_seed=start,count=count,hits=len(hit_seeds),by_type=outcomes,
                examples=hit_seeds[:8])


def main():
    if not __debug__:
        raise RuntimeError('Run with Python assertions enabled')
    ring,p=verify_replication('ring',RING,4,6,4,4)
    bridge,_=verify_replication('bridge',BRIDGE,6,4,2,7)
    walk=verify_motion()
    print('Full-field matched copies',ring['generations'],flush=True)
    print('Motion interventions',dict(walk['interventions']),flush=True)
    ring['holdout']=confirmation('ring',RING,60001,p)
    print(ring['holdout'],flush=True)
    walk['holdout']=confirmation('motion',WALK,70001)
    print(walk['holdout'],flush=True)
    (RESULTS/'field.json').write_text(json.dumps({'ring':ring,'bridge':bridge,'walk':walk},
                                                separators=(',',':')),encoding='utf8')


if __name__=='__main__':
    main()
