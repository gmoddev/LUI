"""Owned loopback TLS/control processes; synthetic PKI only, never a live IdP.

The fixture uses Python's maintained TLS and OpenSSL CLI to provision disposable
keys/certificates and sign test JWTs. Native LUI performs all candidate verification.
No private key, token, password, raw HTTP request or diagnostic environment is
exported in the result. This is transport qualification, not a CAD application.
"""
import argparse
import base64
import hashlib
import http.client
import http.server
import ipaddress
import json
import os
import pathlib
import queue
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import types
import urllib.parse

Root = pathlib.Path(__file__).resolve().parents[2]


def OpenSsl(Folder, *Arguments, Input=None):
    Result = subprocess.run(["openssl", *Arguments], cwd=Folder, input=Input, capture_output=True, timeout=15)
    if Result.returncode:
        raise RuntimeError("[LUI:WorkstationFixture] OpenSSL fixture step failed: " + Arguments[0])
    return Result.stdout


def Provision(Folder,ServerAddress=None):
    (Folder / "index.txt").write_text("")
    (Folder / "serial").write_text("1000\n")
    (Folder / "crlnumber").write_text("1000\n")
    (Folder / "newcerts").mkdir()
    Config = """[ ca ]
default_ca = profile
[ profile ]
database = index.txt
new_certs_dir = newcerts
certificate = ca.pem
private_key = ca.key
serial = serial
crlnumber = crlnumber
default_md = sha256
default_days = 1
default_crl_days = 1
policy = policy
unique_subject = no
[ policy ]
commonName = supplied
[ server ]
basicConstraints = critical,CA:FALSE
keyUsage = critical,digitalSignature,keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = DNS:localhost,IP:127.0.0.1
[ client ]
basicConstraints = critical,CA:FALSE
keyUsage = critical,digitalSignature
extendedKeyUsage = clientAuth
"""
    if ServerAddress:Config=Config.replace('DNS:localhost,IP:127.0.0.1','DNS:localhost,IP:127.0.0.1,IP:'+ServerAddress)
    (Folder / "ca.cnf").write_text(Config)
    OpenSsl(Folder, "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "ca.key", "-out", "ca.pem",
            "-days", "1", "-subj", "/CN=Synthetic Workstation CA", "-addext", "basicConstraints=critical,CA:TRUE",
            "-addext", "keyUsage=critical,keyCertSign,cRLSign")
    for Name, Usage in (("server", "server"), ("control", "client"), ("device", "client"), ("other", "client")):
        OpenSsl(Folder, "req", "-newkey", "rsa:2048", "-nodes", "-keyout", Name + ".key", "-out", Name + ".csr", "-subj", "/CN=Synthetic " + Name)
        OpenSsl(Folder, "ca", "-batch", "-notext", "-config", "ca.cnf", "-in", Name + ".csr", "-out", Name + ".pem", "-extensions", Usage)
    (Folder / "password.txt").write_text("synthetic-only")
    for Name in ("server", "control"):
        OpenSsl(Folder, "pkcs12", "-export", "-in", Name + ".pem", "-inkey", Name + ".key", "-certfile", "ca.pem", "-out", Name + ".p12", "-passout", "pass:synthetic-only")
    OpenSsl(Folder, "ca", "-gencrl", "-config", "ca.cnf", "-out", "device.crl")
    OpenSsl(Folder, "genpkey", "-algorithm", "RSA", "-pkeyopt", "rsa_keygen_bits:2048", "-out", "issuer.key")
    OpenSsl(Folder, "pkey", "-in", "issuer.key", "-pubout", "-out", "issuer.pub")
    for File in Folder.iterdir():
        if File.is_file():
            File.chmod(0o600)


