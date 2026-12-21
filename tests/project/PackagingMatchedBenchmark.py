"""Sequential matched warm-cache cohorts; each sample is a fresh process."""
import argparse
import hashlib
import json
from pathlib import Path
import statistics
import subprocess
import time
import zipfile

def Main():
    Parser=argparse.ArgumentParser();Parser.add_argument('--native',type=Path,required=True)
    Parser.add_argument('--cad',type=Path,required=True);Parser.add_argument('--output',type=Path,required=True)
    Options=Parser.parse_args();Output=Options.output;Output.mkdir(parents=True,exist_ok=False)
    def Run(Arguments):
        Result=subprocess.run([str(Value) for Value in Arguments],capture_output=True,text=True,timeout=90,
            creationflags=subprocess.CREATE_NO_WINDOW)
        if Result.returncode:raise RuntimeError(Result.stdout+Result.stderr)
        return Result.stdout
    Fixture=Output/'Focused';Run([Options.native/'LuiApplicationPackageTests.exe',Fixture])
    Key=Fixture/'Private.pem';Public=Fixture/'Publisher.pem'
    Report={'SchemaVersion':1,'Protocol':'15 sequential rotated fresh-process samples per mode; warmed filesystem, O2/D0 matched except explicit O1/D2 development control. Compiled mode excludes its already completed source preparation from startup but retains those costs separately; it is an in-memory snapshot, not a persistent bytecode format.',
        'MetricsProtocol':'Separate opt-in attribution cohort; default timings have instrumentation off.', 'Workloads':{}}
    for Name,Manifest in [('Focused',Fixture/'lui.json'),('CAD',Options.cad/'lui.json')]:
        Package=Output/(Name+'.lpac');Signature=Output/(Name+'.sig')
        Run([Options.native/'LuiProjectTool.exe','--compile',Manifest,Package,'test.'+Name.lower(),'1.0.0'])
        Run([Options.native/'LuiProjectTool.exe','--sign-application',Package,Key,Signature])
        with zipfile.ZipFile(Package) as Archive:Index=json.loads(Archive.read('LuiApplication.json'))
        # A standard stored ZIP for the identical declared source/metadata set.
        SourceZip=Output/(Name+'Source.zip')
        with zipfile.ZipFile(SourceZip,'w',compression=zipfile.ZIP_STORED) as Archive:
            for Item in Index['Modules']:
                Archive.write(Manifest.parent/Item['Path'],Item['Path'])
            for Item in Index['Files']:Archive.write(Manifest.parent/Item['Path'],Item['Path'])
        Runs={Mode:[] for Mode in ['source','compiled','package','development']}
        Attribution={Mode:[] for Mode in Runs}
        for Metrics,Count,Destination in [(0,15,Runs),(1,5,Attribution)]:
            for Iteration in range(Count):
                Modes=list(Runs);Modes=Modes[Iteration%4:]+Modes[:Iteration%4]
                for Mode in Modes:
                    Arguments=[Options.native/'LuiApplicationBenchmark.exe',Mode,Package if Mode=='package' else Manifest,str(Metrics)]
                    if Mode=='package':Arguments.extend([Signature,Public])
                    Started=time.perf_counter();Text=Run(Arguments)
                    # The CAD assertions print through the ordinary diagnostic policy.
                    Value=json.loads(Text.strip().splitlines()[-1]);Value['ProcessMilliseconds']=(time.perf_counter()-Started)*1000
                    Destination[Mode].append(Value)
                    (Output/'Partial.json').write_text(json.dumps({'Workload':Name,'Runs':Runs,'Attribution':Attribution},indent=2))
        for Mode in ['source','compiled','package']:
            assert len({Run['Storage']['CompiledDigest'] for Run in Runs[Mode]})==1
        assert Runs['source'][0]['Storage']['CompiledDigest']==Runs['package'][0]['Storage']['CompiledDigest']
        Summary={Mode:{'StartupMedianMs':statistics.median(Value['StartupMilliseconds'] for Value in Values),
            'ProcessMedianMs':statistics.median(Value['ProcessMilliseconds'] for Value in Values),
            'PrepareMedianMs':statistics.median(Value['PreparationMilliseconds'] for Value in Values),
            'VmRunMedianMs':statistics.median(Value['VmRunMilliseconds'] for Value in Values),
            'ExecutedResidentMedian':statistics.median(Value['Executed']['Resident'] for Value in Values),
            'PeakResidentMedian':statistics.median(Value['Executed']['PeakResident'] for Value in Values),
            'ExecutedPrivateMedian':statistics.median(Value['Executed'].get('Private',0) for Value in Values),
            'Storage':Values[0]['Storage']} for Mode,Values in Runs.items()}
        Report['Workloads'][Name]={'PackageBytes':Package.stat().st_size,'SourceStoredZipBytes':SourceZip.stat().st_size,
            'PackageSha256':hashlib.sha256(Package.read_bytes()).hexdigest(),'Summary':Summary,'Runs':Runs,'Attribution':Attribution}
        (Output/'Evidence.json').write_text(json.dumps(Report,indent=2))
        print(json.dumps({'Workload':Name,'Summary':Summary}),flush=True)
if __name__=='__main__':Main()
