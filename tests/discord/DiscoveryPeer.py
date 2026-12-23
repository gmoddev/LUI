"""Invalid discovery, transient recovery, eight live sockets and selected shard IDs."""
import json
import socket
import threading
import time


def Handler(Fixture, Peer):
    Discovery, Starts, Replies = [], [], []
    Lock = threading.Lock()

    class DiscoveryPeer(Peer.Handler(Fixture)):
        def do_GET(self):
            if self.path == '/api/v10/gateway/bot':
                assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
                Discovery.append(time.monotonic())
                Step = len(Discovery)
                if Step in (4, 5):
                    return self.Reply(401 if Step == 4 else 503, b'{"message":"DO_NOT_LOG"}')
                if Step == 6:
                    assert Discovery[-1] - Discovery[-2] >= .98
                Endpoint = f'ws://127.0.0.1:{self.server.server_port}'
                Total = 2 if Step == 7 else 8
                self.Reply(200, json.dumps({
                    'url': Endpoint + ('/redirect' if Step == 1 else '/'),
                    'shards': 12 if Step == 3 else 1,
                    'session_start_limit': {'remaining': Total, 'total': Total, 'reset_after': 60000,
                                            'max_concurrency': 0 if Step == 2 else 8},
                }).encode())
                return
            assert self.path == '/?v=10&encoding=json' and len(Discovery) in (6, 7)
            self.connection.settimeout(8)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.Upgrade()
            self.Send(self.Packet(10, {'heartbeat_interval': 60000}))
            Auth = self.Receive()
            assert Auth['op'] == 2 and Auth['d']['intents'] == 513 and Auth['d']['token'] == 'CANARY_TEST_TOKEN'
            Id, Count = Auth['d']['shard']
            if len(Discovery) == 6:
                assert Id in range(8) and Count == 8
            else:
                assert Id in (8, 31) and Count == 32
            with Lock:
                Starts.append(Id)
            Guild = str((Id + 3200) << 22)
            self.Send(self.Packet(0, {'session_id': f'session-{Id}', 'shard': [Id, Count], 'guilds': [{'id': Guild}],
                                      'user': {'id': '900', 'username': 'Local'}}, 'READY', 1))
            self.Send(self.Packet(0, {'id': str(Id + 100), 'guild_id': Guild, 'channel_id': str(Id + 10),
                                      'author': {'id': '99', 'username': 'Local'}, 'content': str(Id)},
                                  'MESSAGE_CREATE', 2))
            while True:
                Op, Payload = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Payload))
                    self.close_connection = True
                    return
                assert Op == 1 and json.loads(Payload)['op'] == 1
                self.Send(self.Packet(11))

        def do_POST(self):
            assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
            Data, _ = Peer.ReadRequest(self)
            Id = int(Data['content'])
            assert self.path == f'/api/v10/channels/{Id + 10}/messages'
            assert Data['message_reference']['message_id'] == str(Id + 100)
            with Lock:
                Replies.append(Id)
            self.Reply(200, b'{"ok":true}')

    DiscoveryPeer.Results = Discovery, Starts, Replies
    return DiscoveryPeer


def Validate(Server):
    Discovery, Starts, Replies = Server.RequestHandlerClass.Results
    assert len(Discovery) == 7 and sorted(Starts) == sorted(Replies) == [*range(8), 8, 31]
