"""Bounded, isolated Windows worker driver for the packaging campaign."""
import argparse
import ctypes
import json
import importlib.util
import os
import shutil
from pathlib import Path
import subprocess
import time

Root = Path('C:/Sandbox/Codex')
Workspace = Root/'Workspaces/LUIApplicationPackaging-20261209'
Build = Root/'Builds/LUIApplicationPackaging-20261209/Windows'
Logs = Root/'Logs/LUIApplicationPackaging-20261209'
CMake = Root/'Tools/cmake-3.31.10/cmake-3.31.10-windows-x86_64/bin/cmake.exe'
Baseline = Root/'Builds/LUIInfrastructure-20261208/Windows'


def Run(Arguments, Name):
    Logs.mkdir(parents=True, exist_ok=True)
    Started = time.perf_counter()
    Log = Logs/(Name+'.log')
    if Log.exists():
        shutil.copy2(Log, Logs/(Name+'-'+str(time.time_ns())+'.previous.log'))
    with Log.open('w', encoding='utf-8') as Output:
        Result = subprocess.run([str(Value) for Value in Arguments], stdout=Output, stderr=subprocess.STDOUT,
                                creationflags=subprocess.CREATE_NO_WINDOW)
    print(json.dumps({'Step': Name, 'ExitCode': Result.returncode, 'Seconds': time.perf_counter()-Started}), flush=True)
    if Result.returncode:
        print((Logs/(Name+'.log')).read_text(encoding='utf-8', errors='replace')[-7000:], flush=True)
        raise SystemExit(Result.returncode)


