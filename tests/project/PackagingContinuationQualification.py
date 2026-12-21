"""Focused complete-SDK, signed native and desktop recipient qualification."""
import argparse
import base64
import ctypes
import hashlib
import importlib.util
import json
import os
import platform
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time
import zlib


Trace=None
def Run(Arguments, Expected=0, Input=None):
    Started=time.perf_counter()
    Result=subprocess.run([str(Value) for Value in Arguments],input=Input,capture_output=True,text=True,timeout=90,
        creationflags=subprocess.CREATE_NO_WINDOW)
    Record={'Arguments':[str(Value) for Value in Arguments],'ExitCode':Result.returncode,'Stdout':Result.stdout,'Stderr':Result.stderr,
            'Milliseconds':(time.perf_counter()-Started)*1000}
    if Trace:
        with Trace.open('a',encoding='utf-8') as File:File.write(json.dumps(Record)+'\n')
    if (Expected==0)!=(Result.returncode==0):raise RuntimeError(json.dumps(Record))
    return Record


def Main():
    global Trace
    Parser=argparse.ArgumentParser();Parser.add_argument('--sdk',type=Path,required=True)
    Parser.add_argument('--native',type=Path,required=True);Parser.add_argument('--output',type=Path,required=True)
    Options=Parser.parse_args();Sdk=Options.sdk.resolve();Native=Options.native.resolve();Output=Options.output.resolve()
    Output.mkdir(parents=True,exist_ok=False)
    Temporary=Output/'Temporary';Temporary.mkdir();os.environ['TEMP']=os.environ['TMP']=str(Temporary)
    Trace=Output/'Commands.jsonl'
    ctypes.windll.kernel32.SetErrorMode(0x0001|0x0002|0x8000)
    Metadata=json.loads((Sdk/'SdkManifest.json').read_text())
    Hash=lambda File:hashlib.sha256(File.read_bytes()).hexdigest()
    assert all(Hash(Sdk/Name)==Digest for Name,Digest in Metadata['Files'].items())
    Cli=Sdk/Metadata['Components']['Cli'];Tool=Sdk/Metadata['Components']['ProjectTool']
    Host=Sdk/Metadata['Components']['NativeHost'];Headless=Sdk/Metadata['Components']['HeadlessHost']
    os.environ['PATH']='C:/Windows/System32;C:/Windows'
    for Name in ['DOTNET_ROOT','DOTNET_ROOT_X64','DOTNET_HOST_PATH','LUI_SDK']:
        os.environ.pop(Name,None)
    Report={'SdkManifestSha256':Hash(Sdk/'SdkManifest.json'),'InventoryFiles':len(Metadata['Files']),'SystemProfile':platform.platform(),
            'SourceBuildToolchainOnPath':False,'Doctor':Run([Cli,'doctor','--sdk',Sdk,'--format','json'])}
    KeyFixture=Output/'Keys'
    Report['NativeSuite']=Run([Native/'LuiApplicationPackageTests.exe',KeyFixture])
    Starter=Output/'Starter'
    Report['New']=Run([Cli,'new',Starter,'--sdk',Sdk])
    Report['SourceCheck']=Run([Cli,'check',Starter/'lui.json','--sdk',Sdk])
    Report['SourceStage']=Run([Cli,'stage',Starter/'lui.json','--sdk',Sdk,'--output',Output/'StarterStaged'])
    Report['SourceVerify']=Run([Cli,'verify',Output/'StarterStaged','--sdk',Sdk])
    Report['Preview']=Run([Cli,'preview',Starter/'lui.json','--sdk',Sdk,'--mode','project'],Input='{"version":2,"type":"shutdown"}\n')
    assert any(json.loads(Line).get('type')=='hello' for Line in Report['Preview']['Stdout'].splitlines())
    Crypto=Output/'CryptoSource'
    # Digest is a shipped example, outside the CLI's curated template names.
    shutil.copytree(Sdk/'Examples/digest',Crypto)
    Report['CryptoExample']={'Files':{Name:Digest for Name,Digest in Metadata['Files'].items() if Name.startswith('Examples/digest/')}}
    Report['CryptoCheck']=Run([Cli,'check',Crypto/'lui.json','--sdk',Sdk])
    Digest=hashlib.sha256(b'abc').hexdigest()
    Report['CryptoSource']=Run([Cli,'run',Crypto/'lui.json','--sdk',Sdk,'--mode','headless','--providers','Crypto','--stdio','true'],Input='abc')
    assert Report['CryptoSource']['Stdout'].strip()==Digest
    CryptoPackage=Output/'Crypto.lpac';CryptoSignature=Output/'Crypto.sig'
    Report['CryptoBuild']=Run([Cli,'build',Crypto/'lui.json','--sdk',Sdk,'--format','lpac','--identity','test.crypto','--version','1.0.0',
        '--target','WindowsX64','--output',CryptoPackage,'--debug-output',Output/'Crypto.ldbg'])
    Report['CryptoSign']=Run([Cli,'sign',CryptoPackage,'--sdk',Sdk,'--key',KeyFixture/'Private.pem','--output',CryptoSignature])
    Report['CryptoDebug']=Run([Cli,'verify',CryptoPackage,'--sdk',Sdk,'--signature',CryptoSignature,'--publisher-key',KeyFixture/'Publisher.pem','--debug',Output/'Crypto.ldbg'])
    CryptoRecipient=Output/'CryptoRecipient'
    Report['CryptoDistribution']=Run([Cli,'build',CryptoPackage,'--sdk',Sdk,'--mode','headless','--output',CryptoRecipient,
        '--signature',CryptoSignature,'--publisher-key',KeyFixture/'Publisher.pem','--providers','Crypto'])
    shutil.move(Crypto,Output/'CryptoSourceUnavailable')
    CryptoArguments=[CryptoRecipient/'LuiHeadlessHost.exe','--package',CryptoRecipient/'Application/App.lpac','--signature',CryptoRecipient/'Application/App.lpac.sig',
        '--publisher-key',CryptoRecipient/'Application/Publisher.pem','--stdio']
    Report['CryptoRecipientDenied']=Run(CryptoArguments,Expected=1,Input='abc')
    Report['CryptoRecipient']=Run([*CryptoArguments,'--provider','Crypto'],Input='abc')
    assert Report['CryptoRecipient']['Stdout'].strip()==Digest
    Spec=importlib.util.spec_from_file_location('RecipientModules',Path(__file__).parents[1]/'headless/SdkRecipient.py')
    Module=importlib.util.module_from_spec(Spec);Spec.loader.exec_module(Module)
    Child=subprocess.Popen([str(Value) for Value in [*CryptoArguments,'--provider','Crypto']],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
        creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        time.sleep(0.2);Images=Module.Modules(Child.pid)
        Captured=[Name for Name in Images if Path(Name).name.lower()=='crypto.dll']
        assert len(Captured)==1 and Path(Captured[0]).is_relative_to(Temporary)
        CapturedHash=Hash(Path(Captured[0]))
        assert CapturedHash==Metadata['Files']['Examples/digest/Native/LuiCrypto.dll']
        with Trace.open('a',encoding='utf-8') as File:File.write(json.dumps({'LoadedImages':Images,'CapturedSha256':CapturedHash})+'\n')
        Data,Error=Child.communicate(b'abc',timeout=10)
        assert Child.returncode==0 and Data.strip()==Digest.encode() and not Error
        Required={'luiruntime.dll','vcruntime140.dll','msvcp140.dll'}
        Bundled=[Name for Name in Images if Path(Name).name.lower() in Required]
        assert len(Bundled)==len(Required) and all(Path(Name).is_relative_to(CryptoRecipient) for Name in Bundled)
        assert not any(Path(Name).name.lower() in {'coreclr.dll','microsoft.ui.xaml.dll'} for Name in Images)
        # The existing native loader retires its temporary image at process exit.
        assert not Path(Captured[0]).exists()
        Report['CryptoLoadedModules']={'Images':Images,'BundledCppRuntime':True,'NoClrOrPresentation':True,'CapturedImageUnderOwnedTemp':True,'CapturedSha256':CapturedHash,'CapturedImageRetired':True}
    finally:
        if Child.poll() is None:Child.kill();Child.wait(timeout=5)
    assert not list(CryptoRecipient.rglob('*.luau')) and not list(CryptoRecipient.rglob('*.pdb'))
    assert not list(CryptoRecipient.rglob('coreclr.dll')) and not list(CryptoRecipient.rglob('LuiTypeCheck*'))
    Desktop=Output/'Desktop';(Desktop/'Src').mkdir(parents=True)
    (Desktop/'Src/Main.luau').write_text('''local W=Instance.new("Window",{Title="LUI packaging qualification",Size=UDim2.fromOffset(400,240)})
local B=Instance.new("TextButton",{Name="PackageButton",Text="Activate",Parent=W,Size=UDim2.fromOffset(160,40)})
B.Activated:Connect(function() B.Text="Activated" end)
Instance.new("ImageLabel",{Name="PackageImage",Parent=W,Position=UDim2.fromOffset(0,60),Size=UDim2.fromOffset(32,32),Source="Icon.png"})
W.Visible=true
''',encoding='utf-8')
    def Chunk(Name,Data):return struct.pack('>I',len(Data))+Name+Data+struct.pack('>I',zlib.crc32(Name+Data)&0xffffffff)
    (Desktop/'Icon.png').write_bytes(b'\x89PNG\r\n\x1a\n'+Chunk(b'IHDR',struct.pack('>IIBBBBB',1,1,8,6,0,0,0))+
        Chunk(b'IDAT',zlib.compress(b'\x00\x20\xa0\x60\xff'))+Chunk(b'IEND',b''))
    Manifest={'SchemaVersion':2,'Script':'Src/Main.luau','Capabilities':[],'Extensions':[],'ExtensionDeclarations':[],
        'Assets':['Icon.png'],'Diagnostics':{'Mode':'Restricted'},'Modules':{'Root':'Src','Files':['Main.luau'],'Requires':[],'Dependencies':[]}}
    (Desktop/'lui.json').write_text(json.dumps(Manifest))
    Package=Output/'Desktop.lpac';Signature=Output/'Desktop.lpac.sig';Debug=Output/'Desktop.ldbg'
    Report['Build']=Run([Cli,'build',Desktop/'lui.json','--sdk',Sdk,'--format','lpac','--identity','test.desktop','--version','1.0.0','--output',Package,'--debug-output',Debug])
    Report['Sign']=Run([Cli,'sign',Package,'--sdk',Sdk,'--key',KeyFixture/'Private.pem','--output',Signature])
    Report['Verify']=Run([Cli,'verify',Package,'--sdk',Sdk,'--signature',Signature,'--publisher-key',KeyFixture/'Publisher.pem','--debug',Debug])
    Recipient=Output/'DesktopRecipient'
    Report['Distribution']=Run([Cli,'build',Package,'--sdk',Sdk,'--mode','project','--output',Recipient,
        '--signature',Signature,'--publisher-key',KeyFixture/'Publisher.pem'])
    assert not list(Recipient.rglob('*.luau')) and not list(Recipient.rglob('Private.pem')) and not list(Recipient.rglob('LuiTypeCheck*'))
    assert not list(Recipient.rglob('LuiProjectTool*')) and not list(Recipient.rglob('lui.exe'))
    Report['DesktopSource']=Run([sys.executable,Path(__file__).with_name('NativeDesktopLaunch.py'),'--host',Host,
        '--input',Desktop/'lui.json','--report',Output/'DesktopSource.json'])
    Report['DesktopCompiled']=Run([sys.executable,Path(__file__).with_name('NativeDesktopLaunch.py'),'--host',Recipient/'Lui.WinUI.exe',
        '--input',Recipient/'Application/App.lpac','--signature',Recipient/'Application/App.lpac.sig',
        '--publisher-key',Recipient/'Application/Publisher.pem','--report',Output/'DesktopCompiled.json'])
    (Output/'Evidence.json').write_text(json.dumps(Report,indent=2))
    print(json.dumps({'Result':'Passed','Evidence':str(Output/'Evidence.json')}))


if __name__=='__main__':Main()
