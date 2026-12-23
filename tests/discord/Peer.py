"""Scripted Discord peer. Never receives a real credential."""
import json
import socket
import time


def Handler(Fixture):
    class DiscordPeer(Fixture.Handler):
        def Packet(self, Op, Data=None, Name=None, Seq=None):
            Value = {'op': Op, 'd': Data}
            if Name:
                Value.update(t=Name, s=Seq)
            Payload = json.dumps(Value, separators=(',', ':')).encode()
            return Fixture.Frame(1, Payload)

        def Receive(self):
            Op, Payload = self.ReadFrame()
            assert Op == 1
            return json.loads(Payload)

        def AwaitBeat(self, Seq):
            while True:
                Beat = self.Receive()
                assert Beat['op'] == 1
                self.Send(self.Packet(11))
                if Beat['d'] == Seq:
                    return

        def do_GET(self):
            assert self.path == '/?v=10&encoding=json'
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.connection.settimeout(5)
            self.Upgrade()
            Interval = 100 if self.server.Fatal and self.server.Connections == 0 else 60000
            self.Send(self.Packet(10, {'heartbeat_interval': Interval}))
            Auth = self.Receive()
            assert Auth['d']['token'] == 'CANARY_TEST_TOKEN'
            if self.server.Fatal:
                self.server.Connections += 1
                if self.server.Connections == 1:
                    assert Auth['op'] == 2
                    self.Send(self.Packet(0, {'user': {'id': '1', 'username': 'Test'}, 'guilds': [],
                                              'session_id': 'stale'}, 'READY', 1))
                    assert self.Receive()['op'] == 1
                    # Withhold the ACK. A zombie connection must be canceled.
                    try:
                        assert self.connection.recv(1) == b''
                    except ConnectionResetError:
                        pass
                    self.close_connection = True
                    return
                if self.server.Connections == 2:
                    assert Auth['op'] == 6 and Auth['d']['session_id'] == 'stale'
                    self.Send(self.Packet(9, False))
                    self.close_connection = True
                    return
                assert self.server.Connections == 3 and Auth['op'] == 2
                self.Send(Fixture.Frame(8, (4014).to_bytes(2, 'big')))
                self.close_connection = True
                return
            if self.server.Connections == 0:
                self.server.Connections += 1
                assert Auth['op'] == 2 and Auth['d']['intents'] == 513
                self.Send(self.Packet(0, {'user': {'id': '9007199254740993', 'username': 'Test'},
                    'guilds': [{}], 'session_id': 'resume-id', 'resume_gateway_url': 'wss://gateway.discord.gg.invalid'},
                    'READY', 1) + self.Packet(1))
                self.AwaitBeat(1)
                self.Send(self.Packet(7))
                self.close_connection = True
                return
            assert self.server.Connections == 1
            self.server.Connections += 1
            assert Auth['op'] == 6 and Auth['d']['session_id'] == 'resume-id' and Auth['d']['seq'] == 1
            Message = {'id': '9007199254740995', 'channel_id': '18', 'guild_id': '19', 'content': '!ping',
                       'author': {'id': '9007199254740994', 'bot': False, 'username': 'Test'}}
            BotMessage = dict(Message, author=dict(Message['author'], bot=True))
            Command = {'id': '20', 'type': 2, 'token': 'command_token', 'application_id': '90', 'data': {'name': 'ping'}}
            Slow = dict(Command, id='21', token='slow_token', data={'name': 'slow'})
            self.Send(self.Packet(0, {}, 'RESUMED', 2) + self.Packet(0, BotMessage, 'MESSAGE_CREATE', 3)
                      + self.Packet(0, Message, 'MESSAGE_CREATE', 4) + self.Packet(0, Command, 'INTERACTION_CREATE', 5)
                      + self.Packet(0, Slow, 'INTERACTION_CREATE', 6))
            assert self.server.Replied.wait(4)
            assert self.server.Command.wait(4)
            assert self.server.Followed.wait(4)
            if self.server.Padding:
                Message['embeds'] = [{'description': 'x' * self.server.Padding}]
            # Limit to eight outstanding data frames. A server-requested heartbeat
            # carrying the last sequence number acknowledges each complete batch.
            for Base in range(0, 1024, 8):
                Wire = b''.join(self.Packet(0, dict(Message, content='Payload', id=str(Index)),
                                            'MESSAGE_CREATE', Index + 6) for Index in range(Base + 1, Base + 9))
                self.server.WireBytes += len(Wire)
                Start = time.perf_counter()
                self.Send(Wire + self.Packet(1))
                self.AwaitBeat(Base + 14)
                self.server.Latencies.append((time.perf_counter() - Start) * 1000)
            Op, Payload = self.ReadFrame()
            assert Op == 8
            self.Send(Fixture.Frame(8, Payload))
            self.close_connection = True

        def do_PATCH(self):
            assert self.path == '/api/v10/webhooks/90/slow_token/messages/@original'
            assert 'Authorization' not in self.headers
            Data = json.loads(self.Exact(int(self.headers['Content-Length'])))
            assert Data['content'] == 'Done'
            self.Reply(200, b'{}')

        def do_POST(self):
            Data = json.loads(self.Exact(int(self.headers['Content-Length'])))
            if self.path == '/api/v10/applications/9007199254740993/guilds/19/commands':
                assert Data['name'] == 'ping' and self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
                self.Reply(200, b'{"name":"ping"}')
                return
            if self.path == '/api/v10/webhooks/90/slow_token':
                assert 'Authorization' not in self.headers and Data['content'] == 'More' and Data['flags'] == 64
                self.Reply(200, b'{}')
                self.server.Followed.set()
                return
            if self.path in ('/api/v10/interactions/20/command_token/callback', '/api/v10/interactions/21/slow_token/callback'):
                assert 'Authorization' not in self.headers and Data['data']['flags'] == 64
                assert Data['type'] == (5 if 'slow_token' in self.path else 4)
                self.send_response(204)
                self.send_header('Connection', 'close')
                self.end_headers()
                self.close_connection = True
                if Data['type'] == 4:
                    self.server.Command.set()
                return
            assert self.path == '/api/v10/channels/18/messages'
            assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
            assert Data['allowed_mentions'] == {'parse': [], 'replied_user': False}
            assert Data['message_reference']['message_id'] == '9007199254740995'
            assert Data['content'] == 'Pong!'
            if not self.server.First:
                self.server.First = time.monotonic()
                self.Reply(429, b'{"global":true,"retry_after":0.08}')
            else:
                assert time.monotonic() - self.server.First >= 0.075
                self.Reply(200, b'{"id":"9007199254740996"}')
                self.server.Replied.set()

    return DiscordPeer
