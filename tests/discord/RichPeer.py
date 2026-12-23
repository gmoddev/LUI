"""Component layouts, attachments, polls and webhook credential boundaries."""
import json
import socket

User = {'id': '123', 'username': 'Local'}
Message = {'id': '201', 'channel_id': '18', 'author': User, 'guild_id': '19', 'content': ''}
Managed = {'name': 'Managed', 'id': '81', 'guild_id': '19', 'channel_id': '18', 'type': 1}
Hook = dict(Managed, id='80', name='Release', token='CANARY_HOOK', url='https://example.com/CANARY_HOOK')


def Events():
    Vote = {'message_id': '201', 'channel_id': '18', 'guild_id': '19', 'user_id': '123'}
    yield 'MESSAGE_POLL_VOTE_ADD', dict(Vote, answer_id=1)
    yield 'MESSAGE_POLL_VOTE_REMOVE', dict(Vote, answer_id=2)
    File = {'id': '277', 'filename': 'test.png', 'width': 3, 'height': 2, 'content_type': 'image/png',
            'url': 'https://example.com/test.png', 'size': 14, 'ephemeral': True}
    Command = {'name': 'inspect', 'type': 1, 'options': [{'name': 'upload', 'value': '277', 'type': 11}],
               'resolved': {'attachments': {'277': File}}}
    Event = {'type': 2, 'id': '1', 'channel_id': '18', 'guild_id': '19', 'application_id': '90',
             'member': {'user': User}, 'token': 'fake_1', 'data': Command}
    yield 'INTERACTION_CREATE', Event
    yield 'INTERACTION_CREATE', dict(Event, type=3, id='2', token='fake_2', message={'id': '205'},
        data={'custom_id': 'room', 'component_type': 8, 'values': ['18', '20']})


def CheckLayout(Data):
    assert Data['flags'] == 32768 and not Data['allowed_mentions']['parse']
    assert 'content' not in Data and 'embeds' not in Data and 'poll' not in Data
    Container, = Data['components']
    assert Container['type'] == 17 and Container['accent_color'] == 0x3080d1
    Parts = Container['components']
    assert [Part['type'] for Part in Parts] == [10, 14, 9, 9, 1, 1, 1, 1, 12, 13]
    assert Parts[1]['spacing'] == 2 and Parts[1]['divider']
    assert Parts[2]['accessory']['custom_id'] == 'join' and Parts[2]['components'][1]['type'] == 10
    assert Parts[3]['accessory']['type'] == 11 and Parts[3]['accessory']['media']['url'].endswith('avatar.png')
    Menus = [Row['components'][0] for Row in Parts[4:8]]
    assert [Menu['type'] for Menu in Menus] == [8, 5, 6, 7] and all('options' not in Menu for Menu in Menus)
    assert Menus[0]['min_values'] == 0 and Menus[0]['max_values'] == 2 and Menus[0]['channel_types'] == [0, 2]
    assert Parts[8]['items'][0]['description'] == 'Photo'
    assert Parts[9]['file']['url'] == 'attachment://agenda.txt' and Parts[9]['spoiler']


