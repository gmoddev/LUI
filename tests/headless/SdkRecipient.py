"""Small Windows recipient probe; exact extracted SDK, restricted PATH, no build.

Can run on a second existing Windows machine without compilation or a database.
This is a fresh application directory, not evidence of a freshly installed OS.
"""
import argparse
import ctypes
from ctypes import wintypes
import hashlib
import json
import os
import platform
from pathlib import Path
import socket
import subprocess
import tarfile
import tempfile
import time


def Hash(P):return hashlib.sha256(P.read_bytes()).hexdigest()


def Modules(Pid):
    Kernel=ctypes.WinDLL('kernel32',use_last_error=True);Psapi=ctypes.WinDLL('psapi',use_last_error=True)
    Kernel.OpenProcess.argtypes=[wintypes.DWORD,wintypes.BOOL,wintypes.DWORD];Kernel.OpenProcess.restype=wintypes.HANDLE
    Kernel.CloseHandle.argtypes=[wintypes.HANDLE]
    Psapi.EnumProcessModules.argtypes=[wintypes.HANDLE,ctypes.c_void_p,wintypes.DWORD,ctypes.POINTER(wintypes.DWORD)]
    Psapi.GetModuleFileNameExW.argtypes=[wintypes.HANDLE,wintypes.HMODULE,wintypes.LPWSTR,wintypes.DWORD]
    Handle=Kernel.OpenProcess(0x410,False,Pid);assert Handle
    try:
        Values=(wintypes.HMODULE*512)();Count=wintypes.DWORD();assert Psapi.EnumProcessModules(Handle,Values,ctypes.sizeof(Values),ctypes.byref(Count));assert Count.value<=ctypes.sizeof(Values)
        Names=[]
        for Item in Values[:Count.value//ctypes.sizeof(wintypes.HMODULE)]:
            Text=ctypes.create_unicode_buffer(32768);assert Psapi.GetModuleFileNameExW(Handle,Item,Text,len(Text));Names.append(Text.value)
        return Names
    finally:Kernel.CloseHandle(Handle)


def Main():
    assert os.name=='nt'
    ctypes.windll.kernel32.SetErrorMode(0x8003)
    Parser=argparse.ArgumentParser(description=__doc__);Parser.add_argument('--archive',type=Path,required=True);Parser.add_argument('--output',type=Path,required=True);Options=Parser.parse_args()
    Report={'SchemaVersion':1,'ArchiveSha256':Hash(Options.archive),'Profile':'Fresh application folder on an existing Windows host; no fresh OS claim','Host':platform.node(),'Platform':platform.platform(),'CompilerOrToolchainInvoked':False,'Commands':[]}
    with tempfile.TemporaryDirectory(prefix='LuiRecipient-') as Folder:
        Directory=Path(Folder)
        with tarfile.open(Options.archive) as Tar:Tar.extractall(Directory,filter='data')
        ManifestPath=next(Directory.glob('*/MilestoneManifest.json'));Sdk=ManifestPath.parent;Manifest=json.loads(ManifestPath.read_text());assert Manifest['Target']=='WindowsX64'
        assert all(Hash(Sdk/Name)==Digest for Name,Digest in Manifest['Files'].items());Native=Sdk/'Native/WindowsX64'
        Report.update(ManifestSha256=Hash(ManifestPath),SourceRevision=Manifest['SourceRevision'],Flavor=Manifest['Flavor'],FileHashesVerified=True)
        Project=Directory/'App';(Project/'Src').mkdir(parents=True)
        Aliases=['Service','Json']+(['PostgreSQL'] if Manifest['Flavor']=='PostgreSQL' else [])
        Dependencies=[];Packages=[];Declarations=[]
        for Alias in Aliases:
            Name=Alias+'.luau';Vendor=Project/'Vendor'/Alias;Vendor.mkdir(parents=True);(Vendor/Name).write_bytes((Sdk/'libraries'/Alias/Name).read_bytes())
            Dependencies.append({'Alias':Alias,'Root':'Vendor/'+Alias,'Files':[Name],'Requires':['Json'] if Alias=='PostgreSQL' else []});Packages.append({'Alias':Alias,'Provenance':{'Kind':'LocalVendor','Id':'LUIRecipient'},'Files':[{'Path':Name,'Sha256':Hash(Vendor/Name)}]})
            if (Sdk/'libraries'/Alias/'Host.json').exists():(Project/(Alias+'.json')).write_bytes((Sdk/'libraries'/Alias/'Host.json').read_bytes());Declarations.append(Alias+'.json')
        Source="local Service=require('@Service/Service');assert(Service.Ready());task.delay(0.8,function() Service.Stop() end)"
        Profile=None
        with socket.socket() as Reservation:
            Reservation.bind(('127.0.0.1',0))
            if Manifest['Flavor']=='PostgreSQL':
                Secret=Project/'SyntheticPassword';Secret.write_text('SYNTHETIC_RECIPIENT_CANARY')
                Profile={'Id':'Qualification','Address':'127.0.0.1','Host':'localhost','Port':Reservation.getsockname()[1],'Database':'synthetic','User':'synthetic','PasswordFile':str(Secret),'AllowInsecureLoopback':True,'TimeoutMs':500}
                (Project/'Profile.json').write_text(json.dumps(Profile))
                Source="local Service=require('@Service/Service');local PostgreSQL=require('@PostgreSQL/PostgreSQL');assert(Service.Ready());PostgreSQL.Open('Qualification',function(Pool,E) assert(Pool and not E);Pool:Query('SELECT 1',{},function(R,F) assert(not F and not R.Ok and R.Code=='ConnectionFailed' and R.Outcome=='NotSent');Pool:Close();task.delay(0.8,function() Service.Stop() end) end) end)"
            (Project/'Src/Main.luau').write_text(Source)
            (Project/'lui.json').write_text(json.dumps({'SchemaVersion':2,'Script':'Src/Main.luau','Capabilities':['HostServices'],'Extensions':[],'Assets':[],'ExtensionDeclarations':Declarations,'Diagnostics':{'Mode':'Development'},'Modules':{'Root':'Src','Files':['Main.luau'],'Requires':Aliases,'Lock':'Modules.lock.json','Dependencies':Dependencies}}))
            (Project/'Modules.lock.json').write_text(json.dumps({'SchemaVersion':1,'Packages':Packages}))
            Environment=os.environ.copy();Environment['PATH']=str(Path(os.environ['SystemRoot'])/'System32')+';'+os.environ['SystemRoot']
            for Key in list(Environment):
                if Key.upper().startswith('PG') or Key.upper().startswith('LUAU_'):Environment.pop(Key)
            def Run(Name,Arguments):
                R=subprocess.run(Arguments,capture_output=True,text=True,env=Environment,creationflags=subprocess.CREATE_NO_WINDOW,timeout=10);Report['Commands'].append({'Name':Name,'Exit':R.returncode,'Stdout':R.stdout,'Stderr':R.stderr});assert R.returncode==0,(Name,R.stdout,R.stderr);return R
            Run('TypeCheck',[str(Native/'LuiTypeCheck.exe'),str(Sdk/'types/LUI.d.luau'),'--project',str(Project/'lui.json'),'--diagnostics','development'])
            Run('Declarations',[str(Native/'LuiProjectTool.exe'),'--types',str(Project/'lui.json'),str(Sdk/'types/LUI.d.luau')])
            Command=[str(Native/'LuiHeadlessHost.exe'),'--project',str(Project/'lui.json'),'--service','--timeout-ms','5000','--diagnostics','development']
            if Profile:Command+=['--postgresql-profile',str(Project/'Profile.json')]
            Child=subprocess.Popen(Command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,env=Environment,creationflags=subprocess.CREATE_NO_WINDOW)
            try:
                time.sleep(.2);Report['LoadedModules']=Modules(Child.pid);Output,Error=Child.communicate(timeout=8)
                Report.update(Exit=Child.returncode,Stdout=Output,Stderr=Error)
                Forbidden={'microsoft.ui.xaml.dll','gtk-4.dll','coreclr.dll','presentationcore.dll'}
                Report['PresentationModules']=[P for P in Report['LoadedModules'] if Path(P).name.lower() in Forbidden]
                Report['NonSystemOrBundleModules']=[P for P in Report['LoadedModules'] if not Path(P).is_relative_to(Sdk) and not Path(P).is_relative_to(Path(os.environ['SystemRoot']))]
                Report['Passed']=Child.returncode==0 and 'NativeResources=0' in Output and not Report['PresentationModules'] and 'SYNTHETIC_RECIPIENT_CANARY' not in Output+Error
            finally:
                if Child.poll() is None:Child.kill();Child.wait()
    Options.output.write_text(json.dumps(Report,indent=2));print(json.dumps({K:Report.get(K) for K in ['Passed','Flavor','ManifestSha256','Exit']}));raise SystemExit(0 if Report.get('Passed') else 1)


if __name__=='__main__':Main()
