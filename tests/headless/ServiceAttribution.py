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
    Output = pathlib.Path(Arguments[Arguments.index("--output") + 1])
    HostName = pathlib.Path(Arguments[Arguments.index("--host") + 1]).name
    Path = pathlib.Path(__file__).with_name("ServicePreflight.py")
    Spec = importlib.util.spec_from_file_location("PreservedServicePreflight", Path)
    Probe = importlib.util.module_from_spec(Spec)
    Spec.loader.exec_module(Probe)
    Connect = http.client.HTTPConnection.connect
    Popen = subprocess.Popen
    Distribution = Probe.Distribution
    Durations, Samples, Invocations = [], [], []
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

    def Collect(Values):
        Values = list(Values)
        Samples.append(Values)
        return Distribution(Values)

    http.client.HTTPConnection.connect = MeasuredConnect
    Probe.subprocess.Popen = Launch
    Probe.Distribution = Collect
    Original = sys.argv
    try:
        sys.argv = [str(Path), *Arguments]
        Status = Probe.Main()
    finally:
        sys.argv = Original
        http.client.HTTPConnection.connect = Connect
        subprocess.Popen = Popen
        Probe.Distribution = Distribution
    Report = json.loads(Output.read_text(encoding="utf-8"))
    Report["Attribution"] = {"DriverSha256": hashlib.sha256(pathlib.Path(__file__).read_bytes()).hexdigest(),
        "Invocations": Invocations, "ClientTcpConnect": Distribution(Durations),
        "ClientSendToBody": Distribution([Total - Queue for Total, Queue in zip(*Samples)]) if len(Samples) == 2 else {},
        "Limitations": ["Identical instrumentation on baseline/candidate is required.",
            "Client connection time is one component; send-to-body still includes transport, parsing, projection and owner delivery.",
            "No database, TLS, physical presentation, process-memory or sustained-service qualification."]}
    Output.write_text(json.dumps(Report, indent=2) + "\n", encoding="utf-8")
    return Status


if __name__ == "__main__":
    raise SystemExit(Main())
