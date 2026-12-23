"""Run the Discord library in LuiHeadlessHost. Offline unless --live is explicit."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import traceback

Root = Path(__file__).resolve().parents[2]
Tests = Path(__file__).parent


def Module(Name, Source):
    Spec = importlib.util.spec_from_file_location(Name, Source)
    Value = importlib.util.module_from_spec(Spec)
    Spec.loader.exec_module(Value)
    return Value


Stage = Module('Stage', Root / 'scripts/Stage-LibraryExample.py').Stage


def Run(Host, Project, Origins, Timeout, Live=False):
    Args = [Host, '--project', str(Project / 'lui.json'), '--grant', 'network.client',
            '--poll-ms', '1', '--context', '--timeout-ms', str(Timeout * 1000)]
    for Origin in Origins:
        Args += ['--http-origin', Origin]
    Env = os.environ.copy()
    for Key in ('DISCORD_BOT_ID', 'DISCORD_BOT_TOKEN', 'DISCORD_TEST_CHANNEL'):
        if Live and Key in Env:
            Args += ['--env-key', Key]
        else:
            Env.pop(Key, None)
    Args += ['--diagnostics', 'development']
    Started = time.perf_counter()
    Result = subprocess.run(Args, capture_output=True, text=True, timeout=Timeout + 5, env=Env)
    Output = Result.stdout + Result.stderr
    if any(Value in Output for Value in [Env.get('DISCORD_BOT_TOKEN', 'CANARY_TEST_TOKEN'), 'DO_NOT_LOG', 'CANARY_HOOK']):
        raise RuntimeError('Unexpected credential in captured output')
    if Live:
        for Line in Output.splitlines():
            if '[Discord:Live]' in Line or '[LUI:Headless]' in Line:
                print(Line)
    else:
        print(Output.strip())
    print(f'[Discord:Test] Exit={Result.returncode} Seconds={time.perf_counter() - Started:.3f}')
    if Result.returncode or 'NativeResources=0' not in Output:
        raise RuntimeError('Host failed or resources remained')
    return Output


def Loopback(Project, Port):
    # Rewrite constants only in the disposable project. Production clients
    # have no API to forward the token to an arbitrary destination.
    Origin = f'http://127.0.0.1:{Port}'
    Manifest, Lock = Project / 'lui.json', Project / 'Modules.lock.json'
    Settings = json.loads(Manifest.read_bytes())
    Settings['NetworkPolicy'].update(ClientLoopbackOnly=True, ClientPortMin=Port, ClientPortMax=Port)
    Manifest.write_text(json.dumps(Settings), encoding='utf-8')
    Packages = json.loads(Lock.read_bytes())
    for Package in Packages['Packages']:
        if Package['Alias'] != 'Discord':
            continue
        for Pin in Package['Files']:
            File = Project / 'Vendor/Discord' / Pin['Path']
            Source = File.read_bytes().replace(b'https://discord.com/api/v10', (Origin + '/api/v10').encode())
            Source = Source.replace(b'wss://gateway.discord.gg', f'ws://127.0.0.1:{Port}'.encode())
            File.write_bytes(Source)
            Pin['Sha256'] = hashlib.sha256(Source).hexdigest()
    Lock.write_text(json.dumps(Packages), encoding='utf-8')
    return Origin


def Offline(Host, Project, Padding=0, Fatal=False, Feature=None):
    Fixture = Module('Fixture', Root / 'examples/headless-websocket/Fixture.py')
    Peer = Module('DiscordPeer', Tests / 'Peer.py')
    class Site(Fixture.Peer):
        request_queue_size = 32

    with Site(('127.0.0.1', 0)) as Server:
        Issues = []
        Server.handle_error = lambda *_: Issues.append(traceback.format_exc())
        if Feature:
            Harness = Module(Feature + 'Peer', Tests / f'{Feature}Peer.py')
            Peer.ReadRequest = Module('RichBodies', Tests / 'ApiPeer.py').ReadRequest
            Server.RequestHandlerClass = Harness.Handler(Fixture, Peer)
        else:
            Server.RequestHandlerClass = Peer.Handler(Fixture)
        if Feature not in ('Shards', 'Discovery', 'Recovery', 'Voice', 'Scale'):
            class Discovery(Server.RequestHandlerClass):
                def do_GET(self):
                    if self.path != '/api/v10/gateway/bot':
                        return super().do_GET()
                    assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
                    self.Reply(200, json.dumps({
                        'url': f'ws://127.0.0.1:{self.server.server_port}', 'shards': 1,
                        'session_start_limit': {'total': 1000, 'remaining': 999, 'reset_after': 60000, 'max_concurrency': 1},
                    }).encode())
            Server.RequestHandlerClass = Discovery
        Server.Connections, Server.First, Server.Latencies = 0, None, []
        Server.Padding, Server.Fatal, Server.WireBytes = Padding, Fatal, 0
        Server.Followed = threading.Event()
        Server.Replied, Server.Command = threading.Event(), threading.Event()
        Origin = Loopback(Project, Server.server_port)
        Script = f'{Feature}.luau' if Feature else ('Limits.luau' if Fatal else 'Offline.luau')
        Entry = Project / 'Src/Main.luau'
        shutil.copyfile(Tests / Script, Entry)
        if Feature == 'Pressure':
            Entry.write_text(Entry.read_text(encoding='utf-8').replace('http://127.0.0.1:0', Origin), encoding='utf-8')
        Worker = threading.Thread(target=Server.serve_forever, daemon=True)
        Worker.start()
        try:
            Output = Run(Host, Project, [Origin], 45 if Feature == 'Discovery' else 20)
            if Feature:
                if hasattr(Harness, 'Validate'):
                    Harness.Validate(Server)
                assert f'[Discord:{Feature}] Passed' in Output
                return
            if Fatal:
                assert '[Discord:Limits] Passed' in Output and Server.Connections == 3
                return
            assert '[Discord:Offline] Passed' in Output
            Times = sorted(Server.Latencies)
            assert len(Times) == 128 and Server.Connections == 2
            print(f'[Discord:Batch] Count=128 Size=8 MeanBytes={Server.WireBytes / 1024:.1f} Rate={1024000/sum(Times):.1f}/s '
                  f'P50Ms={Times[63]:.3f} P95Ms={Times[121]:.3f} P99Ms={Times[126]:.3f}')
        finally:
            Server.shutdown()
            Worker.join()
            if Issues:
                raise RuntimeError(Issues[0])


def Check(Checker, Project):
    for Source in [Project / 'Src/Main.luau', *sorted(Tests.glob('*.luau'))]:
        if Source.parent == Tests:
            shutil.copyfile(Source, Project / 'Src/Main.luau')
        Result = subprocess.run([Checker, str(Root / 'types/LUI.d.luau'), '--project',
                                str(Project / 'lui.json'), '--diagnostics', 'development'],
                                capture_output=True, text=True, timeout=30)
        if Result.returncode:
            raise RuntimeError(Result.stdout + Result.stderr)
        print(f'[Discord:Types] {Source.name} passed')


def Decoder(Host, Project, Expected=None):
    shutil.copyfile(Tests / 'Decoder.luau', Project / 'Src/Main.luau')
    Output = Run(Host, Project, ['http://127.0.0.1'], 20)
    Mark = '[Discord:Decoder] Passed Path='
    if Mark not in Output or (Expected and Mark + Expected not in Output):
        raise RuntimeError('JSON decoder comparison failed or unexpected runtime')


def Main():
    Parser = argparse.ArgumentParser()
    Parser.add_argument('Host')
    Parser.add_argument('--live', action='store_true')
    Parser.add_argument('--stdin-token', action='store_true')
    Parser.add_argument('--bot-id')
    Parser.add_argument('--channel')
    Parser.add_argument('--checker')
    Parser.add_argument('--decoder', choices=['Native', 'Portable'], help='Require the expected Gateway decoder')
    Args = Parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='Discord-') as Folder:
        Project = Stage(Root, 'discord-bot', Path(Folder) / 'Project')
        if Args.checker:
            Check(Args.checker, Project)
        if Args.live:
            if not Args.bot_id or not Args.bot_id.isdecimal() or (Args.channel and not Args.channel.isdecimal()):
                Parser.error('Live mode requires --bot-id and optionally --channel')
            os.environ['DISCORD_BOT_ID'] = Args.bot_id
            os.environ.pop('DISCORD_TEST_CHANNEL', None)
            if Args.channel:
                os.environ['DISCORD_TEST_CHANNEL'] = Args.channel
            if Args.stdin_token:
                os.environ['DISCORD_BOT_TOKEN'] = sys.stdin.readline().strip()
            if not os.environ.get('DISCORD_BOT_TOKEN'):
                Parser.error('Missing DISCORD_BOT_TOKEN')
            shutil.copyfile(Tests / 'Live.luau', Project / 'Src/Main.luau')
            Output = Run(Args.Host, Project, ['https://discord.com', 'https://gateway.discord.gg'], 75, True)
            assert '[Discord:Live] Passed' in Output and '[Discord:Live] Failed' not in Output
        else:
            Decoder(Args.Host, Stage(Root, 'discord-bot', Path(Folder) / 'Decoder'), Args.decoder)
            for Feature in ['Api', 'Management', 'Channels', 'Rich', 'Events', 'Warnings', 'Backlog', 'Ceilings', 'Pressure', 'Discovery', 'Shards', 'Recovery', 'Scale']:
                Offline(Args.Host, Stage(Root, 'discord-bot', Path(Folder) / Feature), Feature=Feature)
            Offline(Args.Host, Stage(Root, 'discord-bot', Path(Folder) / 'Limits'), Fatal=True)
            Offline(Args.Host, Project)
            Offline(Args.Host, Stage(Root, 'discord-bot', Path(Folder) / 'Large'), Padding=1800)


if __name__ == '__main__':
    Main()
