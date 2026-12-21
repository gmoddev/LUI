"""Run a bounded native host on a new, never-switched Windows desktop."""
import argparse
import ctypes as C
from ctypes import wintypes as W
import json
import os
from pathlib import Path
import subprocess
import time
import uuid


class Startup(C.Structure):
    _fields_=[('Size',W.DWORD),('Reserved',W.LPWSTR),('Desktop',W.LPWSTR),('Title',W.LPWSTR),
        *[(Name,W.DWORD) for Name in ['X','Y','Width','Height','CharactersX','CharactersY','Fill','Flags']],
        ('Show',W.WORD),('ReservedBytes',W.WORD),('ReservedPointer',C.c_void_p),
        ('Input',W.HANDLE),('Output',W.HANDLE),('Error',W.HANDLE)]


class Process(C.Structure):
    _fields_=[('Process',W.HANDLE),('Thread',W.HANDLE),('Id',W.DWORD),('ThreadId',W.DWORD)]


def Main():
    Parser=argparse.ArgumentParser()
    for Name in ['host','input','report']:
        Parser.add_argument('--'+Name,type=Path,required=True)
    Parser.add_argument('--signature',type=Path);Parser.add_argument('--publisher-key',type=Path)
    Parser.add_argument('--allow-native',action='store_true')
    Parser.add_argument('--starter',action='store_true',help='Run a self-closing project without the package fixture')
    Options=Parser.parse_args()
    K=C.WinDLL('kernel32',use_last_error=True);U=C.WinDLL('user32',use_last_error=True)
    K.SetErrorMode(0x0001|0x0002|0x8000)
    U.CreateDesktopW.argtypes=[W.LPCWSTR,W.LPCWSTR,C.c_void_p,W.DWORD,W.DWORD,C.c_void_p];U.CreateDesktopW.restype=W.HANDLE
    U.CloseDesktop.argtypes=[W.HANDLE]
    K.CreateProcessW.argtypes=[W.LPCWSTR,W.LPWSTR,C.c_void_p,C.c_void_p,W.BOOL,W.DWORD,C.c_void_p,W.LPCWSTR,C.POINTER(Startup),C.POINTER(Process)]
    K.WaitForSingleObject.argtypes=[W.HANDLE,W.DWORD];K.GetExitCodeProcess.argtypes=[W.HANDLE,C.POINTER(W.DWORD)]
    K.CloseHandle.argtypes=[W.HANDLE];K.TerminateProcess.argtypes=[W.HANDLE,W.UINT]
    os.environ['PATH']='C:/Windows/System32;C:/Windows'
    os.environ.pop('DOTNET_ROOT',None);os.environ.pop('DOTNET_ROOT_X64',None)
    Name='LuiPackaging-'+uuid.uuid4().hex
    Desktop=U.CreateDesktopW(Name,None,None,0,0x01ff,None)
    if not Desktop:
        raise C.WinError(C.get_last_error())
    Arguments=[str(Options.host.resolve()),'--package' if Options.signature else '--project',str(Options.input.resolve())]
    if Options.signature:
        Arguments+=['--signature',str(Options.signature.resolve()),'--publisher-key',str(Options.publisher_key.resolve())]
    if Options.allow_native:
        Arguments+=['--allow-native']
    if not Options.starter:
        Arguments+=['--package-qualification','--qualification-report',str(Options.report.resolve())]
    Info=Startup(Size=C.sizeof(Startup),Desktop='winsta0\\'+Name,Flags=1,Show=0);Child=Process()
    Started=time.perf_counter()
    try:
        Command=C.create_unicode_buffer(subprocess.list2cmdline(Arguments))
        if not K.CreateProcessW(None,Command,None,None,False,0x08000000,None,str(Options.host.resolve().parent),C.byref(Info),C.byref(Child)):
            raise C.WinError(C.get_last_error())
        if K.WaitForSingleObject(Child.Process,30000)!=0:
            K.TerminateProcess(Child.Process,124);K.WaitForSingleObject(Child.Process,5000)
            raise RuntimeError('OwnedNativeHostTimedOut')
        Code=W.DWORD();K.GetExitCodeProcess(Child.Process,C.byref(Code))
        Result={'ExitCode':Code.value,'Milliseconds':(time.perf_counter()-Started)*1000,'Desktop':Name,
                'NoDesktopSwitch':True,'SourceBuildToolchainOnPath':False}
        if Options.report.exists():
            Result['Native']=json.loads(Options.report.read_text())
        Receipt=Options.report.with_suffix('.Launch.json')
        Receipt.write_text(json.dumps(Result,indent=2))
        print(json.dumps(Result))
        if Code.value or (not Options.starter and not Result.get('Native',{}).get('Passed')):
            raise SystemExit(1)
    finally:
        if Child.Process:K.CloseHandle(Child.Process)
        if Child.Thread:K.CloseHandle(Child.Thread)
        U.CloseDesktop(Desktop)


if __name__=='__main__':
    Main()
