"""One versus four automatically discovered shards carrying the same four guilds."""
import copy
from dataclasses import dataclass
import hashlib
import json
import socket
import threading
import time

from Counters import Now
from Peer import WaitUntil
from Workloads import Guild, Message, Packet, Profile, Ready


# Adjacent guilds span buckets 0..3. Keep IDs exact in both languages.
Guilds = [str(2**58 + Index * 2**22 + 1) for Index in range(4)]
Channels = [str(int(Key) + 1) for Key in Guilds]


def ServerGuild(Index):
    Data = copy.deepcopy(Guild)
    Data['id'] = Data['roles'][0]['id'] = Data['channels'][0]['guild_id'] = Guilds[Index]
    Data['channels'][0]['id'] = Channels[Index]
    return Data


@dataclass(frozen=True)
class Partition(Profile):
    Shards: int = 1

    def Prepare(self, Frame):
        assert self.Batch == 4 and self.Shards in (1, 4)
        WireHash, PayloadHash = hashlib.sha256(), hashlib.sha256()
        Wires = []
        Sequences = [1 + self.Batch // self.Shards] * self.Shards
        for Base in range(0, self.Warm + self.Count, self.Batch):
            Group = []
            for GuildIndex in range(self.Batch):
                Shard = GuildIndex % self.Shards
                Sequences[Shard] += 1
                Data = Message(Base + GuildIndex + 1, 'Guild')
                Data.update(guild_id=Guilds[GuildIndex], channel_id=Channels[GuildIndex])
                PayloadHash.update(json.dumps(Data, ensure_ascii=False, separators=(',', ':')).encode())
                Wire = Packet(Frame, 0, Data, 'MESSAGE_CREATE', Sequences[Shard])
                WireHash.update(Wire)
                Group.append(Wire)
            Wires.append(tuple(Group))
        return Wires, WireHash.hexdigest(), PayloadHash.hexdigest()


def Profiles(Quick=False):
    Count, Warm = (400, 100) if Quick else (5000, 1000)
    return {Name: Partition(Name, Count, Warm, 4, 500, Shards=Size)
            for Name, Size in [('OneShard', 1), ('FourShards', 4)]}


def Handler(Server, Fixture):
    Plan = Server.Profile
    ReadyAll = threading.Barrier(Plan.Shards, timeout=12)
    Finish = threading.Event()
    Lock = threading.Lock()
    Server.Peers = {}
    Server.ClosedAll = threading.Event()
    Server.Retired = 0
    Server.Discovery = 0
    Heartbeat, Ack = Packet(Fixture.Frame, 1), Packet(Fixture.Frame, 11)

    class Gateway(Fixture.Handler):
        def do_GET(self):
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.connection.settimeout(20)
            self.close_connection = True
            Url = f'ws://127.0.0.1:{Server.server_port}/'
            if self.path == '/api/v10/gateway/bot':
                assert self.headers['Authorization'] == 'Bot local_test_only'
                Server.Discovery += 1
                Info = {'url': Url, 'shards': Plan.Shards, 'session_start_limit': {
                    'total': 1000, 'remaining': 1000, 'reset_after': 3600000, 'max_concurrency': 4}}
                self.Reply(200, json.dumps(Info).encode())
                return
            assert self.path == '/?v=10&encoding=json'
            self.Upgrade()
            self.Send(Packet(Fixture.Frame, 10, {'heartbeat_interval': 60000}))
            Op, Payload = self.ReadFrame()
            Auth = json.loads(Payload)
            assert Op == 1 and Auth['op'] == 2 and Auth['d']['intents'] == 513
            assert Auth['d']['token'] == 'local_test_only' and not Auth['d'].get('compress')
            Id, Total = Auth['d'].get('shard', (0, 1))
            assert Total == Plan.Shards and 0 <= Id < Total
            with Lock:
                assert Id not in Server.Peers, 'Duplicate IDENTIFY'
                Server.Peers[Id] = self
            Owned = list(range(Id, 4, Total))
            Hello = dict(Ready, shard=[Id, Total], resume_gateway_url=Url, session_id=f'local-{Id}',
                         guilds=[{'id': Guilds[N], 'unavailable': True} for N in Owned])
            self.Send(Packet(Fixture.Frame, 0, Hello, 'READY', 1))
            for Seq, GuildIndex in enumerate(Owned, 2):
                self.Send(Packet(Fixture.Frame, 0, ServerGuild(GuildIndex), 'GUILD_CREATE', Seq))
            ReadyAll.wait()
            if Id == 0:
                try:
                    self.MeasureLoad()
                finally:
                    Finish.set()
            elif not Finish.wait(45):
                raise TimeoutError('Shard zero did not finish')
            while True:
                Op, Payload = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Payload))
                    with Lock:
                        Server.Retired += 1
                        if Server.Retired == Total:
                            Server.Closed = True
                            Server.ClosedAll.set()
                    return
                assert Op == 1 and json.loads(Payload)['op'] == 1
                self.Send(Ack)

        def Probe(self, Delivered):
            Expected = 1 + (4 + Delivered) // Plan.Shards
            for Peer in Server.Peers.values():
                Peer.Send(Heartbeat)
            for Peer in Server.Peers.values():
                while True:
                    Op, Payload = Peer.ReadFrame()
                    Beat = json.loads(Payload)
                    assert Op == 1 and Beat['op'] == 1
                    Peer.Send(Ack)
                    if Beat['d'] == Expected:
                        break

        def Stream(self, Count, Offset):
            Targets = [Server.Peers[N % Plan.Shards] for N in range(4)]
            Samples, Sent = [Server.Measure.Read()], []
            Start = Now()
            for Base in range(0, Count, 4):
                Group = Server.Wires[(Base + Offset) // 4]
                WaitUntil(Start + Plan.OffsetMs(Base))
                At = Now()
                Sent.append(At)
                for Target, Wire in zip(Targets, Group):
                    Target.Send(Wire)
                if At - Samples[-1].TimeMs >= 20:
                    Samples.append(Server.Measure.Read())
            WaitUntil(Start + Count * 1000 / Plan.Offered)
            self.Probe(Offset + Count)
            End = Now()
            Samples.append(Server.Measure.Read())
            Server.Start, Server.Elapsed = Start, End - Start
            Server.Samples, Server.Sent, Server.Rounds = Samples, Sent, []

        def MeasureLoad(self):
            assert len(Server.Peers) == Plan.Shards and Server.Discovery > 0
            assert Server.Connected.wait(timeout=5)
            time.sleep(.1)
            self.Probe(0)
            Server.IdleStart = Server.Measure.Read()
            time.sleep(Server.IdleSeconds)
            Server.IdleEnd = Server.Measure.Read()
            self.Stream(Plan.Warm, 0)
            time.sleep(.05)
            self.Stream(Plan.Count, Plan.Warm)
            time.sleep(.05)
            Server.Drained = Server.Measure.Read()
            Server.FinishAt = Now()
            Count = Plan.Count + Plan.Warm
            Last = dict(Message(Count + 1, 'Small'), content='Finish', guild_id=Guilds[0], channel_id=Channels[0])
            self.Send(Packet(Fixture.Frame, 0, Last, 'MESSAGE_CREATE', 2 + (Count + 4) // Plan.Shards))

    return Gateway
