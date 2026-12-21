"""Install the explicitly authorized official SDK in an isolated worker tools root."""
import ctypes
import hashlib
import json
from pathlib import Path
import subprocess
import urllib.request
import zipfile

Root = Path('C:/Sandbox/Codex')
Version = '10.0.402'
Url = 'https://builds.dotnet.microsoft.com/dotnet/Sdk/10.0.402/dotnet-sdk-10.0.402-win-x64.zip'
Expected = 'ae4fd528cb7e9f6af6aaf7de36715a69f761f183744f1bb3025d19f5a92447090ec561410e46266c1d10a63781ed6f3de771760bc76c876d87daabc367b898cd'
MetadataUrl = 'https://builds.dotnet.microsoft.com/dotnet/release-metadata/10.0/releases.json'


def Main():
    ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002 | 0x8000)
    Cache = Root/'Cache/LUIApplicationPackaging-20261209/DotnetSdk'; Cache.mkdir(parents=True, exist_ok=True)
    Output = Root/('Tools/dotnet-'+Version)
    Metadata = urllib.request.urlopen(MetadataUrl, timeout=60).read()
    Releases = json.loads(Metadata)
    Selected = [File for Release in Releases['releases'] for Sdk in Release.get('sdks', [Release.get('sdk', {})])
                if Sdk.get('version') == Version for File in Sdk['files'] if File.get('url') == Url and File.get('hash') == Expected]
    if len(Selected) != 1:
        raise RuntimeError('OfficialReleaseMetadataMismatch')
    Archive = Cache/'Sdk.zip'
    if not Archive.exists():
        with urllib.request.urlopen(Url, timeout=60) as Source, Archive.with_suffix('.partial').open('xb') as Destination:
            Count = 0
            while Bytes := Source.read(1024*1024):
                Count += len(Bytes)
                if Count > 512*1024*1024:
                    raise RuntimeError('SdkArchiveLimit')
                Destination.write(Bytes)
        Archive.with_suffix('.partial').rename(Archive)
    Digest = hashlib.file_digest(Archive.open('rb'), 'sha512').hexdigest()
    if Digest != Expected:
        raise RuntimeError('SdkSha512Mismatch')
    if not Output.exists():
        with zipfile.ZipFile(Archive) as Input:
            Members = Input.infolist()
            if len(Members) > 50000 or sum(Item.file_size for Item in Members) > 2*1024**3:
                raise RuntimeError('SdkExtractionLimit')
            for Item in Members:
                Parts = Item.filename.replace('\\', '/').split('/')
                if Item.filename.startswith(('/', '\\')) or any(Part in ('.', '..') or ':' in Part for Part in Parts):
                    raise RuntimeError('SdkArchivePath')
            Output.mkdir()
            Input.extractall(Output)
    Start = [str(Output/'dotnet.exe')]
    SignatureCommand = "$S=Get-AuthenticodeSignature -LiteralPath '"+str(Output/'dotnet.exe')+"'; [pscustomobject]@{Status=[string]$S.Status;Subject=$S.SignerCertificate.Subject;Thumbprint=$S.SignerCertificate.Thumbprint}|ConvertTo-Json -Compress"
    Signature = subprocess.run(['C:/Windows/System32/WindowsPowerShell/v1.0/powershell.exe', '-NoProfile', '-NonInteractive', '-Command', SignatureCommand],
        capture_output=True, text=True, creationflags=subprocess.CREATE_NO_WINDOW, check=True)
    Trust = json.loads(Signature.stdout)
    if Trust['Status'] != 'Valid' or 'Microsoft Corporation' not in Trust['Subject']:
        raise RuntimeError('SdkAuthenticodeMismatch')
    VersionResult = subprocess.run([*Start, '--version'], capture_output=True, text=True, creationflags=subprocess.CREATE_NO_WINDOW, check=True)
    if VersionResult.stdout.strip() != Version:
        raise RuntimeError('InstalledSdkMismatch')
    Receipt = {'SdkVersion': Version, 'Url': Url, 'Sha512': Digest, 'MetadataUrl': MetadataUrl,
               'MetadataSha256': hashlib.sha256(Metadata).hexdigest(), 'InstallRoot': str(Output), 'Authenticode': Trust,
               'Scope': 'Official portable SDK; explicit owner authorization; no global PATH, registry or installer UI changes'}
    (Cache/'OfficialReleaseMetadata.json').write_bytes(Metadata)
    (Cache/'VerifiedInstall.json').write_text(json.dumps(Receipt, indent=2))
    print(json.dumps(Receipt), flush=True)


if __name__ == '__main__':
    Main()
