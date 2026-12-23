"""Synthetic command, component, resource and REST assertions."""
import json
import socket
from email.parser import BytesParser
from email.policy import default

User = {'id': '123', 'username': 'Local', 'global_name': 'Owner'}
Message = {'id': '201', 'channel_id': '18', 'guild_id': '19', 'author': User, 'content': 'Hello'}


def Events():
    yield 'MESSAGE_CREATE', Message
    yield 'MESSAGE_CREATE', dict(Message, id='202')
    yield 'MESSAGE_UPDATE', {'id': '201', 'channel_id': '18', 'content': 'Changed'}
    yield 'MESSAGE_DELETE', {'id': '202', 'channel_id': '18'}
    Reaction = {'channel_id': '18', 'message_id': '201', 'guild_id': '19', 'user_id': '123'}
    yield 'MESSAGE_REACTION_ADD', dict(Reaction, emoji={'id': None, 'name': '🧪'})
    yield 'MESSAGE_REACTION_REMOVE', dict(Reaction, emoji={'id': '333', 'name': 'custom'})
    Inputs = [{'name': 'target', 'type': 6, 'value': '333'}, {'name': 'task', 'type': 3, 'value': 'Check code'},
              {'name': 'notify', 'type': 5, 'value': False}, {'name': 'priority', 'type': 4, 'value': 3}]
    Command = {'name': 'assign', 'options': [{'type': 2, 'name': 'issue', 'options': [
        {'type': 1, 'name': 'to', 'options': Inputs}]}], 'resolved': {'users': {'333': dict(User, id='333')}}}
    for Key, (Kind, Value) in enumerate([
        (2, Command),
        (4, {'name': 'assign', 'options': [{'type': 3, 'name': 'task', 'value': 'Ch', 'focused': True}]}),
        (3, {'component_type': 2, 'custom_id': 'confirm'}),
        (3, {'component_type': 2, 'custom_id': 'edit:123'}),
        (3, {'component_type': 3, 'custom_id': 'region', 'values': ['us']}),
        (5, {'custom_id': 'feedback', 'components': [
            {'type': 18, 'component': {'type': 4, 'custom_id': 'note', 'value': 'Looks good'}},
            {'type': 1, 'components': [{'type': 4, 'custom_id': 'old', 'value': 'Legacy'}]}]}),
        (2, {'type': 2, 'name': 'Inspect item', 'target_id': '333', 'resolved': {'users': {'333': dict(User, id='333')}}}),
        (2, {'type': 3, 'name': 'Inspect item', 'target_id': '201', 'resolved': {'messages': {'201': Message}}}),
    ], start=1):
        Event = {'id': str(Key), 'type': Kind, 'token': 'fake_' + str(Key), 'application_id': '90',
                 'member': {'user': User}, 'data': Value, 'channel_id': '18', 'guild_id': '19'}
        if Kind == 3:
            Event['message'] = {'id': '205'}
        yield 'INTERACTION_CREATE', Event


def Verify(Key, Body):
    assert Body['type'] == (4, 8, 7, 9, 6, 4, 4, 4)[Key - 1]
    Data = Body.get('data')
    if Key == 1:
        Buttons = Data['components'][0]['components']
        assert Buttons[0] == {'style': 3, 'type': 2, 'custom_id': 'confirm', 'label': 'Confirm'}
        assert Buttons[1]['style'] == 5 and Buttons[1]['url'] == 'https://example.com'
        assert Data['flags'] == 64 and not Data['allowed_mentions']['parse']
    elif Key == 2:
        assert Data['choices'] == [{'name': 'Check code', 'value': 'Check code'}]
    elif Key == 3:
        assert Data['components'] == [] and Data['embeds'] == [] and Data['content'] == 'Done'
    elif Key == 4:
        Label = Data['components'][0]
        assert Label['type'] == 18 and Label['component']['style'] == 2 and Label['component']['max_length'] == 100
    elif Key == 5:
        assert Data is None
    elif Key == 6:
        assert Data['content'] == 'Thanks!' and Data['flags'] == 64
    elif Key in (7, 8):
        assert Data['content'] == ('User' if Key == 7 else 'Message') and Data['flags'] == 64


def ReadRequest(Request):
    Size = int(Request.headers.get('Content-Length', 0))
    ContentType = Request.headers.get('Content-Type', '')
    Files = {}
    if ContentType.startswith('multipart/form-data'):
        Mime = BytesParser(policy=default).parsebytes(
            b'Content-Type: ' + ContentType.encode() + b'\r\n\r\n' + Request.Exact(Size))
        Parts = list(Mime.iter_parts())
        assert Parts[0].get_param('name', header='content-disposition') == 'payload_json'
        Data = json.loads(Parts[0].get_payload(decode=True))
        for Index, Part in enumerate(Parts[1:]):
            assert Part.get_param('name', header='content-disposition') == f'files[{Index}]'
            Files[Part.get_filename()] = Part.get_payload(decode=True)
    else:
        Data = json.loads(Request.Exact(Size)) if Size else None
    return Data, Files


