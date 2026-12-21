"""Extract public Linux distributions on the recipient-only system profile."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
Artifacts=Path('/artifacts');Archives=Artifacts/'Distributions';Output=Artifacts/'ArchiveQualificationC1';Output.mkdir(exist_ok=False)
assert all(shutil.which(Name) is None for Name in ['dotnet','gcc','g++','cmake','make','ninja'])
Receipt=json.loads((Archives/'Archives.json').read_text());Report={'BuildToolsAbsent':True,'Commands':[]}
def Run(Name,Arguments):
    Result=subprocess.run([str(Value) for Value in Arguments],capture_output=True,text=True,timeout=90)
    Record={'Name':Name,'ExitCode':Result.returncode,'Stdout':Result.stdout,'Stderr':Result.stderr};Report['Commands'].append(Record)
    (Output/'Evidence.json').write_text(json.dumps(Report,indent=2));assert Result.returncode==0,Record
    return Result.stdout
for Name in ['SdkLinux','SyntheticLinuxDesktop','SyntheticLinuxCrypto']:
    Archive=Archives/(Name+'.tar.gz')
    with Archive.open('rb') as Input:assert hashlib.file_digest(Input,'sha256').hexdigest()==Receipt[Archive.name]['Sha256']
    with tarfile.open(Archive) as Input:Input.extractall(Output,filter='data')
Sdk=Output/'SdkLinux';Metadata=json.loads((Sdk/'SdkManifest.json').read_text())
for Name,Digest in Metadata['Files'].items():
    with (Sdk/Name).open('rb') as Input:assert hashlib.file_digest(Input,'sha256').hexdigest()==Digest
Cli=Sdk/Metadata['Components']['Cli'];Run('Doctor',[Cli,'doctor','--sdk',Sdk])
Project=Output/'App';Run('New',[Cli,'new',Project,'--sdk',Sdk]);Run('Check',[Cli,'check',Project/'lui.json','--sdk',Sdk])
Run('Desktop',['xvfb-run','-a','dbus-run-session','--',Output/'SyntheticLinuxDesktop/Start-LUI.sh'])
Result=subprocess.run([Output/'SyntheticLinuxCrypto/Start-LUI.sh','--stdio'],input=b'abc',capture_output=True,timeout=20)
assert Result.returncode==0 and Result.stdout.strip()==hashlib.sha256(b'abc').hexdigest().encode() and not Result.stderr
Report.update(Passed=True,ExecutableModesPreserved=True,SdkInventoryVerified=True,CryptoDigestVerified=True)
(Output/'Evidence.json').write_text(json.dumps(Report,indent=2));print('[LUI:ArchiveRecipient] Passed')
