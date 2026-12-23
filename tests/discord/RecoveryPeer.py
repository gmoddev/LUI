"""Invalidate only one session while the other shard continues to dispatch."""
import json
import socket
import threading
import time


def Handler(Fixture, Peer):
    Guilds = ['288230376151711745', '288230376155906049']
    Identified = [[], []]
    FirstReady = threading.Barrier(2, timeout=5)
    Invalidated = threading.Event()
    SecondReady = threading.Barrier(2, timeout=12)

    class Recovery(Peer.Handler(Fixture)):
        def Presence(self, Expected):
            while True:
                Payload = self.Receive()
                if Payload['op'] == 1:
                    self.Send(self.Packet(11))
                    continue
                assert Payload['op'] == 3 and Payload['d']['activities'][0]['name'] == Expected
                return

        def Guild(self, Id, Name, Channel):
            Data = {'id': Guilds[Id], 'name': Name, 'channels': [{'id': Channel, 'name': Name, 'type': 0}]}
            self.Send(self.Packet(0, Data, 'GUILD_CREATE', 2))

        def Message(self, Id, Channel, Content):
            Data = {'id': Channel, 'channel_id': Channel, 'guild_id': Guilds[Id], 'content': Content,
                    'author': {'id': '300', 'username': 'Local'}}
            self.Send(self.Packet(0, Data, 'MESSAGE_CREATE', 3))

        def do_GET(self):
            if self.path == '/api/v10/gateway/bot':
                assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
                self.Reply(200, json.dumps({'url': f'ws://127.0.0.1:{self.server.server_port}', 'shards': 2,
                    'session_start_limit': {'remaining': 3, 'total': 3, 'reset_after': 60000, 'max_concurrency': 2}}).encode())
                return
            assert self.path == '/?v=10&encoding=json'
            self.connection.settimeout(15)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.close_connection = True
            self.Upgrade()
            self.Send(self.Packet(10, {'heartbeat_interval': 60000}))
            Auth = self.Receive()
            assert Auth['op'] == 2 and Auth['d']['token'] == 'CANARY_TEST_TOKEN'
            Id, Count = Auth['d']['shard']
            assert Count == 2 and 0 <= Id <= 1
            Starts = Identified[Id]
            Starts.append(time.monotonic())
            assert len(Starts) <= Id + 1
            self.Send(self.Packet(0, {'session_id': f'Session-{Id}-{len(Starts)}', 'shard': [Id, Count],
                'guilds': [{'id': Guilds[Id]}], 'user': {'id': '1', 'username': 'Bot'}}, 'READY', 1))
            if len(Starts) == 1:
                self.Guild(Id, 'Second' if Id else 'First', str(100 + Id))
                self.Presence('1')
                FirstReady.wait()
                if Id:
                    self.Send(self.Packet(9, False))
                    Invalidated.set()
                    return
                assert Invalidated.wait(2)
                time.sleep(.15)
                self.Message(0, '100', 'alive')
            else:
                assert Id == 1 and Starts[1] - Starts[0] >= 5
            self.Presence('2')
            SecondReady.wait()
            if Id:
                self.Guild(1, 'Rejoined', '102')
                self.Message(1, '102', 'back')
            while True:
                Op, Body = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Body))
                    return
                assert Op == 1 and json.loads(Body)['op'] == 1
                self.Send(self.Packet(11))

    return Recovery
