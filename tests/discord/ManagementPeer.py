"""Stateful, loopback-only guild, cache and moderation tests."""
from datetime import datetime, timezone
import json
import socket
import threading

User = {'id': '123', 'username': 'Local', 'global_name': None}
Member = {'user': User, 'nick': 'Old', 'roles': ['20'], 'communication_disabled_until': None}
Other = dict(Member, user=dict(User, id='124'), nick=None, communication_disabled_until='2099-12-01T00:00:00.000000+00:00')
Extra = dict(Member, user=dict(User, id='125'), guild_id='19')
Roles = [{'id': '19', 'name': '@everyone', 'position': 0, 'permissions': '1088', 'color': 0},
         {'id': '20', 'name': 'Support', 'position': 1, 'permissions': '2048', 'colors': {'primary_color': 255}}]
Guild = {'id': '19', 'name': 'First', 'owner_id': '777', 'roles': Roles}
Channel = {'id': '18', 'type': 0, 'name': 'support', 'parent_id': '12', 'topic': 'Test', 'permission_overwrites': [
    {'type': 1, 'id': '123', 'allow': '0', 'deny': '64'}]}
Thread = {'id': '27', 'type': 12, 'guild_id': '19', 'parent_id': '18', 'name': 'Discussion'}
Role = {'id': '21', 'name': 'Helpers', 'position': 2, 'colors': {'primary_color': 0xabcdef}, 'permissions': '1099511627778'}


