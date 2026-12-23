"""A host admission refusal is retryable. An uncertain write must not be replayed."""
import threading
import time


def Handler(Fixture, Peer):
    Busy = threading.Barrier(8, timeout=5)

    class Pressure(Peer.Handler(Fixture)):
        def do_GET(self):
            assert self.path == '/busy' and 'Authorization' not in self.headers
            Busy.wait()
            time.sleep(.17)
            self.Reply(200, b'{}')

        def do_POST(self):
            assert self.path == '/api/v10/channels/18/messages' and self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
            Text = Peer.ReadRequest(self)[0]['content']
            self.server.Requests.append(Text)
            if Text == 'Uncertain':
                self.close_connection = True  # Accepted, but no response.
                return
            assert Text == 'Accepted'
            return self.Reply(200, b'{"ok":true}')

    return Pressure


def Validate(Server):
    assert Server.Requests == ['Accepted', 'Uncertain']
