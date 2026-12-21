"""External SDK qualification helpers; standard library only, synthetic identities."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import threading
import time


def Hash(File):
    return hashlib.sha256(Path(File).read_bytes()).hexdigest()


class Sdk:
    def __init__(Self, Directory):
        Self.Root = Path(Directory).resolve()
        ManifestPath = Self.Root / 'MilestoneManifest.json'
        Self.ManifestHash = Hash(ManifestPath)
        Self.Manifest = json.loads(ManifestPath.read_text())
        assert all(Hash(Self.Root / Name) == Digest for Name, Digest in Self.Manifest['Files'].items())
        Self.Native = Self.Root / 'Native' / Self.Manifest['Target']
        Self.Suffix = '.exe' if os.name == 'nt' else ''

    def Prepare(Self, Directory, Source, ServiceMode=False):
        Project = Path(Directory)
        (Project / 'Src').mkdir(parents=True)
        (Project / 'Src/Main.luau').write_text(Source, encoding='utf-8')
        Dependencies, Packages, Declarations = [], [], []
        Aliases = ['Json', 'PostgreSQL'] + (['Service'] if ServiceMode else [])
        for Alias in Aliases:
            Name = Alias + '.luau'
            Vendor = Project / 'Vendor' / Alias
            Vendor.mkdir(parents=True)
            (Vendor / Name).write_bytes((Self.Root / 'libraries' / Alias / Name).read_bytes())
            Dependencies.append({'Alias': Alias, 'Root': 'Vendor/' + Alias, 'Files': [Name], 'Requires': ['Json'] if Alias == 'PostgreSQL' else []})
            Packages.append({'Alias': Alias, 'Provenance': {'Kind': 'LocalVendor', 'Id': 'LUI-Foundation-Qualification'}, 'Files': [{'Path': Name, 'Sha256': Hash(Vendor / Name)}]})
            Sidecar = Self.Root / 'libraries' / Alias / 'Host.json'
            if Sidecar.exists():
                (Project / (Alias + '.json')).write_bytes(Sidecar.read_bytes())
                Declarations.append(Alias + '.json')
        Manifest = {'SchemaVersion': 2, 'Script': 'Src/Main.luau', 'Capabilities': ['HostServices'], 'Extensions': [], 'Assets': [],
            'ExtensionDeclarations': Declarations, 'Diagnostics': {'Mode': 'Development'},
            'Modules': {'Root': 'Src', 'Files': ['Main.luau'], 'Requires': Aliases, 'Lock': 'Modules.lock.json', 'Dependencies': Dependencies}}
        (Project / 'lui.json').write_text(json.dumps(Manifest))
        (Project / 'Modules.lock.json').write_text(json.dumps({'SchemaVersion': 1, 'Packages': Packages}))
        return Manifest

    def Run(Self, Source, Profile, Timeout=12, Arguments=(), Hooks=(), Environment=None, Configure=None):
        with tempfile.TemporaryDirectory(prefix='LuiFoundation-') as Folder:
            Project = Path(Folder)
            Self.Prepare(Project, Source, ServiceMode='--service' in Arguments)
            if Configure:
                Configure(Project)
            (Project / 'Profile.json').write_text(json.dumps(Profile))
            Flags = {'creationflags': subprocess.CREATE_NO_WINDOW} if os.name == 'nt' else {}
            Checked = subprocess.run([str(Self.Native / ('LuiTypeCheck' + Self.Suffix)), str(Self.Root / 'types/LUI.d.luau'),
                '--project', str(Project / 'lui.json'), '--diagnostics', 'development'], capture_output=True, text=True, timeout=30, **Flags)
            Command = [str(Self.Native / ('LuiHeadlessHost' + Self.Suffix)), '--project', str(Project / 'lui.json'),
                '--postgresql-profile', str(Project / 'Profile.json'), '--diagnostics', 'development', '--timeout-ms', str(int((Timeout - 2) * 1000)), *Arguments]
            Started = time.perf_counter()
            Child = subprocess.Popen(Command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=Environment, **Flags)
            HookResults = []
            def Invoke():
                for Delay, Action in Hooks:
                    time.sleep(max(0, Started + Delay - time.perf_counter()))
                    try:
                        Action()
                        HookResults.append({'Seconds': time.perf_counter() - Started, 'Ok': True})
                    except Exception as Error:
                        HookResults.append({'Seconds': time.perf_counter() - Started, 'Ok': False, 'Error': type(Error).__name__})
            Thread = threading.Thread(target=Invoke, daemon=True)
            Thread.start()
            try:
                Output, Error = Child.communicate(timeout=Timeout)
            except subprocess.TimeoutExpired:
                Child.kill()
                Output, Error = Child.communicate()
                raise AssertionError(('HarnessTimeout', Output, Error))
            finally:
                Thread.join(Timeout)
            Records = []
            Chunks = []
            for Line in Output.splitlines():
                if '[LUI:Foundation] ' in Line:
                    Records.append(json.loads(Line.split('[LUI:Foundation] ', 1)[1]))
                elif '[LUI:FoundationChunk] ' in Line:
                    Chunks.append(Line.split('[LUI:FoundationChunk] ',1)[1])
                elif '[LUI:FoundationEnd]' in Line:
                    Records.append(json.loads(bytes.fromhex(''.join(Chunks)).decode('utf-8')))
                    Chunks = []
            assert not Chunks, 'IncompleteQualificationRecord'
            return {'Exit': Child.returncode, 'Seconds': time.perf_counter() - Started, 'Stdout': Output, 'Stderr': Error,
                'Records': Records, 'Hooks': HookResults, 'TypesExit':Checked.returncode,'TypesOutput':Checked.stdout+Checked.stderr,'SourceSha256': hashlib.sha256(Source.encode()).hexdigest()}


Prelude = """local PostgreSQL=require('@PostgreSQL/PostgreSQL')
local Json=require('@Json/Json')
local function Record(Value)
    local Text=Json.Encode(Value);assert(#Text<=2097152)
    if #Text<3000 then print('[LUI:Foundation] '..Text);return end
    for Index=1,#Text,1000 do
        local Hex=string.gsub(string.sub(Text,Index,Index+999),'.',function(Char) return string.format('%02x',string.byte(Char)) end)
        print('[LUI:FoundationChunk] '..Hex)
    end
    print('[LUI:FoundationEnd]')
end
PostgreSQL.Open('Qualification',function(Pool,Failure)
assert(Pool and not Failure,Failure)
"""


def Program(Body):
    return Prelude + Body + '\nend)\n'
