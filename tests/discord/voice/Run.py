"""Encrypted voice playback over two local Gateway shards, TLS and UDP, with no Discord account."""
import argparse
from contextlib import contextmanager
import importlib.util
import json
import os
from pathlib import Path
import socket
import ssl
import struct
import subprocess
import tempfile
import threading
import time
import traceback

Here = Path(__file__).resolve().parent
Root = Here.parents[2]
Tool = Root / 'tools/discord-voice'
Spec = importlib.util.spec_from_file_location('DiscordRun', Here.parent / 'Run.py')
Test = importlib.util.module_from_spec(Spec)
Spec.loader.exec_module(Test)
Launch = Test.Module('Launch', Tool / 'Launch.py')
Fixture = Test.Module('Fixture', Root / 'examples/headless-websocket/Fixture.py')
Peer = Test.Module('DiscordPeer', Here.parent / 'Peer.py')
Dave = json.loads((Here / 'DaveFixture.json').read_bytes())
Guild = '9223372036854775807'
Ssrc = 31415
Mode = 'aead_aes256_gcm_rtpsize'


@contextmanager
def Server(Handler, Tls=None):
    Issues = []
    with Fixture.Peer(('127.0.0.1', 0)) as Site:
        if Tls:
            Site.socket = Tls.wrap_socket(Site.socket, server_side=True)
        Site.RequestHandlerClass = Handler
        Site.handle_error = lambda *_: Issues.append(traceback.format_exc())
        Worker = threading.Thread(target=Site.serve_forever, args=(.05,), daemon=True)
        Worker.start()
        try:
            yield Site
        finally:
            Site.shutdown()
            Worker.join()
            if Issues:
                raise AssertionError(Issues[0])


def Gateway(Port, State, Refuse):
    class Shard(Peer.Handler(Fixture)):
        def do_GET(self):
            Prefix = f'/api/v10/guilds/{Guild}/voice-states/'
            if self.path.startswith(Prefix):
                assert not Refuse and self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
                Member = self.path[len(Prefix):]
                assert Member in ('1', '2', '3', '4', '5')
                Data = {'guild_id': Guild, 'user_id': '99' if Member == '3' else Member,
                        'channel_id': {'2': None, '5': '1000'}.get(Member, Dave['Channel'])}
                self.Reply(403 if Member == '1' else 200, json.dumps(Data).encode())
                return
            if self.path == '/api/v10/gateway/bot':
                assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
                self.Reply(200, json.dumps({'url': f'ws://127.0.0.1:{self.server.server_port}', 'shards': 2,
                    'session_start_limit': {'remaining': 2, 'total': 2, 'reset_after': 60000, 'max_concurrency': 2}}).encode())
                return
            assert self.path == '/?v=10&encoding=json'
            self.connection.settimeout(12)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.Upgrade()
            self.Send(self.Packet(10, {'heartbeat_interval': 5000}))
            Auth = self.Receive()
            Id, Total = Auth['d']['shard']
            assert Total == 2 and Auth['op'] == 2 and Auth['d']['intents'] == 129
            self.Send(self.Packet(0, {'session_id': f'session-{Id}', 'shard': [Id, 2],
                                      'guilds': [{'id': Guild}] if Id else [],
                                      'user': {'id': Dave['Bot'], 'username': 'Local'}}, 'READY', 1))
            Joined = False
            while True:
                Op, Payload = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Payload))
                    self.close_connection = True
                    return
                Packet = json.loads(Payload)
                if Packet['op'] == 1:
                    self.Send(self.Packet(11))
                    continue
                assert Packet['op'] == 4 and Id == 1, 'Voice operation routed to wrong shard'
                Data = Packet['d']
                assert Data['guild_id'] == Guild and Data['self_deaf'] and not Data['self_mute']
                User = dict(Data, user_id=Dave['Bot'], session_id='CANARY_SESSION')
                if Data['channel_id'] is None:
                    assert Joined
                    State['Leave'] += 1
                    self.Send(self.Packet(0, User, 'VOICE_STATE_UPDATE', 5))
                else:
                    assert not Joined and Data['channel_id'] == Dave['Channel']
                    State['Join'] += 1
                    Joined = True
                    Voice = {'guild_id': Guild, 'endpoint': f'127.0.0.1:{Port}', 'token': 'CANARY_VOICE'}
                    if Refuse:
                        self.Send(self.Packet(0, User, 'VOICE_STATE_UPDATE', 2))
                        self.Send(self.Packet(0, Voice, 'VOICE_SERVER_UPDATE', 3))
                    else:
                        # Reverse order plus an unrelated user in the same channel.
                        self.Send(self.Packet(0, Voice, 'VOICE_SERVER_UPDATE', 2))
                        self.Send(self.Packet(0, dict(User, user_id=Dave['Other']), 'VOICE_STATE_UPDATE', 3))
                        self.Send(self.Packet(0, User, 'VOICE_STATE_UPDATE', 4))
    return Shard


