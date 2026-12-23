"""Stateful local guild event, sticker upload and audit log routes."""
from email.parser import BytesParser
from email.policy import default
import json
import socket

User = {'id': '43', 'username': 'Local'}
Audit = {'guild_id': '19', 'id': '61', 'user_id': '43', 'target_id': '18', 'action_type': 11, 'reason': 'Rename',
         'changes': [{'key': 'name', 'old_value': 'From', 'new_value': 'To'}]}
Voice = {'id': '51', 'guild_id': '19', 'name': 'Meetup', 'privacy_level': 2, 'entity_type': 2, 'channel_id': '18',
         'entity_metadata': None, 'scheduled_start_time': '2029-02-18T16:00:00Z', 'status': 1, 'user_count': 3}
Stage = dict(Voice, id='52', entity_type=1)
Subscription = {'guild_id': '19', 'guild_scheduled_event_id': '51', 'user_id': '43'}
Sticker = {'id': '71', 'name': 'Test', 'format_type': 1, 'tags': 'wave', 'description': None}
Base = '/guilds/19/scheduled-events'
Stickers = '/guilds/19/stickers'


def Handler(Fixture, Peer):
    Items = {}

    class Events(Peer.Handler(Fixture)):
        def do_GET(self):
            if self.path.startswith('/api/v10/'):
                return self.Resource()
            assert self.path == '/?v=10&encoding=json'
            self.connection.settimeout(9)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.Upgrade()
            self.Send(self.Packet(10, {'heartbeat_interval': 60000}))
            assert self.Receive()['d']['intents'] == 65541
            self.Send(self.Packet(0, {'session_id': 'events', 'user': dict(User, id='101'), 'guilds': [{'id': '19'}]},
                                  'READY', 1))
            for Number, (Name, Data) in enumerate([
                ('GUILD_AUDIT_LOG_ENTRY_CREATE', Audit),
                ('GUILD_SCHEDULED_EVENT_CREATE', Voice),
                ('GUILD_SCHEDULED_EVENT_UPDATE', dict(Voice, status=2)),
                ('GUILD_SCHEDULED_EVENT_DELETE', Stage),
                ('GUILD_SCHEDULED_EVENT_USER_ADD', Subscription),
                ('GUILD_SCHEDULED_EVENT_USER_REMOVE', Subscription),
            ], start=2):
                self.Send(self.Packet(0, Data, Name, Number))
            while True:
                Op, Data = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Data))
                    self.close_connection = True
                    return
                assert Op == 1 and json.loads(Data)['op'] == 1
                self.Send(self.Packet(11))

        def Resource(self):
            assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
            Reason = self.headers.get('X-Audit-Log-Reason')
            Path = self.path[len('/api/v10'):]
            Method = self.command
            if Path == Stickers and Method == 'POST':
                ContentType = self.headers['Content-Type']
                Body = self.Exact(int(self.headers['Content-Length']))
                Message = BytesParser(policy=default).parsebytes(b'Content-Type: ' + ContentType.encode() + b'\r\n\r\n' + Body)
                Form = {Part.get_param('name', header='content-disposition'): Part for Part in Message.iter_parts()}
                assert Reason == 'Test%20upload' and Form['file'].get_filename() == 'test.png'
                assert Form['file'].get_content_type() == 'image/png'
                assert {Key: Part.get_payload(decode=True) for Key, Part in Form.items()} == {
                    'file': b'local\0sample', 'tags': b'wave', 'name': b'Example', 'description': b''}
                return self.Reply(200, json.dumps(dict(Sticker, id='72', name='Example')).encode())
            Data, _ = Peer.ReadRequest(self)
            if Path == '/guilds/19/audit-logs?limit=4&user_id=43&action_type=11&before=65':
                assert Method == 'GET'
                Result = {'users': [User], 'audit_log_entries': [Audit]}
            elif Path == Base + '?with_user_count=true' and Method == 'GET':
                Result = [Voice, Stage]
            elif Path == Base + '/51?with_user_count=true' and Method == 'GET':
                Result = Voice
            elif Path == Base + '/51/users?limit=2&after=22' and Method == 'GET':
                Result = [{'guild_scheduled_event_id': '51', 'user': User}]
            elif Path == Base and Method == 'POST':
                assert Data['privacy_level'] == 2 and Data['scheduled_start_time'] == Voice['scheduled_start_time']
                if Data['entity_type'] == 2:
                    assert Data['name'] == 'Demo' and Data['channel_id'] == '18' and 'entity_metadata' not in Data
                    Key = '53'
                else:
                    assert Data['entity_type'] == 3 and Data['entity_metadata'] == {'location': 'Park'}
                    assert Data['scheduled_end_time'] == '2029-02-18T17:00:00Z' and 'channel_id' not in Data
                    Key = '54'
                Result = Items[Key] = dict(Data, id=Key, guild_id='19', status=1)
            elif Path.startswith(Base + '/') and Method == 'PATCH':
                Key = Path.rsplit('/', 1)[-1]
                Item = Items[Key]
                if 'status' in Data:
                    assert (Key, Item['status'], Data['status']) in [('53', 1, 2), ('53', 2, 3), ('54', 1, 4)]
                    if Data['status'] == 2:
                        assert Reason == 'Manual'
                else:
                    assert Key == '54' and Data == {'entity_metadata': {'location': 'Lake'}, 'description': None}
                Item.update(Data)
                Result = Item
            elif Path == '/stickers/70' and Method == 'GET':
                Result = dict(Sticker, id='70', pack_id='85')
            elif Path == Stickers and Method == 'GET':
                Result = [Sticker]
            elif Path == Stickers + '/71' and Method == 'GET':
                Result = Sticker
            elif Path == Stickers + '/72' and Method == 'PATCH':
                assert Data == {'name': 'Wave', 'description': None}
                Result = dict(Sticker, id='72', **Data)
            elif Path == '/channels/18/messages' and Method == 'POST':
                assert Data['sticker_ids'] == ['72'] and not Data['allowed_mentions']['parse']
                Result = {'id': '92', 'author': User, 'channel_id': '18', 'content': '',
                          'sticker_items': [dict(Sticker, id='72', name='Wave')]}
            else:
                assert Method == 'DELETE' and Reason == 'Cleanup' and Path in (Base + '/52', Stickers + '/72')
                self.send_response(204)
                self.send_header('Connection', 'close')
                self.end_headers()
                self.close_connection = True
                return
            self.Reply(200, json.dumps(Result).encode())

        do_POST = do_DELETE = do_PATCH = Resource

    return Events