def Handler(Fixture, Peer):
    class Api(Peer.Handler(Fixture)):
        def do_GET(self):
            if self.path.startswith('/api/'):
                return self.Resource()
            assert self.path == '/?v=10&encoding=json'
            self.connection.settimeout(10)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.Upgrade()
            self.Send(self.Packet(10, {'heartbeat_interval': 60000}))
            Auth = self.Receive()
            assert Auth['op'] == 2 and Auth['d']['intents'] == 1537
            self.Send(self.Packet(0, {'user': dict(User, id='90', bot=True), 'guilds': [{}], 'session_id': 'api'},
                                  'READY', 1))
            for Seq, (Name, Data) in enumerate(Events(), start=2):
                self.Send(self.Packet(0, Data, Name, Seq))
                if Seq == 7:
                    self.Send(self.Packet(1))
                    self.AwaitBeat(Seq)
            while True:
                Op, Payload = self.ReadFrame()
                if Op == 8:
                    self.Send(Fixture.Frame(8, Payload))
                    self.close_connection = True
                    return
                assert Op == 1 and json.loads(Payload)['op'] == 1
                self.Send(self.Packet(11))

        def Resource(self):
            assert self.path.startswith('/api/v10/')
            assert self.headers['User-Agent'] == 'DiscordBot (https://github.com/gmoddev/LUI, 0.5.0)'
            Path = self.path[len('/api/v10'):]
            Key = (self.command, Path)
            Data, Files = ReadRequest(self)
            Result = None
            if Path.startswith(('/interactions/', '/webhooks/')):
                assert 'Authorization' not in self.headers
                if Path.startswith('/interactions/'):
                    Index = int(Path.split('/')[2])
                    assert Key == ('POST', f'/interactions/{Index}/fake_{Index}/callback')
                    if Index == 6:
                        assert Files == {'note.txt': b'Hi!'} and Data['data']['attachments'][0]['id'] == 0
                    Verify(Index, Data)
                elif Key == ('GET', '/webhooks/91/test_hook'):
                    Result = {'id': '91'}
                else:
                    assert Key == ('DELETE', '/webhooks/90/fake_5/messages/@original')
            else:
                assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
                if Key == ('GET', '/users/@me?Key=a%20%2F%2B%3F%26&Limit=5&WithCounts=true'):
                    Result = User
                elif Key == ('GET', '/users/999'):
                    return self.Reply(404, b'{"message":"DO_NOT_LOG"}')
                elif Key == ('PATCH', '/guilds/19'):
                    assert self.headers['X-Audit-Log-Reason'] == 'a%20%26%20b%2F%2B' and Data == {'name': 'A'}
                elif Key == ('GET', '/users/123'):
                    Result = User
                elif Key == ('GET', '/channels/18'):
                    Result = {'id': '18', 'name': 'testing', 'guild_id': '19'}
                elif Key == ('POST', '/users/@me/channels'):
                    assert Data == {'recipient_id': '123'}
                    Result = {'id': '99'}
                elif Key == ('GET', '/channels/18/messages?limit=2&before=230'):
                    Result = [Message, dict(Message, id='202')]
                elif Key == ('GET', '/channels/18/messages/201'):
                    Result = Message
                elif Key in {('POST', '/applications/90/guilds/19/commands'), ('POST', '/applications/90/commands')}:
                    if Data['name'] == 'assign':
                        assert Data['description'] == 'Assign owner'
                        Options = Data['options'][0]['options'][0]['options']
                        assert Options[0]['type'] == 6 and Options[0]['required']
                        assert Options[1]['min_length'] == 1 and Options[1]['autocomplete']
                        assert Options[3]['choices'][0]['value'] == 3
                    elif Data['name'] == 'Inspect item':
                        assert Data['type'] in (2, 3) and 'options' not in Data and 'description' not in Data
                    else:
                        assert Data['name'] == 'alpha'
                    Result = Data
                elif Key == ('POST', '/channels/18/messages'):
                    if Files:
                        assert Files == {'test.bin': b'\0binary\xff', 'text.txt': b'LuiDiscordUpload1Boundary'}
                        assert Data['attachments'][0]['description'] == 'Bytes' and Data['attachments'][1]['id'] == 1
                    else:
                        assert Data['embeds'][0]['color'] == 0x0099ff and Data['embeds'][0]['fields'][0]['inline']
                        assert Data['components'][0]['components'][0]['options'][0]['value'] == 'us'
                    Result = dict(Message, id='205')
                elif Key == ('PATCH', '/channels/18/messages/205'):
                    assert Data['content'] == 'Updated' and Data['components'] == []
                    Result = dict(Message, id='205')
                else:
                    assert Key in {('POST', '/channels/18/typing'),
                                   ('PUT', '/channels/18/messages/201/reactions/%F0%9F%A7%AA/@me'),
                                   ('DELETE', '/channels/18/messages/201/reactions/custom%3A333/@me'),
                                   ('PUT', '/channels/18/messages/pins/201'),
                                   ('DELETE', '/channels/18/messages/pins/201')}, Key
            if Result is not None:
                self.Reply(200, json.dumps(Result).encode())
            else:
                self.send_response(204)
                self.send_header('Connection', 'close')
                self.end_headers()
                self.close_connection = True

        do_POST = do_PUT = do_DELETE = do_PATCH = Resource

    return Api
