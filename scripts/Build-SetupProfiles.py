"""Build the shared-runtime Windows profiles from a verified portable SDK archive."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import zipfile

Root = Path(__file__).resolve().parents[1]
PortableHash = 'ad836a7b9db79c418a6bc3e3d5f5026512642c4950a25c879f2cab3e57f40f4b'


def Digest(File):
    with File.open('rb') as Data:
        return hashlib.file_digest(Data, 'sha256').hexdigest()


def Encode(Value):
    return (json.dumps(Value, indent=2) + '\n').encode()


def Publish(Work, Full, Part, Project):
    subprocess.run(['dotnet', 'publish', Root / Project, '-c', 'Release', '-r', 'win-x64',
                    '--self-contained', 'false', '--artifacts-path', Work / 'Managed', '-m:2',
                    '-p:Platform=x64', '-p:LuiProductionPackage=true', '-p:WindowsAppSDKSelfContained=false',
                    '-p:UseSharedCompilation=false', '-p:DebugType=None', '-p:DebugSymbols=false',
                    '-nodeReuse:false', '-p:LuiNativeDll=' + str(Full / 'Cli/LuiRuntime.dll'),
                    '--output', str(Work / Part) + os.sep], cwd=Root, check=True)


def Package(Work, Full, Output, Profile):
    Shared = Profile == 'Shared'
    Product = Full.name + '-' + Profile
    Manifest = json.loads((Full / 'SdkManifest.json').read_bytes())
    Preview = Manifest['SdkVersion'].removeprefix('0.1.0-preview.')
    Hosts = json.loads((Full / 'Cli/HostFiles.json').read_bytes())
    Crt = json.loads((Full / 'CppRuntime.json').read_bytes())['Files']
    Files = {}
    for Key, Hash in Manifest['Files'].items():
        if Key.startswith('Cli/') and Key[4:] not in [*Crt, 'LuiRuntime.dll', 'LuiHeadlessHost.exe',
            'LuiDirect2D.dll', 'Lui.Direct2D.Native.exe'] and not Key.startswith('Cli/THIRD-PARTY-LICENSES/'):
            continue
        Source = Full / Key
        if Digest(Source) != Hash:
            raise ValueError(Key)
        Files[Key] = Source.read_bytes()

    Desktop = set(Crt) | {'LuiRuntime.dll'}
    for Part in (['Cli', 'Preview', 'WinUI'] if Shared else ['Cli', 'Preview']):
        for Source in sorted((Work / Part).rglob('*')):
            if not Source.is_file() or Source.suffix == '.pdb':
                continue
            Relative = Source.relative_to(Work / Part).as_posix()
            Key = 'Cli/' + Relative
            if Relative.startswith('THIRD-PARTY-LICENSES/'):
                continue
            if Key in Files and Files[Key] != Source.read_bytes():
                raise ValueError('Conflicting file ' + Key)
            Files[Key] = Source.read_bytes()
            if Part == 'WinUI':
                Desktop.add(Relative)
    if any(Name in Files for Name in ['Cli/coreclr.dll', 'Cli/Microsoft.ui.xaml.dll', 'Cli/Microsoft.WindowsAppRuntime.dll']):
        raise ValueError('Bundled runtime in shared profile')
    if Shared:
        PackageName = 'microsoft.windowsappsdk.runtime/1.8.260804001'
        Nuget = Path(os.environ.get('NUGET_PACKAGES', Path.home() / '.nuget/packages'))
        for Notice in ['license.txt', 'NOTICE.txt']:
            for Folder in ['ThirdPartyNotices', 'Cli/THIRD-PARTY-LICENSES']:
                Files[Folder + '/Managed/' + PackageName + '/' + Notice] = (Nuget / PackageName / Notice).read_bytes()
        Requirement = 'Windows App Runtime 1.8 x64 (8000.946.1701.0 or newer) and .NET Runtime 10 x64'
    else:
        Manifest['Components']['NativeHost'] = 'Cli/Lui.Direct2D.Native.exe'
        Desktop.update(['Lui.Direct2D.Native.exe', 'LuiDirect2D.dll'])
        Requirement = '.NET Runtime 10 x64 for the CLI and preview host. Native source projects run without .NET'
    Hosts['Desktop'] = sorted(Desktop | {N[4:] for N in Files if N.startswith('Cli/THIRD-PARTY-LICENSES/')})
    Hosts['Direct2D'] = sorted((set(Hosts['Headless']) - {'LuiHeadlessHost.exe'}) |
                               {'Lui.Direct2D.Native.exe', 'LuiDirect2D.dll'})
    Files['Cli/HostFiles.json'] = Encode(Hosts)
    Files['ManagedDependencies.json'] = Encode(sorted({K for Part in ('Cli', 'Preview', 'WinUI') if Shared or Part != 'WinUI'
        for Deps in (Work / Part).glob('*.deps.json') for K in
        [V['path'] for V in json.loads(Deps.read_bytes())['libraries'].values() if 'path' in V]}))
    Notes = f"""# LUI Preview.{Preview} for Windows x64 / {Profile}