def Handler(Fixture, Peer):
    class Rich(Peer.Handler(Fixture)):
        def do_GET(self):
            if self.path.startswith('/api/v10/'):
                return self.Resource()
            assert self.path == '/?v=10&encoding=json'
            self.connection.settimeout(10)
            self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.Upgrade()
            self.Send(self.Packet(10, {'heartbeat_interval': 60000}))
            Auth = self.Receive()
            assert Auth['op'] == 2 and Auth['d']['intents'] == 16777217
            self.Send(self.Packet(0, {'user': dict(User, id='90', bot=True), 'guilds': [], 'session_id': 'rich'},
                                  'READY', 1))
            for Number, (Name, Event) in enumerate(Events(), start=2):
                self.Send(self.Packet(0, Event, Name, Number))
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
            Path = self.path[len('/api/v10'):]
            Data, Files = Peer.ReadRequest(self)
            Key = self.command, Path
            if 'CANARY_HOOK' in Path or Path.startswith('/interactions/'):
                assert 'Authorization' not in self.headers
            else:
                assert self.headers['Authorization'] == 'Bot CANARY_TEST_TOKEN'
            Result = None
            if Path.startswith('/interactions/'):
                Index = int(Path.split('/')[2])
                assert Key == ('POST', f'/interactions/{Index}/fake_{Index}/callback')
                assert Data['type'] == (4 if Index == 1 else 7)
                assert Data['data']['flags'] == (32832 if Index == 1 else 32768)
                assert Data['data']['components'][0]['content'] == ('test.png' if Index == 1 else 'Selected')
            elif Key == ('POST', '/channels/18/messages'):
                if Files:
                    CheckLayout(Data)
                    assert Files == {'agenda.txt': b'Agenda'}
                    Result = dict(Message, id='205', attachments=[{'id': '65', 'filename': 'agenda.txt',
                                  'size': 6, 'url': 'https://example.com/agenda.txt'},
                                  {'id': '66', 'filename': 'readme.md', 'size': 13, 'width': 12,
                                   'url': 'https://example.com/readme.md', 'ephemeral': True}])
                else:
                    Poll = Data['poll']
                    assert Poll['question'] == {'text': 'When?'} and Poll['duration'] == 2 and Poll['allow_multiselect']
                    Answers = [Answer['poll_media'] for Answer in Poll['answers']]
                    assert Answers == [{'text': 'Now'}, {'text': 'Later', 'emoji': {'name': '⏳'}},
                                       {'text': 'Tomorrow', 'emoji': {'id': '85'}}]
                    Result = dict(Message, poll=Poll)
            elif Key == ('GET', '/channels/18/polls/201/answers/1?limit=5&after=74'):
                Result = {'users': [User]}
            elif Key == ('POST', '/channels/18/polls/201/expire'):
                Result = dict(Message, poll={'results': {'is_finalized': True}})
            elif Key == ('POST', '/channels/18/webhooks'):
                assert Data == {'name': 'Release'} and self.headers['X-Audit-Log-Reason'] == 'Test%20setup'
                Result = Hook
            elif Key == ('GET', '/guilds/19/webhooks'):
                Result = [Hook, Managed]
            elif Key == ('GET', '/channels/18/webhooks'):
                Result = [Hook]
            elif Key == ('GET', '/webhooks/81'):
                Result = Managed
            elif Key == ('PATCH', '/webhooks/80'):
                assert Data == {'name': 'Build', 'channel_id': '20'}
                Result = dict(Hook, **Data)
            elif Key == ('DELETE', '/webhooks/80'):
                assert self.headers['X-Audit-Log-Reason'] == 'Cleanup'
            elif Key == ('POST', '/webhooks/80/CANARY_HOOK?wait=true&with_components=true'):
                assert Files == {'log.txt': b'OK'} and Data['content'] == 'Result'
                Result = Message
            elif Key == ('POST', '/webhooks/80/CANARY_HOOK?wait=true&with_components=true&thread_id=201'):
                assert Data['content'] == 'Thread'
                Result = Message
            elif Key == ('GET', '/webhooks/80/CANARY_HOOK/messages/321'):
                Result = dict(Message, id='321')
            elif Key == ('PATCH', '/webhooks/80/CANARY_HOOK/messages/321?with_components=true'):
                assert Data['content'] == 'Updated'
                Result = dict(Message, id='321')
            elif Key == ('PATCH', '/webhooks/82/CANARY_HOOK'):
                assert Data == {'name': 'Token'}
                Result = dict(Managed, id='82', **Data)
            elif Key == ('POST', '/webhooks/83/CANARY_HOOK?wait=true&with_components=true'):
                return self.Reply(403, b'{"message":"DO_NOT_LOG"}')
            else:
                assert Key in {('DELETE', '/webhooks/80/CANARY_HOOK/messages/321'), ('DELETE', '/webhooks/82/CANARY_HOOK')}
            if Result is not None:
                return self.Reply(200, json.dumps(Result).encode())
            self.send_response(204)
            self.send_header('Connection', 'close')
            self.end_headers()
            self.close_connection = True

        do_POST = do_PATCH = do_DELETE = Resource

    return Rich
