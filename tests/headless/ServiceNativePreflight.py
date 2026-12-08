"""Attribute the preserved service fixture using an independent native client.

This is a diagnostic control, not a replacement for ServicePreflight.py. The
fixture and server policy come directly from that unchanged baseline. The native
client reports request timing separately from Python readiness / shutdown work.
"""
import argparse
import ctypes
import hashlib
import http.client
import importlib.util
import json
import os
from pathlib import Path
import platform
import shutil
import socket
import subprocess
import tempfile
import threading
import time


def Digest(File):
    return hashlib.sha256(File.read_bytes()).hexdigest()


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--host', type=Path, required=True)
    Parser.add_argument('--runtime', type=Path, required=True)
    Parser.add_argument('--client', type=Path, required=True)
    Parser.add_argument('--output', type=Path, required=True)
    Parser.add_argument('--seconds', type=int, default=30)
    Parser.add_argument('--rate', type=int, default=100)
    Parser.add_argument('--clients', type=int, default=8)
    Parser.add_argument('--poll-ms', type=int, default=16)
    Parser.add_argument('--connection-api', choices=('Async', 'Select'), default='Async')
    Options = Parser.parse_args()
    assert 1 <= Options.seconds <= 60 and 1 <= Options.rate <= 200
    assert 1 <= Options.clients <= 8 and 1 <= Options.poll_ms <= 1000
    Windows = platform.system() == 'Windows'
    if Windows:
        ctypes.windll.kernel32.SetErrorMode(0x8003)
    Baseline = Path(__file__).with_name('ServicePreflight.py')
    Spec = importlib.util.spec_from_file_location('PreservedPreflight', Baseline)
    Probe = importlib.util.module_from_spec(Spec)
    Spec.loader.exec_module(Probe)
    Output = []
    Report = {'SchemaVersion': 1, 'Scope': 'NativeClientAttributionControl',
              'HostSha256': Digest(Options.host), 'RuntimeSha256': Digest(Options.runtime),
              'ClientSha256': Digest(Options.client), 'DriverSha256': Digest(Path(__file__)),
              'PreservedProbeSha256': Digest(Baseline),
              'FixtureSha256': hashlib.sha256(Probe.Source.encode()).hexdigest(),
              'PollMs': Options.poll_ms, 'Platform': platform.platform(), 'Passed': False,
              'Limitations': ['Different client implementation from the historical Python baseline.',
                              'Loopback transport diagnostic; no CAD or native presentation qualification.']}
    with tempfile.TemporaryDirectory(prefix='LuiNativeServiceProbe-') as Temporary:
        Root = Path(Temporary)
        Bundle = Root / 'Bundle'
        Bundle.mkdir()
        Host = Bundle / Options.host.name
        shutil.copy2(Options.host, Host)
        shutil.copy2(Options.runtime, Bundle / ('LuiRuntime.dll' if Windows else 'libLuiRuntime.so'))
        with socket.socket() as Reservation:
            Reservation.bind(('127.0.0.1', 0))
            Port = Reservation.getsockname()[1]
        Script = Probe.Source.replace('Port=0,', 'Port=' + str(Port) + ',', 1)
        (Root / 'Main.luau').write_text(Script, encoding='utf-8')
        Manifest = Root / 'lui.json'
        Manifest.write_text(json.dumps({'SchemaVersion': 2, 'Script': 'Main.luau',
            'Capabilities': ['network.server'], 'Extensions': [], 'Assets': [], 'ExtensionDeclarations': [],
            'Diagnostics': {'Mode': 'Development'},
            'NetworkPolicy': {'ClientLoopbackOnly': True, 'ClientPortMin': 0, 'ClientPortMax': 0,
                              'ServerLoopbackOnly': True, 'ServerPortMin': Port, 'ServerPortMax': Port},
            'Modules': {'Root': '.', 'Files': ['Main.luau'], 'Requires': [], 'Dependencies': []}}), encoding='utf-8')
        Environment = os.environ.copy()
        if not Windows:
            Environment['LD_LIBRARY_PATH'] = str(Bundle)
        Command = [str(Host), '--project', str(Manifest), '--grant', 'network.server', '--diagnostics',
                   'development', '--poll-ms', str(Options.poll_ms), '--timeout-ms', str((Options.seconds + 15) * 1000)]
        Child = subprocess.Popen(Command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                 env=Environment, creationflags=0x08000000 if Windows else 0)
        def Read(Stream):
            for Line in Stream:
                if len(Output) < 128:
                    Output.append(Line.rstrip())
        Readers = [threading.Thread(target=Read, args=(Stream,), daemon=True) for Stream in (Child.stdout, Child.stderr)]
        for Reader in Readers:
            Reader.start()
        def Request(Method, Route):
            Connection = http.client.HTTPConnection('127.0.0.1', Port, timeout=2)
            try:
                Connection.request(Method, Route)
                Response = Connection.getresponse()
                Data = Response.read(4097)
                assert Response.status == 200 and len(Data) <= 4096
                return Data
            finally:
                Connection.close()
        try:
            Deadline = time.perf_counter() + 5
            while True:
                try:
                    if Request('GET', '/ready') == b'SyntheticReady':
                        break
                except (OSError, http.client.HTTPException):
                    pass
                if Child.poll() is not None or time.perf_counter() >= Deadline:
                    raise RuntimeError('ReadinessNotObserved')
                time.sleep(0.01)
            Raw = Root / 'Client.json'
            Result = subprocess.run([str(Options.client), str(Port), str(Options.seconds), str(Options.rate),
                str(Options.clients), str(Raw), *(['Select'] if Options.connection_api == 'Select' else [])], capture_output=True, text=True, timeout=Options.seconds + 10,
                creationflags=0x08000000 if Windows else 0)
            Report['ClientExit'] = Result.returncode
            Report['Client'] = json.loads(Raw.read_text())
            Report['ClientOutput'] = Result.stdout + Result.stderr
            Report['Ticks'] = Request('GET', '/ticks').decode()
            assert Request('POST', '/stop') == b'Stopping'
            Report['HostExit'] = Child.wait(timeout=5)
            Report['Passed'] = Result.returncode == 0 and Report['HostExit'] == 0 and Report['Client']['Passed']
        except Exception as Error:
            Report['Failure'] = type(Error).__name__
        finally:
            if Child.poll() is None:
                Child.terminate()
                try:
                    Child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    Child.kill()
                    Child.wait(timeout=5)
            for Reader in Readers:
                Reader.join(timeout=1)
            Report['HostOutput'] = Output
    Options.output.write_text(json.dumps(Report, indent=2))
    print(json.dumps({Key: Report.get(Key) for Key in ('Scope', 'Passed', 'Failure')}))
    return 0 if Report['Passed'] else 1


if __name__ == '__main__':
    raise SystemExit(Main())
