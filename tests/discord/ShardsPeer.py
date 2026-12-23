"""Verify token budget, IDENTIFY buckets, shared routing and one independent resume."""
import json
import socket
import threading
import time

Guilds = ['9223372036858970112', '9223372036854775807', '9223372036854775808']


def Handler(Fixture, Peer):
    Requests, Starts = [], {}
    Lock = threading.Lock()
    AllUpdated = threading.Barrier(3, timeout=11)

    class Shards(Peer.Handler(Fixture)):
        def do_GET(self):
            if self.path == '/api/v10/gateway/bot':
                assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
                with Lock:
                    Requests.append(time.monotonic())
                    assert len(Requests) <= 2
                    if len(Requests) == 2:
                        assert Requests[1] - Requests[0] >= 0.98
                    Empty = len(Requests) == 1
                self.Reply(200, json.dumps({'url': f'ws://127.0.0.1:{self.server.server_port}', 'shards': 3,
                    'session_start_limit': {'remaining': 0 if Empty else 3, 'total': 3,
                                            'reset_after': 1000 if Empty else 60000, 'max_concurrency': 2}}).encode())
                return
            assert self.path == '/?v=10&encoding=json' and len(Requests) == 2
            self.connection.settimeout(15)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.Upgrade()
            self.Send(self.Packet(10, {'heartbeat_interval': 60000}))
            Auth = self.Receive()
            assert Auth['d']['token'] == 'CANARY_TEST_TOKEN'
            if Auth['op'] == 6:
                assert Auth['d']['session_id'] == 'session-1' and Auth['d']['seq'] == 3
                self.Send(self.Packet(0, {}, 'RESUMED', 4))
                self.Message(1, '99', 5)
            else:
                assert Auth['op'] == 2 and Auth['d']['intents'] == 513
                Id, Count = Auth['d']['shard']
                with Lock:
                    assert Id in range(3) and Id not in Starts and Count == 3
                    Starts[Id] = time.monotonic()
                    if Id == 2:
                        assert Starts[2] - Starts[0] >= 5 and abs(Starts[0] - Starts[1]) < 1.5
                self.Send(self.Packet(0, {'session_id': f'session-{Id}', 'shard': [Id, 3], 'guilds': [{'id': Guilds[Id]}],
                                          'user': {'id': '900', 'username': 'Local'}}, 'READY', 1))
                self.Send(self.Packet(0, {'id': Guilds[Id], 'name': f'Guild {Id}'}, 'GUILD_CREATE', 2))
                self.Message(Id, str(Id + 100), 3)
                Status = self.Receive()
                while Status['op'] == 1:
                    self.Send(self.Packet(11))
                    Status = self.Receive()
                assert Status['op'] == 3 and Status['d']['activities'][0]['name'] == 'Across shards'
                AllUpdated.wait()
                if Id == 1:
                    self.Send(self.Packet(7))
                    self.close_connection = True
                    return
            while True:
                Op, Payload = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Payload))
                    self.close_connection = True
                    return
                assert Op == 1 and json.loads(Payload)['op'] == 1
                self.Send(self.Packet(11))

        def Message(self, Id, Key, Sequence):
            self.Send(self.Packet(0, {'id': Key, 'guild_id': Guilds[Id], 'channel_id': '888',
                                      'author': {'id': '99', 'username': 'Local'}, 'content': str(Id)},
                                  'MESSAGE_CREATE', Sequence))

    return Shards
