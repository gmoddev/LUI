"""Matched cross-version host/runtime controls around the immutable preflight.

A=baseline host/runtime, B=baseline host/new runtime, C=new host/runtime.
Only the preflight process is invoked; no compile/database/archive work overlaps.
Every result, including failures, is retained. No benchmark outcome closes a gate.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time


def Main():
    Parser=argparse.ArgumentParser(description=__doc__)
    for Name in ['baseline-host','baseline-runtime','candidate-host','candidate-runtime','output']:
        Parser.add_argument('--'+Name,type=Path,required=True)
    Parser.add_argument('--pairs',type=int,default=3)
    Parser.add_argument('--seconds',type=int,default=30)
    Options=Parser.parse_args();Options.output.mkdir(parents=True,exist_ok=False)
    Probe=Path(__file__).with_name('ServicePreflight.py');Rows=[]
    Variants={'A':(Options.baseline_host,Options.baseline_runtime),'B':(Options.baseline_host,Options.candidate_runtime),'C':(Options.candidate_host,Options.candidate_runtime)}
    for Pair in range(1,Options.pairs+1):
        for Name in (['A','B','C'] if Pair%2 else ['C','B','A']):
            Host,Runtime=Variants[Name];Output=Options.output/(f'{Name}-Pair{Pair}.json')
            Command=[sys.executable,str(Probe),'--host',str(Host),'--runtime',str(Runtime),'--seconds',str(Options.seconds),'--rate','100','--clients','8','--output',str(Output)]
            Started=time.perf_counter();Result=subprocess.run(Command,capture_output=True,text=True,creationflags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0)
            Rows.append({'Variant':Name,'Pair':Pair,'Exit':Result.returncode,'Seconds':time.perf_counter()-Started,'Stdout':Result.stdout,'Stderr':Result.stderr})
            (Options.output/'Commands.json').write_text(json.dumps(Rows,indent=2));print(json.dumps(Rows[-1]),flush=True)
            if Result.returncode:raise SystemExit(Result.returncode)
    (Options.output/'ProbePin.json').write_text(json.dumps({'Sha256':hashlib.sha256(Probe.read_bytes()).hexdigest(),'Variants':{'A':'Baseline host/runtime','B':'Baseline host/candidate runtime','C':'Candidate host/runtime'}}))


if __name__=='__main__':Main()
