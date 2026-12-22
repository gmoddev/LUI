"""Windows setup smoke test. Use a logged-in worker account with an isolated output root."""
import argparse
import ctypes as C
from ctypes import wintypes as W
import json
import os
from pathlib import Path
import subprocess
import time
import uuid

from NativeDesktopLaunch import Startup, Process

U = C.WinDLL('user32', use_last_error=True)
K = C.WinDLL('kernel32', use_last_error=True)
K.SetErrorMode(0x8003)
Callback = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
U.CreateDesktopW.argtypes = [W.LPCWSTR, W.LPCWSTR, C.c_void_p, W.DWORD, W.DWORD, C.c_void_p]
U.CreateDesktopW.restype = W.HANDLE
U.EnumDesktopWindows.argtypes = [W.HANDLE, Callback, W.LPARAM]
U.GetWindowThreadProcessId.argtypes = [W.HWND, C.POINTER(W.DWORD)]
U.IsWindowVisible.argtypes = [W.HWND]
U.GetWindowTextW.argtypes = [W.HWND, W.LPWSTR, C.c_int]
U.PostMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
U.CloseDesktop.argtypes = [W.HANDLE]
K.CreateProcessW.argtypes = [W.LPCWSTR, W.LPWSTR, C.c_void_p, C.c_void_p, W.BOOL, W.DWORD,
                             C.c_void_p, W.LPCWSTR, C.POINTER(Startup), C.POINTER(Process)]
K.WaitForSingleObject.argtypes = [W.HANDLE, W.DWORD]
K.GetExitCodeProcess.argtypes = [W.HANDLE, C.POINTER(W.DWORD)]
K.CloseHandle.argtypes = [W.HANDLE]
K.TerminateProcess.argtypes = [W.HANDLE, W.UINT]


def Run(Desktop, Name, Args, Drive=None, Limit=35):
    Info = Startup(Size=C.sizeof(Startup), Desktop='winsta0\\' + Name)
    Child = Process()
    Command = C.create_unicode_buffer(subprocess.list2cmdline(list(map(str, Args))))
    if not K.CreateProcessW(None, Command, None, None, False, 0x08000000, None,
                            str(Args[0].parent), C.byref(Info), C.byref(Child)):
        raise C.WinError(C.get_last_error())
    try:
        if Drive:
            Drive(Desktop, Child)
        if K.WaitForSingleObject(Child.Process, Limit * 1000):
            raise TimeoutError(str(Args))
        Code = W.DWORD()
        K.GetExitCodeProcess(Child.Process, C.byref(Code))
        assert Code.value == 0, (Code.value, Args)
    finally:
        if K.WaitForSingleObject(Child.Process, 0) == 258:
            K.TerminateProcess(Child.Process, 124)
            K.WaitForSingleObject(Child.Process, 5000)
        K.CloseHandle(Child.Process)
        K.CloseHandle(Child.Thread)


def Wizard(Button, Base, Destination):
    def Drive(Desktop, Child):
        Found = []

        @Callback
        def Inspect(Window, Data):
            Pid = W.DWORD()
            U.GetWindowThreadProcessId(Window, C.byref(Pid))
            if Pid.value == Child.Id and U.IsWindowVisible(Window):
                Text = C.create_unicode_buffer(200)
                U.GetWindowTextW(Window, Text, len(Text))
                if Text.value.startswith("LUI Setup"):
                    Found.append(Window)
            return True

        def Dialog(Previous=None):
            for _ in range(220):
                Found.clear()
                U.EnumDesktopWindows(Desktop, Inspect, 0)
                if Found and Found[0] != Previous:
                    time.sleep(.25)
                    return Found[0]
                assert K.WaitForSingleObject(Child.Process, 0) == 258, 'Wizard exited early'
                time.sleep(.1)
            raise TimeoutError('No setup dialog')

        def Click(Window, Choice):
            assert U.PostMessageW(Window, 1126, Choice, 0)

        First = Dialog()
        Click(First, Button)
        Confirm = Dialog(First)
        Click(Confirm, 100)
        for _ in range(400):
            if Destination.is_dir():
                break
            time.sleep(.1)
        assert Destination.is_dir(), (Button, list(Base.glob('*')))
        time.sleep(1)
        Click(Dialog(), 1)
    return Drive


def Main():
    Parser = argparse.ArgumentParser()
    Parser.add_argument('Installer', type=Path)
    Parser.add_argument('Output', type=Path)
    Parser.add_argument('--version', choices=('0.1.0-preview.6', '0.1.0-preview.6c'), default='0.1.0-preview.6c')
    Options = Parser.parse_args()
    Base = Options.Output.resolve()
    Base.mkdir(exist_ok=False, parents=True)
    Name = 'LUI-Setup-' + uuid.uuid4().hex
    Desktop = U.CreateDesktopW(Name, None, None, 0, 0x01ff, None)
    if not Desktop:
        raise C.WinError(C.get_last_error())
    try:
        for Profile, Button in [('Direct2D', 110), ('Shared', 111), ('Portable', 112)]:
            Sdk = Base / (f'LUI-{Options.version}-WindowsX64' + ('' if Button == 112 else '-' + Profile))
            Run(Desktop, Name, [Options.Installer.resolve(), '--directory', Base], Wizard(Button, Base, Sdk))
            Cli = Sdk / 'Cli/lui.exe'
            App = Base / ('Hello' + Profile)
            Manifest = App / 'lui.json'
            def Invoke(*Args):
                Result = subprocess.run([Cli, *Args, '--sdk', Sdk], capture_output=True,
                                        creationflags=0x08000000, timeout=45)
                if Result.returncode:
                    print(Result.stderr.decode(errors="replace")[-350:], flush=True)
                    Result.check_returncode()
                return Result.stdout
            print(Profile, 'installed', json.loads(Invoke('doctor', '--format', 'json'))['Status'], flush=True)
            Invoke('new', App)
            with (App / 'Src/Main.luau').open('a', encoding='utf8') as File:
                File.write('\ntask.delay(0.6,function() Window:Destroy() end)\n')
            Invoke('check', Manifest)
            for Backend in (['direct2d', 'winui'] if Button == 111 else ['direct2d'] if Button == 110 else ['winui']):
                Flags = ['--backend', Backend] if Button == 111 else []
                Run(Desktop, Name, [Cli, 'run', Manifest, '--sdk', Sdk, *Flags])
                Distribution = Base / (Profile + '-' + Backend)
                Invoke('build', Manifest, '--output', Distribution, *Flags)
                Binary = 'Lui.Direct2D.Native.exe' if Backend == 'direct2d' else 'Lui.WinUI.exe'
                assert Binary in (Distribution / 'Start-LUI.cmd').read_text()
                if Backend == 'direct2d':
                    assert not any((Distribution / F).exists() for F in ('coreclr.dll', 'Microsoft.ui.xaml.dll', 'lui.dll'))
                Run(Desktop, Name, [Distribution / Binary, '--project', Distribution / 'Application/lui.json'])
                print(Profile, Backend, 'source and standalone passed', flush=True)
            if Button == 110:
                try:
                    Invoke('build', Manifest, '--output', Base / 'Unexpected', '--backend', 'winui')
                except subprocess.CalledProcessError as Error:
                    assert b'BackendUnavailable' in Error.stderr
                else:
                    raise AssertionError('Absent backend accepted')
    finally:
        U.CloseDesktop(Desktop)


if __name__ == '__main__':
    Main()
