"""Check the public Luau examples as complete projects without executing them."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from Run import Root, Stage


Bindings = """--!strict
local Discord = require('@Discord/Discord')
local Token = 'EXAMPLE_ONLY'
local Bot = Discord.CreateBot(Token)
local GuildId, ChannelId = '100', '200'
local Guild, Channel = Bot:GetGuild(GuildId), Bot:GetChannel(ChannelId)
local StartTime, EndTime = '2028-05-06T14:00:00Z', '2028-05-06T16:00:00Z'
"""


def Check(Checker, Project):
    Result = subprocess.run([Checker, str(Root / 'types/LUI.d.luau'), '--project',
                             str(Project / 'lui.json'), '--diagnostics', 'development'],
                            capture_output=True, encoding='utf-8', timeout=30)
    if Result.returncode:
        raise RuntimeError(Result.stdout + Result.stderr)


def Examples(Checker):
    Count = 0
    with tempfile.TemporaryDirectory(prefix='DiscordDocs-') as Temp:
        Folder = Path(Temp)
        for Alias, Example in [('Discord', 'discord-bot'), ('DiscordVoice', 'discord-voice')]:
            Project = Stage(Root, Example, Folder / Alias)
            Main = Project / 'Src/Main.luau'
            Check(Checker, Project)
            Guides = sorted((Root / 'libraries' / Alias).glob('*.md'))
            if Alias == 'Discord':
                Guides.append(Root / 'libraries/Json/README.md')
            for Guide in Guides:
                Text = Guide.read_text(encoding='utf-8')
                for Index, Match in enumerate(re.finditer(r'^```luau\n(.+?)^```', Text, re.M | re.S), 1):
                    Snippet = Match[1]
                    if not Snippet.startswith('--!strict'):
                        Snippet = Bindings + 'do\n' + Snippet + '\nend\n'
                    Main.write_text(Snippet, encoding='utf-8')
                    try:
                        Check(Checker, Project)
                    except RuntimeError as Error:
                        raise RuntimeError(f'{Guide.parent.name}/{Guide.name} block {Index}: {Error}') from Error
                    Count += 1
        if not Count:
            raise ValueError('No executable Luau examples found')
    print(f'[Discord:Docs] Both projects and all {Count} Luau snippets passed')


if __name__ == '__main__':
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--checker', required=True)
    Examples(Parser.parse_args().checker)
