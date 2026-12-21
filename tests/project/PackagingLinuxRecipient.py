"""Linux SDK-only and source-free recipient on one declared GTK system profile."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import time
def Main():
    Parser=argparse.ArgumentParser();Parser.add_argument('--sdk',type=Path,required=True);Parser.add_argument('--native',type=Path,required=True)
    Parser.add_argument('--output',type=Path,required=True);Parser.add_argument('--recipient-only',action='store_true');Options=Parser.parse_args()
    Output=Options.output;Output.mkdir(parents=True,exist_ok=False);Sdk=Options.sdk;Native=Options.native
    Metadata=json.loads((Sdk/'SdkManifest.json').read_text());Hash=lambda File:hashlib.sha256(File.read_bytes()).hexdigest()
    assert all(Hash(Sdk/Name)==Digest for Name,Digest in Metadata['Files'].items())
    Cli=Sdk/Metadata['Components']['Cli'];Report={'SdkManifestSha256':Hash(Sdk/'SdkManifest.json'),'SystemProfile':subprocess.check_output(['dpkg-query','-W','libgtk-4-1','libssl3t64','libicu74','libstdc++6'],text=True).strip(),
        'InventoryFiles':len(Metadata['Files']),'Commands':[],'Scope':'Self-contained managed CLI/preview; GTK/OpenSSL/system libraries remain prerequisites. Ubuntu image, no other distro/physical display claim.'}
    def Run(Name,Arguments,Input=None,Expected=0,Environment=None):
        Result=subprocess.run([str(Value) for Value in Arguments],input=Input,capture_output=True,text=True,timeout=120,env=Environment)
        Record={'Name':Name,'Arguments':[str(Value) for Value in Arguments],'ExitCode':Result.returncode,'Stdout':Result.stdout,'Stderr':Result.stderr}
        Report['Commands'].append(Record);(Output/'Evidence.json').write_text(json.dumps(Report,indent=2))
        assert (Result.returncode==0)==(Expected==0),Record
        return Record
    Environment=os.environ.copy();Environment['PATH']='/usr/bin:/bin'
    if Options.recipient_only:
        Forbidden=['dotnet','gcc','g++','clang','cmake','make','ninja']
        assert all(shutil.which(Name) is None for Name in Forbidden)
        assert not Path('/src').exists() and not Path('/build').exists() and not Path('/opt/lui-dotnet').exists()
        Report['BuildToolchainAbsent']=Forbidden;Report['SourceAndBuildMountsAbsent']=True
    for Name in list(Environment):
        if Name.startswith('DOTNET_'):Environment.pop(Name)
    Run('Doctor',[Cli,'doctor','--sdk',Sdk,'--format','json'],Environment=Environment)
    Starter=Output/'Starter';Run('New',[Cli,'new',Starter,'--sdk',Sdk],Environment=Environment)
    Run('Check',[Cli,'check',Starter/'lui.json','--sdk',Sdk],Environment=Environment)
    Preview=Run('Preview',[Cli,'preview',Starter/'lui.json','--sdk',Sdk,'--mode','project'],Input='{"version":2,"type":"shutdown"}\n',Environment=Environment)
    assert any(json.loads(Line).get('type')=='hello' for Line in Preview['Stdout'].splitlines())
    HarnessEnvironment=Environment|{'LD_LIBRARY_PATH':str(Sdk/'Native/lib')}
    Fixture=Output/'Keys';Run('NativeSuite',[Native/'LuiApplicationPackageTests',Fixture],Environment=HarnessEnvironment)
    # Reuse the exact qualified Windows desktop source/resource bytes.
    Desktop=Output/'Desktop';shutil.copytree(Output.parent/'QualificationC5/Desktop',Desktop)
    Package=Output/'Desktop.lpac';Signature=Output/'Desktop.sig'
    Run('Build',[Cli,'build',Desktop/'lui.json','--sdk',Sdk,'--format','lpac','--identity','test.desktop','--version','1.0.0','--output',Package,'--debug-output',Output/'Desktop.ldbg'],Environment=Environment)
    Run('Sign',[Cli,'sign',Package,'--sdk',Sdk,'--key',Fixture/'Private.pem','--output',Signature],Environment=Environment)
    Run('Debug',[Cli,'verify',Package,'--sdk',Sdk,'--signature',Signature,'--publisher-key',Fixture/'Publisher.pem','--debug',Output/'Desktop.ldbg'],Environment=Environment)
    Windows=Output.parent/'QualificationC7'
    assert Hash(Package)==Hash(Windows/'Desktop.lpac')
    Report['PortableArchiveIdenticalToWindows']=True
    Run('WindowsSignature',[Cli,'verify',Package,'--sdk',Sdk,'--signature',Windows/'Desktop.lpac.sig','--publisher-key',Windows/'Keys/Publisher.pem','--debug',Windows/'Desktop.ldbg'],Environment=Environment)
    Recipient=Output/'DesktopRecipient'
    Run('Distribution',[Cli,'build',Package,'--sdk',Sdk,'--mode','project','--signature',Signature,'--publisher-key',Fixture/'Publisher.pem','--output',Recipient],Environment=Environment)
    assert not list(Recipient.rglob('*.luau')) and not list(Recipient.rglob('LuiTypeCheck*'))
    Display=Environment|{'GDK_BACKEND':'x11','GSK_RENDERER':'cairo','GTK_A11Y':'none','GTK_USE_PORTAL':'0','G_DEBUG':'fatal-criticals'}
    WidgetTest=Native/('LuiGtkPackageTests' if Options.recipient_only else 'backends/gtk4/LuiGtkPackageTests')
    Run('NativeWidgets',['xvfb-run','-a','dbus-run-session','--',WidgetTest,Package,Signature,Fixture/'Publisher.pem',Output/'NativeWidgets.json'],Environment=Display|{'LD_LIBRARY_PATH':str(Sdk/'Native/lib')})
    # Public native host process: entry owns its bounded window retirement.
    with (Desktop/'Src/Main.luau').open('a') as File:
        File.write('\ntask.delay(0.6,function() W:Destroy() end)\n')
    LaunchPackage=Output/'Launch.lpac';LaunchSignature=Output/'Launch.sig'
    Run('LaunchBuild',[Cli,'build',Desktop/'lui.json','--sdk',Sdk,'--format','lpac','--identity','test.launch','--version','1.0.0','--output',LaunchPackage],Environment=Environment)
    Run('LaunchSign',[Cli,'sign',LaunchPackage,'--sdk',Sdk,'--key',Fixture/'Private.pem','--output',LaunchSignature],Environment=Environment)
    shutil.copy2(LaunchPackage,Recipient/'Application/App.lpac');shutil.copy2(LaunchSignature,Recipient/'Application/App.lpac.sig')
    shutil.move(Desktop,Output/'DesktopSourceUnavailable')
    Run('NativeHost',['xvfb-run','-a','dbus-run-session','--','sh',Recipient/'Start-LUI.sh'],Environment=Display)
    Crypto=Output/'Crypto';shutil.copytree(Sdk/'Examples/digest',Crypto)
    CryptoPackage=Output/'Crypto.lpac';CryptoSignature=Output/'Crypto.sig'
    Run('CryptoCheck',[Cli,'check',Crypto/'lui.json','--sdk',Sdk],Environment=Environment)
    Run('CryptoBuild',[Cli,'build',Crypto/'lui.json','--sdk',Sdk,'--format','lpac','--identity','test.crypto','--version','1.0.0','--target','LinuxX64','--output',CryptoPackage],Environment=Environment)
    Run('CryptoSign',[Cli,'sign',CryptoPackage,'--sdk',Sdk,'--key',Fixture/'Private.pem','--output',CryptoSignature],Environment=Environment)
    CryptoRecipient=Output/'CryptoRecipient'
    Run('CryptoDistribution',[Cli,'build',CryptoPackage,'--sdk',Sdk,'--mode','headless','--signature',CryptoSignature,'--publisher-key',Fixture/'Publisher.pem','--providers','Crypto','--output',CryptoRecipient],Environment=Environment)
    Digest=Run('CryptoRecipient',['sh',CryptoRecipient/'Start-LUI.sh','--stdio'],Input='abc',Environment=Environment)
    assert Digest['Stdout'].strip()==hashlib.sha256(b'abc').hexdigest()
    Report['Passed']=True;(Output/'Evidence.json').write_text(json.dumps(Report,indent=2))
    print(json.dumps({'Passed':True,'Evidence':str(Output/'Evidence.json')}))
if __name__=='__main__':Main()
