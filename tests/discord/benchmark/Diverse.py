"""Additional burst that varies object layout, Unicode escapes and nested collections."""
import hashlib
import json

from Workloads import Message, Profile, Profiles


def Wire(Frame, Index):
    Data = Message(Index, 'Guild')
    Member = Data['member']
    Member.update(roles=[str(22 + N) for N in range(Index % 5)],
                  nick=f'ようこそ {Index}' if Index % 3 else None)
    if Index % 4:
        Embed = Data['embeds'][0]
        Embed['description'] = f'#{Index} "status" \\ 🧪\n' + '進行中 · actualización 🐦 ' * (Index * 7 % 37)
        Embed['fields'] = [{'name': f'Region {N}', 'value': f'#{Index + N}', 'inline': bool(N % 2)}
                           for N in range(Index % 6)]
    else:
        Data['embeds'] = []
    if Index % 7 == 0:
        Data['attachments'] = [{'id': str(Index), 'filename': 'update.txt', 'size': Index,
                                'url': 'https://example.invalid/update.txt',
                                'proxy_url': 'https://example.invalid/update.txt', 'content_type': 'text/plain'}]
    Keys = list(Data)
    Pivot = (Index * 11) % len(Keys)
    Packet = {'op': 0, 't': 'MESSAGE_CREATE', 's': Index + 2,
              'd': {Key: Data[Key] for Key in Keys[Pivot:] + Keys[:Pivot]}}
    return Frame(1, json.dumps(Packet, ensure_ascii=Index % 3 == 0, separators=(',', ':')).encode())


class Varied(Profile):
    def Prepare(self, Frame):
        assert self.Warm % self.Batch == self.Count % self.Batch == 0
        Digest, Wires = hashlib.sha256(), []
        for Base in range(0, self.Warm + self.Count, self.Batch):
            Group = b''.join(Wire(Frame, Index) for Index in range(Base + 1, Base + self.Batch + 1))
            Digest.update(Group)
            Wires.append(Group)
        return Wires, Digest.hexdigest()


def Diverse(Quick=False):
    Base = Profiles(Quick)['Guild']
    return Varied('Diverse', Base.Count, Base.Warm, Base.Batch)
