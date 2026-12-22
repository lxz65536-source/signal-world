"""Geometric information capacity of the unchanged wired-example rule.

All code defining bits or expected descendants is outside the model.
See protocol.md for the finite-radius argument and scope of the claim.
"""
import csv
from itertools import product
import json
from functools import lru_cache

from inspect_field import first, offsets, evolve, draw
from mutations import connected
from verify_field import BRIDGE, RESULTS, check, job, replay, translate


def discover_strips():
    """Enumerate connected 12-column shapes up to three rows tall.

    Every pair of consecutive columns must share a contact, a necessary
    but not sufficient condition. A full connectivity test follows.
    """
    empty=(0,0,0)
    alphabet=list(product((0,1,-1),repeat=3))[1:]

    def cells(cols):
        return {(x,y):s for x,col in enumerate(cols) for y,s in enumerate(col) if s}

    @lru_cache(None)
    def agrees(window):
        after=evolve(evolve(cells(window),BRIDGE),BRIDGE)
        expected={(2,y+dy):s for dy in (-2,2) for y,s in enumerate(window[2]) if s}
        return {k:s for k,s in after.items() if k[0]==2}==expected

    @lru_cache(None)
    def suffixes(prefix,left):
        if not left:
            for _ in range(4):
                if not agrees((*prefix,empty)):
                    return ()
                prefix=(*prefix[1:],empty)
            return ((),)
        out=[]
        for col in alphabet:
            prev=prefix[-1]
            if prev!=empty and not any(a and b for a,b in zip(prev,col)):
                continue
            if agrees((*prefix,col)):
                out.extend((col,*tail) for tail in suffixes((*prefix[1:],col),left-1))
        return tuple(out)

    all_shapes=suffixes((empty,)*4,12)
    valid=0
    with (RESULTS/'geometry-discovery.csv').open('w',newline='',encoding='utf8') as f:
        out=csv.writer(f)
        out.writerow(['shape','devices','connected','two_tick_copies','four_tick_copies'])
        for shape in all_shapes:
            p=cells(shape)
            q=evolve(evolve(p,BRIDGE),BRIDGE)
            assert offsets(p,q)==[(0,-2),(0,2)]
            z=evolve(evolve(q,BRIDGE),BRIDGE)
            valid+=int(connected(p))
            out.writerow([draw(p).replace('\n','/'),len(p),int(connected(p)),2,len(offsets(p,z))])
    print('Twelve-column enumeration',len(all_shapes),'including',valid,'wired shapes')


def strip(word, width=4, layers=(0,)):
    # One bit is a vertical offset. The two occupied rows in each column
    # have equal phase; between adjacent runs the phase convention changes.
    return {(x,y+shift):(-1)**(x+v)
            for shift in layers for i,v in enumerate(word) if v in (0,1)
            for x in range(width*i,width*(i+1)) for y in (v,v+1)}


def certificate(width,writer):
    cases=[]
    for word in product((-1,0,1),repeat=3):
        for flags in product((0,1),repeat=3):
            layers=[4*i for i,on in enumerate(flags) if on]
            target=[4*i-2 for i in (1,2) if flags[i-1]!=flags[i]]
            cases.append((word,flags,strip(word,width,layers),strip(word,width,target)))
    errors=0
    checked=0
    for (word,flags,p,desired),seq in zip(cases,replay(BRIDGE,[job(0,2,c[2]) for c in cases]),strict=True):
        check(seq,BRIDGE,p)
        observed=seq[2].cells
        cells=list(product(range(width,2*width),range(4,8)))
        def signature(z):
            return ''.join({0:'.',1:'+',-1:'-'}[z.get(i,0)] for i in cells)
        wrong=sum(desired.get(i)!=observed.get(i) for i in cells)
        writer.writerow([width,*word,*flags,signature(desired),signature(observed),wrong])
        checked+=len(cells)
        errors+=wrong
    return dict(width=width,cases=len(cases),cells=checked,errors=errors)


