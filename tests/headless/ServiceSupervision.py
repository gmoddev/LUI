"""Bounded Linux/systemd supervision control using an existing synthetic fixture.

Creates one transient task-owned unit. Does not install a unit, account, host
credential key, package or persistent manager setting. Application readiness is
verified by HTTP plus a successful PostgreSQL query, independently of Type=exec.
"""
import argparse
import hashlib
import http.client
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'postgresql'))
from Harness import Sdk, Hash

Source = """local PostgreSQL=require('@PostgreSQL/PostgreSQL')
local Json=require('@Json/Json')
local Service=require('@Service/Service')
local Server=app:GetService('HttpServerService'):CreateServer({Address='127.0.0.1',Port=__PORT__,MaxConnections=8,TimeoutMs=1000,MaxRequestBytes=4096,MaxResponseBytes=4096})
local Pool:any=nil
local Transaction:any=nil
local Pending=false
Server:Route('GET','/health',function() return {Body=Json.Encode({State=Service.GetState(),Pending=Pending})} end)
Server:Route('POST','/pending',function()
    if Pending then return {StatusCode=409,Body='busy'} end
    Pending=true
    Pool:Begin(nil,function(T,R,E)
        assert(T and R.Ok and not E);Transaction=T
        print('[LUI:SupervisorProbe] TransactionPending')
        T:Query('SELECT pg_sleep(20)',{},function(Value,Failure)
            print('[LUI:SupervisorProbe] PendingSettled='..tostring(Failure or (Value and Value.Code)))
            if Service.GetState()~='Draining' then T:Close() end
            Pending=false
        end)
    end)
    return {Body='queued'}
end)
Service.OnStopping(function()
    if Transaction then Transaction:Close() end
    if Pool then Pool:Close() end
    Server:Close()
end)
PostgreSQL.Open('Qualification',function(Opened,Failure)
    assert(Opened and not Failure);Pool=Opened
    Opened:Query('SELECT 937::int8',{},function(R:any,E:string?)
        assert(not E and R.Ok and R.Rows[1][1]=='937');Server:Start();assert(Service.Ready())
    end)
end)
"""


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--sdk', type=Path, required=True)
    Parser.add_argument('--profile', type=Path, required=True)
    Parser.add_argument('--output', type=Path, required=True)
    Options = Parser.parse_args()
    assert sys.platform == 'linux' and os.geteuid() == 0
    Bundle = Sdk(Options.sdk)
    Profile = json.loads(Options.profile.read_text())
    SecretFile = Path(Profile.pop('PasswordFile')).resolve()
    assert SecretFile.is_file() and SecretFile.stat().st_mode & 0o077 == 0
    Unit = 'codex-lui-supervision-' + str(os.getpid())
    Root = Options.output.with_suffix('.case').resolve()
    Root.mkdir(mode=0o700, parents=True, exist_ok=False)
    with socket.socket() as Reservation:
        Reservation.bind(('127.0.0.1', 0)); Port = Reservation.getsockname()[1]
    Script = Source.replace('__PORT__', str(Port))
    Manifest = Bundle.Prepare(Root / 'Project', Script, ServiceMode=True)
    Manifest['Capabilities'].append('network.server')
    Manifest['NetworkPolicy'] = {'ClientLoopbackOnly': True, 'ClientPortMin': 0, 'ClientPortMax': 0,
        'ServerLoopbackOnly': True, 'ServerPortMin': Port, 'ServerPortMax': Port}
    Project = Root / 'Project'
    (Project / 'lui.json').write_text(json.dumps(Manifest))
    Profile['Credential'] = {'Kind': 'Supervisor', 'Id': 'postgresql-password'}
    (Project / 'Profile.json').write_text(json.dumps(Profile))
    Report = {'SchemaVersion': 1, 'Scope': 'Existing root identity / transient systemd unit / synthetic PostgreSQL',
        'SdkManifestSha256': Bundle.ManifestHash, 'SourceRevision': Bundle.Manifest['SourceRevision'],
        'DriverSha256': Hash(Path(__file__)), 'FixtureSha256': hashlib.sha256(Source.encode()).hexdigest(),
        'Unit': Unit, 'Identity': 'root', 'ExpectedSignalExit': 130, 'Commands': [], 'Passed': False,
        'Limitations': ['LoadCredential delivery is not encrypted-at-rest qualification.',
                        'No boot/logout, alternate service account, SCM, HA or production readiness claim.',
                        'RuntimeMaxSec bounds this experiment; the host uses --service --timeout-ms 0.']}
    def Save():
        Options.output.write_text(json.dumps(Report, indent=2))
    def Run(Arguments, Check=True):
        Value = subprocess.run(Arguments, capture_output=True, text=True, timeout=15)
        Report['Commands'].append({'Command': Arguments, 'Exit': Value.returncode, 'Stdout': Value.stdout, 'Stderr': Value.stderr})
        Save()
        if Check:
            assert Value.returncode == 0, Arguments[0]
        return Value
    def State(Final=False):
        Result = Run(['systemctl', 'show', Unit, '--property=LoadState,MainPID,NRestarts,ActiveState,SubState,ControlGroup,Result,ExecMainStatus'], Check=not Final)
        return dict(Line.split('=', 1) for Line in Result.stdout.splitlines() if '=' in Line)
    def Health(Timeout=12):
        Deadline = time.monotonic() + Timeout
        while time.monotonic() < Deadline:
            Connection = http.client.HTTPConnection('127.0.0.1', Port, timeout=1)
            try:
                Connection.request('GET', '/health'); Response = Connection.getresponse(); Data = Response.read(4096)
                Value = json.loads(Data)
                if Response.status == 200 and Value['State'] == 'Ready':
                    return Value
            except (OSError, ValueError, http.client.HTTPException):
                pass
            finally:
                Connection.close()
            time.sleep(0.05)
        raise AssertionError('ApplicationReadinessNotObserved')
    try:
        Check = Run([str(Bundle.Native / 'LuiTypeCheck'), str(Bundle.Root / 'types/LUI.d.luau'), '--project', str(Project / 'lui.json'), '--diagnostics', 'development'])
        Report['TypesPassed'] = Check.returncode == 0
        Properties = ['Type=exec', 'Restart=on-failure', 'SuccessExitStatus=130', 'RestartSec=250ms', 'StartLimitIntervalSec=60', 'StartLimitBurst=3',
            'KillSignal=SIGTERM', 'KillMode=control-group', 'TimeoutStopSec=8', 'RuntimeMaxSec=120',
            'MemoryMax=134217728', 'TasksMax=32', 'CPUQuota=25%', 'Nice=19', 'NoNewPrivileges=yes',
            'PrivateTmp=yes', 'ProtectSystem=strict', 'LoadCredential=postgresql-password:' + str(SecretFile)]
        Command = ['systemd-run', '--no-ask-password', '--quiet', '--unit=' + Unit]
        for Property in Properties:
            Command.extend(['--property', Property])
        Command.extend(['--setenv=LD_LIBRARY_PATH=' + str(Bundle.Native), str(Bundle.Native / 'LuiHeadlessHost'),
            '--project', str(Project / 'lui.json'), '--grant', 'network.server', '--postgresql-profile', str(Project / 'Profile.json'),
            '--diagnostics', 'development', '--service', '--timeout-ms', '0', '--shutdown-timeout-ms', '3000', '--resource-sample-ms', '1000'])
        Run(Command)
        Report['FirstHealth'] = Health(); First = State(); Report['First'] = First
        FirstPid = int(First['MainPID']); assert FirstPid > 0
        CredentialDirectory = Path('/run/credentials') / (Unit + '.service')
        Report['CredentialDirectoryDuringService'] = CredentialDirectory.exists()
        Run(['systemctl', 'kill', '--kill-whom=main', '--signal=SIGKILL', Unit])
        Deadline = time.monotonic() + 12
        while time.monotonic() < Deadline:
            Current = State()
            if int(Current.get('MainPID', '0')) not in (0, FirstPid):
                Report['RestartHealth'] = Health(); break
            time.sleep(0.1)
        else:
            raise AssertionError('SupervisedRestartNotObserved')
        Report['Restart'] = State()
        Report['RetiredPidGone'] = not Path('/proc/' + str(FirstPid)).exists()
        assert int(Report['Restart']['NRestarts']) == 1 and Report['RetiredPidGone']
        Connection = http.client.HTTPConnection('127.0.0.1', Port, timeout=2)
        try:
            Connection.request('POST', '/pending'); Response = Connection.getresponse(); assert Response.status == 200 and Response.read() == b'queued'
        finally:
            Connection.close()
        time.sleep(0.15)
        Started = time.perf_counter(); Run(['systemctl', 'stop', Unit]); Report['GracefulStopSeconds'] = time.perf_counter() - Started
        Report['Final'] = State(Final=True)
        Journal = Run(['journalctl', '--no-pager', '--unit=' + Unit, '--output=cat']).stdout
        Report['Journal'] = Journal
        assert SecretFile.read_bytes() not in Journal.encode(), 'CredentialDisclosed'
        Report['CredentialDirectoryRemoved'] = not CredentialDirectory.exists()
        Group = Path('/sys/fs/cgroup') / First['ControlGroup'].lstrip('/')
        Report['ControlGroupRemoved'] = not Group.exists()
        # A completed transient unit may already be garbage-collected by PID 1.
        Final = Report['Final']
        CleanExit = (Final.get('ActiveState') == 'inactive' and Final.get('Result') == 'success' and Final.get('ExecMainStatus') == '130') or (Final.get('LoadState') == 'not-found' and 'Deactivated successfully' in Journal)
        Report['Passed'] = CleanExit and 'TransactionPending' in Journal and 'NativeResources=0' in Journal and Report['CredentialDirectoryRemoved'] and Report['ControlGroupRemoved']
    except Exception as Error:
        Report['Failure'] = type(Error).__name__ + ':' + str(Error)[:128]
    finally:
        Run(['systemctl', 'stop', Unit], False)
        Run(['systemctl', 'reset-failed', Unit], False)
        Save()
    print(json.dumps({Key: Report.get(Key) for Key in ['Passed', 'Failure', 'GracefulStopSeconds', 'CredentialDirectoryRemoved', 'ControlGroupRemoved']}))
    return 0 if Report['Passed'] else 1


if __name__ == '__main__':
    raise SystemExit(Main())
