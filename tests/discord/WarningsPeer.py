"""The same soft marks warn once per crossing, with no refused HTTP requests."""


def Handler(Fixture, Peer):
    class Warnings(Peer.Handler(Fixture)):
        def do_POST(self):
            assert self.path == '/api/v10/channels/18/messages'
            assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
            Data, _ = Peer.ReadRequest(self)
            assert Data['content'] == 'x' * 80
            self.server.Requests.append(self.path)
            self.Reply(200, b'{}')

    return Warnings


def Validate(Server):
    assert len(Server.Requests) == 10