def payloads():
    # Geometric 8-bit words are test inputs, not random scattering.
    words=[tuple(map(int,format(i,'08b'))) for i in range(256)]
    states={}
    example=None
    with (RESULTS/'words.csv').open('w',newline='',encoding='utf8') as f:
        out=csv.writer(f)
        out.writerow(['word','devices','wires','descendants_t2','descendants_t6',
                      'descendants_t30','descendants_t32','born_total','gone_total'])
        for start in range(0,256,8):
            tasks=[job(0,32,strip(w)) for w in words[start:start+8]]
            for i,frames in enumerate(replay(BRIDGE,tasks),start):
                word=words[i]
                p=strip(word)
                assert connected(p) and len(p)==64 and frames[0].cells==p
                current={0}
                counts=[]
                for frame in frames[::2]:
                    expected=strip(word,layers=current)
                    assert frame.cells==expected
                    assert frame.edges==len(current)*frames[0].edges
                    assert frame.tick==0 or not set(frame.ids.values()).intersection(frames[frame.tick-2].ids.values())
                    counts.append(len(current))
                    current={v-2 for v in current}^{v+2 for v in current}
                out.writerow([format(i,'08b'),len(p),frames[0].edges,
                              counts[1],counts[3],counts[15],counts[16],frames[-1].births,frames[-1].gone])
                states[i]=[frames[t].cells for t in (2,6,30)]
                if i==0b01101001:
                    check(frames,BRIDGE,p)
                    example=dict(rule=BRIDGE,word='01101001',frames=[q.export() for q in frames[:15]])
    # For paired interventions, the altered column block must be the *only*
    # difference in every child. Test both directions at three generations.
    checked=0
    for i,word in enumerate(words):
        for j in range(8):
            m=i^(1<<(7-j))
            p,q=strip(word),strip(words[m])
            expected={xy for xy in p.keys()|q.keys() if p.get(xy)!=q.get(xy)}
            assert len(expected)==12 and {x//4 for x,y in expected}=={j}
            for a,b,n in zip(states[i],states[m],(2,4,16),strict=True):
                changed={k for k in a.keys()|b.keys() if a.get(k)!=b.get(k)}
                assert len(changed)==n*len(expected) and {x//4 for x,y in changed}=={j}
                checked+=1
    return example,checked


def confirm_bands():
    # Search output stores initial positions relative to the first cell.
    # Use the original seed, not the recorded shape, for the square case.
    cases=[]
    totals=[0,0]
    with (RESULTS/'band-search.csv').open(encoding='utf8') as f:
        for kind,rect,seed,t,bits,raw in csv.reader(f):
            if kind=='batch':
                totals[int(rect)]+=int(t)
                continue
            p={(x,y):s for x,y,s in (map(int,a.split(':')) for a in raw.split())}
            cases.append((int(rect),int(seed),int(t),bits,p))
    assert totals==[16777216,16777216]
    accepted=[]
    with (RESULTS/'band-confirmation.csv').open('w',newline='',encoding='utf8') as f:
        out=csv.writer(f)
        out.writerow(['rectangle','seed','tick','offsets','copies_after_two','copies_after_four'])
        for rect,seed,t,bits,p in cases:
            seq=next(replay(BRIDGE,[job(seed,t+4,initial=p if rect else None)]))
            check(seq,BRIDGE,p if rect else first(seed))
            assert offsets(p,seq[0].cells)
            origin=seq[t].cells
            first_pair=offsets(origin,seq[t+2].cells)
            second=offsets(origin,seq[t+4].cells)
            out.writerow([rect,seed,t,bits,len(first_pair),len(second)])
            if len(first_pair)==2 and len(second)==2:
                accepted.append((rect,seed,t,bits))
    assert accepted==[(0,12385805,4,'000111')]
    _,seed,start,_=accepted[0]
    frames=next(replay(BRIDGE,[job(seed,start+2*32)]))
    check(frames,BRIDGE,first(seed))
    p=frames[start].cells
    assert connected(p) and frames[start].edges==15
    assert p=={(y,x):s for (x,y),s in strip((0,1),3).items()}
    counts=[]
    for frame in frames[start::2]:
        copies=offsets(p,frame.cells)
        assert len(copies)==2**len(counts).bit_count() and len(copies)*15==frame.edges
        assert set(frame.ids.values()).isdisjoint(frames[frame.tick-2].ids.values())
        counts.append(len(copies))
    daughters=[]
    for dx,dy in offsets(p,frames[6].cells):
        cohort=translate(p,dx,dy)
        erase=[(*k,0) for k in frames[6].cells if k not in cohort]
        seq=next(replay(BRIDGE,[job(seed,8,when=6,edits=erase)]))
        assert seq[6].cells==cohort and all(v==frames[6].ids[k] for k,v in seq[6].ids.items())
        assert seq[8].cells==translate(frames[6].cells,dx,dy)
        daughters.append(dict(shift=(dx,dy),ids=sorted(seq[6].ids.values())))
    # Physically different initial positions for the four two-block controls.
    # These controls did not arise in the random trial.
    for word in product((0,1),repeat=2):
        shape=strip(word,3)
        seq=next(replay(BRIDGE,[job(0,64,shape)]))
        for i,frame in enumerate(seq[::2]):
            assert len(offsets(shape,frame.cells))==2**i.bit_count()
    return dict(rule=BRIDGE,seed=seed,start=4,period=2,isolated=daughters,
                cases=len(cases),scanned=totals,generations=counts,
                frames=[q.export() for q in frames[:35]])


def main():
    if not __debug__:
        raise RuntimeError('Run with Python assertions enabled')
    discover_strips()
    with (RESULTS/'local-certificate.csv').open('w',newline='',encoding='utf8') as f:
        out=csv.writer(f)
        out.writerow(['width','left','center','right','above','row','below','expected','observed','wrong_cells'])
        tests=[certificate(w,out) for w in (2,3,4,5)]
    assert tests[0]['errors'] and tests[1]['errors'] and not tests[2]['errors'] and not tests[3]['errors']
    print('Local cases',tests,flush=True)
    example,comparisons=payloads()
    print('8-bit complete words',256,'directed single-bit contrasts',comparisons)
    data=dict(example=example,certificate=tests,comparisons=comparisons,natural=confirm_bands())
    (RESULTS/'geometry.json').write_text(json.dumps(data,separators=(',',':')),encoding='utf8')


if __name__=='__main__':
    main()
