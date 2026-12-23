"""Build reproducible, source-only Discord projects on the worker."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import tempfile
import zipfile

from Docs import Check, Examples
from Run import Root, Stage

VoiceTool = Root / 'tools/discord-voice'
AdapterFiles = ('Bridge.cjs', 'Launch.py', 'package.json', 'package-lock.json')


def Digest(File):
    return hashlib.sha256(File.read_bytes()).hexdigest()


def Guides(Project, Name, Aliases, Version, Directory):
    Files = {
        Root / 'examples' / Name / 'README.md': Project / 'README.md',
        Root / 'examples' / Name / 'Src/Main.luau': Project / 'Src/Main.luau',
        Root / 'libraries/Discord/README.md': Project / 'Guide/Client.md',
        Root / 'libraries/Discord/API.md': Project / 'Guide/API.md',
        Root / 'libraries/Discord/Discord.luau': Project / Directory / 'Discord/Discord.luau',
    }
    if 'DiscordVoice' in Aliases:
        Files[Root / 'libraries/DiscordVoice/README.md'] = Project / 'Guide/Voice.md'
    (Project / 'Guide').mkdir()
    for Source, Destination in Files.items():
        if Source.suffix != '.md':
            continue

        def Link(Match):
            Title, Url = Match.groups()
            if Url.startswith('https://'):
                return Match[0]
            PathName = (Source.parent / Url).resolve()
            if not PathName.is_file():
                raise ValueError(f'Broken source link in {Source.name}: {Url}')
            if PathName not in Files:
                return Title
            Relative = Path(os.path.relpath(Files[PathName], Destination.parent)).as_posix()
            return f'[{Title}]({Relative})'

        Text = re.sub(r'\[([^\]\n]+)\]\(([^)\n]+)\)', Link, Source.read_text(encoding='utf-8'))
        if Destination == Project / 'README.md':
            Text += f'\nThe pinned libraries and their manifests are in `{Directory}`. See the [API guide](Guide/API.md).\n'
            if 'DiscordVoice' not in Aliases:
                Text += f'The optional audio adapter is distributed separately in `DiscordVoice-{Version}.zip`.\n'
        Destination.write_text(Text, encoding='utf-8', newline='\n')


def Verify(Project, Aliases, Checker, Directory):
    Manifest = json.loads((Project / 'lui.json').read_bytes())
    Lock = json.loads((Project / 'Modules.lock.json').read_bytes())
    Expected = {'LICENSE', 'Src/Main.luau', 'lui.json', 'Modules.lock.json', 'README.md', 'Guide/API.md', 'Guide/Client.md'}
    assert set(Manifest['Modules']['Requires']) == Aliases == {P['Alias'] for P in Lock['Packages']}
    Dependencies = Manifest['Modules']['Dependencies']
    assert len(Dependencies) == len(Aliases) == len(Lock['Packages'])
    assert {D['Alias'] for D in Dependencies} == Aliases
    if Directory == 'Libraries':
        assert not Manifest['Capabilities'] and not Manifest['Extensions']
    Services = Aliases.intersection({'Context', 'Stdio'})
    assert set(Manifest['ExtensionDeclarations']) == {Alias + '.json' for Alias in Services}
    for Alias in Services:
        Declaration = Alias + '.json'
        assert Digest(Project / Declaration) == Digest(Root / 'libraries' / Alias / 'Host.json')
        Expected.add(Declaration)
    for Package in Lock['Packages']:
        Alias = Package['Alias']
        Dependency = next(D for D in Dependencies if D['Alias'] == Alias)
        assert Dependency['Root'] == f'{Directory}/{Alias}'
        assert Dependency['Files'] == [Pin['Path'] for Pin in Package['Files']]
        Catalog = f'{Directory}/{Alias}/Library.json'
        assert Digest(Project / Catalog) == Digest(Root / 'libraries' / Alias / 'Library.json')
        assert Dependency['Requires'] == json.loads((Project / Catalog).read_bytes()).get('Requires', [])
        assert set(Dependency['Requires']) <= Aliases
        Expected.add(Catalog)
        for Pin in Package['Files']:
            Relative = f"{Directory}/{Alias}/{Pin['Path']}"
            assert Digest(Project / Relative) == Pin['Sha256'] == Digest(Root / 'libraries' / Alias / Pin['Path'])
            Expected.add(Relative)
    if 'DiscordVoice' in Aliases:
        Expected.add('Guide/Voice.md')
        for File in AdapterFiles:
            Expected.add('Adapter/' + File)
            assert Digest(Project / 'Adapter' / File) == Digest(VoiceTool / File)
    Actual = {File.relative_to(Project).as_posix() for File in Project.rglob('*') if File.is_file()}
    assert Actual == Expected, Actual ^ Expected
    for File in Project.rglob('*.md'):
        for Url in re.findall(r'\]\(([^)\n]+)\)', File.read_text(encoding='utf-8')):
            if not Url.startswith('https://'):
                Target = (File.parent / Url).resolve()
                assert Target.is_relative_to(Project.resolve()) and Target.is_file(), Url
    Check(Checker, Project)


def ArchiveProject(Project, Archive):
    with zipfile.ZipFile(Archive, 'w') as Zip:
        for File in sorted(Project.rglob('*')):
            if not File.is_file():
                continue
            Info = zipfile.ZipInfo(File.relative_to(Project.parent).as_posix())
            Info.create_system = 3
            Info.external_attr = 0o100644 << 16
            Zip.writestr(Info, File.read_bytes(), compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    with zipfile.ZipFile(Archive) as Zip:
        assert Zip.testzip() is None
        Zip.extractall(Project.parent / 'Extracted')
    return Project.parent / 'Extracted' / Project.name


def Publish(Archive, Output, Replace):
    if Output.exists() and not Replace and Digest(Output) != Digest(Archive):
        raise FileExistsError(Output)
    shutil.copyfile(Archive, Output)
    assert Digest(Output) == Digest(Archive)
    print(f'[Discord:Package] {Output.name} {Output.stat().st_size} bytes SHA256 {Digest(Output)}')


def Package(Name, Folder, Version, Args):
    Aliases = {'Discord', 'Json'}
    LibraryRoot = 'Libraries' if Name == 'discord-library' else 'Vendor'
    if Name != 'discord-library':
        Aliases.add('Context')
    with tempfile.TemporaryDirectory(prefix='DiscordPackage-') as Temp:
        Directory = Path(Temp)
        Project = Stage(Root, Name, Directory / Folder)
        shutil.copyfile(Root / 'LICENSE', Project / 'LICENSE')
        if Name == 'discord-voice':
            Aliases.update({'DiscordVoice', 'Stdio'})
            (Project / 'Adapter').mkdir()
            for File in AdapterFiles:
                shutil.copyfile(VoiceTool / File, Project / 'Adapter' / File)
        for Alias in Aliases:
            shutil.copyfile(Root / 'libraries' / Alias / 'Library.json', Project / LibraryRoot / Alias / 'Library.json')
        Guides(Project, Name, Aliases, Version, LibraryRoot)
        Output = Args.output / f'{Folder}-{Version}.zip'
        Archive = Directory / Output.name
        Verify(ArchiveProject(Project, Archive), Aliases, Args.checker, LibraryRoot)
        Publish(Archive, Output, Args.replace)


def Main():
    if not __debug__:
        raise RuntimeError('Package checks require Python assertions')
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--checker', required=True)
    Parser.add_argument('--output', type=Path, required=True)
    Parser.add_argument('--replace', action='store_true')
    Args = Parser.parse_args()
    Args.output.mkdir(parents=True, exist_ok=True)
    Version = json.loads((VoiceTool / 'package.json').read_bytes())['version']
    assert re.fullmatch(r'\d+\.\d+\.\d+', Version)
    assert f"local Version = '{Version}'" in (Root / 'libraries/Discord/Rest.luau').read_text(encoding='utf-8')
    Examples(Args.checker)
    Package('discord-library', 'DiscordLibrary', Version, Args)
    Package('discord-bot', 'DiscordBot', Version, Args)
    Package('discord-voice', 'DiscordVoice', Version, Args)


if __name__ == '__main__':
    Main()
