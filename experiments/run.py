"""Rebuild and repeat the recorded batches locally. No network or external service."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys

HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
BUILD=HERE/'build'
OUT=HERE/'results'
DEFAULT_COMPILER=r'C:\Xilinx\Vivado\2023.2\tps\mingw\9.3.0\win64.o\nt\bin\g++.exe'


def command(*args,stdout=None):
    print('>',*(str(a) for a in args),flush=True)
    subprocess.run(list(map(str,args)),cwd=ROOT,check=True,stdout=stdout)


def binary(name):
    return BUILD/(name+('.exe' if os.name=='nt' else ''))


def build():
    compiler=os.environ.get('CXX', DEFAULT_COMPILER if os.name=='nt' else 'g++')
    os.environ['PATH']=str(Path(compiler).parent)+os.pathsep+os.environ['PATH']
    flags=['-std=c++17','-O3','-march=native','-pthread','-Wall','-Wextra','-Icore']
    if os.name=='nt':
        flags.append('-static')
    objs={}
    for name in ('engine','phase','predictive'):
        objs[name]=BUILD/(name+'.o')
        command(compiler,*flags,'-c','core/'+name+'.cpp','-o',objs[name])
    for target,extra in [('search',[]),('hazard',['predictive','engine']),('budget',['predictive','engine']),
                         ('lifetime',['predictive','engine']),
                         ('joint',['predictive','phase','engine']),
                         ('phase_run',['phase','engine'])]:
        command(compiler,*flags,HERE/(target+'.cpp'),*[objs[k] for k in extra],
                '-o',binary(target))
    if os.name=='nt':
        command('node','core/build.mjs')


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage',nargs='?',default='all',
                        choices=['build','search','hazard','field','joint','analyze','replay','all'])
    parser.add_argument('--threads',default=6,type=int,choices=range(1,17))
    args=parser.parse_args()
    def do(stage):
        return args.stage in ('all',stage)
    BUILD.mkdir(exist_ok=True)
    OUT.mkdir(exist_ok=True)
    if do('build'):
        build()
    if do('search'):
        for name,options in [('field-search',[]),('field-returns',['returns']),
                             ('field-all-hits',['all-hits']),('field-all-returns',['all-returns'])]:
            with (OUT/(name+'.csv')).open('wb') as f:
                command(binary('search'),1,512,args.threads,*options,stdout=f)
        with (OUT/'band-search.csv').open('wb') as f:
            command(binary('search'),200001,16777216,args.threads,'bands',stdout=f)
        command(sys.executable,HERE/'inspect_field.py')
        command(sys.executable,HERE/'find_recovery.py')
        command(sys.executable,HERE/'variants.py')
        command(sys.executable,HERE/'mutations.py')
    if do('hazard'):
        for stage,seed,count in [('pilot',12001,24),('main',40001,256),
                                 ('transfer',50001,128),('robust',100001,96),('stairs',18000001,256)]:
            command(binary('hazard'),stage,seed,count,args.threads,OUT/stage)
        with (OUT/'signal-budget.csv').open('wb') as f:
            command(binary('budget'),stdout=f)
        command(binary('lifetime'),args.threads,OUT/'lifetime')
    if do('analyze'):
        command(sys.executable,HERE/'analyze.py')
    if do('joint'):
        command(binary('joint'),'pilot',20000001,128,args.threads,OUT/'joint-pilot.csv')
        command(binary('joint'),'main',21000001,2048,args.threads,OUT/'joint.csv')
        command(sys.executable,HERE/'analyze_joint.py')
    if do('field'):
        command(sys.executable,HERE/'verify_field.py')
        command(sys.executable,HERE/'recovery.py')
        command(sys.executable,HERE/'geometry.py')
    if do('replay'):
        command('node',HERE/'replay-data.mjs')
        command('node',HERE/'standalone.mjs')
        command(sys.executable,HERE/'figures.py')
    if args.stage=='all':
        paths=[p for p in OUT.iterdir() if p.suffix in ('.js','.json','.csv')]
        manifest=''.join(hashlib.sha256(p.read_bytes()).hexdigest()+'  '+p.name+'\n'
                         for p in sorted(paths))
        (OUT/'sha256.txt').write_text(manifest,encoding='ascii',newline='\n')


if __name__=='__main__':
    main()
