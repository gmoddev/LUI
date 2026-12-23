"""Real HTTP completion after a Gateway update must not regress cached state."""
import json
import socket
import threading

Room = {'id': '18', 'guild_id': '100', 'type': 0, 'name': 'Initial', 'permission_overwrites': []}
Thread = {'id': '19', 'guild_id': '100', 'type': 11, 'name': 'Thread', 'parent_id': '18'}


def Handler(Fixture, Peer):
    Pending = threading.Event()
    Steps = [threading.Event() for _ in range(5)]

    class Channels(Peer.Handler(Fixture)):
        def do_GET(self):
            if self.path == '/api/v10/channels/18':
                Pending.set()
                assert Steps[1].wait(4)
                return self.Reply(200, json.dumps(Room).encode())
            if self.path == '/api/v10/channels/22':
                return self.Reply(200, json.dumps(dict(Room, id='22')).encode())
            if self.path.startswith('/api/v10/users/'):
                Steps[int(self.path.rsplit('/', 1)[-1])].set()
                return self.Reply(200, b'{}')
            assert self.path == '/?v=10&encoding=json'
            self.connection.settimeout(9)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.Upgrade()
            self.Send(self.Packet(10, {'heartbeat_interval': 60000}))
            assert self.Receive()['op'] == 2
            self.Send(self.Packet(0, {'session_id': 'channels', 'user': {'id': '101', 'username': 'Local'},
                                      'guilds': [{'id': '100'}]}, 'READY', 1))
            self.Send(self.Packet(0, {'id': '100', 'channels': [Room], 'threads': [Thread]}, 'GUILD_CREATE', 2))
            assert Pending.wait(4)
            self.Send(self.Packet(0, dict(Room, name='Current'), 'CHANNEL_UPDATE', 3))
            assert Steps[2].wait(4)
            self.Send(self.Packet(0, {'guild_id': '100', 'channel_ids': ['18'],
                                      'threads': [dict(Thread, id='20', name='Synced')]}, 'THREAD_LIST_SYNC', 4))
            self.Send(self.Packet(0, dict(Room, id='21', name='Newcomer'), 'CHANNEL_CREATE', 5))
            assert Steps[3].wait(4)
            self.Send(self.Packet(0, {'guild_id': '100', 'id': '21'}, 'CHANNEL_DELETE', 6))
            assert Steps[4].wait(4)
            self.Send(self.Packet(0, {'id': '100'}, 'GUILD_DELETE', 7))
            while True:
                Op, Data = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Data))
                    self.close_connection = True
                    return
                assert Op == 1 and json.loads(Data)['op'] == 1
                self.Send(self.Packet(11))

        def do_PATCH(self):
            assert self.path == '/api/v10/channels/22'
            assert Peer.ReadRequest(self)[0]['name'] == 'Renamed'
            self.Reply(200, json.dumps(dict(Room, id='22', name='Renamed')).encode())

        def do_PUT(self):
            assert self.path == '/api/v10/channels/22/permissions/123'
            assert Peer.ReadRequest(self)[0]['allow'] == '1024'
            self.Reply(200, b'{}')

    return Channels
