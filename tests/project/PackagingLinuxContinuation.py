"""One bounded task container, persistent native/NuGet caches, no host installs."""
import argparse
import json
from pathlib import Path
import subprocess
import shutil
import time
Root=Path('C:/Sandbox/Codex');Workspace=Root/'Workspaces/LUIApplicationPackaging-20261209'
Build=Root/'Builds/LUIApplicationPackaging-20261209'
Artifacts=Root/'Artifacts/LUIApplicationPackaging-20261209/Continuation'
Logs=Root/'Logs/LUIApplicationPackaging-20261209/Continuation'
Docker=Path('C:/Program Files/Docker/Docker/resources/bin/docker.exe')
Image='codex-lui-packaging-desktop:20261209'
def Run(Arguments,Name):
    Log=Logs/(Name+'-'+str(time.time_ns())+'.log');Started=time.perf_counter()
    with Log.open('w',encoding='utf-8') as Output:
        Result=subprocess.run([str(Value) for Value in Arguments],stdout=Output,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
    print(json.dumps({'Step':Name,'ExitCode':Result.returncode,'Seconds':time.perf_counter()-Started,'Log':str(Log)}),flush=True)
    if Result.returncode:print(Log.read_text(errors='replace')[-10000:]);raise SystemExit(Result.returncode)
Parser=argparse.ArgumentParser();Parser.add_argument('Action',choices=['image','native','sdk','runtime-image','runtime','archive']);Options=Parser.parse_args()
if Options.Action in ['image','runtime-image']:
    Runtime=Options.Action=='runtime-image'
    SelectedImage='codex-lui-packaging-recipient:20261209' if Runtime else Image
    File='PackagingRuntimeLinux.Dockerfile' if Runtime else 'PackagingDesktopLinux.Dockerfile'
    Run([Docker,'build','--label','codex.managed=true','--label','codex.project=lui-application-packaging','-t',SelectedImage,
        '-f',Workspace/'tests/project'/File,Workspace/'tests/project'],'LinuxRuntimeImage' if Runtime else 'LinuxDesktopImage')
elif Options.Action=='archive':
    shutil.copy2(Workspace/'tests/project/PackagingArchiveRecipient.py',Artifacts/'LinuxRecipientHarness/PackagingArchiveRecipient.py')
    Run([Docker,'run','--rm','--name','codex-lui-packaging-archive','--cpus','2','--memory','2g','--network','none',
        '--label','codex.managed=true','--label','codex.project=lui-application-packaging','--mount','type=bind,source='+str(Artifacts)+',target=/artifacts',
        'codex-lui-packaging-recipient:20261209','python3','/artifacts/LinuxRecipientHarness/PackagingArchiveRecipient.py'],'LinuxArchiveRecipient')
elif Options.Action=='runtime':
    Harness=Artifacts/'LinuxRecipientHarness';Harness.mkdir(exist_ok=True)
    for Source,Name in [(Build/'LinuxNinja/LuiApplicationPackageTests','LuiApplicationPackageTests'),
        (Build/'LinuxNinja/backends/gtk4/LuiGtkPackageTests','LuiGtkPackageTests'),
        (Workspace/'tests/project/PackagingLinuxRecipient.py','PackagingLinuxRecipient.py')]:shutil.copy2(Source,Harness/Name)
    Run([Docker,'run','--rm','--name','codex-lui-packaging-recipient','--cpus','2','--memory','2g','--network','none',
        '--label','codex.managed=true','--label','codex.project=lui-application-packaging','--mount','type=bind,source='+str(Artifacts)+',target=/artifacts',
        'codex-lui-packaging-recipient:20261209','python3','/artifacts/LinuxRecipientHarness/PackagingLinuxRecipient.py',
        '--sdk','/artifacts/SdkLinuxC2','--native','/artifacts/LinuxRecipientHarness','--output','/artifacts/LinuxQualificationC2','--recipient-only'],'LinuxRecipientOnly')
else:
    Cache=dict(Line.split('=',1) for Line in (Build/'Windows/CMakeCache.txt').read_text().splitlines() if '=' in Line and not Line.startswith(('#','//')))
    Mounts=[(Workspace,'/src',True),(Build/'LinuxNinja','/build',False),(Artifacts,'/artifacts',False),
        (Path(Cache['LUAU_SOURCE_DIR:UNINITIALIZED']),'/deps/luau',True),(Path(Cache['FETCHCONTENT_SOURCE_DIR_ASIO:PATH']),'/deps/asio',True),
        (Path(Cache['FETCHCONTENT_SOURCE_DIR_LUIJSON:PATH']),'/deps/json',True),(Build/'Windows/_deps/luiminiz-src','/deps/miniz',True),
        (Root/'Cache/LUIApplicationPackaging-20261209/LinuxNuGet','/nuget',False)]
    Arguments=[Docker,'run','--rm','--name','codex-lui-packaging-desktop','--label','codex.managed=true','--label','codex.project=lui-application-packaging',
        '--cpus','2','--memory','4g','--entrypoint','/bin/sh']
    for Source,Target,ReadOnly in Mounts:
        if not ReadOnly:Source.mkdir(parents=True,exist_ok=True)
        Arguments+=['--mount','type=bind,source='+str(Source)+',target='+Target+(',readonly' if ReadOnly else '')]
    Script='set -eu\nexport TMPDIR=/tmp NUGET_PACKAGES=/nuget DOTNET_CLI_HOME=/tmp/dotnet-home\n'
    if Options.Action=='native':
        Script+='''cmake -S /src -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release -DLUI_BUILD_GTK4=ON -DLUI_STANDARD_CRYPTO=ON -DLUAU_SOURCE_DIR=/deps/luau -DFETCHCONTENT_SOURCE_DIR_ASIO=/deps/asio -DFETCHCONTENT_SOURCE_DIR_LUIJSON=/deps/json -DFETCHCONTENT_SOURCE_DIR_LUIMINIZ=/deps/miniz
cmake --build /build --parallel 2 --target LuiApplicationPackageTests LuiApplicationBenchmark LuiSampleExtension LuiNativeLoaderTests LuiProjectTool LuiHeadlessHost LuiTypeCheck LuiGtkHost LuiGtkPackageTests
ctest --test-dir /build --output-on-failure -R '^(LuiApplicationPackageTests|LuiApplicationNativePackageTests|LuiCompiledProjectTests|LuiPackageTests|LuiModuleTests|LuiProjectTests|LuiCapturedProjectTests|LuiNativeLoaderTests)$'
'''
    else:
        Script+='''python3 /src/scripts/Build-SdkLinux.py --native-build /build --output /artifacts/SdkLinuxC2 --version 0.1.0-preview.6 --runtime-framework-version 10.0.16
'''
    Run([*Arguments,Image,'-c',Script],'LinuxContinuation-'+Options.Action)