def Main():
    ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002 | 0x8000)
    os.environ['PATH'] = 'C:/Windows/System32;C:/Windows;'+os.environ.get('PATH', '')
    Temporary = Root/'Artifacts/LUIApplicationPackaging-20261209/Temporary'
    Temporary.mkdir(parents=True, exist_ok=True)
    os.environ['TEMP'] = os.environ['TMP'] = str(Temporary)
    Parser = argparse.ArgumentParser()
    Parser.add_argument('Action', choices=['inspect', 'build', 'test', 'managed', 'linux', 'cross', 'notices'])
    Action = Parser.parse_args().Action
    Cache = dict(Line.split('=', 1) for Line in (Baseline/'CMakeCache.txt').read_text().splitlines()
                 if '=' in Line and not Line.startswith(('#', '//')))
    if Action == 'inspect':
        print(json.dumps({Key: Value for Key, Value in Cache.items() if any(Name in Key for Name in
            ['SOURCE_DIR', 'GENERATOR', 'OPENSSL_INSTALL', 'FETCHCONTENT', 'CXX_COMPILER_VERSION'])}, indent=2))
        print('LogicalProcessors', os.cpu_count())
        return
    if Action == 'build':
        Run([CMake, '-S', Workspace, '-B', Build, '-G', 'Visual Studio 17 2022', '-A', 'x64', '-T', 'v143,version=14.44.35207',
             '-DLUAU_SOURCE_DIR='+Cache['LUAU_SOURCE_DIR:UNINITIALIZED'],
             '-DFETCHCONTENT_SOURCE_DIR_ASIO='+Cache['FETCHCONTENT_SOURCE_DIR_ASIO:PATH'],
             '-DFETCHCONTENT_SOURCE_DIR_LUIJSON='+Cache['FETCHCONTENT_SOURCE_DIR_LUIJSON:PATH'],
             '-DLUI_OPENSSL_INSTALL_ROOT='+Cache['LUI_OPENSSL_INSTALL_ROOT:PATH'],
             '-DLUI_BUILD_POSTGRESQL=OFF'], 'Configure')
        Run([CMake, '--build', Build, '--config', 'Release', '--parallel', '2', '--target',
             'LuiApplicationPackageTests', 'LuiProjectTool', 'LuiHeadlessHost', 'LuiCompiledProjectTests',
             'LuiPackageTests', 'LuiModuleTests', 'LuiProjectTests', 'LuiCapturedProjectTests'], 'Build')
    if Action == 'test':
        Run([CMake.with_name('ctest.exe'), '--test-dir', Build, '-C', 'Release', '--output-on-failure',
             '-R', '^(LuiApplicationPackageTests|LuiCompiledProjectTests|LuiPackageTests|LuiModuleTests|LuiProjectTests|LuiCapturedProjectTests)$'], 'NativeTests')
    if Action == 'managed':
        Dotnet = Root/'Tools/lui-studio-dotnet'
        os.environ['DOTNET_ROOT'] = os.environ['DOTNET_ROOT_X64'] = str(Dotnet)
        os.environ['DOTNET_HOST_PATH'] = str(Dotnet/'dotnet.exe')
        os.environ['NUGET_PACKAGES'] = str(Root/'Cache/NuGet')
        Run([Dotnet/'dotnet.exe', Dotnet/'sdk/10.0.201/MSBuild.dll', Workspace/'backends/winui3/Lui.WinUI.csproj',
             '/restore', '/t:Build', '/p:Configuration=Release', '/p:Platform=x64', '/p:UseSharedCompilation=false',
             '/m:2', '/nodeReuse:false', '/nologo', '/verbosity:minimal'], 'ManagedWinUI')
    if Action == 'cross':
        Input = Build.parent/'LinuxNinja/CrossPlatform'
        Run([Build/'Release/LuiProjectTool.exe', '--verify-application', Input/'LinuxFocused.lpac',
             Input/'LinuxFocused.lpac.sig', Input/'Publisher.pem'], 'WindowsCrossVerify')
        Run([Build/'Release/LuiHeadlessHost.exe', '--package', Input/'LinuxFocused.lpac',
             '--signature', Input/'LinuxFocused.lpac.sig', '--publisher-key', Input/'Publisher.pem'], 'WindowsCrossExecute')
    if Action == 'notices':
        Spec = importlib.util.spec_from_file_location('PackagingNotices', Workspace/'scripts/Stage-WindowsNotices.py')
        Module = importlib.util.module_from_spec(Spec); Spec.loader.exec_module(Module)
        Files, Managed = Module.Collect(Workspace, Build, Workspace/'backends/winui3/bin', Root/'Cache/NuGet')
        if Files.get('Miniz.txt') != (Build/'_deps/luiminiz-src/LICENSE').read_bytes():
            raise RuntimeError('Missing or mismatched ZIP dependency notice')
        Module.Stage(Files, [Root/'Artifacts/LUIApplicationPackaging-20261209/NoticesVerification'])
        print(json.dumps({'MinizNotice': 'Passed', 'Notices': len(Files), 'ManagedDependencies': len(Managed)}))
    if Action == 'linux':
        Docker = Path('C:/Program Files/Docker/Docker/resources/bin/docker.exe')
        Image = 'codex-lui-application-packaging:20261209'
        Current = subprocess.check_output([str(Docker), 'image', 'inspect', 'codex-carbonluau-tooling-a:net10', '--format', '{{.Id}}']).decode().strip()
        if Current != 'sha256:67585c6aa972ed55e60816f72dce2c9f6d3726c7ed287c88bb21ceb8eefa5024':
            raise RuntimeError('Existing Linux toolchain image changed; inspect before reuse')
        Run([Docker, 'build', '--label', 'codex.managed=true', '--label', 'codex.project=lui-application-packaging',
             '-t', Image, '-f', Workspace/'tests/project/PackagingLinux.Dockerfile', Workspace/'tests/project'], 'LinuxImage')
        LinuxBuild = Build.parent/'LinuxNinja'; LinuxBuild.mkdir(exist_ok=True)
        Arguments = [Docker, 'run', '--rm', '--name', 'codex-lui-application-packaging-build',
            '--label', 'codex.managed=true', '--label', 'codex.project=lui-application-packaging',
            '--cpus', '2', '--memory', '4g', '--network', 'none', '--entrypoint', '/bin/sh']
        for SourcePath, Destination, ReadOnly in [
            (Workspace, '/src', True), (LinuxBuild, '/build', False),
            (Path(Cache['LUAU_SOURCE_DIR:UNINITIALIZED']), '/deps/luau', True),
            (Path(Cache['FETCHCONTENT_SOURCE_DIR_ASIO:PATH']), '/deps/asio', True),
            (Path(Cache['FETCHCONTENT_SOURCE_DIR_LUIJSON:PATH']), '/deps/json', True),
            (Build/'_deps/luiminiz-src', '/deps/miniz', True),
            (Root/'Artifacts/LUIApplicationPackaging-20261209/Qualification3/FocusedRecipient', '/windows-focused', True),
            (Root/'Artifacts/LUIApplicationPackaging-20261209/Qualification3/CADDomainRecipient', '/windows-cad', True),
        ]:
            Arguments += ['--mount', 'type=bind,source='+str(SourcePath)+',target='+Destination+(',readonly' if ReadOnly else '')]
        Script = '''set -eu
mkdir -p /tmp/lui-application-packaging
export TMPDIR=/tmp/lui-application-packaging
cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DLUAU_SOURCE_DIR=/deps/luau -DFETCHCONTENT_SOURCE_DIR_ASIO=/deps/asio -DFETCHCONTENT_SOURCE_DIR_LUIJSON=/deps/json -DFETCHCONTENT_SOURCE_DIR_LUIMINIZ=/deps/miniz
cmake --build /build --parallel 2 --target LuiApplicationPackageTests LuiProjectTool LuiHeadlessHost LuiCompiledProjectTests LuiPackageTests LuiModuleTests LuiProjectTests LuiCapturedProjectTests
ctest --test-dir /build --output-on-failure -R '^(LuiApplicationPackageTests|LuiCompiledProjectTests|LuiPackageTests|LuiModuleTests|LuiProjectTests|LuiCapturedProjectTests)$'
/build/LuiProjectTool --verify-application /windows-focused/Focused.lpac /windows-focused/Focused.lpac.sig /windows-focused/Publisher.pem
/build/LuiHeadlessHost --package /windows-focused/Focused.lpac --signature /windows-focused/Focused.lpac.sig --publisher-key /windows-focused/Publisher.pem
/build/LuiProjectTool --verify-application /windows-cad/CADDomain.lpac /windows-cad/CADDomain.lpac.sig /windows-cad/Publisher.pem
/build/LuiHeadlessHost --package /windows-cad/CADDomain.lpac --signature /windows-cad/CADDomain.lpac.sig --publisher-key /windows-cad/Publisher.pem
dpkg-query -W libssl-dev libssl3t64 g++ cmake
python3 - <<'PY'
from pathlib import Path
import hashlib,json,shutil,subprocess
Fixture=sorted(Path('/tmp/lui-application-packaging').glob('LuiApplicationPackage-*'),key=lambda P:P.stat().st_mtime)[-1]
Output=Path('/build/CrossPlatform');Output.mkdir(exist_ok=True)
Package=Output/'LinuxFocused.lpac'
if not Package.exists():
    subprocess.run(['/build/LuiProjectTool','--compile',str(Fixture/'lui.json'),str(Package),'test.focused','1.0.0'],check=True)
    subprocess.run(['/build/LuiProjectTool','--sign-application',str(Package),str(Fixture/'Private.pem'),str(Output/'LinuxFocused.lpac.sig')],check=True)
shutil.copy2(Fixture/'Publisher.pem',Output/'Publisher.pem')
Digest=lambda P:hashlib.sha256(P.read_bytes()).hexdigest()
assert Digest(Package)==Digest(Path('/windows-focused/Focused.lpac')), 'Cross-platform package bytes differ'
(Output/'Evidence.json').write_text(json.dumps({'WindowsPackageSha256':Digest(Path('/windows-focused/Focused.lpac')),'LinuxPackageSha256':Digest(Package),'DeterministicAcrossPlatforms':True},indent=2))
print('[LUI:PackagingLinux] Cross-platform package bytes match')
PY
'''
        Run([*Arguments, Image, '-c', Script], 'LinuxBuildTests')


if __name__ == '__main__':
    Main()
