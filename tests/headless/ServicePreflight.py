"""Focused synthetic HTTP/scheduler preflight for an existing LUI headless host.

This is a short transport probe, not a transactional reference application or
long-running service qualification. It needs only Python's standard library.
"""
import argparse
from collections import deque
from concurrent.futures import ThreadPoolExecutor
import ctypes
import hashlib
import http.client
import json
import math
import os
from pathlib import Path
import platform
import shutil
import socket
import statistics
import subprocess
import tempfile
import threading
import time

Clock = time.perf_counter


Source = """local Server=app:GetService('HttpServerService'):CreateServer({
    Address='127.0.0.1',Port=0,MaxConnections=16,MaxRequestBytes=4096,MaxResponseBytes=4096})
local Running,Ticks,MaxDelay=true,0,0
local Last=os.clock()
local function Tick()
    if not Running then return end
    local Now=os.clock()
    MaxDelay=math.max(MaxDelay,Now-Last)
    Last=Now
    Ticks+=1
    task.delay(0.01,Tick)
end
Server:Route('GET','/ready',function() return {Body='SyntheticReady'} end)
Server:Route('POST','/echo',function(Request) return {Body=Request.Body} end)
Server:Route('GET','/ticks',function() return {Body=tostring(Ticks)..','..tostring(MaxDelay)} end)
Server:Route('POST','/stop',function()
    task.delay(0.1,function() Running=false;Server:Close() end)
    return {Body='Stopping'}
end)
Server:Start()
Tick()
print('[LUI:ServiceProbe] Ready='..tostring(Server.Port))
"""


