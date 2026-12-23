"""Wire-identical test payloads for both gateway clients."""
import hashlib
import json
from dataclasses import dataclass

Bot = {'id': '9007199254740993', 'username': 'Benchmark', 'discriminator': '0000', 'avatar': None, 'bot': True}
Author = {'id': '9007199254740994', 'bot': False, 'username': 'Test'}
Ready = {'v': 10, 'user': Bot, 'guilds': [{'id': '19', 'unavailable': True}],
         'session_id': 'local', 'application': {'id': Bot['id'], 'flags': 0}}
Guild = {'id': '19', 'unavailable': False, 'name': 'Local test', 'owner_id': Author['id'],
         'roles': [{'id': '19', 'name': '@everyone', 'permissions': '68608', 'position': 0}],
         'channels': [{'id': '18', 'type': 0, 'name': 'test', 'guild_id': '19', 'permission_overwrites': []}],
         'members': [{'user': Bot, 'roles': [], 'joined_at': '2026-01-01T00:00:00Z'}],
         'member_count': 2, 'emojis': [], 'features': [], 'presences': [], 'voice_states': [], 'threads': []}


def Message(Index, Kind):
    # The same short and embed shapes as tests/discord/Peer.py.
    Data = {'id': str(Index), 'channel_id': '18', 'guild_id': '19', 'content': 'Payload', 'author': Author}
    if Kind == 'Embed':
        Data['embeds'] = [{'description': 'x' * 1800}]
    if Kind in ('Guild', 'Paced'):
        Data.update(author=dict(Author, discriminator='0000', global_name='Example', avatar=None),
                    type=0, timestamp='2026-01-01T00:00:00.000000+00:00', edited_timestamp=None,
                    flags=0, mention_everyone=False, pinned=False, tts=False, mentions=[], mention_roles=[],
                    member={'roles': ['22'], 'nick': None, 'joined_at': '2026-01-01T00:00:00Z',
                            'deaf': False, 'mute': False, 'flags': 0},
                    attachments=[], components=[], embeds=[{'type': 'rich', 'color': 5037123,
                        'description': 'LUI • メッセージ 🧪\n' + 'Regional update ' * 20,
                        'fields': [{'name': 'Status', 'value': 'in progress', 'inline': True}]}])
    if Kind == 'Reply':
        Data['content'] = '!ping'
    return Data


def Packet(Frame, Op, Data=None, Name=None, Seq=None):
    Value = {'op': Op, 'd': Data}
    if Name:
        Value.update(t=Name, s=Seq)
    return Frame(1, json.dumps(Value, ensure_ascii=False, separators=(',', ':')).encode())


@dataclass(frozen=True)
class Profile:
    Name: str
    Count: int
    Warm: int
    Batch: int
    Offered: int = 0
    JitterMs: int = 0

    def OffsetMs(self, Index):
        # All clients get identical send targets. At 20/s a uniform 50 ms
        # interval aliases with Windows accounting ticks. Deterministic
        # offsets change the sampling phase without changing the mean load.
        Offset = 1000 * Index / self.Offered
        if self.JitterMs and Index:
            Phase = ((Index * 2654435761) & 0xffffffff) / 4294967296
            Offset += self.JitterMs * (Phase * 2 - 1)
        return Offset

    def Prepare(self, Frame):
        assert self.Warm % self.Batch == self.Count % self.Batch == 0
        Digest = hashlib.sha256()
        Wires = []
        for Base in range(0, self.Warm + self.Count, self.Batch):
            Wire = b''.join(Packet(Frame, 0, Message(Index, self.Name), 'MESSAGE_CREATE', Index + 2)
                            for Index in range(Base + 1, Base + self.Batch + 1))
            Wires.append(Wire)
            Digest.update(Wire)
        return Wires, Digest.hexdigest()


def Profiles(Quick=False):
    Count, Warm = (1024, 0) if Quick else (32768, 4096)
    return {
        **{Name: Profile(Name, Count, Warm, 8) for Name in ('Small', 'Embed', 'Guild')},
        'Paced': Profile('Paced', 400 if Quick else 5000, 100 if Quick else 1000, 4, 500),
        'Reply': Profile('Reply', 10 if Quick else 240, 3 if Quick else 40, 1, 20, 6),
    }
