"""Continuation orchestration; uses the same owned incremental state and caches."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import subprocess
import sys
import time

Root = Path('C:/Sandbox/Codex')
Workspace = Root/'Workspaces/LUIApplicationPackaging-20261209'
Build = Root/'Builds/LUIApplicationPackaging-20261209/Windows'
Artifacts = Root/'Artifacts/LUIApplicationPackaging-20261209/Continuation'
Logs = Root/'Logs/LUIApplicationPackaging-20261209/Continuation'
Dotnet = Root/'Tools/dotnet-10.0.402/dotnet.exe'
CMake = Root/'Tools/cmake-3.31.10/cmake-3.31.10-windows-x86_64/bin/cmake.exe'


def Run(Arguments, Name, Cwd=Workspace):
    Logs.mkdir(parents=True, exist_ok=True)
    Log = Logs/(Name+'-'+str(time.time_ns())+'.log')
    Started = time.perf_counter()
    with Log.open('w', encoding='utf-8') as Output:
        Result = subprocess.run([str(Value) for Value in Arguments], cwd=Cwd, stdout=Output, stderr=subprocess.STDOUT,
            creationflags=subprocess.CREATE_NO_WINDOW)
    Record = {'Step': Name, 'ExitCode': Result.returncode, 'Seconds': time.perf_counter()-Started, 'Log': str(Log)}
    print(json.dumps(Record), flush=True)
    (Logs/(Name+'.json')).write_text(json.dumps(Record, indent=2))
    if Result.returncode:
        print(Log.read_text(errors='replace')[-8000:], flush=True)
        raise SystemExit(Result.returncode)


def Main():
    ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002 | 0x8000)
    Artifacts.mkdir(parents=True, exist_ok=True)
    Temporary = Artifacts/'Temporary'; Temporary.mkdir(exist_ok=True)
    os.environ['TEMP'] = os.environ['TMP'] = str(Temporary)
    os.environ['DOTNET_ROOT'] = os.environ['DOTNET_ROOT_X64'] = str(Dotnet.parent)
    os.environ['DOTNET_HOST_PATH'] = str(Dotnet)
    os.environ['DOTNET_CLI_HOME'] = str(Root/'Cache/LUIApplicationPackaging-20261209/DotnetHome')
    os.environ['DOTNET_CLI_TELEMETRY_OPTOUT'] = '1'
    os.environ['DOTNET_SKIP_FIRST_TIME_EXPERIENCE'] = '1'
    os.environ['DOTNET_GENERATE_ASPNET_CERTIFICATE'] = 'false'
    os.environ['NUGET_PACKAGES'] = str(Root/'Cache/NuGet')
    os.environ['PATH'] = str(Dotnet.parent)+';C:/Sandbox/Codex/Tools/python-3.12.6-controlled-v1;C:/Windows/System32;C:/Windows;'+os.environ.get('PATH','')
    Parser = argparse.ArgumentParser(); Parser.add_argument('Action', choices=['inspect', 'native', 'managed', 'sdk','regressions','regression-tail','managed-regressions','journeys'])
    Action = Parser.parse_args().Action
    if Action == 'inspect':
        class Memory(ctypes.Structure):
            _fields_ = [('Size',ctypes.c_ulong),('Load',ctypes.c_ulong),*[(Name,ctypes.c_ulonglong) for Name in ['Total','Available','TotalPage','AvailablePage','TotalVirtual','AvailableVirtual','Extended']]]
        Value=Memory();Value.Size=ctypes.sizeof(Value);ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(Value))
        print(json.dumps({'Processors':os.cpu_count(),'PhysicalBytes':Value.Total,'AvailableBytes':Value.Available}))
        Run([Dotnet,'--info'],'SdkInfo')
        Cache = Root/'Cache'
        for Directory in Cache.iterdir():
            if 'lui' in Directory.name.lower():
                print(str(Directory))
        return
    if Action == 'native':
        Run([CMake,'-S',Workspace,'-B',Build,'-DLUI_STANDARD_CRYPTO=ON'],'Configure')
        Run([CMake,'--build',Build,'--config','Release','--parallel','2','--target',
             'LuiApplicationPackageTests','LuiProjectTool','LuiHeadlessHost','LuiTypeCheck','LuiWinUIFrames','LuiWinUIText',
             'LuiSampleExtension','LuiNativeLoaderTests','LuiApplicationBenchmark'],'NativeBuild')
        Run([CMake.with_name('ctest.exe'),'--test-dir',Build,'-C','Release','--output-on-failure',
             '-R','^(LuiApplicationPackageTests|LuiApplicationNativePackageTests|LuiProjectTests|LuiPackageTests|LuiCapturedProjectTests|LuiModuleTests|LuiCompiledProjectTests|LuiNativeLoaderTests)$'],'NativeTests')
    if Action == 'managed':
        for Project,Name in [('tools/cli/Lui.Cli.csproj','Cli'),('tests/cli/CliTests.csproj','CliTests'),('backends/winui3/Lui.WinUI.csproj','WinUI')]:
            Run([Dotnet,'build',Workspace/Project,'--configuration','Release','--nologo','-m:2',
                 '-p:Platform=x64','-p:UseSharedCompilation=false','-nodeReuse:false'],Name)
    if Action == 'sdk':
        Cpp = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Redist/MSVC/14.44.35112/x64/Microsoft.VC143.CRT')
        Run(['C:/Windows/System32/WindowsPowerShell/v1.0/powershell.exe','-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass',
             '-File',Workspace/'scripts/Build-SdkWindows.ps1','-NativeDirectory',Build/'Release',
             '-OutputDirectory',Artifacts/'SdkWindowsC6','-CppRuntimeDirectory',Cpp,'-SdkVersion','0.1.0-preview.6',
             '-RuntimeFrameworkVersion','10.0.16'],'SdkPublish')
    if Action == 'regressions':
        Run([CMake,'--build',Build,'--config','Release','--parallel','2','--target','LuiNativeQualification',
            'LuiNetworkResourceTests','LuiCredentialTests','LuiPostgreSQLResultTests'],'NativeRegressionBuild')
        Run([CMake.with_name('ctest.exe'),'--test-dir',Build,'-C','Release','--output-on-failure','-E','^(LuiWinUIFrameGpuTests|LuiTemporaryTextTests)$'],'NativeRegression')
    if Action == 'regression-tail':
        Run([CMake,'--build',Build,'--config','Release','--parallel','2','--target','LuiNetworkResourceTests','LuiCredentialTests','LuiPostgreSQLResultTests'],'NativeRegressionSupplementBuild')
        Run([CMake.with_name('ctest.exe'),'--test-dir',Build,'-C','Release','--output-on-failure','-R','^(LuiNetworkResourceTests|LuiCredentialTests|LuiPostgreSQLResultTests)$'],'NativeRegressionSupplement')
    if Action in ['regressions','regression-tail','managed-regressions']:
        Managed=Artifacts/'ManagedRegressionC1'
        if Managed.exists():raise RuntimeError('PreserveManagedRegressionAttempt')
        Managed.mkdir()
        for Project in ['diagnostics/DiagnosticsTests','cli/CliTests','preview/PreviewTests','packaging/PackagingTests','manifest/ManifestTests']:
            Name=Project.split('/')[0];Arguments=[]
            Run([Dotnet,'publish',Workspace/('tests/'+Project+'.csproj'),'--configuration','Release','--runtime','win-x64','--self-contained','true',
                '--artifacts-path',Managed/'Build','--output',Managed/Name,'--nologo','-m:2',
                '-p:UseSharedCompilation=false','-nodeReuse:false','-p:RuntimeFrameworkVersion=10.0.16'],Name+'RegressionPublish')
            if Name=='diagnostics':os.environ['LUI_TEST_DIAGNOSTICS']=str(Managed/Name/'DiagnosticsTests.exe')
            if Name=='cli':Arguments=[Build/'Release/LuiRuntime.dll',Build/'Release/LuiTypeCheck.exe']
            if Name=='preview':Arguments=[Artifacts/'SdkWindowsC5/Cli/lui-preview-host.dll',Build/'Release/LuiRuntime.dll']
            if Name=='manifest':Arguments=[Workspace]
            Run([Managed/Name/(Project.split('/')[1]+'.exe'),*Arguments],Name+'Regression')
    if Action == 'journeys':
        Run([Root/'Tools/python-3.12.6-controlled-v1/python.exe',Workspace/'tests/sdk/DeveloperJourneys.py',
            '--sdk',Artifacts/'SdkWindowsC6','--output',Artifacts/'DeveloperJourneysC1'],'DeveloperJourneys')


if __name__ == '__main__':
    Main()
