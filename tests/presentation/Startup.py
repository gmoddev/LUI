"""Compare no-widget process launch with an unchanged host and two runtimes."""
import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import time


def Main():
    Parser=argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--host',type=Path,required=True)
    Parser.add_argument('--baseline',type=Path,required=True)
    Parser.add_argument('--candidate',type=Path,required=True)
    Parser.add_argument('--output',type=Path,required=True)
    Options=Parser.parse_args()
    if platform.system()!='Windows':
        raise RuntimeError('This launcher packaging fixture targets Windows')
    C.windll.kernel32.SetErrorMode(0x8003)
    Root=Options.output.resolve().parent
    Root.mkdir(parents=True,exist_ok=True)
    App=Root/'App';App.mkdir(exist_ok=True)
    (App/'Main.luau').write_text('return true\n',encoding='utf-8')
    (App/'lui.json').write_text(json.dumps({'SchemaVersion':2,'Script':'Main.luau','Capabilities':[],
        'Extensions':[],'Assets':[],'ExtensionDeclarations':[],'Diagnostics':{'Mode':'Restricted'},
        'Modules':{'Root':'.','Files':['Main.luau'],'Requires':[],'Dependencies':[]}}),encoding='utf-8')
    Profiles={}
    for Name,Library in (('Baseline',Options.baseline),('Candidate',Options.candidate)):
        Bundle=Root/Name;Bundle.mkdir(exist_ok=True)
        shutil.copy2(Options.host,Bundle/Options.host.name)
        shutil.copy2(Library,Bundle/'LuiRuntime.dll')
        Profiles[Name]={'RuntimeSha256':hashlib.sha256(Library.read_bytes()).hexdigest(),'SamplesMs':[]}
    for Round in range(16):
        for Name in (('Baseline','Candidate') if Round%2==0 else ('Candidate','Baseline')):
            Started=time.perf_counter_ns()
            Result=subprocess.run([str(Root/Name/Options.host.name),'--project',str(App/'lui.json'),
                '--diagnostics','restricted'],cwd=Root,capture_output=True,timeout=10,creationflags=0x08000000)
            Elapsed=(time.perf_counter_ns()-Started)/1e6
            if Result.returncode:
                raise RuntimeError(Name+': '+Result.stderr.decode('utf-8',errors='replace'))
            if Round: Profiles[Name]['SamplesMs'].append(Elapsed)
    for Profile in Profiles.values(): Profile['MedianMs']=statistics.median(Profile['SamplesMs'])
    Increase=Profiles['Candidate']['MedianMs']-Profiles['Baseline']['MedianMs']
    Budget=max(Profiles['Baseline']['MedianMs']*0.1,2)
    Report={'Scope':'NoWidgetNativeHeadlessProcessWallTime','HostSha256':hashlib.sha256(Options.host.read_bytes()).hexdigest(),
        'Machine':platform.platform(),'Profiles':Profiles,'IncreaseMs':Increase,'BudgetMs':Budget,'WithinBudget':Increase<=Budget,
        'Limitations':['Uses one prebuilt Preview.5 host for both runtime libraries.',
            'No native presentation, process-memory or cold-disk measurement.','One alternating 15-sample pair; repeat on the same worker before attribution.']}
    Options.output.write_text(json.dumps(Report,indent=2)+'\n',encoding='utf-8')
    print('[LUI:AppearanceStartup] '+json.dumps({'MediansMs':{Name:Profile['MedianMs'] for Name,Profile in Profiles.items()},'WithinBudget':Report['WithinBudget']}))


if __name__=='__main__':
    Main()
