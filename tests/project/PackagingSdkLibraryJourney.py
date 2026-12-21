"""Actual extracted SDK: reusable source package through signed app recipient."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import shutil
import subprocess
Parser=argparse.ArgumentParser();Parser.add_argument('--sdk',type=Path,required=True);Parser.add_argument('--output',type=Path,required=True);Options=Parser.parse_args()
Sdk=Options.sdk;Output=Options.output;Output.mkdir(exist_ok=False);Cli=Sdk/'Cli/lui.exe'
ctypes.windll.kernel32.SetErrorMode(0x8003)
os.environ['PATH']='C:/Windows/System32;C:/Windows'
for Name in ['DOTNET_ROOT','DOTNET_ROOT_X64','DOTNET_HOST_PATH']:os.environ.pop(Name,None)
Temporary=Output/'Temporary';Temporary.mkdir();os.environ['TEMP']=os.environ['TMP']=str(Temporary)
Report={'Scope':'Public SDK only, restricted PATH, local reusable source package and existing resolver into signed LPAC; no compiler/SDK invocation','Commands':[]}
def Run(Name,Arguments):
    Result=subprocess.run([str(Value) for Value in Arguments],capture_output=True,text=True,timeout=90,creationflags=subprocess.CREATE_NO_WINDOW)
    Record={'Name':Name,'ExitCode':Result.returncode,'Stdout':Result.stdout,'Stderr':Result.stderr};Report['Commands'].append(Record)
    (Output/'Evidence.json').write_text(json.dumps(Report,indent=2));assert Result.returncode==0,Record
    return Result.stdout
for Template in ['commands','workbench','spec-cli','parallel-data']:
    Project=Output/('Template-'+Template)
    Run('TemplateNew-'+Template,[Cli,'new',Project,'--template',Template,'--sdk',Sdk])
    Run('TemplateCheck-'+Template,[Cli,'check',Project/'lui.json','--sdk',Sdk])
Catalog=Output/'Catalog';Library=Catalog/'Greeter/1.0.0'
Run('Init',[Cli,'package','init',Library,'--name','Greeter','--version','1.0.0','--license','MIT'])
(Library/'Main.luau').write_text('return table.freeze({Answer=42})\n')
Archive=Library.parent/'1.0.0.luipkg';Run('Pack',[Cli,'package','pack',Library,'--output',Archive])
Run('VerifyLibrary',[Cli,'package','verify',Archive]);shutil.move(Library,Output/'LibrarySource')
App=Output/'Consumer';Run('New',[Cli,'new',App,'--sdk',Sdk])
(App/'Src/Main.luau').write_text('local G=require("@Greeter/Main")\nassert(G.Answer==42)\nprint("[LUI:SdkPackage] Ready")\n')
Run('Add',[Cli,'package','add','Greeter','--manifest',App/'lui.json','--version','1.0.0'])
Run('Restore',[Cli,'package','restore',App/'lui.json','--sdk',Sdk,'--source',Catalog])
Run('LockedCacheRestore',[Cli,'package','restore',App/'lui.json','--sdk',Sdk,'--locked','true','--output','lui.locked.json'])
Run('Inspect',[Cli,'package','inspect',App/'lui.json','--sdk',Sdk])
Resolved=App/'lui.resolved.json';Run('Check',[Cli,'check',Resolved,'--sdk',Sdk])
Source=Run('Source',[Cli,'run',Resolved,'--sdk',Sdk,'--mode','headless','--diagnostics','development'])
Package=Output/'Consumer.lpac';Signature=Output/'Consumer.sig';Debug=Output/'Consumer.ldbg';Keys=Output.parent/'QualificationC8/Keys'
Run('Compile',[Cli,'build',Resolved,'--sdk',Sdk,'--format','lpac','--identity','test.restored','--version','1.0.0','--output',Package,'--debug-output',Debug])
Run('Sign',[Cli,'sign',Package,'--sdk',Sdk,'--key',Keys/'Private.pem','--output',Signature])
Run('VerifyDebug',[Cli,'verify',Package,'--sdk',Sdk,'--signature',Signature,'--publisher-key',Keys/'Publisher.pem','--debug',Debug])
Recipient=Output/'Recipient';Run('Distribution',[Cli,'build',Package,'--sdk',Sdk,'--mode','headless','--signature',Signature,'--publisher-key',Keys/'Publisher.pem','--output',Recipient])
shutil.move(App,Output/'SourceUnavailable')
Standalone=Run('Standalone',[Recipient/'LuiHeadlessHost.exe','--package',Recipient/'Application/App.lpac','--signature',Recipient/'Application/App.lpac.sig','--publisher-key',Recipient/'Application/Publisher.pem','--diagnostics','development'])
assert Standalone==Source and '[LUI:SdkPackage] Ready' in Standalone
assert not list(Recipient.rglob('*.luau')) and not list(Recipient.rglob('Private.pem'))
Report['Passed']=True;(Output/'Evidence.json').write_text(json.dumps(Report,indent=2));print('[LUI:SdkPackage] Passed')