This unsigned SDK requires {Requirement}.

Run .\\lui.cmd doctor, then .\\lui.cmd new Hello and .\\lui.cmd run Hello\\lui.json.
Use .\\lui.cmd build Hello\\lui.json --output Dist to stage the desktop app.
You can select --backend direct2d or --backend winui (Shared edition) for run and build.
Keep all files in Dist together. You can open the SDK from the VS Code extension in Editor.
The Direct2D profile supports source projects with a subset of Windows controls.
Use WinUI for compiled desktop packages. Shared WinUI apps need the same shared runtimes on recipient PCs.
Use the original portable SDK for self-contained WinUI distribution.
SDK pins differ between profiles. Keep existing projects pinned until you explicitly migrate.
"""
    Files['README.md'] = Notes.encode()
    Files['ReleaseNotes.md'] = Notes.encode()
    Manifest['Files'] = {K: hashlib.sha256(V).hexdigest() for K, V in sorted(Files.items())}
    Files['SdkManifest.json'] = Encode(Manifest)
    Archive = Output / (Product + '.zip')
    with zipfile.ZipFile(Archive, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as Zip:
        for Key, Data in sorted(Files.items()):
            Entry = zipfile.ZipInfo(Product + '/' + Key)
            Zip.writestr(Entry, Data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    Path(str(Archive) + '.sha256').write_bytes((Digest(Archive) + '  ' + Archive.name + '\n').encode())
    print(Product, Digest(Archive), Archive.stat().st_size, sum(map(len, Files.values())))


def Main():
    Parser = argparse.ArgumentParser()
    for Key in ['archive', 'work', 'output']:
        Parser.add_argument('--' + Key, type=Path, required=True)
    Parser.add_argument('--sdk-version', default='0.1.0-preview.6', choices=('0.1.0-preview.6', '0.1.0-preview.6c'))
    Parser.add_argument('--sha256', help='Expected SHA-256 for a newly built Preview.6c portable archive')
    Args = Parser.parse_args()
    Work = Args.work.resolve()
    Expected = PortableHash if Args.sdk_version == '0.1.0-preview.6' else Args.sha256
    if not Expected or Digest(Args.archive) != Expected.lower():
        raise ValueError('Portable SDK archive does not match the expected SHA-256')
    Name = 'LUI-' + Args.sdk_version + '-WindowsX64'
    Work.mkdir(parents=True, exist_ok=False)
    Args.output.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(Args.archive) as Zip:
        Zip.extractall(Work)
    Full = Work / Name
    Manifest = json.loads((Full / 'SdkManifest.json').read_bytes())
    if Manifest['SdkVersion'] != Args.sdk_version or Manifest['Target'] != 'WindowsX64':
        raise ValueError('Portable SDK version or platform differs from the requested profiles')
    for Part, Project in [('Cli', 'tools/cli/Lui.Cli.csproj'), ('Preview', 'tools/preview-host/Lui.PreviewHost.csproj'),
                          ('WinUI', 'backends/winui3/Lui.WinUI.csproj')]:
        Publish(Work, Full, Part, Project)
    for Profile in ('Direct2D', 'Shared'):
        Package(Work, Full, Args.output, Profile)


if __name__ == '__main__':
    Main()