def Token(Folder, Case):
    Encode = lambda Data: base64.urlsafe_b64encode(Data).rstrip(b"=").decode()
    Der = ssl.PEM_cert_to_DER_cert((Folder / "device.pem").read_text())
    Now = int(time.time())
    Claims = {"iss": "https://issuer.invalid", "aud": "https://resource.invalid", "sub": "synthetic-operator",
              "client_id": "synthetic-client", "jti": "synthetic-token", "iat": Now, "exp": Now + (3 if Case == "expiry" else 120),
              "cnf": {"x5t#S256": Encode(hashlib.sha256(Der).digest())}}
    if Case == "issuer":
        Claims["iss"] = "https://wrong.invalid"
    if Case == "audience":
        Claims["aud"] = "https://wrong.invalid"
    Wire = Encode(json.dumps({"alg": "RS256", "kid": "key-1", "typ": "at+jwt"}, separators=(",", ":")).encode()) + "." + Encode(json.dumps(Claims, separators=(",", ":")).encode())
    Signature = Encode(OpenSsl(Folder, "dgst", "-sha256", "-sign", "issuer.key", Input=Wire.encode()))
    if Case == "signature":
        Index = len(Signature) // 2
        Signature = Signature[:Index] + ("A" if Signature[Index] != "A" else "B") + Signature[Index + 1:]
    return Wire + "." + Signature, Claims


class Control(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *_Arguments):
        pass

    def do_POST(self):
        Owner = self.server
        Size = int(self.headers.get("Content-Length", "0"))
        if not 0 < Size <= 33000 or self.path != "/introspect":
            self.send_error(400)
            return
        Values = urllib.parse.parse_qs(self.rfile.read(Size).decode(), strict_parsing=True)
        with Owner.Lock:
            Owner.Queries += 1
            Count, Mode = Owner.Queries, Owner.Mode
            if Count>=3 and Owner.ReleaseMode:
                Mode=Owner.ReleaseMode
        if Owner.PauseRelease and Count >= 3:
            time.sleep(0.08)
        Match = Values.get("token") == [Owner.Token] and Values.get("token_type_hint") == ["access_token"]
        Peer = hashlib.sha256(self.connection.getpeercert(binary_form=True)).hexdigest()
        Match = Match and Peer == Owner.ControlPeer
        Body = {"active": False}
        if Match and Mode == "active":
            Body = {"active": True, **Owner.Claims}
        Raw = json.dumps(Body).encode()
        self.send_response(503 if Mode == "unavailable" else 200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(Raw)))
        self.send_header("Connection", "close")
        self.end_headers()
        try:
            self.wfile.write(Raw)
        except (ssl.SSLError, BrokenPipeError):
            pass