def ReadVector(Data, Start):
    # RFC 9420 variable-size length for the public MLS Welcome wire format.
    Size = 1 << (Data[Start] >> 6)
    if Size > 4 or Start + Size > len(Data):
        return None
    Length = int.from_bytes(Data[Start:Start + Size], 'big') & ((1 << (Size * 8 - 2)) - 1)
    End = Start + Size + Length
    return End if End <= len(Data) else None


def Commit(Combined):
    # The DAVE opcode 28 frame concatenates the commit and a Welcome. The
    # server relays the former with opcode 29. No access to MLS group keys.
    Matches = []
    for Index in range(1, len(Combined) - 3):
        if Combined[Index:Index + 2] != b'\x00\x02':
            continue
        End = ReadVector(Combined, Index + 2)
        if End and End < len(Combined) and ReadVector(Combined, End) == len(Combined):
            Matches.append(Index)
    assert len(Matches) == 1, 'Invalid test Welcome boundary'
    return Combined[:Matches[0]]


def Media(Udp, State, Key, Refuse):
    class Voice(Peer.Handler(Fixture)):
        def Control(self, Number, Data):
            self.Seq += 1
            self.Send(Fixture.Frame(1, json.dumps({'op': Number, 'd': Data, 'seq': self.Seq}).encode()))

        def Binary(self, Number, Data):
            self.Seq += 1
            self.Send(Fixture.Frame(2, struct.pack('!HB', self.Seq, Number) + Data))

        def do_GET(self):
            self.connection.settimeout(8)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.close_connection = True
            assert self.path == '/?v=8'
            self.Upgrade()
            self.Seq = 0
            self.Control(8, {'heartbeat_interval': 8000, 'v': 8})
            Auth = self.Receive()
            assert Auth['op'] == 0 and Auth['d']['max_dave_protocol_version'] >= 1
            assert Auth['d']['session_id'] == 'CANARY_SESSION' and Auth['d']['token'] == 'CANARY_VOICE'
            assert Auth['d']['server_id'] == Guild and Auth['d']['user_id'] == Dave['Bot']
            self.Control(2, {'ssrc': Ssrc, 'ip': '127.0.0.1', 'port': Udp.getsockname()[1], 'modes': [Mode]})
            Probe, Remote = Udp.recvfrom(1500)
            assert struct.unpack('!HHI', Probe[:8]) == (1, 70, Ssrc)
            Udp.sendto(struct.pack('!HHI64sH', 2, 70, Ssrc, Remote[0].encode(), Remote[1]), Remote)
            Select = self.Receive()
            assert Select['op'] == 1 and Select['d']['protocol'] == 'udp' and Select['d']['data']['mode'] == Mode
            assert Select['d']['data']['port'] == Remote[1]
            State['Negotiated'] = True
            self.Control(4, {'mode': Mode, 'secret_key': list(Key), 'dave_protocol_version': 0 if Refuse else 1})
            if not Refuse:
                Op, Payload = self.ReadFrame()
                assert Op == 2 and Payload[0] == 26, 'Client did not request an MLS key package'
                self.Control(11, {'user_ids': [Dave['Other']]})
                self.Binary(25, bytes.fromhex(Dave['ExternalSender']))
                self.Binary(27, b'\x00' + bytes.fromhex(Dave['Proposals']))
                Op, Payload = self.ReadFrame()
                assert Op == 2 and Payload[0] == 28
                self.Binary(29, b'\x00\x00' + Commit(Payload[1:]))
                State['Mls'] = True
            while True:
                try:
                    Op, Payload = self.ReadFrame()
                except (EOFError, ConnectionResetError):
                    break
                if Op == 8:
                    self.Send(Fixture.Frame(8, Payload))
                    break
                assert Op == 1
                Packet = json.loads(Payload)
                if Packet['op'] == 3:
                    self.Control(6, Packet['d'])
                else:
                    assert Packet['op'] == 5
                    State['Speaking'].append(Packet['d']['speaking'])
    return Voice


