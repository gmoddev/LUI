"""Transparent attribution driver for the unchanged ServicePreflight.py baseline.

Use baseline arguments plus --poll-ms N. Records driver hash and invocation
override separately; the original fixture, probe and baseline reports stay intact.
Client send-to-body time includes TCP + HTTP + server/owner work; it is not an
isolated backend or scheduler measurement. Run the existing native HTTP policy
benchmark alongside this experiment for owner-pump/wake observations.
"""
import hashlib
import http.client
import importlib.util
import json
import pathlib
import socket
import subprocess
import sys
import threading
import time


def Main():
    Arguments = sys.argv[1:]
    Index = Arguments.index("--poll-ms")
    Poll = int(Arguments[Index + 1])
    assert 1 <= Poll <= 1000
    del Arguments[Index:Index + 2]
    Mode = 'fresh'
    SwitchInterval = sys.getswitchinterval()
    if '--switch-interval-seconds' in Arguments:
        Index = Arguments.index('--switch-interval-seconds')
        SwitchInterval = float(Arguments[Index + 1])
        assert 0.00001 <= SwitchInterval <= 1
        del Arguments[Index:Index + 2]
    if '--connection-mode' in Arguments:
        Index = Arguments.index('--connection-mode')
        Mode = Arguments[Index + 1]
        assert Mode in ('fresh', 'persistent')
        del Arguments[Index:Index + 2]
    Output = pathlib.Path(Arguments[Arguments.index("--output") + 1])
    HostName = pathlib.Path(Arguments[Arguments.index("--host") + 1]).name
    Path = pathlib.Path(__file__).with_name("ServicePreflight.py")
    Spec = importlib.util.spec_from_file_location("PreservedServicePreflight", Path)
    Probe = importlib.util.module_from_spec(Spec)
    Spec.loader.exec_module(Probe)
    ConnectionClass = http.client.HTTPConnection
    Connect = ConnectionClass.connect
    Resolve = socket.getaddrinfo
    SocketConnect = socket.socket.connect
    Popen = subprocess.Popen
    Distribution = Probe.Distribution
    Durations, Samples, Invocations, Resolutions, Handshakes = [], [], [], [], []
    Connections = {}
    Mutex = threading.Lock()

    def MeasuredConnect(Self):
        Started = time.perf_counter()
        try:
            return Connect(Self)
        finally:
            with Mutex:
                Durations.append((time.perf_counter() - Started) * 1000)

    def Launch(Command, *Positional, **Keywords):
        if pathlib.Path(Command[0]).name == HostName:
            Command = [*Command, "--poll-ms", str(Poll)]
            Invocations.append({"Executable": HostName, "AdditionalArguments": ["--poll-ms", str(Poll)]})
        return Popen(Command, *Positional, **Keywords)

    def MeasuredResolve(*Values, **Keywords):
        Started = time.perf_counter()
        try:
            return Resolve(*Values, **Keywords)
        finally:
            with Mutex:
                Resolutions.append((time.perf_counter() - Started) * 1000)

    def MeasuredSocketConnect(Self, *Values, **Keywords):
        Started = time.perf_counter()
        try:
            return SocketConnect(Self, *Values, **Keywords)
        finally:
            with Mutex:
                Handshakes.append((time.perf_counter() - Started) * 1000)

    class Persistent:
        def __init__(Self, Inner):
            Self.Inner = Inner
            Self.LastRequest = 0
        def __getattr__(Self, Name):
            return getattr(Self.Inner, Name)
        def request(Self, *Values, **Keywords):
            Now = time.perf_counter()
            if Self.LastRequest and Now - Self.LastRequest > 1:
                Self.Inner.close()
            Self.LastRequest = Now
            return Self.Inner.request(*Values, **Keywords)
        def close(Self):
            pass # Request fixture cleanup only; internal HTTP close still runs.

    def PersistentConnection(*Values, **Keywords):
        Key = threading.get_ident()
        with Mutex:
            if Key not in Connections:
                Connections[Key] = Persistent(ConnectionClass(*Values, **Keywords))
            return Connections[Key]

    def Collect(Values):
        Values = list(Values)
        Samples.append(Values)
        return Distribution(Values)

    ConnectionClass.connect = MeasuredConnect
    socket.getaddrinfo = MeasuredResolve
    socket.socket.connect = MeasuredSocketConnect
    if Mode == 'persistent':
        http.client.HTTPConnection = PersistentConnection
    Probe.subprocess.Popen = Launch
    Probe.Distribution = Collect
    Original = sys.argv
    OriginalSwitchInterval = sys.getswitchinterval()
    try:
        sys.setswitchinterval(SwitchInterval)
        sys.argv = [str(Path), *Arguments]
        Status = Probe.Main()
    finally:
        sys.setswitchinterval(OriginalSwitchInterval)
        sys.argv = Original
        http.client.HTTPConnection = ConnectionClass
        ConnectionClass.connect = Connect
        socket.getaddrinfo = Resolve
        socket.socket.connect = SocketConnect
        for Value in Connections.values():
            Value.Inner.close()
        subprocess.Popen = Popen
        Probe.Distribution = Distribution
    Report = json.loads(Output.read_text(encoding="utf-8"))
    Report["Attribution"] = {"DriverSha256": hashlib.sha256(pathlib.Path(__file__).read_bytes()).hexdigest(),
        "Invocations": Invocations, "PythonSwitchIntervalSeconds": SwitchInterval, "ConnectionMode": Mode, "PersistentIdleRetirementMs": 1000 if Mode == 'persistent' else None, "ClientTcpConnect": Distribution(Durations),
        "ClientNameResolution": Distribution(Resolutions), "ClientSocketConnect": Distribution(Handshakes),
        "ClientSendToBody": Distribution([Total - Queue for Total, Queue in zip(*Samples)]) if len(Samples) == 2 else {},
        "Limitations": ["Identical instrumentation on baseline/candidate is required.",
            "Client connection time is one component; send-to-body still includes transport, parsing, projection and owner delivery.",
            "HTTP connection time includes name resolution/socket setup; socket connect still includes OS scheduling and server listen/backlog behavior.",
            "No database, TLS, physical presentation, process-memory or sustained-service qualification."]}
    Output.write_text(json.dumps(Report, indent=2) + "\n", encoding="utf-8")
    return Status


if __name__ == "__main__":
    raise SystemExit(Main())
