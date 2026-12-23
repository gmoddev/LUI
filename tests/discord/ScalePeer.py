"""Stress the full REST queue, token budget, per-resource ordering and interaction reserve."""
import threading
import time


def Handler(Fixture, Peer):
    Timings = []
    Sequence, Attempts = {}, {}
    Interaction = []
    Busy = set()
    Lock = threading.Lock()
    Together = threading.Barrier(8, timeout=5)

    class Scale(Peer.Handler(Fixture)):
        def Resource(self):
            Started = time.monotonic()
            assert self.path.startswith('/api/v10/')
            Path = self.path[len('/api/v10'):]
            Anonymous = Path == '/interactions/9/local/callback'
            with Lock:
                assert Path not in Busy, 'Overlapping requests in one resource lane'
                Busy.add(Path)
                if Anonymous:
                    Interaction.append(Started)
                else:
                    Timings.append(Started)
                First = len(Interaction) + len(Timings) <= 8
                Attempts.setdefault(Path, []).append(Started)
                Attempt = len(Attempts[Path])
            if First:
                Together.wait()
            Headers, Status, Body = {}, 200, b'{"ok":true}'
            if Anonymous:
                assert 'Authorization' not in self.headers and Peer.ReadRequest(self)[0] == {'type': 5}
            else:
                assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
                Number = int(Path.split('/')[2])
                if Path.startswith('/channels/'):
                    assert self.command == 'POST'
                    if Number <= 6:
                        Data, Files = Peer.ReadRequest(self)
                        assert Files['large.bin'] == bytes(810000) and Data['attachments'][0]['id'] == 0
                    else:
                        Data, _ = Peer.ReadRequest(self)
                        Next = Sequence.get(Number, Number - 9)
                        assert Data['seq'] == Next, 'FIFO violation or duplicate'
                        if Number == 10 and Attempt == 1:
                            Status = 429
                            Body = b'{"retry_after":0.15}'
                        else:
                            Sequence[Number] = Next + 41
                            if Number == 11 and Attempt == 1:
                                Headers.update({'X-RateLimit-Remaining': '0', 'X-RateLimit-Reset-After': '0.18'})
                elif Path == '/guilds/70' and Attempt == 1:
                    Status, Body = 429, b'not JSON'
                    Headers['Retry-After'] = '0.12'
                elif Path == '/guilds/72':
                    Status, Body = 429, b'{"retry_after":0.07}'
                else:
                    assert Path in ('/guilds/70', '/guilds/71', '/guilds/74')
            with Lock:
                Busy.remove(Path)
            self.send_response(Status)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(Body)))
            self.send_header('Connection', 'close')
            for Key, Value in Headers.items():
                self.send_header(Key, Value)
            self.end_headers()
            self.wfile.write(Body)
            self.close_connection = True

        do_POST = do_GET = Resource

    Scale.Results = Timings, Sequence, Attempts, Interaction, Busy
    return Scale


def Validate(Server):
    Times, Sequence, Attempts, Interaction, Busy = Server.RequestHandlerClass.Results
    Times.sort()
    assert len(Times) == 260 and len(Interaction) == 1 and not Busy, (len(Times), len(Interaction))
    assert Interaction[0] <= Times[7] and len(Sequence) == 41
    for Number in range(10, 51):
        assert Sequence[Number] == Number - 9 + 246
    for Path, Count, Minimum in [('/channels/10/messages', 7, .145), ('/channels/11/messages', 6, .175),
                                 ('/guilds/70', 2, .115), ('/guilds/72', 3, .065)]:
        Starts = Attempts[Path]
        assert len(Starts) == Count and Starts[1] - Starts[0] >= Minimum
        if Path == '/guilds/72':
            assert Starts[2] - Starts[1] >= Minimum
    # These are times at the peer. Small differences from the client's start
    # times are expected due to TCP connection and thread scheduling.
    Shortest = min(End - Begin for Begin, End in zip(Times, Times[50:]))
    assert Shortest >= .9, Shortest
    print(f'[Discord:Scale] Checked {len(Times)} authenticated attempts, shortest 51-start span {Shortest:.3f}s')
