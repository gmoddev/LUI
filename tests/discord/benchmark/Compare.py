"""Paired Windows benchmarks with real clients on a loopback Discord peer."""
import argparse
import dataclasses
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess
import tempfile
import threading
import time
import traceback
import winreg
import zipfile

from Counters import Frequency, Now, Process
from Diverse import Diverse
from Peer import Handler
import Partitions
from Workloads import Profiles

Here = Path(__file__).resolve().parent
Root = Here.parents[2]
Spec = importlib.util.spec_from_file_location('DiscordTests', Here.parent / 'Run.py')
Tests = importlib.util.module_from_spec(Spec)
Spec.loader.exec_module(Tests)
Fixture = Tests.Module('Fixture', Root / 'examples/headless-websocket/Fixture.py')


def Sha(PathName):
    return hashlib.sha256(PathName.read_bytes()).hexdigest()


def ClientVersion(Source):
    Version = re.search(rb"^local Version = '(\d+\.\d+\.\d+)'", Source, re.MULTILINE)
    return Version[1].decode('ascii') if Version else 'earlier'


def Summary(Values):
    Values = sorted(Values)
    return {Key: round(Values[math.ceil(Percentile * len(Values)) - 1], 6)
            for Key, Percentile in [('P50', .5), ('P95', .95), ('P99', .99), ('Max', 1)]}


def GetTimes(Output, Key):
    Tag = f'[Bench:{Key}] '
    return [float(Item) for Line in Output.splitlines() if Tag in Line
            for Item in Line.split(Tag)[1].split()]


