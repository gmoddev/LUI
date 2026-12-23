"""Sustained two-socket TLS delivery using the unmodified release runtime."""
import argparse
import json
from pathlib import Path
from statistics import median

from Compare import Here, Root, Sha
from Counters import Process
from Fair import Prepare, Trial
from Workloads import Profile


def Measure(Args, Client, Plan, Prepared):
    # Keep the peer's existing 20 ms samples through warmup. No additional
    # system calls or listener instrumentation are needed for this trace.
    Samples = []

    class Recorder(Process):
        def Read(self):
            Sample = super().Read()
            Samples.append(Sample)
            return Sample

    Row = Trial(Args,Client,Plan,Prepared,True,False,200,Counter=Recorder)
    # Two idle samples, both streams including endpoints, then a drain sample.
    Cut = len(Samples) - Row['MemorySamples'] - 1
    Long, Tail = Samples[2:Cut], Samples[Cut:-1]
    assert len(Long) > 100 and len(Tail) > 2 and Tail[0].TimeMs > Long[-1].TimeMs
    assert round(median(S.WorkingMiB for S in Tail),2) == Row['WorkingMiB']
    assert round(Tail[-1].PeakWorkingMiB,2) == Row['PeakWorkingMiB']
    Duration = Long[-1].TimeMs - Long[0].TimeMs
    Count = Plan.Warm + Plan.Count
    Row['ActiveEventsPerSecond'] = round(1000 * Count / (Duration + Row['ElapsedMs']),2)
    Row['ActiveCpuUsPerEvent'] = round(1000 * (Long[-1].CpuMs - Long[0].CpuMs + Row['CpuMs']) / Count,3)
    Row['WarmSamples'] = len(Long)
    for Index in range(4):
        Window = [S for S in Long if min(3,int(4 * (S.TimeMs - Long[0].TimeMs) / Duration)) == Index]
        for Key in ('WorkingMiB','PrivateMiB'):
            Row[f'WarmQ{Index+1}{Key}'] = round(median(getattr(S,Key) for S in Window),3)
    return Row


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--host', type=Path, required=True, help='Loopback-only TlsHost executable')
    Parser.add_argument('--node', type=Path, required=True)
    Parser.add_argument('--checker', type=Path, required=True)
    Parser.add_argument('--reference', type=Path, required=True, help='Matching primary run')
    Parser.add_argument('--output', type=Path, required=True)
    Parser.add_argument('--openssl', default=r'C:\Program Files\Git\usr\bin\openssl.exe')
    Args = Parser.parse_args()
    Args.local_ca = True
    if not __debug__:
        Parser.error('Verification requires assertions')

    Reference = json.loads(Args.reference.read_bytes())
    Runtime = Sha(Args.host.with_name('LuiRuntime.dll'))
    assert Runtime == Reference['Runtime'] and Sha(Args.checker) == Reference['Checker']
    assert not Reference['Quick'] and all(Sha(Root / File) == Hash for File, Hash in Reference['Source'].items())
    Files = ('Fair.py','Fair.luau','Fair.cjs','FairSoak.py','TlsHost/CMakeLists.txt','TlsHost/Trust.h')
    Clients = ['LUI', 'Default', 'Typed', 'NoMessages']
    Plan = Profile('TLS', 32768, 1048576 - 32768, 8)
    Prepared = Prepare(Plan, 200, False)
    assert Prepared[2].startswith('[Bench:Cache] 1048572 1047776 ')
    Report = dict(Host=Sha(Args.host),Runtime=Runtime,Reference=Sha(Args.reference),
                  Inputs={File: Sha(Here/File) for File in Files},Trials=[])
    Args.output.parent.mkdir(parents=True,exist_ok=True)
    for Index in range(4):
        for Client in Clients[Index:]+Clients[:Index]:
            Row = Measure(Args,Client,Plan,Prepared)
            Row['Run'] = Index+1
            Report['Trials'].append(Row)
            print('[Bench:TlsSoak]',Row['Run'],Client,Row['EventsPerSecond'],Row['WorkingMiB'],Row['PeakWorkingMiB'],flush=True)
            Temporary = Args.output.with_suffix('.partial')
            Temporary.write_text(json.dumps(Report,indent=2)+'\n',encoding='utf-8',newline='\n')
            Temporary.replace(Args.output)


if __name__ == '__main__':
    Main()
