"""Package a matching release headless host and exercise the extracted Discord bot on loopback."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

from Package import ArchiveProject, Digest, Publish, VoiceTool
from Run import Decoder, Module, Offline, Root


def Notices(Destination, Build):
    Cache = (Build / 'CMakeCache.txt').read_text(encoding='utf-8')

    def Dependency(Key, Default):
        Value = re.search('^' + Key + r':[^=\n]+=(.+)$', Cache, re.MULTILINE)
        return Path(Value[1].strip()) if Value and Value[1].strip() else Build / Default

    Luau = Dependency('LUAU_SOURCE_DIR', '_deps/luau-src')
    Asio = Dependency('FETCHCONTENT_SOURCE_DIR_ASIO', '_deps/asio-src')
    Files = {'Luau.txt': Luau / 'LICENSE.txt', 'Lua.txt': Luau / 'lua_LICENSE.txt',
             'Asio.txt': next(File for File in (Asio / 'asio/LICENSE_1_0.txt', Asio / 'LICENSE_1_0.txt')
                              if File.is_file())}
    for Name in ('Json.txt', 'OpenSSL.txt', 'VisualCppRuntime.txt'):
        Files[Name] = Root / 'third_party/licenses' / Name
    for Name, Source in Files.items():
        shutil.copyfile(Source, Destination / Name)


def Stage(Host, Args):
    License = Host / 'THIRD-PARTY-LICENSES'
    License.mkdir(parents=True)
    Notices(License, Args.build)
    Cpp = Module('WindowsCppRuntime', Root / 'scripts/Stage-WindowsCppRuntime.py')
    Metadata, Payload = Cpp.ReadRuntime(Root, Args.crt)
    for File in ('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'):
        (Host / File).write_bytes(Payload[File])
    (License / 'VisualCppRuntime.json').write_text(json.dumps(Metadata, indent=2) + '\n',
                                                  encoding='utf-8', newline='\n')
    shutil.copyfile(Root / 'LICENSE', Host / 'LICENSE')
    shutil.copyfile(Root / 'types/LUI.d.luau', Host / 'LUI.d.luau')
    for Name in ('LuiHeadlessHost.exe', 'LuiRuntime.dll'):
        shutil.copyfile(Args.build / 'Release' / Name, Host / Name)
    if Args.benchmark:
        Run = json.loads(Args.benchmark.read_bytes())
        assert Digest(Host / 'LuiHeadlessHost.exe') == Run['Host']
        assert Digest(Host / 'LuiRuntime.dll') == Run['Runtime']
        assert Digest(Host / 'LUI.d.luau') == Run['Source']['types/LUI.d.luau']
    (Host / 'README.md').write_text(
        '# LUI headless host for Windows x64\n\n'
        'This development build includes buffered WebSocket delivery and the native Gateway JSON decoder. '
        'The archive version identifies the matching Discord client. Keep the executable and DLLs together. '
        'Extract the matching DiscordBot project beside DiscordHost. From the DiscordBot folder, follow '
        'its README and use ..\\DiscordHost\\LuiHeadlessHost.exe as the executable. '
        'After Ready, Bot:GetStats().GatewayDecoder should read "Native". '
        'The optional voice adapter has separate dependencies. No bot credentials are included.\n',
        encoding='utf-8', newline='\n')


def CheckLibrary(Output, Directory, Version, Executable):
    with zipfile.ZipFile(Output / f'DiscordLibrary-{Version}.zip') as Zip:
        assert Zip.testzip() is None
        Zip.extractall(Directory / 'Library')
    Project = Directory / 'Library/DiscordLibrary'
    Manifest = json.loads((Project / 'lui.json').read_bytes())
    assert not Manifest['Capabilities'] and not Manifest['ExtensionDeclarations']
    for Alias in ('Discord', 'Json'):
        Files = sorted((Root / 'libraries' / Alias).glob('*.luau'))
        assert Files
        for File in Files:
            assert Digest(Project / 'Libraries' / Alias / File.name) == Digest(File)
    Result = subprocess.run([Executable, '--project', Project / 'lui.json', '--timeout-ms', '5000',
                             '--diagnostics', 'development'], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=10)
    print(Result.stdout, end='')
    assert Result.returncode == 0 and f'[Discord:Library] Loaded {Version}' in Result.stdout
    assert 'NativeResources=0 ' in Result.stdout and 'HttpPeak=0 ' in Result.stdout


def Main():
    if not __debug__:
        raise RuntimeError('Package checks require Python assertions')
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--build', type=Path, required=True, help='Windows x64 CMake build directory')
    Parser.add_argument('--crt', type=Path, required=True, help='Pinned Visual Studio x64 release CRT directory')
    Parser.add_argument('--output', type=Path, required=True, help='Directory containing the trusted bot ZIP from Package.py')
    Parser.add_argument('--benchmark', type=Path, help='Match the host, DLL, definitions and bot modules to a measured run')
    Parser.add_argument('--replace', action='store_true')
    Parser.add_argument('--release', action='store_true', help='Verify the library and prepare notes and SHA256SUMS for all four packages')
    Args = Parser.parse_args()
    Version = json.loads((VoiceTool / 'package.json').read_bytes())['version']
    assert re.fullmatch(r'\d+\.\d+\.\d+', Version)
    Output = Args.output / f'DiscordHost-Windows-x64-{Version}.zip'
    with tempfile.TemporaryDirectory(prefix='DiscordHost-') as Temp:
        Directory = Path(Temp)
        Host = Directory / 'DiscordHost'
        Stage(Host, Args)
        Archive = Directory / Output.name
        Extracted = ArchiveProject(Host, Archive)
        for File in Host.rglob('*'):
            if File.is_file():
                assert Digest(File) == Digest(Extracted / File.relative_to(Host))
        with zipfile.ZipFile(Args.output / f'DiscordBot-{Version}.zip') as Zip:
            Zip.extractall(Directory / 'App')
        Project = Directory / 'App/DiscordBot'
        if Args.benchmark:
            Run = json.loads(Args.benchmark.read_bytes())
            assert Run['ClientVersion'] == Version
            for Key, Hash in Run['Source'].items():
                if Key.startswith('libraries/') and Key.endswith('.luau'):
                    assert Digest(Project / 'Vendor' / Key.removeprefix('libraries/')) == Hash
        Executable = Extracted / 'LuiHeadlessHost.exe'
        if Args.release:
            CheckLibrary(Args.output, Directory, Version, Executable)
        Decoder(Executable, Project, 'Native')
        Offline(Executable, Project, Padding=1800)
        Publish(Archive, Output, Args.replace)
        if Args.release:
            Files = [Args.output / f'{Name}-{Version}.zip' for Name in
                     ('DiscordLibrary', 'DiscordBot', 'DiscordVoice', 'DiscordHost-Windows-x64')]
            for File in Files:
                with zipfile.ZipFile(File) as Zip:
                    assert Zip.testzip() is None
            Notes = Root / 'tests/discord' / f'Release-{Version}.md'
            Publish(Notes, Args.output / Notes.name, Args.replace)
            Sums = Directory / 'SHA256SUMS'
            Sums.write_text(''.join(f'{Digest(File)}  {File.name}\n' for File in Files + [Notes]),
                            encoding='ascii', newline='\n')
            Publish(Sums, Args.output / Sums.name, Args.replace)


if __name__ == '__main__':
    Main()