def Source(Port, Case,Address='127.0.0.1',Published=False):
    return f"""local S=app:GetService('ServiceHost')
local W=require('@Workstation/Workstation')
local Json=require('@Json/Json')
local Bound,Server=pcall(function() return app:GetService('HttpServerService'):CreateServer({{Address='{Address}',Port={Port},TLS=true,MaxConnections=1,MaxRequestBytes=65536,MaxResponseBytes=65536}}) end)
if not Bound then
 print(if string.find(tostring(Server),'[LUI:Network] AddressInUse',1,true)~=nil then '[LUI:WorkstationTest] BindAddressInUse' else '[LUI:WorkstationTest] BindFailed')
 error('[LUI:WorkstationTest] BindFailed')
end
local function Handler(Request: HttpRequest,Respond: (HttpReplyOptions) -> boolean)
 local Context=assert(Request.Context)
 assert(tostring(Context)=='NativeHandle')
 W.Inspect(Context,function(Identity,_Handle,Error)
  assert(Identity and not Error,'Native inspection refused')
  assert(Identity.Subject=='synthetic-operator')
  W.Stats(function(Stats,_StatsHandle,StatsError)
   assert(Stats and not StatsError and Stats.Resources>=1)
  W.CaptureOutput(Context,function(_Data,Lease,CaptureError)
   assert(Lease and not CaptureError,'Output capture refused')
   local Change: NativeHandle?=nil
   W.ObserveRelease(Context,function(Data,_Ignored,ObserveError)
    assert(Data and not ObserveError)
    print('[LUI:WorkstationTest] Release '..Json.Encode(Data))
    Lease:Close();print('[LUI:WorkstationTest] LeaseClosed')
    Context:Close();print('[LUI:WorkstationTest] ContextClosed')
    if Change then Change:Close() end
    S:Stop();print('[LUI:WorkstationTest] StopRequested')
   end)
   local function Send()
    if '{Case}'=='missing-release' then assert(not Respond({{Body='synthetic-protected-output'}}));return end
    assert(Respond({{Body='synthetic-protected-output',Release=Lease}}))
    if '{Case}'=='duplicate' or '{Case}'=='duplicate-close' then assert(not Respond({{Body='must-not-send',Release=Lease}})) end
   end
   print('[LUI:WorkstationTest] Projected')
   if '{Case}'=='revoked' or '{Case}'=='unavailable' then task.delay(0.15,Send)
   elseif '{Case}'=='expiry' then task.delay(3.2,Send)
   elseif '{Case}'=='authority' or '{Case}'=='rollback' then
    W.BeginAuthorityChange(function(_Result,Changed,ChangeError)
     assert(Changed and not ChangeError);Change=Changed
     if '{Case}'=='rollback' then W.CompleteAuthorityChange(Changed,function(_Complete,_None,CompleteError) assert(not CompleteError);Send() end)
     else Send() end
    end)
   elseif '{Case}'=='queue' then
    task.delay(0.02,function() W.BeginAuthorityChange(function(_Result,Changed,ChangeError) assert(Changed and not ChangeError);Change=Changed end) end)
    Send()
   else Send() end
  end)
  end)
 end)
end
Server:RouteAsync('GET','/entries',Handler);Server:RouteAsync('POST','/note',Handler)
{'Server:RouteAsync("GET","/operation",Handler);Server:RouteAsync("GET","/receipt",Handler)' if Published else ''}
S.Stopping:Connect(function() print('[LUI:WorkstationTest] Stopping');Server:Close();print('[LUI:WorkstationTest] ServerClosed') end)
Server:Start();S:Ready()
"""


