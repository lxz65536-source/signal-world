"""All-seed paired estimates for carrier propagation over a degrading array."""
import csv
import json
import subprocess
import sys
from collections import defaultdict
import numpy as np
from inspect_field import ROOT

RESULTS=ROOT/'results'


def paired(x):
    rng=np.random.default_rng(20261221)
    means=[]
    for _ in range(20):
        idx=rng.integers(0,len(x),(500,len(x)))
        means.append(x[idx].mean(1))
    return [float(x.mean()),*map(float,np.quantile(np.concatenate(means),[.025,.975]))]


def analyze():
    groups=defaultdict(lambda:defaultdict(list))
    with (RESULTS/'joint.csv').open(encoding='utf8') as f:
        for row in csv.DictReader(f):
            key=(int(row['probe']),float(row['pulse']))
            groups[key][row['arm']].append(row)
    report=[]
    controls=[]
    assert len(groups)==5
    for (probe,pulse),arms in groups.items():
        def vec(arm,name):
            return np.array([float(row[name]) for row in arms[arm]])
        result=dict(probe=probe,pulse=pulse,n=len(arms['online']))
        for arm in ('online','erase','no_shock','no_tone'):
            assert np.array_equal(vec(arm,'seed'),np.arange(21000001,21002049))
            assert np.array_equal(vec(arm,'live'),vec('online','live'))
            if arm!='no_tone':
                assert np.array_equal(vec(arm,'formed'),vec('online','formed'))
                assert np.all(vec(arm,'exact')<=vec('no_shock','exact'))
            assert np.all(vec(arm,'exact')<=vec(arm,'formed')*vec(arm,'matched'))
            result[arm]={k:int(vec(arm,k).sum()) for k in ('formed','matched','exact')}
            result[arm]['lossRate']=float((100*vec(arm,'lost')/vec(arm,'live')).mean())
            result[arm]['gain']=float(vec(arm,'gainBefore').mean())
        assert not np.any(vec('no_shock','lost'))
        assert not np.any(vec('no_tone','matched'))
        diff=vec('online','exact')-vec('erase','exact')
        if probe in (144,12385805):
            controls.extend(f'{int(i)} {probe}\n' for i in vec('online','seed')[diff==1])
        result.update(pairedExact=paired(100*diff),online_only=int(np.sum(diff==1)),
                      erase_only=int(np.sum(diff==-1)),
                      affectedByTone=int(np.sum(vec('online','lost')!=vec('no_tone','lost'))))
        for field,condition in [
            ('witness',diff==1),('reversed',diff==-1),('any_online',vec('online','exact')==1)]:
            eligible=vec('online','seed')[condition]
            result[field]=int(eligible.min()) if len(eligible) else None
        print(probe,pulse,'online, erase, no shock',*[result[k]['exact'] for k in ('online','erase','no_shock')],
              'paired pp',np.round(result['pairedExact'],3),'seed',result['witness'])
        report.append(result)
    program=ROOT/'build'/('joint.exe' if sys.platform=='win32' else 'joint')
    subprocess.run([program,'local','0','1','1',RESULTS/'joint-local.csv'],
                   input=''.join(controls).encode(),check=True)
    with (RESULTS/'joint-local.csv').open(encoding='utf8') as f:
        rows=list(csv.DictReader(f))
        assert len(rows)==len(controls)
        for v in report:
            group=[r for r in rows if int(r['probe'])==v['probe']]
            if not group:
                continue
            v['eraseOne']=sum(int(r['erase_one_exact']) for r in group)
            v['keepOne']=sum(int(r['keep_one_exact']) for r in group)
            print(v['probe'],'erase one',v['eraseOne'],'keep one',v['keepOne'],'of',len(group))
    for mode,value in [('witness',report[0]['witness']),('combined',report[-1]['any_online'])]:
        subprocess.run([program,mode,str(value),'1','1',RESULTS/f'joint-{mode}.csv'],check=True)
    (RESULTS/'joint-summary.json').write_text(json.dumps(report,indent=2),encoding='utf8')


if __name__=='__main__':
    if not __debug__:
        raise RuntimeError('Run with Python assertions enabled')
    analyze()
