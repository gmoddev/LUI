"""Measure acknowledgment sensitivity or sustained memory with the original guild listeners."""
import argparse
from dataclasses import asdict, replace
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import subprocess

from Compare import Fixture, Here, Root, Sha, Trial
from Counters import Frequency
from Report import Summarize
from Workloads import Profiles


def Main():
    if not __debug__:
        raise RuntimeError('Stress checks require Python assertions')
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('Mode', choices=('Feedback', 'Soak'))
    Parser.add_argument('--host', required=True, type=Path)
    Parser.add_argument('--node', required=True, type=Path)
    Parser.add_argument('--checker', required=True, type=Path)
    Parser.add_argument('--reference', required=True, type=Path, help='Completed five-workload run on this worker')
    Parser.add_argument('--output', required=True, type=Path)
    Args = Parser.parse_args()
    Original = json.loads(Args.reference.read_bytes())
    Summarize(Original)
    assert platform.platform() == Original['System'] and platform.python_version() == Original['Python']
    assert os.cpu_count() == Original['Processors'] and Frequency.value == Original['QpcHz']
    assert not Original['Quick'] and all(Sha(Root / Key) == Value for Key, Value in Original['Source'].items())
    assert Sha(Args.host) == Original['Host'] and Sha(Args.host.with_name('LuiRuntime.dll')) == Original['Runtime']
    assert Sha(Args.checker) == Original['Checker']
    assert subprocess.check_output([Args.node, '--version'], text=True).strip() == Original['Node']
    assert json.loads((Here / 'node_modules/discord.js/package.json').read_bytes())['version'] == Original['DiscordJs']
    Args.idle = Original['IdleSeconds']
    Plans, Groups, Workloads = {}, {}, {}
    Base = Profiles()['Guild']
    assert all(Original['Workloads']['Guild'][Key] == Value for Key, Value in asdict(Base).items())
    LongRun = Args.Mode == 'Soak'
    for Size in ([Base.Batch] if LongRun else [1, 4, 8, 16]):
        Name = 'Guild' if LongRun else f'Group{Size}'
        # Keep both listener timestamp arrays at their original size. A long
        # warmup exercises one million messages before the timed tail.
        Plan = replace(Base, Warm=1048576 - Base.Count) if LongRun else replace(Base, Batch=Size)
        Wires, Digest = Plan.Prepare(Fixture.Frame)
        if not LongRun:
            assert Digest == Original['Workloads']['Guild']['Sha256'], 'Different wire stream'
        Plans[Name], Groups[Name] = Plan, Wires
        Total = sum(map(len, Wires[Plan.Warm // Plan.Batch:]))
        Workloads[Name] = {**asdict(Plan), 'Sha256': Digest, 'BytesPerEvent': round(Total / Plan.Count, 2)}
    Clients = ['LUI', 'Default', 'NoMessages']
    Names, Trials = list(Plans), []
    Result = {Key: Original[Key] for Key in ('ProcessorName', 'System', 'Node', 'DiscordJs', 'Python', 'Host',
                                             'Runtime', 'Checker', 'ClientVersion', 'IdleSeconds', 'Source',
                                             'Processors', 'QpcHz')}
    Result.update(Mode=Args.Mode, ReferenceSha256=Sha(Args.reference), ScriptSha256=Sha(Path(__file__)),
                  StartedUtc=datetime.now(timezone.utc).isoformat(), Quick=False, Previous=None,
                  Clients=Clients, Profiles=Names, Workloads=Workloads, Runs=3 if LongRun else 4, Trials=Trials)
    Args.output.parent.mkdir(parents=True, exist_ok=True)
    for Run in range(Result['Runs']):
        Offset = Run % len(Names)
        for Name in Names[Offset:] + Names[:Offset]:
            Shift = (Names.index(Name) + Run) % len(Clients)
            for Client in Clients[Shift:] + Clients[:Shift]:
                Values = Trial(Args, Client, Plans[Name], Groups[Name])
                Trials.append({'Profile': Name, 'Run': Run + 1, 'Client': Client, **Values})
                print(f"[Discord:{Args.Mode}] {Name} {Client} {Run + 1} {Values['EventsPerSecond']:.0f}/s "
                      f"p95={Values['HandlerMs']['P95']:.3f} ms Working={Values['WorkingMiB']} MiB "
                      f"Peak={Values['PeakWorkingMiB']} MiB", flush=True)
    Summarize(Result)
    Result['UpdatedUtc'] = datetime.now(timezone.utc).isoformat()
    Args.output.write_text(json.dumps(Result, indent=2) + '\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    Main()