def Main():
    Parser=argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('Host',type=pathlib.Path);Parser.add_argument('Destination',type=pathlib.Path)
    Parser.add_argument('Checker',type=pathlib.Path,nargs='?');Parser.add_argument('DatabasePort',type=int,nargs='?');Parser.add_argument('DependencyNative',type=pathlib.Path,nargs='?')
    Parser.add_argument('--wrapper-module',dest='WrapperModule',type=pathlib.Path);Parser.add_argument('--expect-initialization-effect',dest='ExpectInitializationEffect',action='store_true')
    Parser.add_argument('--published-profile',dest='Published',action='store_true')
    Options=Parser.parse_args()
    Host, Destination = Options.Host.resolve(), Options.Destination.resolve()
    ConnectAddress='127.0.0.1'
    if Options.Published:
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as Route:
            Route.connect(('192.0.2.1',9));ConnectAddress=Route.getsockname()[0]
        assert not ipaddress.ip_address(ConnectAddress).is_loopback,'No actual non-loopback namespace interface'
    Wrapper=(Options.WrapperModule or Root/'libraries/Workstation/Workstation.luau').read_bytes()
    Report = {"Scope": "Actual loopback native host transport, synthetic mTLS/issuer/control and single writer; not CAD", "HostSha256":hashlib.sha256(Host.read_bytes()).hexdigest(),"RuntimeSha256":hashlib.sha256((Host.parent/'libLuiRuntime.so').read_bytes()).hexdigest(),"FixtureSha256":hashlib.sha256(pathlib.Path(__file__).read_bytes()).hexdigest(),"PublicWorkstationWrapperSha256":hashlib.sha256(Wrapper).hexdigest(),"PublicWrapperRequired":True,"Cases": []}
    Report['Profile']='SyntheticPublishedSingleWriterLinuxV1' if Options.Published else 'SyntheticSingleWriterLinuxV1'
    Report['ConnectAddress']=ConnectAddress
    if Options.Published:Report['Scope']='Actual non-loopback namespace socket; synthetic mTLS/control, not physical NAT/firewall/CAD evidence'
    with tempfile.TemporaryDirectory(prefix="LuiVerifiedWorkstation-") as Temporary:
        Folder = pathlib.Path(Temporary)
        Provision(Folder,ConnectAddress if Options.Published else None)
        DatabasePort = Options.DatabasePort
        Database = None
        if DatabasePort:
            sys.path.insert(0,str(Root / 'tests/postgresql'))
            from FixtureControl import Control as DatabaseControl
            Secret = Folder / 'database-password'
            Secret.write_text('LUI_Qualification_Only');Secret.chmod(0o600)
            DatabaseProfile = {'Id':'Foreground','Address':'127.0.0.1','Host':'localhost','Port':DatabasePort,'Database':'luiqualification','User':'postgres','PasswordFile':str(Secret),'AllowInsecureLoopback':True,'MaxConnections':1,'MaxPending':4,'TimeoutMs':5000}
            Database = DatabaseControl(types.SimpleNamespace(Native=Options.DependencyNative.resolve()),DatabaseProfile)
            Database.SQL('DROP TABLE IF EXISTS workstation_wait; CREATE TABLE workstation_wait(id bigint GENERATED ALWAYS AS IDENTITY); CREATE OR REPLACE FUNCTION workstation_wait_commit() RETURNS trigger LANGUAGE plpgsql AS $$ BEGIN PERFORM pg_sleep(2); RETURN NEW; END $$; CREATE CONSTRAINT TRIGGER workstation_wait_trigger AFTER INSERT ON workstation_wait DEFERRABLE INITIALLY DEFERRED FOR EACH ROW EXECUTE FUNCTION workstation_wait_commit()')
        ControlServer = http.server.HTTPServer(("127.0.0.1", 0), Control)
        Tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        Tls.minimum_version = ssl.TLSVersion.TLSv1_3
        Tls.load_cert_chain(Folder / "server.pem", Folder / "server.key")
        Tls.verify_mode = ssl.CERT_REQUIRED
        Tls.load_verify_locations(Folder / "ca.pem")
        ControlServer.socket = Tls.wrap_socket(ControlServer.socket, server_side=True)
        ControlServer.Lock, ControlServer.Queries = threading.Lock(), 0
        ControlServer.ControlPeer = hashlib.sha256(ssl.PEM_cert_to_DER_cert((Folder / "control.pem").read_text())).hexdigest()
        Thread = threading.Thread(target=ControlServer.serve_forever, kwargs={"poll_interval": 0.05})
        Thread.start()
        try:
            Cases = ['normal','note','close-header','duplicate','duplicate-close','missing-release','signature','issuer','audience','device','revoked','unavailable','expiry','authority','rollback','queue']
            if Options.ExpectInitializationEffect:Cases=['normal']
            if Database and not Options.ExpectInitializationEffect:
                Cases += ['database','database-revoked','database-expiry','database-cancel','database-commit-expiry']
            if Options.Published:
                Cases+=['operation','receipt','published-peer','published-policy','published-duration','published-routes','published-listen','published-vm','published-control','legacy-published-policy']
                if Database:Cases+=['published-pg','published-audit']
            for Case in Cases:
                IsDatabase = Case.startswith('database') or Case in ('published-pg','published-audit')
                StartupError=Case in ('published-policy','published-duration','published-routes','published-listen','published-vm','published-control','legacy-published-policy','published-pg','published-audit')
                Withheld = Case in ("missing-release", "revoked", "unavailable", "expiry", "authority", "rollback", "queue") or (IsDatabase and Case!='database')
                PreDenied = Case in ("signature", "issuer", "audience", "device",'published-peer')
                with ControlServer.Lock:
                    ControlServer.Token, ControlServer.Claims, ControlServer.Mode, ControlServer.Queries = '', {}, "active", 0
                    ControlServer.PauseRelease = Case == "queue"
                    ControlServer.ReleaseMode = 'inactive' if Case=='revoked' else 'unavailable' if Case=='unavailable' else None
                with socket.socket() as Probe:
                    Probe.bind(('0.0.0.0' if Options.Published else ConnectAddress, 0))
                    Port = Probe.getsockname()[1]
                Project = Folder / Case
                Project.mkdir()
                (Project / "Src").mkdir()
                ListenAddress='0.0.0.0' if Options.Published else '127.0.0.1'
                if Case=='published-listen':ListenAddress='127.0.0.1'
                Code = (Root / 'tests/workstation/Guarded.luau').read_text().replace('__PORT__',str(Port)).replace('__CASE__',Case).replace('__ADDRESS__',ListenAddress) if IsDatabase else Source(Port, Case,ListenAddress,Options.Published)
                (Project / "Src/Main.luau").write_text(Code)
                for Name in ("Service", "Workstation"):
                    (Project / (Name + ".json")).write_bytes((Root / "libraries" / Name / "Host.json").read_bytes())
                Manifest = {"SchemaVersion": 2, "Script": "Src/Main.luau", "Capabilities": ["HostServices", "network.server"],
                            "Extensions": [], "Assets": [], "ExtensionDeclarations": ["Service.json", "Workstation.json"], "Diagnostics": {"Mode": "Development"},
                            "NetworkPolicy": {"ServerLoopbackOnly": True, "ClientLoopbackOnly": True, "ServerPortMin": Port, "ServerPortMax": Port, "ClientPortMin": 1, "ClientPortMax": 65535},
                            "Modules": {"Root": "Src", "Files": ["Main.luau"], "Requires": [], "Dependencies": []}}
                Flags = []
                if Options.Published:
                    Manifest['NetworkPolicy']['ServerLoopbackOnly']=False
                    Manifest['Sandbox']={'MaxMemoryBytes':67108864,'MaxInterrupts':100000000}
                    if Case=='published-policy':Manifest['NetworkPolicy']['ServerPortMin']=max(1,Port-1)
                    if Case=='published-vm':Manifest['Sandbox']['MaxMemoryBytes']=134217728
                Packages=[]
                Aliases=['Json','Workstation']+(['PostgreSQL'] if IsDatabase else [])
                for Name in Aliases:
                    Directory=Project/'Vendor'/Name;Directory.mkdir(parents=True)
                    Data=Wrapper if Name=='Workstation' else (Root/'libraries'/Name/(Name+'.luau')).read_bytes()
                    (Directory/(Name+'.luau')).write_bytes(Data)
                    Manifest['Modules']['Dependencies'].append({'Alias':Name,'Root':'Vendor/'+Name,'Files':[Name+'.luau'],'Requires':['Json'] if Name in ('PostgreSQL','Workstation') else []})
                    Packages.append({'Alias':Name,'Provenance':{'Kind':'LocalVendor','Id':'LUI-Workstation-Qualification'},'Files':[{'Path':Name+'.luau','Sha256':hashlib.sha256(Data).hexdigest()}]})
                Manifest['Modules']['Requires']=Aliases;Manifest['Modules']['Lock']='Modules.lock.json'
                (Project/'Modules.lock.json').write_text(json.dumps({'SchemaVersion':1,'Packages':Packages}))
                if IsDatabase:
                    for Name in ('Host','HostAudit'):
                        (Project/(Name+'.json')).write_bytes((Root/'libraries/PostgreSQL'/(Name+'.json')).read_bytes());Manifest['ExtensionDeclarations'].append(Name+'.json')
                    for Name, Id in (('foreground','Foreground'),('audit','Audit')):
                        DbConfig={**DatabaseProfile,'Id':Id}
                        if (Case=='published-pg' and Name=='foreground') or (Case=='published-audit' and Name=='audit'):
                            DbConfig.update(Address='192.0.2.1',AllowInsecureLoopback=False,RootCertificate=str(Folder/'ca.pem'))
                        (Project/(Name+'.json')).write_text(json.dumps(DbConfig))
                    Flags=['--postgresql-profile',str(Project/'foreground.json'),'--postgresql-audit-profile',str(Project/'audit.json')]
                (Project / "lui.json").write_text(json.dumps(Manifest))
                Password = {"Kind": "File", "Reference": str(Folder / "password.txt")}
                Profile = {"SchemaVersion": 1, "Profile": "SyntheticSingleWriterLinuxV1", "ProviderInstanceId": "synthetic-provider", "Issuer": "https://issuer.invalid", "Audience": "https://resource.invalid", "TrustRevision": "synthetic-1", "ExpiresAtUtcMilliseconds": (int(time.time()) + 600) * 1000,
                           "SigningKeys": [{"Id": "key-1", "PublicKeyFile": str(Folder / "issuer.pub")}], "DeviceCaFile": str(Folder / "ca.pem"), "DeviceCrlFile": str(Folder / "device.crl"), "ServerPkcs12File": str(Folder / "server.p12"), "ServerPassword": Password,
                           "ControlCaFile": str(Folder / "ca.pem"), "ControlPkcs12File": str(Folder / "control.p12"), "ControlPassword": Password, "IntrospectionEndpoint": f"https://localhost:{ControlServer.server_port}/introspect", "ControlAddress": "127.0.0.1", "Routes": [{"Method": "GET", "Path": "/entries"}, {"Method": "POST", "Path": "/note"}]}
                if Options.Published:
                    Profile['Profile']='SyntheticPublishedSingleWriterLinuxV1'
                    Profile['PeerCertificateThumbprint']=base64.urlsafe_b64encode(hashlib.sha256(ssl.PEM_cert_to_DER_cert((Folder/('other.pem' if Case=='published-peer' else 'device.pem')).read_text())).digest()).rstrip(b'=').decode()
                    Profile['Routes'] += [{'Method':'GET','Path':'/operation'},{'Method':'GET','Path':'/receipt'}]
                    if Case=='published-routes':Profile['Routes'].append({'Method':'GET','Path':'/extra'})
                    if Case=='published-control':Profile['ControlAddress']='192.0.2.1'
                    if Case=='legacy-published-policy':Profile['Profile']='SyntheticSingleWriterLinuxV1'
                if Case in ('database-expiry','database-commit-expiry'):
                    Profile['ExpiresAtUtcMilliseconds']=int(time.time()*1000)+1500
                (Project / "profile.json").write_text(json.dumps(Profile))
                (Project / "profile.json").chmod(0o600)
                if Options.Checker:
                    Checked = subprocess.run([str(Options.Checker.resolve()), str(Root / "types/LUI.d.luau"), "--project", str(Project / "lui.json"), "--diagnostics", "development"], capture_output=True, text=True, timeout=15)
                    if Checked.returncode:
                        Report['FailedAttempt']={'Name':Case,'Stage':'FixtureTypeCheck','Exit':Checked.returncode,'Output':(Checked.stdout+Checked.stderr)[-8192:]}
                    assert Checked.returncode == 0, {"Name":Case,"Stage":"FixtureTypeCheck","Output":Checked.stdout + Checked.stderr}
                if Case in ('database-expiry','database-commit-expiry'):
                    Profile['ExpiresAtUtcMilliseconds']=int(time.time()*1000)+1500
                    (Project/'profile.json').write_text(json.dumps(Profile))
                elif Options.Published:
                    Profile['ExpiresAtUtcMilliseconds']=int(time.time()*1000)+(60000 if Case=='published-duration' else 23000)
                    (Project/'profile.json').write_text(json.dumps(Profile))
                Process = subprocess.Popen([str(Host), "--project", str(Project / "lui.json"), "--service", "--grant", "network.server", "--workstation-profile", str(Project / "profile.json"), "--timeout-ms", "12000", "--diagnostics", "development",*Flags], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                Lines, Ready, DatabaseObserved = [], threading.Event(), threading.Event()
                MonitorStop, Monitor = threading.Event(), None
                def Collect():
                    for Line in Process.stdout:
                        Lines.append(Line)
                        if '"Code":"Ready"' in Line:
                            Ready.set()
                Reader = threading.Thread(target=Collect)
                Reader.start()
                Body, Status = b"", None
                try:
                    if StartupError:
                        Exit=Process.wait(timeout=5);Reader.join(timeout=2);Output=''.join(Lines)
                        Code='RuntimeFailed' if Case in ('published-listen','published-vm') else 'InvalidPostgreSQLProfile' if Case in ('published-pg','published-audit') else 'InvalidWorkstationProfile'
                        assert Exit==1 and not Ready.is_set() and Code in Output and ControlServer.Queries==0,(Case,Exit,Output)
                        assert not any(Marker in Output for Marker in ('ERROR: AddressSanitizer','ERROR: LeakSanitizer','runtime error:')),(Case,Output)
                        Reported='NativeResources=0' in Output
                        if Code=='RuntimeFailed':assert Reported,(Case,Output)
                        Report['Cases'].append({'Name':Case,'Exit':Exit,'ExpectedRejection':Code,'Ready':False,'HttpRequests':0,'NativeResources':0 if Reported else None,'NativeResourceEvidence':'Reported' if Reported else 'Pre-entry configuration rejection does not emit a resource counter; process exited before application/network work'})
                        continue
                    if Options.ExpectInitializationEffect:
                        Exit=Process.wait(timeout=5);Reader.join(timeout=2)
                        Output=''.join(Lines)
                        assert Exit==1 and not Ready.is_set() and 'InitializationEffect' in Output and 'NativeResources=0' in Output,(Exit,Output)
                        Report['ExpectedFailureControl']='Original public wrapper rejected by unchanged module purity guard before Ready/HTTP'
                        Report['Cases'].append({'Name':Case,'Exit':Exit,'ExpectedInitializationEffect':True,'Ready':False,'HttpRequests':0,'NativeResources':0,'ControlQueries':ControlServer.Queries})
                        continue
                    if not Ready.wait(5):
                        raise RuntimeError(f"[LUI:WorkstationFixture] {Case}: host not ready; exit={Process.poll()}; sanitized output=" + "".join(Lines))
                    # Short-lived tokens begin after checker/host startup. The
                    # actual Inspect/Capture must succeed before the delayed
                    # release; expired intake never counts as this expiry proof.
                    Wire,Claims=Token(Folder,Case)
                    with ControlServer.Lock:
                        ControlServer.Token,ControlServer.Claims=Wire,Claims
                    if IsDatabase and Case!='database':
                        def ObserveDatabase():
                            Until=time.monotonic()+5
                            while not MonitorStop.is_set() and time.monotonic()<Until:
                                if Database.SQL("SELECT count(*) FROM pg_stat_activity WHERE application_name='LUIPostgreSQL' AND state='active' AND (query='SELECT pg_sleep(2)' OR query='COMMIT')")!='0':
                                    DatabaseObserved.set()
                                    if Case=='database-revoked':
                                        with ControlServer.Lock:ControlServer.Mode='inactive'
                                    return
                                MonitorStop.wait(0.01)
                        Monitor=threading.Thread(target=ObserveDatabase);Monitor.start()
                    Client = ssl.create_default_context(cafile=str(Folder / "ca.pem"))
                    Client.load_cert_chain(Folder / ("other.pem" if Case == "device" else "device.pem"), Folder / ("other.key" if Case == "device" else "device.key"))
                    Connection = http.client.HTTPSConnection(ConnectAddress if Options.Published else 'localhost', Port, timeout=5, context=Client)
                    try:
                        Headers={"Authorization":"Bearer "+Wire}
                        if Case in ('close-header','duplicate-close'):Headers['Connection']='close'
                        Path='/note' if Case=='note' else '/operation' if Case=='operation' else '/receipt' if Case=='receipt' else '/entries'
                        Connection.request("POST" if Case == "note" else "GET",Path,headers=Headers)
                        Response = Connection.getresponse()
                        Status, Body = Response.status, Response.read()
                    except (http.client.RemoteDisconnected, ConnectionResetError, ssl.SSLError):
                        if not Withheld:
                            raise
                    finally:
                        Connection.close()
                    if PreDenied:
                        assert Status == 403 and b"synthetic-protected-output" not in Body, Case
                        Process.terminate()
                    elif Case=='missing-release':
                        assert Status==500 and b'synthetic-protected-output' not in Body,Case
                    elif Withheld:
                        assert b"synthetic-protected-output" not in Body and Status is None, Case
                    else:
                        assert Status == 200 and Body == b"synthetic-protected-output", (Case,Status,hashlib.sha256(Body).hexdigest(),"".join(Lines))
                    Exit = Process.wait(timeout=5)
                    Reader.join(timeout=2)
                    Output = "".join(Lines)
                    assert Exit == (130 if PreDenied else 0) and "NativeResources=0" in Output, (Case, Exit, Output)
                    if not PreDenied:
                        assert ('"Outcome":"Withheld"' if Withheld else '"Outcome":"Submitted"') in Output, (Case, Output)
                    if IsDatabase:
                        assert 'AuditAfterForeground' in Output,(Case,Output)
                        if Case!='database':assert DatabaseObserved.is_set(),(Case,'NoConfirmedDatabaseWait')
                        if Case=='database-commit-expiry':assert 'UnknownCommit' in Output,(Case,Output)
                    Report["Cases"].append({"Name": Case, "Exit": Exit, "ProtectedOutput": not (Withheld or PreDenied), "ControlQueries": ControlServer.Queries, "NativeResources": 0,"ConfirmedDatabaseWait":DatabaseObserved.is_set()})
                finally:
                    MonitorStop.set()
                    if Monitor:
                        Monitor.join(timeout=3)
                    Forced = Process.poll() is None
                    if Process.poll() is None:
                        Process.terminate()
                        try:
                            Process.wait(timeout=3)
                        except subprocess.TimeoutExpired:
                            Process.kill()
                            Process.wait(timeout=3)
                    Reader.join(timeout=2)
                    if not Report["Cases"] or Report["Cases"][-1]["Name"] != Case:
                        Report["FailedAttempt"] = {"Name":Case,"HttpStatus":Status,"ResponseSha256":hashlib.sha256(Body).hexdigest(),"Exit":Process.returncode,"OwnedCleanupRequired":Forced,"ControlQueries":ControlServer.Queries,"NativeOutput":Lines[-40:]}
                    assert not Monitor or not Monitor.is_alive(),'Owned database observer did not retire'
            Report["Passed"] = True
        finally:
            ControlServer.shutdown()
            ControlServer.server_close()
            Thread.join(timeout=3)
            Report["ControlThreadRetired"] = not Thread.is_alive()
            Destination.parent.mkdir(parents=True, exist_ok=True)
            Destination.write_text(json.dumps(Report, indent=2) + "\n")
    print("[LUI:WorkstationFixture] Completed cases=" + str(len(Report["Cases"])))


if __name__ == "__main__":
    Main()