def Results(Server, Output):
    Plan, Samples = Server.Profile, Server.Samples
    Times = GetTimes(Output, 'Received')
    Count = Plan.Count
    Replies = Count + Plan.Warm if Plan.Name == 'Reply' else 0
    assert f'[Bench:Done] {Count + Plan.Warm} {Replies}' in Output
    assert len(Times) == Count and len(Server.Posts) == Replies and Server.Closed
    Stride = getattr(Plan, 'Shards', 1)
    assert all(A <= B for A, B in zip(Times, Times[Stride:])), 'Listener order within shard'
    Sent = [Stamp for Stamp in Server.Sent for _ in range(Plan.Batch)]
    Delay = [Time - Start for Time, Start in zip(Times, Sent)]
    # A clock origin mismatch or an out-of-order finish invalidates this trial.
    assert min(Delay) >= 0 and max(Times) <= Server.FinishAt, (min(Delay), max(Times), Server.FinishAt)
    Last = max(Times)
    if Replies:
        Returns = GetTimes(Output, 'Returned')
        assert len(Returns) == Count
        Last = max(Last, max(Returns))
    Elapsed = max(Server.Elapsed, Last - Server.Start)
    # Stop accounting on the final batch receipt. A paced client with
    # outstanding callbacks uses the later drain sample instead.
    End = Samples[-1] if Last <= Samples[-1].TimeMs else Server.Drained
    CpuMs = End.CpuMs - Samples[0].CpuMs
    IdleFrom, IdleTo = Server.IdleStart, Server.IdleEnd
    Duration = End.TimeMs - Samples[0].TimeMs
    Result = {
        'Events': Count, 'ElapsedMs': round(Elapsed, 3),
        'EventsPerSecond': round(Count * 1000 / Elapsed, 2),
        'HandlerTailMs': round(max(0, Last - Server.Start - Server.Elapsed), 4),
        'ListenerPerSecond': round((Count - 1) * 1000 / (max(Times) - min(Times)), 2),
        'HandlerMs': Summary(Delay),
        'CpuWindowMs': round(Duration, 3),
        'CpuMs': round(CpuMs, 3), 'CpuPercentOneCore': round(100 * CpuMs / Duration, 2),
        'CyclesPerEvent': round((End.Cycles - Samples[0].Cycles) / Count),
        'CpuUsPerEvent': round(CpuMs * 1000 / Count, 3),
        'IdleCpuPercentOneCore': round(100 * (IdleTo.CpuMs - IdleFrom.CpuMs) / (IdleTo.TimeMs - IdleFrom.TimeMs), 2),
        'IdleWorkingMiB': round(IdleTo.WorkingMiB, 2),
        'WorkingMiB': round(statistics.median(S.WorkingMiB for S in Samples), 2),
        'PrivateMiB': round(statistics.median(S.PrivateMiB for S in Samples), 2),
        'PeakWorkingMiB': round(Samples[-1].PeakWorkingMiB, 2),
        'MemorySamples': len(Samples),
    }
    if Server.Rounds:
        Result['BatchRoundTripMs'] = Summary(Server.Rounds)
        assert Server.AckClosed.wait(1)
    if Plan.Offered:
        Result['SendJitterMs'] = Summary([Value - Sent[0] - Plan.OffsetMs(Index // Plan.Batch * Plan.Batch)
                                          for Index, Value in enumerate(Sent)])
    if Replies:
        Post = [Server.Posts[Plan.Warm + Index + 1] for Index in range(Count)]
        assert all(A <= B <= D <= Server.FinishAt for A, B, D in zip(Times, Post, Returns))
        Result['OutboundMs'] = Summary([B - A for A, B in zip(Sent, Post)])
        Result['ReplyMs'] = Summary([B - A for A, B in zip(Sent, Returns)])
    return Result


def FreshProject(Folder, Baseline):
    Project = Tests.Stage(Root, 'discord-bot', Path(Folder) / 'App')
    if Baseline:
        with zipfile.ZipFile(Baseline) as Package:
            Lock, Manifest = Project / 'Modules.lock.json', Project / 'lui.json'
            Packages = json.loads(Lock.read_bytes())
            Settings = json.loads(Manifest.read_bytes())
            Previous = json.loads(Package.read('DiscordBot/Modules.lock.json'))['Packages']
            for PackageInfo in Packages['Packages']:
                Alias = PackageInfo['Alias']
                if Alias not in ('Json', 'Discord'):
                    continue
                Old = next(Value for Value in Previous if Value['Alias'] == Alias)
                Dependency = next(Value for Value in Settings['Modules']['Dependencies'] if Value['Alias'] == Alias)
                Dependency['Files'] = [Pin['Path'] for Pin in Old['Files']]
                PackageInfo.update(Old)
                for Pin in PackageInfo['Files']:
                    File = Pin['Path']
                    if not File.isascii() or not File.endswith('.luau') or not File[:-5].isalpha():
                        raise ValueError('Invalid module path in baseline archive')
                    Data = Package.read(f'DiscordBot/Vendor/{Alias}/{File}')
                    if hashlib.sha256(Data).hexdigest() != Pin['Sha256']:
                        raise ValueError('Invalid baseline file digest')
                    (Project / 'Vendor' / Alias / File).write_bytes(Data)
            Lock.write_text(json.dumps(Packages), encoding='utf-8')
            Manifest.write_text(json.dumps(Settings), encoding='utf-8')
    shutil.copyfile(Here / 'Client.luau', Project / 'Src/Main.luau')
    return Project


def Trial(Args, Client, Plan, Wires, Probe=None):
    with Fixture.Peer(('127.0.0.1', 0)) as Server, tempfile.TemporaryDirectory(prefix='Compare-') as Folder:
        Multi = isinstance(Plan, Partitions.Partition)
        Server.Connections = 0
        Server.Closed = False
        Server.Profile, Server.Wires, Server.IdleSeconds = Plan, Wires, Args.idle
        Server.RequestHandlerClass = Partitions.Handler(Server, Fixture) if Multi else Handler(Fixture)
        Server.Connected = threading.Event()
        Server.CloseAck, Server.AckClosed = threading.Event(), threading.Event()
        Server.Returned, Server.Posts = threading.Condition(), {}
        Issues = []
        Server.handle_error = lambda *_: Issues.append(traceback.format_exc())
        Origin = f'http://127.0.0.1:{Server.server_port}'
        if Client in ('LUI', 'Previous'):
            Project = FreshProject(Folder, Args.previous if Client == 'Previous' else None)
            if Multi:
                shutil.copyfile(Here / 'Partitions.luau', Project / 'Src/Main.luau')
            if Probe:
                Probe.Instrument(Project, Plan)
            if Tests.Loopback(Project, Server.server_port) != Origin:
                raise RuntimeError('Loopback configuration failed')
            Host = getattr(Args, 'previous_host', None) if Client == 'Previous' else None
            Command = [Host or Args.host, '--project', str(Project / 'lui.json'), '--context',
                       '--env-key', 'BENCH_WARM', '--env-key', 'BENCH_COUNT',
                       '--env-key', 'BENCH_PORT', '--env-key', 'BENCH_WINDOW',
                       '--grant', 'network.client', '--http-origin', Origin, '--poll-ms', '1',
                       '--timeout-ms', '90000', '--diagnostics', 'development']
            if Multi:
                Command.extend(['--env-key', 'BENCH_SHARDS'])
            if Args.checker:
                Checked = subprocess.run([Args.checker, str(Root / 'types/LUI.d.luau'), '--project',
                                         str(Project / 'lui.json'), '--diagnostics', 'development'],
                                         capture_output=True, text=True, timeout=30)
                if Checked.returncode:
                    raise RuntimeError(Checked.stdout + Checked.stderr)
        else:
            Command = [Args.node, str(Here / ('Partitions.cjs' if Multi else 'Client.cjs')), Origin, Client]
        Env = {Name: Value for Name, Value in os.environ.items()
               if Name.upper() in {'SYSTEMROOT', 'PATH', 'TEMP', 'TMP', 'WINDIR', 'COMSPEC'}}
        Env.update(BENCH_WARM=str(Plan.Warm), BENCH_COUNT=str(Plan.Count),
                   BENCH_WINDOW=str(0 if Plan.Offered else Plan.Batch), BENCH_PORT=str(Server.server_port))
        if Multi:
            Env['BENCH_SHARDS'] = str(Plan.Shards)
        Thread = threading.Thread(target=Server.serve_forever, args=(0.05,), daemon=True)
        Thread.start()
        Started = Now()
        try:
            with subprocess.Popen(Command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  env=Env, stdin=subprocess.DEVNULL, encoding='utf-8', errors='replace') as Child:
                Server.Measure = Process(Child.pid)
                Server.Connected.set()
                try:
                    Limit = time.monotonic() + 100
                    while True:
                        try:
                            Output = Child.communicate(timeout=1)[0]
                            break
                        except subprocess.TimeoutExpired:
                            if Issues or time.monotonic() > Limit:
                                Child.kill()
                                Output = Child.communicate()[0]
                                break
                finally:
                    Server.Measure.Close()
            if Child.returncode or Issues or '[Bench:Error]' in Output:
                raise RuntimeError(f'{Client} exit={Child.returncode}: {Output[:1800]} {Issues[:1]}')
            if Client in ('LUI', 'Previous'):
                assert 'NativeResources=0' in Output
            if Multi:
                assert Server.ClosedAll.wait(2), 'Missing shard shutdown'
            Result = Results(Server, Output)
            if Probe:
                Result['ProfileUs'] = Probe.Read(Output, Plan)
            Result['LaunchToIdleMs'] = round(Server.IdleStart.TimeMs - Started, 3)
            Result['ProcessSeconds'] = round((Now() - Started) / 1000, 3)
            return Result
        finally:
            Server.CloseAck.set()
            Server.shutdown()
            Thread.join()


def Main():
    if not __debug__:
        raise RuntimeError('Benchmarks require Python assertions')
    Available = Profiles()
    Parser = argparse.ArgumentParser()
    Parser.add_argument('--node', type=Path, required=True)
    Parser.add_argument('--host', type=Path, required=True)
    Parser.add_argument('--previous', type=Path, help='Original staged DiscordBot.zip')
    Parser.add_argument('--previous-host', type=Path, help='Host for Previous only. Defaults to --host.')
    Parser.add_argument('--checker', type=Path)
    Parser.add_argument('--output', type=Path, required=True)
    Parser.add_argument('--quick', action='store_true')
    Parser.add_argument('--resume', action='store_true', help='Continue an interrupted run with identical sources and options')
    Parser.add_argument('--idle', type=float, default=2.0)
    Parser.add_argument('--runs', type=int, default=3)
    Parser.add_argument('--profiles', choices=[*Available, *Partitions.Profiles(), 'Diverse'], nargs='+', default=list(Available))
    Parser.add_argument('--clients', choices=['LUI', 'Previous', 'Default', 'NoMessages'], nargs='+',
                        default=['LUI', 'Default', 'NoMessages'])
    Args = Parser.parse_args()
    assert Args.runs > 0 and Args.idle > 0 and ('Previous' not in Args.clients or Args.previous)
    Available = {**Profiles(Args.quick), **Partitions.Profiles(Args.quick)}
    Available['Diverse'] = Diverse(Args.quick)
    if Args.previous_host and 'Previous' not in Args.clients:
        Parser.error('--previous-host requires Previous')
    if 'Previous' in Args.clients and any(Name in Partitions.Profiles() for Name in Args.profiles):
        Parser.error('The original client does not implement automatic sharding')
    Library = Root / 'libraries'
    Inputs = [*sorted((Library / 'Discord').glob('*.luau')), Library / 'Json/Json.luau',
              Library / 'Context/Context.luau', Root / 'types/LUI.d.luau', Root / 'scripts/Stage-LibraryExample.py',
              Root / 'examples/headless-websocket/Fixture.py', Here.parent / 'Run.py',
              *(Here / f'{Name}.py' for Name in ('Compare', 'Workloads', 'Counters', 'Peer', 'Diverse')),
              Here / 'Client.luau', Here / 'Client.cjs', Here / 'package-lock.json',
              Here / 'Partitions.py', Here / 'Partitions.luau', Here / 'Partitions.cjs']
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'HARDWARE\DESCRIPTION\System\CentralProcessor\0') as Key:
        CpuName = winreg.QueryValueEx(Key, 'ProcessorNameString')[0].strip()
    Signature = {
        'ProcessorName': CpuName, 'Python': platform.python_version(),
        'Clients': Args.clients, 'Runs': Args.runs, 'Profiles': Args.profiles, 'Quick': Args.quick,
        'Checker': Sha(Args.checker) if Args.checker else None,
        'System': platform.platform(), 'Processors': os.cpu_count(), 'QpcHz': Frequency.value,
        'Node': subprocess.check_output([Args.node, '--version'], text=True).strip(),
        'DiscordJs': json.loads((Here / 'node_modules/discord.js/package.json').read_bytes())['version'],
        'Host': Sha(Args.host), 'Runtime': Sha(Args.host.with_name('LuiRuntime.dll')),
        'ClientVersion': ClientVersion((Library / 'Discord/Rest.luau').read_bytes()),
        'Previous': Sha(Args.previous) if Args.previous else None,
        'Source': {File.relative_to(Root).as_posix(): Sha(File) for File in Inputs},
        'IdleSeconds': Args.idle,
    }
    if 'Previous' in Args.clients:
        Host = Args.previous_host or Args.host
        with zipfile.ZipFile(Args.previous) as Archive:
            Version = ClientVersion(Archive.read('DiscordBot/Vendor/Discord/Rest.luau'))
        Signature.update(PreviousHost=Sha(Host), PreviousRuntime=Sha(Host.with_name('LuiRuntime.dll')),
                         PreviousVersion=Version)
    assert len(Args.clients) == len(set(Args.clients)) and len(Args.profiles) == len(set(Args.profiles))
    ResultsFile = {**Signature, 'Workloads': {}, 'Trials': [], 'StartedUtc': datetime.now(timezone.utc).isoformat()}
    if Args.resume and Args.output.exists():
        ResultsFile = json.loads(Args.output.read_bytes())
        if any(ResultsFile.get(Key) != Value for Key, Value in Signature.items()):
            raise ValueError('Refusing to mix different builds, inputs or schedules')
    Position = 0
    Args.output.parent.mkdir(parents=True, exist_ok=True)
    for Step, Profile in enumerate(Args.profiles):
        Plan = Available[Profile]
        Wires, Digest, *Logical = Plan.Prepare(Fixture.Frame)
        Groups = Wires[Plan.Warm // Plan.Batch:]
        Size = sum(len(Frame) for Group in Groups for Frame in Group) if Logical else sum(map(len, Groups))
        Metadata = {**dataclasses.asdict(Plan), 'Sha256': Digest,
                    'BytesPerEvent': round(Size / Plan.Count, 2)}
        if Logical:
            Metadata['PayloadSha256'] = Logical[0]
            for Prior in ResultsFile['Workloads'].values():
                if 'PayloadSha256' in Prior:
                    assert Prior['PayloadSha256'] == Logical[0], 'Sharding changed the application workload'
        assert ResultsFile['Workloads'].setdefault(Profile, Metadata) == Metadata
        for Rep in range(Args.runs):
            Shift = (Step + Rep) % len(Args.clients)
            for Client in Args.clients[Shift:] + Args.clients[:Shift]:
                Record = {'Profile': Profile, 'Run': Rep + 1, 'Client': Client}
                Position += 1
                if Position <= len(ResultsFile['Trials']):
                    Previous = ResultsFile['Trials'][Position - 1]
                    if any(Previous[Key] != Value for Key, Value in Record.items()):
                        raise ValueError('Trial order mismatch')
                    continue
                Record.update(Trial(Args, Client, Plan, Wires))
                ResultsFile['Trials'].append(Record)
                ResultsFile['UpdatedUtc'] = datetime.now(timezone.utc).isoformat()
                Pending = Args.output.with_suffix('.partial')
                Pending.write_text(json.dumps(ResultsFile, indent=2) + '\n', encoding='utf-8', newline='\n')
                Pending.replace(Args.output)
                print(f"[Bench:{Profile}] {Rep+1} {Client} {Record['EventsPerSecond']:.0f}/s "
                      f"{Record['CpuUsPerEvent']} us CPU/event {Record['WorkingMiB']} MiB "
                      f"p95={Record['HandlerMs']['P95']:.3f} ms", flush=True)

    assert Position == len(ResultsFile['Trials'])


if __name__ == '__main__':
    Main()
