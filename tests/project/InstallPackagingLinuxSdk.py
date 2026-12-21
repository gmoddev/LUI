"""Official hash-verified SDK inside the task-owned Linux image only."""
import hashlib
import json
from pathlib import Path
import tarfile
import urllib.request
Version='10.0.402'
MetadataUrl='https://builds.dotnet.microsoft.com/dotnet/release-metadata/10.0/releases.json'
Metadata=urllib.request.urlopen(MetadataUrl,timeout=60).read()
Url=f'https://builds.dotnet.microsoft.com/dotnet/Sdk/{Version}/dotnet-sdk-{Version}-linux-x64.tar.gz'
Files=[File for Release in json.loads(Metadata)['releases'] for Sdk in Release.get('sdks',[Release.get('sdk',{})])
    if Sdk.get('version')==Version for File in Sdk['files'] if File.get('url')==Url]
assert len(Files)==1
Archive=Path('/tmp/LuiSdk.tar.gz')
with urllib.request.urlopen(Url,timeout=60) as Input,Archive.open('xb') as Output:
    Count=0
    while Bytes:=Input.read(1024*1024):
        Count+=len(Bytes);assert Count<512*1024*1024;Output.write(Bytes)
Digest=hashlib.file_digest(Archive.open('rb'),'sha512').hexdigest()
assert Digest==Files[0]['hash'].lower()
Root=Path('/opt/lui-dotnet');Root.mkdir()
with tarfile.open(Archive) as Input:Input.extractall(Root,filter='data')
(Root/'PackagingInstall.json').write_text(json.dumps({'SdkVersion':Version,'Url':Url,'Sha512':Digest,
    'MetadataUrl':MetadataUrl,'MetadataSha256':hashlib.sha256(Metadata).hexdigest()},indent=2))
Archive.unlink()
