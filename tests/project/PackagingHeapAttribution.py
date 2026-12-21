"""Separate observer cohort; never replace observer-off startup measurements."""
import ctypes
import hashlib
import json
from pathlib import Path
import subprocess
Root=Path('C:/Sandbox/Codex');A=Root/'Artifacts/LUIApplicationPackaging-20261209/Continuation';B=Root/'Builds/LUIApplicationPackaging-20261209/Windows/Release'
Output=A/'HeapC1';Output.mkdir(exist_ok=False);ctypes.windll.kernel32.SetErrorMode(0x8003)
Report={'Scope':'Five fresh processes/mode, opt-in module and Windows HeapWalk observations; live busy blocks differ from process committed pages. Observer/report allocations are included; no allocation stack attribution.',
    'BenchmarkSha256':hashlib.sha256((B/'LuiApplicationBenchmark.exe').read_bytes()).hexdigest(),'Workloads':{}}
for Name,Manifest in [('Focused',A/'MatchedC3/Focused/lui.json'),('CAD',Root/'Workspaces/LUIApplicationPackaging-20261209/build/packaging/CADInputQualified/lui.json')]:
    Runs={Mode:[] for Mode in ['source','package']}
    for Iteration in range(5):
        for Mode in Runs:
            Arguments=[B/'LuiApplicationBenchmark.exe',Mode,A/('MatchedC3/'+Name+'.lpac') if Mode=='package' else Manifest,'1']
            if Mode=='package':Arguments.extend([A/('MatchedC3/'+Name+'.sig'),A/'MatchedC3/Focused/Publisher.pem'])
            Result=subprocess.run([str(Value) for Value in Arguments],capture_output=True,text=True,timeout=30,creationflags=subprocess.CREATE_NO_WINDOW)
            assert Result.returncode==0,(Result.stdout,Result.stderr)
            Runs[Mode].append(json.loads(Result.stdout.strip().splitlines()[-1]))
    Report['Workloads'][Name]=Runs
    (Output/'Evidence.json').write_text(json.dumps(Report,indent=2))
print('[LUI:HeapAttribution] Complete')
