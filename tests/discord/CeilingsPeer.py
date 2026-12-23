"""Only the two warmup requests may reach the wire."""


def Handler(Fixture, Peer):
    class Ceilings(Peer.Handler(Fixture)):
        def do_GET(self):
            assert self.path == '/api/v10/users/@me'
            assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
            self.server.Requests.append(self.path)
            self.Reply(200, b'{"id":"1"}')

        def do_POST(self):
            raise AssertionError('Canceled request reached the network')

    return Ceilings


def Validate(Server):
    assert len(Server.Requests) == 2
