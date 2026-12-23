"""Closed-loop, four-guild equivalence test. Never connects to Discord."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import socket
import ssl
import subprocess
import tempfile
import threading
import time
import traceback
import zlib

from Compare import Fixture, FreshProject, Here, Root, Sha, Tests, Results
from Counters import Now, Process
from Peer import Handler
from Workloads import Bot, Guild, Ready, Message, Packet, Profile


def Event(I, Mixed):
    Group, Slot = divmod(I-1, 8)
    K = Group % 4 + 1
    G, C, Role = str(200+K), str(100+K), str(300+K)
    Id = 10**12 + I * 4194304
    User = 1000 + (Group % 32)*8 + min(Slot, 4)
    Author = dict(id=str(User), username=f'User{User}', avatar=None, discriminator='0000', bot=False)
    Member = dict(roles=[Role], nick=f'Nick{User}', joined_at='2026-01-01T00:00:00Z', deaf=False, mute=False, flags=0)
    Common = dict(guild_id=G, channel_id=C)
    if Mixed and Slot == 5:
        Ref = Id-4194304
        return 'MESSAGE_REACTION_ADD', dict(**Common, message_id=str(Ref), user_id=str(User),
            member=dict(Member,user=Author), emoji=dict(id='900',name='star'), burst=False,type=0), Ref%100000+User+4
    if Mixed and Slot == 6:
        return 'INTERACTION_CREATE', dict(**Common, id=str(Id), application_id=Bot['id'], type=2,
            token='local_only',version=1,authorizing_integration_owners={'0':G},context=0,
            member=dict(Member,user=Author,permissions='68608'),
            locale='en-US',app_permissions='68608',entitlements=[],data=dict(id='600',name='find',type=1,
            options=[dict(name='query',type=3,value='abc')])), Id%100000+User+7
    if Mixed and Slot == 7:
        Status = 'online' if Group//32%2 else 'idle'
        return 'PRESENCE_UPDATE', dict(guild_id=G,user={'id':str(User)},status=Status,
            activities=[dict(name='Game',type=0,created_at=1600000000000)],client_status={'web':Status}), User+len(Status)+4
    D = Message(Id,'Guild')
    Size = 100 + I%997
    D.update(**Common,author=Author,member=Member,content=f'Payload {I}',attachments=[
        dict(id=str(Id),filename='report.txt',size=Size,url='https://example.invalid/a',proxy_url='https://example.invalid/b')])
    Description = 'Regional update ' * (5 + I%20)
    D['embeds'][0]['description'] = Description
    Value = ((Id//4194304+1420070400000)%100000 + int(G)+K+Size+10+8+8+len(D['content'])+
             len(Description)+11+int(Role)+User)
    return 'MESSAGE_CREATE', D, Value


def Prepare(Plan, Capacity, Compressed):
    History = [[] for _ in range(4)]
    Hash = Hits = Evictions = 0
    Wires, Hashes, Group = [], [], []
    Digest = hashlib.sha256()
    for I in range(1,Plan.Warm+Plan.Count+1):
        Name, Data, Value = Event(I,Plan.Name.startswith('Mixed'))
        Raw = Packet(lambda _,Body: Body,0,Data,Name,I+5)
        Digest.update(Raw)
        Group.append(Fixture.Frame(2,zlib.compress(Raw,6)) if Compressed else Fixture.Frame(1,Raw))
        if Capacity and Name == 'MESSAGE_CREATE':
            Lane = History[int(Data['channel_id'])-101]
            if Lane:
                Value += Lane[-1]%97
                Hits += 1
            if len(Lane) == Capacity:
                Lane.pop(0)
                Evictions += 1
            Lane.append(Value)
        Hash = (Hash*131+Value)%1000000007
        if I%8 == 0:
            Wires.append(b''.join(Group))
            Hashes.append(Hash)
            Group.clear()
    return Wires, Hashes, f'[Bench:Cache] {Hits} {Evictions} {Hash}', Digest.hexdigest()


class Peer(Fixture.Peer):
    def get_request(self):
        Connection, Address = super().get_request()
        if self.Tls:
            Connection.settimeout(5)
            # The diagnostic control keeps only the receipt socket in plaintext.
            if self.Profile.Name == 'GatewayTLS' and Connection.recv(1,socket.MSG_PEEK)==b'G':
                return Connection, Address
            Connection = self.Tls.wrap_socket(Connection,server_side=True)
        return Connection, Address


class Gateway(Handler(Fixture)):
    def do_GET(self):
        S = self.server
        assert isinstance(self.connection,ssl.SSLSocket) == (
            bool(S.Tls) and not (S.Profile.Name=='GatewayTLS' and self.path=='/ack'))
        if self.path == '/ack':
            return super().do_GET()
        self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.connection.settimeout(8)
        self.close_connection = True
        Endpoint = S.Endpoint
        if self.path == '/api/v10/gateway/bot':
            assert self.headers['Authorization'] == 'Bot local_test_only'
            self.Reply(200,json.dumps(dict(url=Endpoint,shards=1,session_start_limit=dict(
                total=1000,remaining=1000,reset_after=3600000,max_concurrency=1))).encode())
            return
        assert self.path == '/?v=10&encoding=json', self.path
        S.Connections += 1
        assert S.Connections == 1
        self.Upgrade()
        self.Send(Packet(Fixture.Frame,10,{'heartbeat_interval':60000}))
        Op, Payload = self.ReadFrame()
        Auth = json.loads(Payload)
        assert Op == 1 and Auth['op'] == 2 and Auth['d']['intents'] == 1793 and Auth['d']['token']=='local_test_only'
        Guilds = [dict(id=str(200+K),unavailable=True) for K in range(1,5)]
        self.Send(Packet(Fixture.Frame,0,dict(Ready,guilds=Guilds,resume_gateway_url=Endpoint),'READY',1))
        for K in range(1,5):
            G = str(200+K)
            Server = dict(Guild,id=G,roles=[dict(Guild['roles'][0],id=G),
                dict(id=str(300+K),name='Reader',permissions='0',position=1)],member_count=100,
                channels=[dict(Guild['channels'][0],id=str(100+K),guild_id=G)])
            self.Send(Packet(Fixture.Frame,0,Server,'GUILD_CREATE',K+1))
        Reader = S.AckReader

        class Checked:
            def ReadFrame(self):
                Op, Payload = Reader.ReadFrame()
                Count, Hash = Payload.split(b'/')
                Expected = S.Hashes[int(Count)//8-1]
                assert int(Hash)==Expected, (Count, Hash, Expected)
                return Op, Count

        S.AckReader = Checked()
        self.Probe, self.Ack = Packet(Fixture.Frame,1), Packet(Fixture.Frame,11)
        assert S.Connected.wait(5)
        time.sleep(.1)
        self.Send(self.Probe)
        self.Beat()
        S.IdleStart = S.Measure.Read()
        time.sleep(.25)
        S.IdleEnd = S.Measure.Read()
        self.Stream(False)
        time.sleep(.05)
        self.Stream(True)
        time.sleep(.05)
        S.Drained = S.Measure.Read()
        S.CloseAck.set()
        S.FinishAt = Now()
        Index = S.Profile.Count+S.Profile.Warm+1
        self.Send(Packet(Fixture.Frame,0,dict(Event(Index,False)[1],content='Finish'),'MESSAGE_CREATE',Index+5))
        while True:
            Op, Payload = self.ReadFrame()
            if Op == 8:
                self.Send(Fixture.Frame(8,Payload))
                S.Closed = True
                return
            assert Op == 1 and json.loads(Payload)['op']==1
            self.Send(self.Ack)


def Certificate(Directory, OpenSsl, LocalCa=False):
    Config = Directory / 'Local.cnf'
    Cert, Private = Directory / 'Peer.crt', Directory / 'Peer.key'
    Config.write_text('[req]\ndistinguished_name=dn\n[dn]\n', encoding='ascii')
    Request = [OpenSsl,'req','-newkey','ec','-pkeyopt','ec_paramgen_curve:prime256v1','-nodes','-config',Config]
    if LocalCa:
        # The runtime's public trust API requires CA certificates. Issue a
        # separate server leaf. Only the root PEM goes to either client.
        Anchor, Key = Directory/'Root.crt', Directory/'Root.key'
        Csr, Extensions = Directory/'Peer.csr', Directory/'Peer.cnf'
        Extensions.write_text('basicConstraints=critical,CA:FALSE\nsubjectAltName=IP:127.0.0.1\n'
                              'keyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n',encoding='ascii')
        subprocess.run([*Request,'-x509','-keyout',Key,'-out',Anchor,'-days','1','-subj','/CN=Loopback fixture',
                        '-addext','basicConstraints=critical,CA:TRUE,pathlen:0','-addext','keyUsage=critical,keyCertSign'],
                       check=True,capture_output=True)
        subprocess.run([*Request,'-new','-keyout',Private,'-out',Csr,'-subj','/CN=127.0.0.1'],
                       check=True,capture_output=True)
        subprocess.run([OpenSsl,'x509','-req','-in',Csr,'-CA',Anchor,'-CAkey',Key,'-set_serial','1','-days','1',
                        '-extfile',Extensions,'-out',Cert],check=True,capture_output=True)
    else:
        Anchor = Cert
        subprocess.run([*Request,'-x509','-keyout',Private,'-out',Cert,'-days','1','-subj','/CN=127.0.0.1',
                        '-addext','subjectAltName=IP:127.0.0.1'],check=True,capture_output=True)
    Tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    Tls.load_cert_chain(Cert, Private)
    return Tls, Anchor


def Stage(Folder, Port, Secure, Compressed, Mixed):
    Project = FreshProject(Folder,None)
    shutil.copyfile(Here/'Fair.luau',Project/'Src/Main.luau')
    Tests.Loopback(Project,Port)
    Lock = Project/'Modules.lock.json'
    Packages = json.loads(Lock.read_bytes())
    for Package in Packages['Packages']:
        if Package['Alias'] != 'Discord':
            continue
        for Pin in Package['Files']:
            File = Project/'Vendor/Discord'/Pin['Path']
            Data = File.read_bytes()
            if Secure:
                Data = Data.replace(b'http://127.',b'https://127.').replace(b'ws://127.',b'wss://127.')
            if Compressed:
                Data = Data.replace(b"if Frame.Binary then error('Binary') end",b'')
            if Mixed and File.name=='Discord.luau':
                Data = Data.replace(b'local Warnings, OnWarning',b'local BenchPresence, FirePresence = Signal()\n    local Warnings, OnWarning')
                Data = Data.replace(b'Ready = ReadySignal,',b'BenchPresence = BenchPresence, Ready = ReadySignal,')
                Data = Data.replace(b"if Name == 'MESSAGE_CREATE' then",
                    b"if Name == 'PRESENCE_UPDATE' then FirePresence(Data) elseif Name == 'MESSAGE_CREATE' then")
            File.write_bytes(Data)
            Pin['Sha256'] = Sha(File)
    Lock.write_text(json.dumps(Packages),encoding='utf-8')
    return Project


LocalClients = ('LUI','Direct','Channels','IdOnly','Typed')


def Listener(Main, Client):
    # Generate variations in the disposable project. Ordinary LUI and Direct
    # keep the exact same callback used for the original comparison.
    if Client in ('LUI','Direct'):
        return
    Source = Main.read_bytes()

    def Change(Old, New):
        nonlocal Source
        assert Source.count(Old) == 1, Old
        Source = Source.replace(Old,New)

    if Client == 'Channels':
        Change(b'Intents = 1793', b'Intents = 1793, Cache = {Channels = 4}')
        Change(b'local Stats = Bot:GetStats()', b"local Stats = Bot:GetStats()\n        for I = 101,104 do assert(Bot:GetCachedChannel(tostring(I))) end")
    if Client in ('IdOnly','Typed'):
        Change(b'if Raw then M.ChannelId else M.Channel.Id',b'M.ChannelId')
    if Client == 'Typed':
        Change(b'if Raw then D.author.username else M.Author.Username', b'M.AuthorUsername')
        Change(b'if Raw then D.attachments[1] else M.Attachments[1]', b'assert(M:GetAttachment())')
        Change(b'if Raw then File.filename else File.Name', b'File.Name')
        Change(b'if Raw then File.size else File.Size', b'File.Size')
        Change(b"local Raw = Context.Get('FAIR_CLIENT') == 'Direct'",b'')
    Main.write_bytes(Source)


def Trial(Args, Client, Plan, Prepared, Secure, Compressed, Capacity, Counter=Process):
    Wires, Hashes, Expected, Digest = Prepared
    with Peer(('127.0.0.1',0)) as Server, tempfile.TemporaryDirectory(prefix='Fair-') as Folder:
        Server.Tls = None
        if Secure:
            Server.Tls, Cert = Certificate(Path(Folder),Args.openssl,getattr(Args,'local_ca',False))
        Server.Connections, Server.Closed = 0, False
        Server.Profile, Server.Wires, Server.Hashes = Plan,Wires,Hashes
        Server.RequestHandlerClass = Gateway
        Server.Connected = threading.Event()
        Server.CloseAck, Server.AckClosed = threading.Event(), threading.Event()
        Server.Posts = {}
        Issues = []
        Server.handle_error = lambda *_: Issues.append(traceback.format_exc())
        Origin = ('https' if Secure else 'http') + f'://127.0.0.1:{Server.server_port}'
        Server.Endpoint = Origin.replace('http','ws')+'/'
        Keys = dict(BENCH_WARM=str(Plan.Warm),BENCH_COUNT=str(Plan.Count),FAIR_CACHE=str(Capacity),
                    FAIR_ACK=Server.Endpoint+'ack',FAIR_CLIENT=Client,FAIR_ZLIB=str(int(Compressed)))
        if Plan.Name == 'GatewayTLS':
            Keys['FAIR_ACK'] = Keys['FAIR_ACK'].replace('wss://','ws://')
        Env = {Name: Value for Name, Value in os.environ.items()
               if Name.upper() in {'SYSTEMROOT', 'PATH', 'TEMP', 'TMP', 'WINDIR', 'COMSPEC'}}
        Env.update(Keys)
        if Secure:
            Env.update(FAIR_CERT=str(Cert),NODE_EXTRA_CA_CERTS=str(Cert))
        if Client in LocalClients:
            Project = Stage(Folder, Server.server_port, Secure, Compressed, Plan.Name.startswith('Mixed'))
            Listener(Project/'Src/Main.luau',Client)
            Command = [Args.host,'--project',str(Project/'lui.json'),'--context','--grant','network.client',
                       '--http-origin',Origin,'--poll-ms','1','--timeout-ms','90000','--diagnostics','development']
            if Plan.Name == 'GatewayTLS':
                Command.extend(['--http-origin',Origin.replace('https://','http://')])
            for Key in Keys:
                Command.extend(['--env-key',Key])
            if Args.checker:
                Checked = subprocess.run([Args.checker, str(Root / 'types/LUI.d.luau'), '--project',
                                         str(Project / 'lui.json'), '--diagnostics', 'development'],
                                         capture_output=True, text=True, timeout=30)
                if Checked.returncode:
                    raise RuntimeError(Checked.stdout + Checked.stderr)
        else:
            Command = [Args.node, str(Here/'Fair.cjs'), Origin]
        Thread = threading.Thread(target=Server.serve_forever, args=(0.05,), daemon=True)
        Thread.start()
        Started = Now()
        try:
            with subprocess.Popen(Command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  env=Env, stdin=subprocess.DEVNULL, encoding='utf-8', errors='replace') as Child:
                Server.Measure = Counter(Child.pid)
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
            if Client in LocalClients:
                assert 'NativeResources=0' in Output
            assert Expected in Output, (Expected,Output[-400:])
            Result = Results(Server,Output)
            Result.update(Client=Client,Profile=Plan.Name,Validation=Expected,Sha256=Digest,
                          WireBytes=sum(map(len,Wires)),Warm=Plan.Warm)
            return Result
        finally:
            Server.CloseAck.set()
            Server.shutdown()
            Thread.join()


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Comparison requires assertions')
    Parser = argparse.ArgumentParser()
    Parser.add_argument('--host',required=True)
    Parser.add_argument('--node',required=True)
    Parser.add_argument('--output',type=Path,required=True)
    Parser.add_argument('--checker')
    Parser.add_argument('--quick',action='store_true')
    Parser.add_argument('--local-ca',action='store_true',help='Use a throwaway CA and leaf with the release DLL')
    Parser.add_argument('--runs',type=int,default=4)
    Parser.add_argument('--openssl',default=r'C:\Program Files\Git\usr\bin\openssl.exe')
    Profiles = ['Rich','Cache','Mixed','TLS','Zlib','Both','MixedBoth']
    Parser.add_argument('--profiles',nargs='+',choices=Profiles+['GatewayTLS'],default=Profiles)
    Parser.add_argument('--clients',nargs='+',choices=LocalClients+('Default','NoMessages'),
                        default=['LUI','Default','Direct','NoMessages'])
    Args = Parser.parse_args()
    Rows = []
    for Name in Args.profiles:
        Plan = Profile(Name,1024 if Args.quick else 32768,1024 if Args.quick else 4096,8)
        Capacity = 0 if Name=='Rich' else 200
        Secure = Name in ('TLS','Both','MixedBoth','GatewayTLS')
        Compressed = Name in ('Zlib','Both','MixedBoth')
        Prepared = Prepare(Plan,Capacity,Compressed)
        for Run in range(1 if Args.quick else Args.runs):
            Offset = Run%len(Args.clients)
            for Client in Args.clients[Offset:]+Args.clients[:Offset]:
                print('[Bench:Trial]',Name,Run+1,Client,flush=True)
                Row = Trial(Args,Client,Plan,Prepared,Secure,Compressed,Capacity)
                Row['Run'] = Run+1
                Rows.append(Row)
                Args.output.write_text(json.dumps(Rows,indent=2),encoding='utf-8')
                print('[Bench:Rate]',Row['EventsPerSecond'],Row['WorkingMiB'],flush=True)