def Certificate(Directory, OpenSsl):
    Config = Directory / 'Local.cnf'
    Cert, Private = Directory / 'Peer.crt', Directory / 'Peer.key'
    Config.write_text('[req]\ndistinguished_name=dn\n[dn]\n', encoding='ascii')
    subprocess.run([OpenSsl, 'req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1',
                    '-nodes', '-keyout', Private, '-out', Cert, '-days', '1', '-subj', '/CN=127.0.0.1',
                    '-addext', 'subjectAltName=IP:127.0.0.1', '-config', Config], check=True, capture_output=True)
    Tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    Tls.load_cert_chain(Cert, Private)
    return Tls, Cert


def Check(Checker, Project):
    Result = subprocess.run([Checker, str(Root / 'types/LUI.d.luau'), '--project',
                            str(Project / 'lui.json'), '--diagnostics', 'development'],
                            capture_output=True, text=True, timeout=30)
    if Result.returncode:
        raise RuntimeError(Result.stdout + Result.stderr)


def Observe(Udp, State, Frames, Times, Stop):
    while not State['Negotiated']:
        if Stop.wait(.001):
            return
    Udp.settimeout(.15)
    while True:
        try:
            Data = Udp.recv(4096)
            if Data == bytes(8) and not Frames:  # Initial UDP keepalive, sequence zero.
                continue
            Times.append(time.perf_counter())
            Frames.append(Data)
        except socket.timeout:
            if Stop.is_set():
                break


def Validate(Args, State, Key, Frames, Times, Sample, Env):
    assert State['Join'] == State['Leave'] == 1 and State['Negotiated'], 'Missing voice state'
    assert State['Mls'] and State['Speaking'] == [1, 0, 1, 0], State
    assert len(Frames) == 29, f'Unexpected RTP count {len(Frames)}, sizes {[len(B) for B in Frames]}'
    for Index, Frame in enumerate(Frames):
        Header, Type, Sequence, Timestamp, Id = struct.unpack('!BBHII', Frame[:12])
        assert Header == 128 and Type == 120 and Id == Ssrc
        if Index:
            assert Sequence == (Previous + 1) % 65536 and Timestamp == (Last + 960) % 4294967296
        Previous, Last = Sequence, Timestamp
    assert Times[-1] - Times[0] >= .50, 'Audio was not paced at 20 ms per packet'
    Data = json.dumps({'Key': Key.hex(), 'Frames': [Frame.hex() for Frame in Frames], 'Source': Sample})
    subprocess.run([Args.node, Here / 'Packets.cjs'], input=Data, text=True, check=True, env=Env)
    print(f'[Discord:Voice] RTP duration {(Times[-1] - Times[0]) * 1000:.1f} ms, '
          f'largest gap {max(B - A for A, B in zip(Times, Times[1:])) * 1000:.1f} ms')


