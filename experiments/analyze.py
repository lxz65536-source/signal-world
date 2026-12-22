"""Paired analysis, using the recorded per-port bitmaps, not device counts."""
from collections import defaultdict
import csv
import json
from pathlib import Path
import numpy as np

RESULTS=Path(__file__).resolve().parent/'results'


def decode(s):
    return int(s[::-1],16)


def load(name):
    groups=defaultdict(dict)
    with (RESULTS/(name+'.csv')).open(encoding='utf8') as f:
        for row in csv.DictReader(f):
            seed=int(row['seed'])
            assert seed not in groups[row['arm']]
            masks=[decode(row[k]) for k in ('before','firstMask','end')]
            a,b,c=masks
            assert not (b & ~a or c & ~b)
            initial,live,first,loss=map(int,[row['initial'],row['live'],row['lost1'],row['lost']])
            assert a.bit_length()<=initial and (a.bit_count(),b.bit_count(),c.bit_count())==(
                live,live-first,live-loss)
            assert live+sum(map(int,row['losses'].split()))==initial
            if not live:
                raise ValueError('Extinction must be reported separately')
            metrics={k:float(row[k]) for k in ('gainBefore','loadBefore','powerBefore',
                'gainFirst','gainMinus8','gainAfter','energyPerInitial','live','lost','lost1')}
            metrics.update(test=100*loss/live, first=100*first/live, hot=100*int(row['hot'])/live,
                           survival=100*live/initial,total=100*(initial-live+loss)/initial,
                           quiet=100*(metrics['gainMinus8']-metrics['gainBefore']),
                           cost=100*loss/initial)
            groups[row['arm']][seed]=(metrics,masks,row)
    return groups


def analyze(name):
    arms=load(name)
    seeds=sorted(next(iter(arms.values())))
    count=len(seeds)
    assert all(sorted(data)==seeds for data in arms.values())
    # One common set of paired resamples per batch. Percentile intervals,
    # not independent draws per port. Keep the same seed for reproducibility.
    rng=np.random.default_rng(20261221)
    indices=rng.integers(0,count,(10000,count))
    def interval(x):
        z=x[indices].mean(axis=1)
        return [float(x.mean()),*map(float,np.quantile(z,[.025,.975]))]
    def vec(k,m):
        return np.array([arms[k][s][0][m] for s in seeds])
    result=dict(n=count,firstSeed=seeds[0],lastSeed=seeds[-1],arms={},pairs={})
    for label,group in arms.items():
        item={m:float(vec(label,m).mean()) for m in group[seeds[0]][0]}
        item['testCI']=interval(vec(label,'test'))
        item['firstCI']=interval(vec(label,'first'))
        item['quietCI']=interval(vec(label,'quiet'))
        item['aliveRange']=[int(vec(label,'live').min()),int(vec(label,'live').max())]
        for key in ('losses','lead'):
            item[key]=np.mean([np.fromstring(group[s][2][key],sep=' ') for s in seeds],axis=0).tolist()
        result['arms'][label]=item
    def compare(a,b):
        first=[]
        full=[]
        size=[]
        for s in seeds:
            am,bm=arms[a][s][1],arms[b][s][1]
            ids=am[0]&bm[0]
            n=ids.bit_count()
            if not n:
                raise ValueError(f'No shared ports for {a}, {b} in seed {s}')
            size.append(n)
            for v,j in [(first,1),(full,2)]:
                v.append(100*((bm[j]&ids).bit_count()-(am[j]&ids).bit_count())/n)
        pair={m:interval(vec(a,m)-vec(b,m)) for m in
              ('test','first','total','lost','cost','energyPerInitial','gainBefore')}
        pair.update(sameFirst=interval(np.array(first)),sameTest=interval(np.array(full)),
                    shared=float(np.mean(size)),sameRoster=all(arms[a][s][1][0]==arms[b][s][1][0]
                                                               for s in seeds),
                    wins=int(np.sum(vec(a,'test')<vec(b,'test'))))
        result['pairs'][a+'-'+b]=pair
        if b.endswith('erase') or b in ('rotate','clear','hold'):
            assert pair['sameRoster']
    if name=='main':
        assert seeds==list(range(40001,40257))
        for k in arms:
            if k not in ('periodic','omitted','irregular_frozen'):
                compare('periodic',k)
        compare('frozen','irregular_frozen')
        compare('hold','erase')
        compare('hold','rotate')
        compare('hold','clear')
        assert np.array_equal(vec('omitted','gainBefore'),vec('periodic','gainBefore'))
        assert np.all(vec('omitted','lost')==0)
        for seed in seeds:
            p,j=arms['periodic'][seed][2],arms['irregular'][seed][2]
            assert p['dates'].split()==['81','106','131','156','181','206']
            assert len(j['dates'].split())==6 and j['dates'].split()[::5]==['81','206']
            assert p['losses'].split()[0]==j['losses'].split()[0]
        result['timingFirst']=interval(vec('periodic','first')-
                                       .5*(vec('shift-8','first')+vec('shift8','first')))
        result['interaction']=interval(vec('periodic','test')-vec('irregular','test')
                                      -vec('frozen','test')+vec('irregular_frozen','test'))
        result['criteria']={
            'vs_irregular':result['pairs']['periodic-irregular']['test'][2]<0,
            'vs_reset':result['pairs']['periodic-erase']['test'][2]<0,
            'anticipation':result['arms']['periodic']['quietCI'][1]>3,
            'shifted':result['timingFirst'][2]<0,
            'recovery':result['arms']['periodic']['gainAfter']>.95}
    elif name=='stairs':
        assert seeds==list(range(18000001,18000257))
        for label in ('frozen','hold','erase'):
            compare('online',label)
        compare('hold','erase')
    elif name=='transfer':
        assert seeds==list(range(50001,50129))
        for p in ('19','31','37','55'):
            for label in ('irregular','erase'):
                compare('periodic'+p,label+p)
        for label in ('irregular','frozen','erase'):
            compare('descending_periodic','descending_'+label)
    else:
        for label in arms:
            if label.endswith('_periodic'):
                for control in ('irregular','erase'):
                    compare(label,label.removesuffix('periodic')+control)
    return result