def Handler(Fixture, Peer):
    InFlight, Updated, Finish = threading.Event(), threading.Event(), threading.Event()

    class Management(Peer.Handler(Fixture)):
        def do_GET(self):
            if self.path.startswith('/api/'):
                return self.Resource()
            assert self.path == '/?v=10&encoding=json'
            self.connection.settimeout(10)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.Upgrade()
            self.Send(self.Packet(10, {'heartbeat_interval': 60000}))
            Auth = self.Receive()
            assert Auth['op'] == 2 and Auth['d']['intents'] == 3
            assert Auth['d']['shard'] == [1, 3]
            assert Auth['d']['presence'] == {'status': 'idle', 'since': 1000, 'afk': False,
                                             'activities': [{'type': 0, 'name': 'Test'}]}
            self.Send(self.Packet(0, {'user': dict(User, id='90', bot=True), 'guilds': [{}], 'session_id': 'guilds'},
                                  'READY', 1))
            UpdatedStatus = self.Receive()
            while UpdatedStatus['op'] == 1:
                self.Send(self.Packet(11))
                UpdatedStatus = self.Receive()
            assert UpdatedStatus == {'op': 3, 'd': {'status': 'dnd', 'since': None, 'afk': False,
                                                    'activities': [{'type': 3, 'name': 'Tickets'}]}}
            self.Send(self.Packet(0, dict(Guild, members=[Member, Other], member_count=2), 'GUILD_CREATE', 2))
            assert InFlight.wait(5)
            self.Send(self.Packet(0, Extra, 'GUILD_MEMBER_ADD', 3))
            self.Send(self.Packet(0, Extra, 'GUILD_MEMBER_REMOVE', 4))
            self.Send(self.Packet(0, dict(Guild, name='Second'), 'GUILD_UPDATE', 5))
            self.Send(self.Packet(0, dict(Member, guild_id='19', nick='Gateway'), 'GUILD_MEMBER_UPDATE', 6))
            assert Finish.wait(8)
            self.Send(self.Packet(0, {'id': '19', 'unavailable': True}, 'GUILD_DELETE', 7))
            while True:
                Op, Payload = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Payload))
                    self.close_connection = True
                    return
                assert Op == 1 and json.loads(Payload)['op'] == 1
                self.Send(self.Packet(11))

        def Resource(self):
            assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
            assert self.path.startswith('/api/v10/')
            Path = self.path[len('/api/v10'):]
            Size = int(self.headers.get('Content-Length', 0))
            Data = json.loads(self.Exact(Size)) if Size else None
            Reason = self.headers.get('X-Audit-Log-Reason')
            Result = self.Check(self.command, Path, Data, Reason)
            if Result is not None:
                return self.Reply(200, json.dumps(Result).encode())
            self.send_response(204)
            self.send_header('Connection', 'close')
            self.end_headers()
            self.close_connection = True

        def Check(self, Method, Path, Data, Reason):
            match Method, Path:
                case 'GET', '/users/@me':
                    Updated.set()
                    return User
                case 'GET', '/users/999':
                    Finish.set()
                    return dict(User, id='999')
                case 'GET', '/guilds/19?with_counts=true':
                    return dict(Guild, approximate_member_count=2)
                case 'GET', '/guilds/19/members/123':
                    InFlight.set()
                    assert Updated.wait(5)
                    return Member
                case 'GET', '/guilds/19/members?limit=2&after=99':
                    return [Member, Other]
                case 'GET', '/guilds/19/roles':
                    return Roles
                case 'POST', '/guilds/19/roles':
                    assert Reason == 'Setup'
                    assert Data == {'name': 'Helpers', 'permissions': '1099511627778', 'colors': {'primary_color': 0xabcdef},
                                    'hoist': True, 'mentionable': False}
                    return Role
                case 'PATCH', '/guilds/19/roles/21':
                    assert Data == {'name': 'Guides'}
                    return dict(Role, name='Guides')
                case 'DELETE', '/guilds/19/roles/21':
                    assert Reason == 'Cleanup'
                case 'PUT', '/guilds/19/members/123/roles/21':
                    assert Reason == 'Case%201'
                case 'DELETE', '/guilds/19/members/123/roles/21':
                    assert not Reason
                case 'PATCH', '/guilds/19/members/123':
                    if 'nick' in Data:
                        assert Data == {'nick': None if Reason == 'Clear' else 'New'}
                    elif Reason == 'Reason':
                        Expiration = datetime.fromisoformat(Data['communication_disabled_until'])
                        assert 50 < (Expiration - datetime.now(timezone.utc)).total_seconds() <= 61
                    else:
                        assert Data == {'communication_disabled_until': None}
                    return dict(Member, **Data)
                case 'DELETE', '/guilds/19/members/123':
                    assert Reason == 'Case%202'
                case 'PUT', '/guilds/19/bans/123':
                    assert Reason == 'Case%203' and Data == {'delete_message_seconds': 3600}
                case 'DELETE', '/guilds/19/bans/123':
                    assert Reason == 'Case%204'
                case 'PUT', '/guilds/19/bans/555':
                    assert Data == {'delete_message_seconds': 0}
                case 'GET', '/guilds/19/channels':
                    return [Channel]
                case 'POST', '/guilds/19/channels':
                    assert Reason == 'Case%201' and Data == {
                        'name': 'ticket', 'type': 0, 'parent_id': '12', 'rate_limit_per_user': 5, 'permission_overwrites': [
                            {'id': '19', 'type': 0, 'deny': '1024', 'allow': '0'},
                            {'id': '123', 'type': 1, 'allow': '1024', 'deny': '0'}]}
                    return dict(Data, id='25')
                case 'PATCH', '/channels/25':
                    assert Data == {'name': 'support', 'rate_limit_per_user': 0, 'parent_id': None}
                    return dict(Data, id='25', guild_id='19', type=0)
                case 'PUT', '/channels/25/permissions/123':
                    assert Reason == 'Allow' and Data == {'type': 1, 'allow': '2048', 'deny': '0'}
                case 'DELETE', '/channels/25/permissions/123':
                    assert Reason == 'Revoke'
                case 'DELETE', '/channels/25':
                    assert Reason == 'Resolved'
                    return dict(Channel, id='25')
                case 'POST', '/channels/18/threads':
                    assert Data == {'name': 'Discussion', 'auto_archive_duration': 60, 'type': 12, 'invitable': False}
                    return Thread
                case 'GET', '/channels/18/messages/77':
                    return {'id': '77', 'author': User, 'channel_id': '18', 'content': 'Post'}
                case 'POST', '/channels/18/messages/77/threads':
                    assert Data == {'name': 'Public'}
                    return dict(Thread, id='77', type=11)
                case 'POST', '/channels/26/threads':
                    assert Data['message']['content'] == 'Hello!' and Data['message']['allowed_mentions']['parse'] == []
                    assert Data['applied_tags'] == ['5', '6'] and Data['name'] == 'Feature' and 'type' not in Data
                    return dict(Thread, id='28', type=11)
                case ('PUT' | 'DELETE'), ('/channels/27/thread-members/@me' | '/channels/27/thread-members/123'):
                    assert Data is None
                case 'PATCH', '/channels/27':
                    assert Data == {'archived': True, 'locked': True}
                    return dict(Thread, thread_metadata=Data)
                case _:
                    raise AssertionError((Method, Path))

        do_POST = do_PUT = do_DELETE = do_PATCH = Resource
    return Management
