"""Focused compiled-package/clean-directory evidence; optional immutable CAD input.

No database, provider, operational data or downstream admission changes. All
outputs are new, task-owned directories. Signing keys are generated test fixtures
and never included in the recipient inventory.
"""
import argparse
import ctypes
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import time
import zipfile


def Hash(PathName):
    return hashlib.sha256(PathName.read_bytes()).hexdigest()


def Run(Arguments, Expected=0):
    Started = time.perf_counter()
    Child = subprocess.Popen([str(Value) for Value in Arguments], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                             creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
    Output, Error = Child.communicate(timeout=60)
    Elapsed = (time.perf_counter()-Started)*1000
    Peak = None
    if os.name == 'nt':
        class Counters(ctypes.Structure):
            _fields_ = [('Size', ctypes.c_uint32), ('PageFaults', ctypes.c_uint32), *[(Name, ctypes.c_size_t) for Name in
                ['PeakWorkingSet', 'WorkingSet', 'PeakPaged', 'Paged', 'PeakNonPaged', 'NonPaged', 'Pagefile', 'PeakPagefile']]]
        Value = Counters(); Value.Size = ctypes.sizeof(Value)
        if ctypes.windll.psapi.GetProcessMemoryInfo(ctypes.c_void_p(int(Child._handle)), ctypes.byref(Value), Value.Size):
            Peak = Value.PeakWorkingSet
    Result = {'ExitCode': Child.returncode, 'Milliseconds': Elapsed, 'PeakWorkingSetBytes': Peak,
              'Stdout': Output.decode('utf-8', errors='replace'), 'Stderr': Error.decode('utf-8', errors='replace')}
    if (Expected == 0 and Child.returncode != 0) or (Expected != 0 and Child.returncode == 0):
        raise RuntimeError(json.dumps({'Arguments': [str(Value) for Value in Arguments], **Result}))
    return Result


def PrepareCad(Cad, Revision, Output):
    if len(Revision) != 40 or any(Value not in '0123456789abcdef' for Value in Revision):
        raise ValueError('Full immutable CAD revision required')
    Names = subprocess.check_output(['git', '-C', str(Cad), 'ls-tree', '-r', '--name-only', Revision,
                                    'Application/Domain', 'Application/Protocol', 'Tests/Domain/Run.luau']).decode().splitlines()
    Inputs = {}
    for Name in Names:
        if not Name.endswith('.luau'):
            continue
        Bytes = subprocess.check_output(['git', '-C', str(Cad), 'show', Revision+':'+Name])
        Destination = Output/'Body'/Name; Destination.parent.mkdir(parents=True, exist_ok=True); Destination.write_bytes(Bytes)
        Inputs[Name] = hashlib.sha256(Bytes).hexdigest()
    Manifest = {'SchemaVersion': 2, 'Script': 'Body/Tests/Domain/Run.luau', 'Capabilities': [], 'Extensions': [], 'Assets': [],
                'ExtensionDeclarations': [], 'Diagnostics': {'Mode': 'Restricted'},
                'Sandbox': {'MaxMemoryBytes': 32*1024*1024, 'MaxInterrupts': 100000000},
                'Modules': {'Root': 'Body', 'Files': sorted(Inputs), 'Requires': [], 'Dependencies': []}}
    (Output/'lui.json').write_text(json.dumps(Manifest), encoding='utf-8')
    (Output/'CadInput.json').write_text(json.dumps({'Revision': Revision, 'Inputs': Inputs,
        'Scope': 'Unmodified committed synthetic pure domain/protocol test. Packaging experiment only; admission unchanged.'}, indent=2))


def Summarize(Values):
    Times = sorted(Value['Milliseconds'] for Value in Values)
    Peaks = [Value['PeakWorkingSetBytes'] for Value in Values if Value['PeakWorkingSetBytes'] is not None]
    return {'Samples': len(Times), 'MedianMilliseconds': statistics.median(Times),
            'P95Milliseconds': Times[math.ceil(len(Times)*0.95)-1],
            'MedianPeakWorkingSetBytes': statistics.median(Peaks) if Peaks else None, 'Runs': Values}


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--tool', type=Path); Parser.add_argument('--host', type=Path)
    Parser.add_argument('--fixture-tests', type=Path); Parser.add_argument('--output', type=Path, required=True)
    Parser.add_argument('--cad-input', type=Path); Parser.add_argument('--prepare-cad', type=Path)
    Parser.add_argument('--revision'); Parser.add_argument('--samples', type=int, default=15)
    Parser.add_argument('--cli', type=Path); Parser.add_argument('--dotnet', type=Path)
    Options = Parser.parse_args(); Output = Options.output.resolve()
    if Output.exists():
        raise ValueError('Output must not exist')
    Output.mkdir(parents=True)
    if Options.prepare_cad:
        PrepareCad(Options.prepare_cad, Options.revision, Output); return
    if os.name != 'nt':
        raise ValueError('This recipient/working-set driver is Windows-only; use the portable C++ suites and Linux worker checks on Linux')
    if os.name == 'nt':
        ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002 | 0x8000)
    if not (Options.tool and Options.host and Options.fixture_tests) or not 3 <= Options.samples <= 50:
        raise ValueError('Tool, host, fixture tests and 3..50 samples required')
    Tool, Host = Options.tool.resolve(), Options.host.resolve()
    SourceRoot = Path(__file__).resolve().parents[2]
    Critical = ['CMakeLists.txt', 'cmake/ApplicationPackaging.cmake', 'cmake/Dependencies.json',
        'runtime/project/Application.cpp', 'runtime/project/Application.h', 'runtime/project/Compile.cpp',
        'runtime/project/Files.h', 'runtime/project/Paths.cpp', 'runtime/project/Project.cpp', 'runtime/project/Project.h',
        'runtime/project/Host.cpp', 'native/abi/LuiProject.h', 'tools/packaging/ProjectTool.cpp',
        'tools/cli/CliProgram.cs', 'tools/cli/ProjectPackager.cs', 'tools/cli/SdkInstallation.cs',
        'tools/project/PreparedProject.cs', 'tools/headless/Main.cpp', 'backends/gtk4/Main.cpp',
        'backends/winui3/App.xaml.cs', 'backends/winui3/WinUIBackend.cs', 'backends/winui3/Images.cs',
        'tests/project/ApplicationPackage.cpp', 'tests/project/ApplicationQualification.py']
    Report = {'SchemaVersion': 1, 'Platform': os.name, 'ToolSha256': Hash(Tool), 'HostSha256': Hash(Host),
              'DriverSha256': Hash(Path(__file__)), 'FixtureTestsSha256': Hash(Options.fixture_tests.resolve()),
              'CriticalSourceInputs': {Name: Hash(SourceRoot/Name) for Name in Critical},
              'RuntimeSha256': Hash(Host.parent/('LuiRuntime.dll' if os.name == 'nt' else 'libLuiRuntime.so')),
              'FixtureTests': Run([Options.fixture_tests.resolve(), Output/'Fixture']), 'Workloads': []}
    (Output/'Evidence.json').write_text(json.dumps(Report, indent=2))
    Fixture = Output/'Fixture'
    Workloads = [('Focused', Fixture/'lui.json')]
    if Options.cad_input:
        Workloads.append(('CADDomain', Options.cad_input.resolve()/'lui.json'))
        Report['CadInput'] = json.loads((Options.cad_input/'CadInput.json').read_text())
    for Name, Manifest in Workloads:
        Package, Signature = Output/(Name+'.lpac'), Output/(Name+'.lpac.sig')
        Build = Run([Tool, '--compile', Manifest, Package, 'test.'+Name.lower(), '1.0.0'])
        Run([Tool, '--compile', Manifest, Output/(Name+'Again.lpac'), 'test.'+Name.lower(), '1.0.0'])
        assert Hash(Package) == Hash(Output/(Name+'Again.lpac'))
        Run([Tool, '--sign-application', Package, Fixture/'Private.pem', Signature])
        Verify = Run([Tool, '--verify-application', Package, Signature, Fixture/'Publisher.pem'])
        Stage = Output/(Name+'Source'); Run([Tool, '--stage', Manifest, Stage])
        SourceBytes = sum(PathName.stat().st_size for PathName in Stage.rglob('*') if PathName.is_file())
        with zipfile.ZipFile(Output/(Name+'Source.zip'), 'x', compression=zipfile.ZIP_STORED) as Archive:
            for PathName in sorted(Stage.rglob('*')):
                if PathName.is_file():
                    Info = zipfile.ZipInfo(PathName.relative_to(Stage).as_posix(), (1980, 1, 1, 0, 0, 0))
                    Archive.writestr(Info, PathName.read_bytes())
        SourceCommand = [Host, '--project', Manifest]
        CompiledCommand = [Host, '--package', Package, '--signature', Signature, '--publisher-key', Fixture/'Publisher.pem']
        Source, Compiled = [], []
        for Index in range(Options.samples):
            if Index % 2:
                Compiled.append(Run(CompiledCommand)); Source.append(Run(SourceCommand))
            else:
                Source.append(Run(SourceCommand)); Compiled.append(Run(CompiledCommand))
        assert all(Value['Stdout'] == Source[0]['Stdout'] for Value in Source+Compiled)
        Recipient = Output/(Name+'Recipient'); Recipient.mkdir()
        for PathName in [Host, Host.parent/'LuiRuntime.dll', Package, Signature, Fixture/'Publisher.pem']:
            shutil.copy2(PathName, Recipient/PathName.name)
        if (Host.parent/'THIRD-PARTY-LICENSES').is_dir():
            shutil.copytree(Host.parent/'THIRD-PARTY-LICENSES', Recipient/'THIRD-PARTY-LICENSES')
        # Source-free, isolated directory on the same controlled Windows host.
        # This is not a pristine-OS or complete SDK installer qualification.
        RecipientRun = Run([Recipient/Host.name, '--package', Recipient/Package.name, '--signature', Recipient/Signature.name,
                            '--publisher-key', Recipient/'Publisher.pem'])
        assert RecipientRun['Stdout'] == Source[0]['Stdout']
        Report['Workloads'].append({'Name': Name, 'Build': Build, 'Verify': Verify, 'PackageSha256': Hash(Package),
            'SignatureSha256': Hash(Signature), 'PackageBytes': Package.stat().st_size, 'SourceStagedBytes': SourceBytes,
            'SourceStoredZipBytes': (Output/(Name+'Source.zip')).stat().st_size,
            'Source': Summarize(Source), 'Compiled': Summarize(Compiled), 'Recipient': RecipientRun,
            'RecipientFiles': {PathName.relative_to(Recipient).as_posix(): Hash(PathName) for PathName in Recipient.rglob('*') if PathName.is_file()}})
        (Output/'Evidence.json').write_text(json.dumps(Report, indent=2))
    if Options.cli:
        Prefix = [Options.dotnet.resolve(), Options.cli.resolve()]
        Package, Signature = Output/'CLI.lpac', Output/'CLI.lpac.sig'
        Commands = [
            ['build', Fixture/'lui.json', '--format', 'lpac', '--identity', 'test.cli', '--version', '1.0.0', '--output', Package, '--project-tool', Tool],
            ['inspect', Package, '--project-tool', Tool],
            ['sign', Package, '--key', Fixture/'Private.pem', '--output', Signature, '--project-tool', Tool],
            ['verify', Package, '--signature', Signature, '--publisher-key', Fixture/'Publisher.pem', '--project-tool', Tool],
            ['run', Package, '--mode', 'headless', '--host', Host, '--signature', Signature, '--publisher-key', Fixture/'Publisher.pem'],
        ]
        Report['CLI'] = [Run(Prefix+Command) for Command in Commands]
        assert json.loads(Report['CLI'][1]['Stdout'])['Verification'] == 'Unverified'
        assert json.loads(Report['CLI'][3]['Stdout'])['Verification'] == 'Verified'
        Report['CLIRejectedMissingTrust'] = Run(Prefix+['run', Package, '--mode', 'headless', '--host', Host], Expected=1)
        Report['CLIRejectedWrongPublisher'] = Run(Prefix+['verify', Package, '--signature', Signature,
            '--publisher-key', Fixture/'WrongPublisher/Publisher.pem', '--project-tool', Tool], Expected=1)
        # Focused SDK-discovery fixture, not a qualified complete SDK release.
        Sdk = Output/'SdkDiscoveryFixture'; Sdk.mkdir()
        Components = {}
        for Name, PathName in {'ProjectTool': Tool, 'HeadlessHost': Host, 'Runtime': Host.parent/'LuiRuntime.dll',
                               'Cli': Options.cli.resolve()}.items():
            shutil.copy2(PathName, Sdk/PathName.name); Components[Name] = PathName.name
        for Name in ['Checker', 'Definitions', 'PreviewHost', 'NativeHost']:
            (Sdk/(Name+'.txt')).write_text('Unused component placeholder for SDK discovery only')
            Components[Name] = Name+'.txt'
        Metadata = {'SchemaVersion': 1, 'SdkVersion': '0.0.0-packaging-fixture', 'Target': 'WindowsX64', 'Components': Components,
                    'Files': {PathName.name: Hash(PathName) for PathName in Sdk.iterdir()}}
        (Sdk/'SdkManifest.json').write_text(json.dumps(Metadata))
        (Fixture/'LuiToolchain.json').write_text(json.dumps({'SchemaVersion': 1, 'SdkVersion': Metadata['SdkVersion'],
            'SdkManifestSha256': Hash(Sdk/'SdkManifest.json')}))
        SdkCommand = ['build', Fixture/'lui.json', '--format', 'lpac', '--identity', 'test.sdk', '--version', '1.0.0', '--output', Output/'Sdk.lpac', '--sdk', Sdk]
        Report['CLISdkDiscovery'] = Run(Prefix+SdkCommand)
        Report['CLISdkRejectedMixedTool'] = Run(Prefix+SdkCommand+['--project-tool', Tool], Expected=1)
        assert 'ComponentOverrideMismatch' in Report['CLISdkRejectedMixedTool']['Stderr']
        (Output/'Evidence.json').write_text(json.dumps(Report, indent=2))
    print(json.dumps({'Result': 'Passed', 'Evidence': str(Output/'Evidence.json'), 'Workloads': [Value['Name'] for Value in Report['Workloads']]}))


if __name__ == '__main__':
    Main()