def equal_budget():
    d=np.genfromtxt(RESULTS/'signal-budget.csv',names=True,delimiter=',')
    assert np.array_equal(d['seed'],np.arange(17000001,17000257))
    assert np.all(d['timed_first']==d['feedback_first'])
    assert max(d['max_relative_error'])<1e-12
    indices=np.random.default_rng(20261221).integers(0,len(d),(10000,len(d)))
    metrics={'n':len(d),'maxRelativeError':float(max(d['max_relative_error']))}
    for arm in ('timed','flat','feedback'):
        metrics[arm]={m:float(np.mean(100*d[arm+'_'+m]/d['live'])) for m in ('first','loss')}
        metrics[arm]['gain']=float(np.mean(d[arm+'_gain']))
    for a,b in [('timed','flat'),('feedback','timed')]:
        x=100*(d[a+'_loss']-d[b+'_loss'])/d['live']
        metrics[a+'-'+b]=[float(x.mean()),*map(float,np.quantile(x[indices].mean(1),[.025,.975]))]
    return metrics


def lifetime():
    d=np.genfromtxt(RESULTS/'lifetime.csv',names=True,delimiter=',')
    r=np.genfromtxt(RESULTS/'lifetime-rounds.csv',names=True,delimiter=',')
    seeds=np.arange(19000001,19000129)
    rng=np.random.default_rng(20261221)
    indices=rng.integers(0,len(seeds),(10000,len(seeds)))
    groups={}
    samples={}
    for i,j,name in [(0,1,'periodic'),(1,1,'irregular'),(0,0,'frozen'),(1,0,'irregular_frozen')]:
        a=d[(d['irregular']==i)&(d['learning']==j)]
        b=r[(r['irregular']==i)&(r['learning']==j)]
        assert np.array_equal(a['seed'],seeds)
        assert np.array_equal(b['seed'][b['after']==0],seeds)
        assert np.array_equal(b['round'][b['after']==0],a['extinct'])
        assert np.all(b['before']>=b['after'])
        samples[name]=a
        # Extinct worlds contribute zeros for all later rounds.
        curve=np.bincount(b['round'].astype(int),weights=b['after'],
                          minlength=int(d['extinct'].max())+1)/len(seeds)
        curve[0]=392
        groups[name]={'meanLive':curve.tolist(),
                      'maxRound':int(max(a['extinct'])),
                      'meanSignal':float(a['signal_per_initial'].mean()),
                      'medianRounds':[float(np.median(a[m])) for m in ('half','decile','extinct')]}
    for arm in ('irregular','frozen'):
        x=samples['periodic']['extinct']-samples[arm]['extinct']
        groups['periodic-'+arm]=[float(x.mean()),*map(float,np.quantile(x[indices].mean(1),[.025,.975]))]
    return groups


def main():
    if not __debug__:
        raise RuntimeError('Run with Python assertions enabled')
    result={name:analyze(name) for name in ('main','transfer','robust','stairs')}
    output={**result,'equalBudget':equal_budget(),'lifetime':lifetime()}
    (RESULTS/'analysis.json').write_text(json.dumps(output,indent=2,allow_nan=False),encoding='utf8')
    with (RESULTS/'paired.csv').open('w',encoding='utf8',newline='') as f:
        out=csv.writer(f)
        out.writerow(['batch','arm_a_minus_b','mean_shared_ports','same_roster','seed_wins',
                      'metric','difference','lo95','hi95'])
        for name,d in result.items():
            for pair,v in d['pairs'].items():
                for k,ci in v.items():
                    if isinstance(ci,list):
                        out.writerow([name,pair,v['shared'],v['sameRoster'],v['wins'],k,*ci])
    for name,batch in result.items():
        for name_pair,pair in batch['pairs'].items():
            print(name_pair,'full exposure',np.round(pair['test'],3),'same',np.round(pair['sameTest'],3),
                  '1-tick',np.round(pair['first'],3))
    print('Registered criteria',result['main']['criteria'])


if __name__=='__main__':
    main()
