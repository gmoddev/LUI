"""A local Discord Gateway plus REST endpoint. No Internet or account involved."""
import json
import socket
import time

from Counters import Now
from Workloads import Bot, Guild, Message, Packet, Ready


def WaitUntil(At):
    Remaining = (At - Now()) / 1000
    if Remaining > 0:
        time.sleep(Remaining)


def Handler(Fixture):
    class Gateway(Fixture.Handler):
        def do_GET(self):
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.connection.settimeout(8)
            self.close_connection = True
            Port = self.server.server_port
            Endpoint = f'ws://127.0.0.1:{Port}/'
            if self.path == '/ack':
                assert not self.server.Profile.Offered and not hasattr(self.server, 'AckReader')
                # During bursts the Gateway worker reads this connection
                # directly. The last handler in each group sends its count.
                self.server.AckReader = self
                self.Upgrade()
                if not self.server.CloseAck.wait(95):
                    raise TimeoutError('No end of stream')
                Op, Payload = self.ReadFrame()
                assert Op == 8
                self.Send(Fixture.Frame(8, Payload))
                self.server.AckClosed.set()
                return
            if self.path == '/api/v10/gateway/bot':
                assert self.headers['Authorization'] == 'Bot local_test_only'
                Info = {'url': Endpoint, 'shards': 1, 'session_start_limit': {
                    'total': 1000, 'remaining': 1000, 'reset_after': 3600000, 'max_concurrency': 1}}
                self.Reply(200, json.dumps(Info).encode())
                return
            assert self.path == '/?v=10&encoding=json', self.path
            self.server.Connections += 1
            assert self.server.Connections == 1, 'Unexpected reconnect'
            self.Upgrade()
            self.Send(Packet(Fixture.Frame, 10, {'heartbeat_interval': 60000}))
            Op, Payload = self.ReadFrame()
            Auth = json.loads(Payload)
            assert Op == 1 and Auth['op'] == 2 and Auth['d']['intents'] == 513
            assert Auth['d']['token'] == 'local_test_only' and not Auth['d'].get('compress')
            self.Send(Packet(Fixture.Frame, 0, dict(Ready, resume_gateway_url=Endpoint), 'READY', 1))
            self.Send(Packet(Fixture.Frame, 0, Guild, 'GUILD_CREATE', 2))
            self.Probe, self.Ack = Packet(Fixture.Frame, 1), Packet(Fixture.Frame, 11)
            self.server.Connected.wait(5)
            Measure = self.server.Measure
            time.sleep(0.1)
            self.Send(self.Probe)
            self.Beat()
            self.server.IdleStart = Measure.Read()
            time.sleep(self.server.IdleSeconds)
            self.server.IdleEnd = Measure.Read()
            self.Stream(False)
            time.sleep(0.05)
            self.Stream(True)
            # A heartbeat confirms protocol progress, not the downstream
            # listener. Allow the final deferred handlers to drain before
            # requesting the timestamp dump, outside the streaming interval.
            time.sleep(0.05)
            self.server.Drained = Measure.Read()
            self.server.CloseAck.set()
            self.server.FinishAt = Now()
            Index = self.server.Profile.Warm + self.server.Profile.Count + 1
            Finish = dict(Message(Index, 'Small'), content='Finish')
            self.Send(Packet(Fixture.Frame, 0, Finish, 'MESSAGE_CREATE', Index + 2))
            while True:
                Op, Payload = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Payload))
                    self.server.Closed = True
                    return
                assert Op == 1 and json.loads(Payload)['op'] == 1
                self.Send(self.Ack)

        def Beat(self):
            Op, Payload = self.ReadFrame()
            Asserted = json.loads(Payload)
            assert Op == 1 and Asserted['op'] == 1
            self.Send(self.Ack)
            return Asserted['d']

        def Stream(self, Measured):
            Server, Plan = self.server, self.server.Profile
            Count = Plan.Count if Measured else Plan.Warm
            Offset = Plan.Warm if Measured else 0
            Samples, Sent, Rounds = [Server.Measure.Read()], [], []
            Start = Now()
            for Index in range(0, Count, Plan.Batch):
                Wire = Server.Wires[(Offset + Index) // Plan.Batch]
                if Plan.Offered:
                    WaitUntil(Start + Plan.OffsetMs(Index))
                At = Now()
                Sent.append(At)
                self.Send(Wire)
                if not Plan.Offered:
                    Op, Payload = Server.AckReader.ReadFrame()
                    Rounds.append(Now() - At)
                    assert Op == 1 and Payload == str(Offset + Index + Plan.Batch).encode(), 'Invalid batch receipt'
                if At - Samples[-1].TimeMs >= 20:
                    Samples.append(Server.Measure.Read())
            if Plan.Offered and Count:
                WaitUntil(Start + 1000 * Count / Plan.Offered)
                self.Send(self.Probe)
                self.Beat()
                if Plan.Name == 'Reply':
                    with Server.Returned:
                        assert Server.Returned.wait_for(lambda: len(Server.Posts) == Count + Offset, timeout=3)
            End = Now()
            Samples.append(Server.Measure.Read())
            if Measured:
                Server.Start = Start
                Server.Elapsed = End - Start
                Server.Samples, Server.Sent = Samples, Sent
                Server.Rounds = Rounds

        def do_POST(self):
            At = Now()
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            assert self.path == '/api/v10/channels/18/messages', self.path
            assert self.headers['Authorization'] == 'Bot local_test_only'
            Data = json.loads(self.Exact(int(self.headers['Content-Length'])))
            assert Data['content'] == 'Pong!' and Data['allowed_mentions']['parse'] == []
            assert Data['allowed_mentions']['replied_user'] is False
            Ref = int(Data['message_reference']['message_id'])
            Response = dict(Message(Ref + 100000, 'Small'), author=Bot, content='Pong!',
                            message_reference=Data['message_reference'])
            self.Reply(200, json.dumps(Response).encode())
            with self.server.Returned:
                assert Ref not in self.server.Posts
                self.server.Posts[Ref] = At
                self.server.Returned.notify_all()

    return Gateway
