"""Actual service lifecycle/admission; separate from immutable ServicePreflight.py."""
import http.client
import http.server
import json
import hashlib
import pathlib
import signal
import socket
import subprocess
import sys
import tempfile
import threading

Root = pathlib.Path(__file__).resolve().parents[2]


def Main():
    Host = str(pathlib.Path(sys.argv[1]).resolve())
    Results = []
    with tempfile.TemporaryDirectory(prefix="LuiService-") as Folder:
        Project = pathlib.Path(Folder)
        (Project / "Src").mkdir()
        (Project / "Service.json").write_bytes((Root / "libraries/Service/Host.json").read_bytes())

        def Prepare(Source, Port=None):
            (Project / "Src/Main.luau").write_text(Source, encoding="utf-8")
            Manifest = {"SchemaVersion": 2, "Script": "Src/Main.luau", "Capabilities": ["HostServices"],
                "Extensions": [], "Assets": [], "ExtensionDeclarations": ["Service.json"],
                "Diagnostics": {"Mode": "Development"},
                "Modules": {"Root": "Src", "Files": ["Main.luau"], "Requires": [], "Dependencies": []}}
            if Port:
                Manifest["Capabilities"].append("network.server")
                Manifest["NetworkPolicy"] = {"ServerLoopbackOnly": True, "ClientLoopbackOnly": True,
                    "ServerPortMin": Port, "ServerPortMax": Port, "ClientPortMin": 1, "ClientPortMax": 65535}
            Path = Project / "lui.json"
            Path.write_text(json.dumps(Manifest), encoding="utf-8")
            return [Host, "--project", str(Path), "--service"]

        def Check(Name, Source, Expected=0, Args=(), Codes=()):
            Result = subprocess.run([*Prepare(Source), *Args], capture_output=True, text=True, timeout=8)
            Output = Result.stdout + Result.stderr
            assert Result.returncode == Expected and "NativeResources=0" in Output, (Name, Result.returncode, Output)
            for Code in Codes:
                assert f'"Code":"{Code}"' in Output, (Name, Output)
            Results.append({"Name": Name, "Exit": Result.returncode})

        Check("ready-stop", """local S=app:GetService('ServiceHost')
assert(S:GetState()=='Starting'); assert(S:Ready()); assert(S:Ready())
S.Stopping:Connect(function(Reason) assert(Reason=='Requested'); assert(S:GetState()=='Draining'); assert(not S:Ready()) end)
S:Stop()""", Codes=("Starting", "Ready", "Draining", "StoppedClean"))
        Check("above-one-hour", "app:GetService('ServiceHost'):Stop()", Args=("--timeout-ms", "3600001"))
        Check("opt-in-resource-samples", "task.delay(0.04,function() app:GetService('ServiceHost'):Stop() end)",
              Args=("--resource-sample-ms", "10"), Codes=("ResourceSample",))
        Check("uint64-saturation", "app:GetService('ServiceHost'):Stop()", Args=("--timeout-ms", "18446744073709551615"))
        Check("drain-deadline", "task.delay(9999,function() end); app:GetService('ServiceHost'):Stop()", 124,
              Args=("--shutdown-timeout-ms", "25"), Codes=("DrainTimedOut", "StoppedClean"))
        if len(sys.argv) > 2:
            Command = Prepare("""--!strict
local Service=require('@Service/Service')
assert(Service.GetState()=='Starting');assert(Service.Ready())
Service.OnStopping(function(Reason) assert(Reason=='Requested') end)
Service.Stop()""")
            Vendor = Project / "Vendor/Service"
            Vendor.mkdir(parents=True)
            Bytes = (Root / "libraries/Service/Service.luau").read_bytes()
            (Vendor / "Service.luau").write_bytes(Bytes)
            ManifestPath = Project / "lui.json"
            Manifest = json.loads(ManifestPath.read_text())
            Manifest["Modules"].update({"Requires": ["Service"], "Lock": "Modules.lock.json", "Dependencies": [
                {"Alias": "Service", "Root": "Vendor/Service", "Files": ["Service.luau"], "Requires": []}]})
            ManifestPath.write_text(json.dumps(Manifest))
            (Project / "Modules.lock.json").write_text(json.dumps({"SchemaVersion": 1, "Packages": [{"Alias": "Service",
                "Provenance": {"Kind": "LocalVendor", "Id": "LUI-Service-qualification"},
                "Files": [{"Path": "Service.luau", "Sha256": hashlib.sha256(Bytes).hexdigest()}]}]}))
            Checked = subprocess.run([str(pathlib.Path(sys.argv[2]).resolve()), str(Root / "types/LUI.d.luau"), "--project", str(ManifestPath), "--diagnostics", "development"], capture_output=True, text=True, timeout=30)
            assert Checked.returncode == 0, Checked.stdout + Checked.stderr
            Executed = subprocess.run(Command, capture_output=True, text=True, timeout=5)
            assert Executed.returncode == 0 and "NativeResources=0" in Executed.stdout, Executed.stderr
            Results.append({"Name": "public-library-types-and-lifecycle", "Exit": 0})
        BudgetPath = Project / "Budgets.json"
        for Name, Text in (("zero-budget", '{"SchemaVersion":1,"MaxTcpConnections":0}'),
                           ("unknown-budget", '{"SchemaVersion":1,"MaxConnectionsTypo":100}'),
                           ("duplicate-budget", '{"SchemaVersion":1,"MaxTcpConnections":4,"MaxTcpConnections":100}')):
            BudgetPath.write_text(Text)
            Checked = subprocess.run([*Prepare("app:GetService('ServiceHost'):Stop()"), "--network-budgets", str(BudgetPath)], capture_output=True, text=True, timeout=5)
            assert Checked.returncode == 1 and "InvalidNetworkBudgets" in Checked.stderr, (Name, Checked.stderr)
            Results.append({"Name": Name, "Exit": 1})
        BudgetPath.write_text('{"SchemaVersion":1,"MaxHttpConnections":128,"MaxHttpConnectionsPerServer":128}')
        Check("partial-budget-override", "app:GetService('ServiceHost'):Stop()", Args=("--network-budgets", str(BudgetPath)))
        if sys.platform != "win32":
            Ready = threading.Event()
            Process = subprocess.Popen(Prepare("assert(app:GetService('ServiceHost'):Ready())"), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            Records = []
            def Read():
                for Line in Process.stderr:
                    Records.append(Line)
                    if '"Code":"Ready"' in Line:
                        Ready.set()
            Reader = threading.Thread(target=Read, daemon=True)
            Reader.start()
            try:
                assert Ready.wait(5), Records
                assert Process.poll() is None, "idle service exited"
                Process.send_signal(signal.SIGTERM)
                assert Process.wait(5) == 130
                Reader.join(1)
                assert '"Code":"StoppedClean"' in "".join(Records), Records
            finally:
                if Process.poll() is None:
                    Process.kill(); Process.wait()
            Results.append({"Name": "idle-sigterm", "Exit": 130})
        with socket.socket() as Probe:
            Probe.bind(("127.0.0.1", 0)); Port = Probe.getsockname()[1]
        Budgets = {"SchemaVersion": 1, "MaxTcpConnections": 128, "MaxHttpConnections": 100, "MaxHttpConnectionsPerServer": 100,
            "MaxPendingOperations": 512, "MaxTcpQueuedBytes": 262144, "MaxWebSocketConnections": 128,
            "MaxWebSocketMessageBytes": 65536, "MaxWebSocketFrameBytes": 65536, "MaxWebSocketQueuedBytes": 262144,
            "MaxWebSocketQueuedMessages": 16, "MaxWebSocketReservedBytes": 134217728, "MaxHttpReservedBytes": 1073741824}
        BudgetPath = Project / "Budgets.json"
        BudgetPath.write_text(json.dumps(Budgets), encoding="utf-8")
        Release = threading.Event()
        class SlowPeer(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"
            def log_message(self, *_Args):
                pass
            def do_GET(self):
                assert Release.wait(5), "service did not begin draining"
                self.send_response(200); self.send_header("Content-Length", "2"); self.end_headers(); self.wfile.write(b"ok")
        Peer = http.server.ThreadingHTTPServer(("127.0.0.1", 0), SlowPeer)
        PeerThread = threading.Thread(target=Peer.serve_forever, daemon=True)
        PeerThread.start()
        Origin = f"http://127.0.0.1:{Peer.server_port}"
        Source = f"""local S=app:GetService('ServiceHost')
local Server=app:GetService('HttpServerService'):CreateServer({{Address='127.0.0.1',Port={Port},MaxConnections=100}})
Server:Route('GET','/',function() return {{StatusCode=200,Body='ok'}} end)
Server:Route('GET','/stop',function() assert(Server.Port=={Port}); S:Stop(); app:GetService('HttpService'):GetAsync('{Origin}/'); return {{StatusCode=200,Body='drained'}} end)
Server:Start(); S:Ready()"""
        Command = Prepare(Source, Port)
        ManifestPath = Project / "lui.json"
        Manifest = json.loads(ManifestPath.read_text()); Manifest["Capabilities"].append("network.client"); ManifestPath.write_text(json.dumps(Manifest))
        Process = subprocess.Popen([*Command, "--grant", "network.server", "--grant", "network.client", "--http-origin", Origin, "--network-budgets", str(BudgetPath)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        Connections = []
        try:
            Records = []
            while True:
                Line = Process.stderr.readline()
                assert Line, (Process.poll(), Records)
                Records.append(Line)
                if '"Code":"Ready"' in Line:
                    break
            for _ in range(100):
                Connection = http.client.HTTPConnection("127.0.0.1", Port, timeout=4)
                Connection.request("GET", "/"); Response = Connection.getresponse()
                assert Response.status == 200 and Response.read() == b"ok"
                Connections.append(Connection)
            Excess = http.client.HTTPConnection("127.0.0.1", Port, timeout=4)
            try:
                try:
                    # Immediate admission RST can surface at connect/send or
                    # response read; either rejects this over-budget socket.
                    Excess.request("GET", "/")
                    Excess.getresponse(); raise AssertionError("over-budget connection admitted")
                except (ConnectionError, http.client.RemoteDisconnected):
                    pass
            finally:
                Excess.close()
            Connections[0].request("GET", "/stop")
            while True:
                Line = Process.stderr.readline(); assert Line, Records; Records.append(Line)
                if '"Code":"Draining"' in Line:
                    break
            Release.set()
            Response = Connections[0].getresponse()
            assert Response.status == 200 and Response.read() == b"drained", "admitted response lost during drain"
            Output, Error = Process.communicate(timeout=5)
            assert Process.returncode == 0 and "NativeResources=0" in Output, (Output, Error, Records)
            assert "ResourceBudgetsAboveCompatibilityDefaults" in "".join(Records)
        except Exception as Error:
            if Process.poll() is None:
                Process.kill()
            Output, Diagnostics = Process.communicate(timeout=3)
            raise AssertionError((str(Error), Output, Diagnostics, Records)) from Error
        finally:
            Release.set(); Peer.shutdown(); Peer.server_close(); PeerThread.join(1)
            for Connection in Connections:
                Connection.close()
            if Process.poll() is None:
                Process.kill(); Process.wait()
        Results.append({"Name": "100-http-overload-drain", "Exit": 0})
    print(json.dumps({"Cases": Results}, indent=2))


if __name__ == "__main__":
    Main()