def Exercise(Directory, Args, Tls, Env, Sample, Refuse):
    Name = 'Refuse' if Refuse else 'Audio'
    Project = Test.Stage(Root, 'discord-voice', Directory / Name)
    Key = os.urandom(32)
    State = {'Join': 0, 'Leave': 0, 'Negotiated': False, 'Mls': False, 'Speaking': []}
    Frames, Times, Stop = [], [], threading.Event()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as Udp:
        Udp.bind(('127.0.0.1', 0))
        Udp.settimeout(6)
        Worker = threading.Thread(target=Observe, args=(Udp, State, Frames, Times, Stop), daemon=True)
        Worker.start()
        try:
            with Server(Media(Udp, State, Key, Refuse), Tls) as Site, Server(Gateway(Site.server_port, State, Refuse)) as Gate:
                # Restrict a disposable copy to the single loopback origin. The
                # production endpoint check and Node TLS verification stay enabled.
                Bridge = Directory / 'Bridge.cjs'
                Source = (Tool / 'Bridge.cjs').read_text(encoding='utf-8')
                assert Source.count('!ValidEndpoint(Header.Endpoint)') == 1
                Bridge.write_text(Source.replace('!ValidEndpoint(Header.Endpoint)',
                                  f"Header.Endpoint !== '127.0.0.1:{Site.server_port}'"), encoding='utf-8')
                Origin = Test.Loopback(Project, Gate.server_port)
                Main = Project / 'Src/Main.luau'
                if Args.checker and not Refuse:
                    Check(Args.checker, Project)
                Script = (Here / f'{Name}.luau').read_text(encoding='utf-8')
                Packet = ''.join(f'\\x{Byte:02x}' for Byte in bytes.fromhex(Sample))
                Main.write_text(Script.replace("'' -- OPUS_PACKET", f"'{Packet}'"), encoding='utf-8')
                if Args.checker:
                    Check(Args.checker, Project)
                BotArgs = [Args.host, '--project', str(Project / 'lui.json'), '--stdio', '--context',
                           '--grant', 'network.client', '--http-origin', Origin, '--poll-ms', '1', '--timeout-ms', '14000']
                BotCode, AudioCode, BotLog, AudioLog = Launch.RunPair(
                    BotArgs, Launch.CleanEnvironment(), [Args.node, str(Bridge)], Env, 20, True)
                assert b'CANARY_' not in BotLog + AudioLog, 'Fixture credential in output'
                if BotCode or AudioCode or b'[Discord:Voice] Passed' not in BotLog:
                    raise RuntimeError(f'{Name} host={BotCode} worker={AudioCode} {BotLog!r} {AudioLog!r}, {State}')
        finally:
            Stop.set()
            Worker.join(timeout=2)
    if Refuse:
        assert State['Join'] == State['Leave'] == 1 and State['Negotiated']
        assert not Frames and not State['Speaking'] and not State['Mls']
        print('[Discord:Voice] Declined protocol zero, no RTP sent')
    else:
        Validate(Args, State, Key, Frames, Times, Sample, Env)


def Controls(Args, Env):
    subprocess.run([Args.node, Here / 'Packets.cjs', 'endpoints'], env=Env, check=True)
    for Data in (b'{CANARY_BAD_PACKET}\n', b'x' * 8193, b'{"Op":"Frame","Size":3841}\n',
                 b'{"Op":"Frame","Size":2}\nX', b'{"Op":"Play","Size":1}\nx'):
        Result = subprocess.run([Args.node, Tool / 'Bridge.cjs'], input=Data, capture_output=True,
                                env=Env, timeout=5)
        assert Result.returncode != 0 and not Result.stdout
        assert Result.stderr.strip() in (b'', b'[Discord:Voice] Adapter stopped')
    print('[Discord:Voice] Endpoint allowlist and 5 invalid pipe messages passed')


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--host', required=True)
    Parser.add_argument('--node', default='node')
    Parser.add_argument('--openssl', default='openssl')
    Parser.add_argument('--checker')
    Args = Parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='DiscordVoice-') as Temp:
        Directory = Path(Temp)
        Tls, Cert = Certificate(Directory, Args.openssl)
        Env = Launch.CleanEnvironment()
        Env.update(NODE_EXTRA_CA_CERTS=str(Cert), NODE_PATH=str(Tool / 'node_modules'))
        Controls(Args, Env)
        Sample = subprocess.check_output([Args.node, Here / 'Packets.cjs', 'sample'], text=True, env=Env)
        for Refuse in (False, True):
            Exercise(Directory, Args, Tls, Env, Sample, Refuse)


if __name__ == '__main__':
    Main()