def Distribution(Values):
    Ordered = sorted(Values)
    if not Ordered:
        return {"Samples": 0}
    return {"Samples": len(Ordered), "MedianMs": statistics.median(Ordered),
            "P95Ms": Ordered[math.ceil(len(Ordered)*0.95)-1],
            "P99Ms": Ordered[math.ceil(len(Ordered)*0.99)-1], "MaxMs": Ordered[-1]}


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument("--host", type=Path, required=True)
    Parser.add_argument("--runtime", type=Path)
    Parser.add_argument("--seconds", type=float, default=2)
    Parser.add_argument("--rate", type=int, default=100)
    Parser.add_argument("--clients", type=int, default=8)
    Parser.add_argument("--output", type=Path, required=True)
    Options = Parser.parse_args()
    if not 0.5 <= Options.seconds <= 60 or not 1 <= Options.rate <= 200 or not 1 <= Options.clients <= 8:
        Parser.error("Use 0.5..60 seconds, 1..200 requests/second and 1..8 clients")
    if platform.system() == "Windows":
        ctypes.windll.kernel32.SetErrorMode(0x8003)
    Host = Options.host.resolve()
    Runtime = (Options.runtime or Host.parent / ("LuiRuntime.dll" if platform.system() == "Windows" else "libLuiRuntime.so")).resolve()
    Report = {"SchemaVersion": 1, "Scope": "SyntheticHeadlessHttpSchedulerPreflight",
              "HostSha256": hashlib.sha256(Host.read_bytes()).hexdigest(),
              "RuntimeSha256": hashlib.sha256(Runtime.read_bytes()).hexdigest(),
              "FixtureSha256": hashlib.sha256(Source.encode()).hexdigest(),
              "ProbeSha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
              "Clock": {"Implementation": time.get_clock_info("perf_counter").implementation,
                        "ResolutionSeconds": time.get_clock_info("perf_counter").resolution},
              "Platform": platform.platform(), "Python": platform.python_version(),
              "Seconds": Options.seconds, "OfferedRate": Options.rate, "Clients": Options.clients,
              "QueueLimit": 64, "Passed": False,
              "Limitations": ["Short focused preflight, not sustained service or CAD qualification.",
                              "Plain HTTP loopback only; no TLS, database, authentication or rendering.",
                              "No process-memory, durability, supervision or physical latency claim."]}
    Output = deque(maxlen=64)
    try:
        with tempfile.TemporaryDirectory(prefix="LuiServiceProbe-") as Temporary:
            Root = Path(Temporary)
            Bundle = Root / "Bundle"
            Bundle.mkdir()
            shutil.copy2(Host, Bundle / Host.name)
            NativeName = "LuiRuntime.dll" if platform.system() == "Windows" else "libLuiRuntime.so"
            shutil.copy2(Runtime, Bundle / NativeName)
            # Reserve a candidate loopback port, then verify the actual application
            # response. This short fixture does not treat buffered stdout as READY.
            with socket.socket() as Reservation:
                Reservation.bind(("127.0.0.1", 0))
                Port = Reservation.getsockname()[1]
            Script = Source.replace("Port=0,", "Port=" + str(Port) + ",", 1)
            Report["RenderedFixtureSha256"] = hashlib.sha256(Script.encode()).hexdigest()
            Entry = Root / "Main.luau"
            Entry.write_text(Script, encoding="utf-8")
            Manifest = Root / "lui.json"
            Manifest.write_text(json.dumps({"SchemaVersion": 2, "Script": "Main.luau",
                "Capabilities": ["network.server"], "Extensions": [], "Assets": [], "ExtensionDeclarations": [],
                "Diagnostics": {"Mode": "Development"},
                "NetworkPolicy": {"ClientLoopbackOnly": True, "ClientPortMin": 0, "ClientPortMax": 0,
                                  "ServerLoopbackOnly": True, "ServerPortMin": Port, "ServerPortMax": Port},
                "Modules": {"Root": ".", "Files": ["Main.luau"], "Requires": [], "Dependencies": []}}), encoding="utf-8")
            def Read(Stream):
                for Line in Stream:
                    Output.append(Line.rstrip())

            Command = [str(Bundle / Host.name), "--project", str(Manifest), "--grant", "network.server",
                       "--diagnostics", "development", "--timeout-ms", str(int((Options.seconds+10)*1000))]
            Environment = os.environ.copy()
            if platform.system() == "Linux":
                # A build-tree RUNPATH must not silently select a different SO
                # than the runtime whose digest this report records.
                Environment["LD_LIBRARY_PATH"] = str(Bundle)
            with subprocess.Popen(Command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                  text=True, env=Environment,
                                  creationflags=0x08000000 if platform.system() == "Windows" else 0) as Child:
                Readers = [threading.Thread(target=Read, args=(Stream,), daemon=True) for Stream in (Child.stdout, Child.stderr)]
                for Reader in Readers:
                    Reader.start()
                try:
                    def Request(Method, Route, Body=None):
                        Connection = http.client.HTTPConnection("127.0.0.1", Port, timeout=2)
                        try:
                            Connection.request(Method, Route, Body)
                            Response = Connection.getresponse()
                            Data = Response.read(4097)
                            if Response.status != 200 or len(Data) > 4096:
                                raise RuntimeError("InvalidResponse")
                            return Data
                        finally:
                            Connection.close()

                    Deadline = Clock()+5
                    while True:
                        try:
                            if Request("GET", "/ready") == b"SyntheticReady":
                                break
                        except (OSError, http.client.HTTPException):
                            pass
                        if Child.poll() is not None or Clock() >= Deadline:
                            raise RuntimeError("ReadinessNotObserved")
                        time.sleep(0.01)
                    Capacity = threading.BoundedSemaphore(64)
                    Results, Futures = [], []
                    Started = Clock()
                    Planned = int(Options.seconds * Options.rate)
                    Rejected = 0

                    def Echo(Index, Scheduled):
                        Began = Clock()
                        try:
                            Body = ("Synthetic-" + str(Index)).encode() + b"\0" + bytes(range(32))
                            if Request("POST", "/echo", Body) != Body:
                                raise RuntimeError("EchoMismatch")
                            return {"Ok": True, "EndToEndMs": (Clock()-Scheduled)*1000,
                                    "QueueMs": (Began-Scheduled)*1000}
                        except Exception as Error:
                            return {"Ok": False, "Code": type(Error).__name__,
                                    "EndToEndMs": (Clock()-Scheduled)*1000,
                                    "QueueMs": (Began-Scheduled)*1000}
                        finally:
                            Capacity.release()

                    with ThreadPoolExecutor(max_workers=Options.clients) as Pool:
                        for Index in range(Planned):
                            Scheduled = Started + Index / Options.rate
                            Delay = Scheduled-Clock()
                            if Delay > 0:
                                time.sleep(Delay)
                            if Capacity.acquire(blocking=False):
                                Futures.append(Pool.submit(Echo, Index, Scheduled))
                            else:
                                Rejected += 1
                        Results = [Future.result() for Future in Futures]
                    TickData = Request("GET", "/ticks").decode().split(",")
                    Ticks, MaxTickDelay = int(TickData[0]), float(TickData[1])*1000
                    if Request("POST", "/stop") != b"Stopping":
                        raise RuntimeError("StopNotObserved")
                    Child.wait(timeout=5)
                    for Reader in Readers:
                        Reader.join(timeout=1)
                    Report.update({"Planned": Planned, "Admitted": len(Results), "Rejected": Rejected,
                        "Failed": sum(not Result["Ok"] for Result in Results),
                        "ElapsedSeconds": Clock()-Started, "SchedulerTicks": Ticks,
                        "MaxSchedulerTickDelayMs": MaxTickDelay, "ExitCode": Child.returncode,
                        "EndToEnd": Distribution([Result["EndToEndMs"] for Result in Results]),
                        "Queue": Distribution([Result["QueueMs"] for Result in Results]),
                        "Failures": [Result for Result in Results if not Result["Ok"]]})
                    Report["Passed"] = (len(Results)+Rejected == Planned and not Rejected and
                        not Report["Failed"] and Ticks > 0 and Child.returncode == 0 and
                        any("NativeResources=0" in Line for Line in Output))
                finally:
                    if Child.poll() is None:
                        Child.kill()
                        Child.wait(timeout=5)
        if not Report["Passed"]:
            raise RuntimeError("PreflightFailed")
    except Exception as Error:
        Report["Error"] = type(Error).__name__ + ":" + str(Error)
    finally:
        Report["Logs"] = list(Output)
        Options.output.parent.mkdir(parents=True, exist_ok=True)
        Options.output.write_text(json.dumps(Report, indent=2) + "\n", encoding="utf-8")
    print("[LUI:ServiceProbe] " + json.dumps({Key: Report.get(Key) for Key in
        ("Passed", "Planned", "Admitted", "Rejected", "Failed", "Error")}))
    return 0 if Report["Passed"] else 1


if __name__ == "__main__":
    raise SystemExit(Main())
