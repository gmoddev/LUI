"""Stage admitted CAD with the public SDK, then archive qualified distributions."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tarfile
import zipfile
Root=Path('C:/Sandbox/Codex');Artifacts=Root/'Artifacts/LUIApplicationPackaging-20261209/Continuation'
Workspace=Root/'Workspaces/LUIApplicationPackaging-20261209'
def Hash(File):
    with File.open('rb') as Input:return hashlib.file_digest(Input,'sha256').hexdigest()
Parser=argparse.ArgumentParser();Parser.add_argument('Action',choices=['cad','archives']);Options=Parser.parse_args()
if Options.Action=='cad':
    Output=Artifacts/'CADFinalC1';Output.mkdir(exist_ok=False);Sdk=Artifacts/'SdkWindowsC6'
    os.environ['PATH']='C:/Windows/System32;C:/Windows'
    for Name in ['DOTNET_ROOT','DOTNET_ROOT_X64','DOTNET_HOST_PATH']:os.environ.pop(Name,None)
    Cli=Sdk/'Cli/lui.exe';Input=Workspace/'build/packaging/CADInputQualified';Keys=Artifacts/'QualificationC8/Keys'
    Package=Output/'CAD.lpac';Signature=Output/'CAD.sig';Debug=Output/'CAD.ldbg';Recipient=Output/'Recipient'
    Report={'Scope':'PSAP-CAD 4f4393262810b6cf9e2574c18f999f76fe67b716, unchanged admitted 16-module pure domain/protocol synthetic workload; no new admission or operational data',
        'SdkManifestSha256':Hash(Sdk/'SdkManifest.json'),'Commands':[]}
    def Run(Name,Arguments):
        Result=subprocess.run([str(Value) for Value in Arguments],capture_output=True,text=True,timeout=60,creationflags=subprocess.CREATE_NO_WINDOW)
        Record={'Name':Name,'ExitCode':Result.returncode,'Stdout':Result.stdout,'Stderr':Result.stderr}
        Report['Commands'].append(Record);(Output/'Evidence.json').write_text(json.dumps(Report,indent=2))
        assert Result.returncode==0,Record
        return Result.stdout
    Source=Run('Source',[Cli,'run',Input/'lui.json','--sdk',Sdk,'--mode','headless'])
    Run('Build',[Cli,'build',Input/'lui.json','--sdk',Sdk,'--format','lpac','--identity','test.cad','--version','1.0.0','--output',Package,'--debug-output',Debug])
    Run('Sign',[Cli,'sign',Package,'--sdk',Sdk,'--key',Keys/'Private.pem','--output',Signature])
    Run('Verify',[Cli,'verify',Package,'--sdk',Sdk,'--signature',Signature,'--publisher-key',Keys/'Publisher.pem','--debug',Debug])
    Run('Distribution',[Cli,'build',Package,'--sdk',Sdk,'--mode','headless','--signature',Signature,'--publisher-key',Keys/'Publisher.pem','--output',Recipient])
    Standalone=Run('Standalone',[Recipient/'LuiHeadlessHost.exe','--package',Recipient/'Application/App.lpac','--signature',Recipient/'Application/App.lpac.sig',
        '--publisher-key',Recipient/'Application/Publisher.pem'])
    assert Source==Standalone
    assert not any(File.suffix in ['.luau','.pdb'] or File.name in ['Private.pem','lui.exe','LuiProjectTool.exe','LuiTypeCheck.exe'] for File in Recipient.rglob('*'))
    Report.update(Passed=True,SourceEqualsPackage=True,PackageBytes=Package.stat().st_size,DebugBytes=Debug.stat().st_size,
        RecipientBytes=sum(File.stat().st_size for File in Recipient.rglob('*') if File.is_file()),PackageSha256=Hash(Package),DebugSha256=Hash(Debug))
    (Output/'Evidence.json').write_text(json.dumps(Report,indent=2));print(json.dumps(Report))
else:
    Output=Artifacts/'Distributions';Output.mkdir(exist_ok=False);Receipt={}
    Inputs=[('SdkWindows',Artifacts/'SdkWindowsC6',False),('SdkLinux',Artifacts/'SdkLinuxC2',True),
        ('SyntheticWindowsDesktop',Artifacts/'QualificationC8/DesktopRecipient',False),
        ('SyntheticWindowsCrypto',Artifacts/'QualificationC8/CryptoRecipient',False),
        ('SyntheticWindowsCAD',Artifacts/'CADFinalC1/Recipient',False),
        ('SyntheticLinuxDesktop',Artifacts/'LinuxQualificationC2/DesktopRecipient',True),
        ('SyntheticLinuxCrypto',Artifacts/'LinuxQualificationC2/CryptoRecipient',True)]
    for Name,Directory,Linux in Inputs:
        Files=sorted(File for File in Directory.rglob('*') if File.is_file())
        assert Files and not any(File.name=='Private.pem' for File in Files)
        Destination=Output/(Name+('.tar.gz' if Linux else '.zip'))
        if Linux:
            def Permissions(Entry):
                Entry.uid=Entry.gid=0;Entry.uname=Entry.gname='';Entry.mtime=0
                Parts=Path(Entry.name).parts;Base=Parts[-1]
                Entry.mode=0o755 if Entry.isdir() or Base in ['lui','lui-preview-host','LuiTypeCheck','LuiProjectTool','LuiHeadlessHost','lui-gtk','Start-LUI.sh'] else 0o644
                return Entry
            with tarfile.open(Destination,'w:gz',compresslevel=6) as Archive:Archive.add(Directory,arcname=Name,filter=Permissions)
        else:
            with zipfile.ZipFile(Destination,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6) as Archive:
                for File in Files:Archive.write(File,Name+'/'+File.relative_to(Directory).as_posix())
        Receipt[Destination.name]={'Sha256':Hash(Destination),'Bytes':Destination.stat().st_size,'Files':len(Files),'PayloadBytes':sum(File.stat().st_size for File in Files)}
        if not Linux:
            with zipfile.ZipFile(Destination) as Archive:
                assert Archive.testzip() is None
                assert all(hashlib.sha256(Archive.read(Name+'/'+File.relative_to(Directory).as_posix())).hexdigest()==Hash(File) for File in Files)
            Receipt[Destination.name]['RoundtripBytesVerified']=True
        print(json.dumps({Destination.name:Receipt[Destination.name]}),flush=True)
    (Output/'Archives.json').write_text(json.dumps(Receipt,indent=2))
