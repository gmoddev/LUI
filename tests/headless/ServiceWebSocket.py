"""100 actual simultaneous WebSocket sessions with the service profile, then drain."""
import base64
import hashlib
import importlib.util
import json
import pathlib
import socket
import subprocess
import sys
import tempfile
import http.client

Root = pathlib.Path(__file__).resolve().parents[2]
Spec = importlib.util.spec_from_file_location("ExistingWebSocketPeer", Root / "examples/headless-websocket/Fixture.py")
Fixture = importlib.util.module_from_spec(Spec)
Spec.loader.exec_module(Fixture)


def ReadFrame(Stream):
    Header = Stream.read(2)
    assert len(Header) == 2 and not Header[1] & 128
    Length = Header[1] & 127
    if Length == 126:
        Length = int.from_bytes(Stream.read(2), "big")
    elif Length == 127:
        Length = int.from_bytes(Stream.read(8), "big")
    assert Length <= 65536
    Data = Stream.read(Length)
    assert len(Data) == Length
    return Header[0] & 15, Data


def Main():
    Host = str(pathlib.Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory(prefix="LuiServiceWebSocket-") as Folder:
        Project = pathlib.Path(Folder)
        (Project / "Src").mkdir()
        (Project / "Service.json").write_bytes((Root / "libraries/Service/Host.json").read_bytes())
        with socket.socket() as Probe:
            Probe.bind(("127.0.0.1", 0)); Port = Probe.getsockname()[1]
        Source = f"""local Service=app:GetService('ServiceHost')
local Sockets={{}}
local Server=app:GetService('HttpServerService'):CreateServer({{Address='127.0.0.1',Port={Port},MaxConnections=128}})
Server:RouteWebSocket('/ws',function(Socket)
    table.insert(Sockets,Socket);Socket:SendAsync('ready');assert(Socket:ReceiveAsync()==nil)
end)
Service.Stopping:Connect(function() for _, Socket in Sockets do Socket:Close() end end)
Server:Route('GET','/stop',function() assert(Server.Port=={Port});Service:Stop();return {{Body='stopping'}} end)
Server:Start();Service:Ready()"""
        (Project / "Src/Main.luau").write_text(Source)
        Manifest = {"SchemaVersion": 2, "Script": "Src/Main.luau", "Capabilities": ["HostServices", "network.server"],
            "Extensions": [], "Assets": [], "ExtensionDeclarations": ["Service.json"], "Diagnostics": {"Mode": "Development"},
            "NetworkPolicy": {"ServerLoopbackOnly": True, "ClientLoopbackOnly": True, "ServerPortMin": Port, "ServerPortMax": Port,
                              "ClientPortMin": 1, "ClientPortMax": 65535},
            "Modules": {"Root": "Src", "Files": ["Main.luau"], "Requires": [], "Dependencies": []}}
        Path = Project / "lui.json"
        Path.write_text(json.dumps(Manifest))
        Child = subprocess.Popen([Host, "--project", str(Path), "--service", "--grant", "network.server", "--shutdown-timeout-ms", "8000"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        Peers, Streams, Records = [], [], []
        try:
            while True:
                Line = Child.stderr.readline(); assert Line, (Child.poll(), Records); Records.append(Line)
                if '"Code":"Ready"' in Line:
                    break
            Key = base64.b64encode(b"0123456789abcdef").decode()
            Expected = base64.b64encode(hashlib.sha1((Key + Fixture.GUID).encode()).digest())
            for _ in range(100):
                Peer = socket.create_connection(("127.0.0.1", Port), timeout=4); Peers.append(Peer)
                Stream = Peer.makefile("rb"); Streams.append(Stream)
                Peer.sendall((f"GET /ws HTTP/1.1\r\nHost: 127.0.0.1:{Port}\r\nConnection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: {Key}\r\n\r\n").encode())
                assert Stream.readline().startswith(b"HTTP/1.1 101")
                Headers = []
                while True:
                    Line = Stream.readline(); assert Line
                    if Line == b"\r\n":
                        break
                    Headers.append(Line.lower())
                assert any(Expected.lower() in Line for Line in Headers)
                assert ReadFrame(Stream) == (1, b"ready")
            Request = http.client.HTTPConnection("127.0.0.1", Port, timeout=4)
            Request.request("GET", "/stop"); Response = Request.getresponse()
            assert Response.status == 200 and Response.read() == b"stopping"; Request.close()
            for Peer, Stream in zip(Peers, Streams):
                Opcode, Data = ReadFrame(Stream)
                assert Opcode == 8
                Peer.sendall(Fixture.Frame(8, Data, Masked=True))
            Output, Error = Child.communicate(timeout=10)
            assert Child.returncode == 0 and "NativeResources=0" in Output, (Output, Error, Records)
            print(json.dumps({"Sessions": 100, "Exit": 0, "Scope": "Short plaintext loopback transport and drain; no sustained/CAD qualification"}))
        finally:
            for Stream in Streams:
                Stream.close()
            for Peer in Peers:
                Peer.close()
            if Child.poll() is None:
                Child.kill(); Child.wait()


if __name__ == "__main__":
    Main()
