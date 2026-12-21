$ErrorActionPreference='Stop'
$Root='C:\Sandbox\Codex'
$Artifacts=Join-Path $Root 'Artifacts/LUIApplicationPackaging-20261209/Continuation'
$Build=Join-Path $Root 'Builds/LUIApplicationPackaging-20261209/Windows/Release'
$Docker='C:\Program Files\Docker\Docker\resources\bin\docker.exe'
$RuntimeHash=(Get-FileHash -LiteralPath (Join-Path $Build 'LuiRuntime.dll')).Hash
if($RuntimeHash -ne (Get-FileHash -LiteralPath (Join-Path $Artifacts 'SdkWindowsC6/Cli/LuiRuntime.dll')).Hash){throw '[LUI:Packaging] RuntimeArtifactChanged'}
$Active=@(Get-CimInstance Win32_Process | Where-Object {
    $_.Name -match '^(Lui.*\.exe|python\.exe|dotnet\.exe|cl\.exe|link\.exe|MSBuild\.exe|VBCSCompiler\.exe|c1xx\.exe)$' -and
    ($_.CommandLine -like '*LUIApplicationPackaging-20261209*' -or $_.ExecutablePath -like '*LUIApplicationPackaging-20261209*')
} | Select-Object ProcessId,Name)
if($Active.Count){throw '[LUI:Packaging] OwnedProcessesStillActive'}
$TaskNames=@(Get-ChildItem -LiteralPath $Artifacts -Directory | Where-Object {$_.Name.EndsWith('.Control')} | ForEach-Object {
    $File=Join-Path $_.FullName 'Launch.json';if(Test-Path -LiteralPath $File){(Get-Content -LiteralPath $File -Raw|ConvertFrom-Json).Task}
})
foreach($Name in $TaskNames){if(Get-ScheduledTask -TaskName $Name -ErrorAction SilentlyContinue){throw '[LUI:Packaging] OwnedTaskStillPresent'}}
$Images=@{}
foreach($Image in @('codex-lui-packaging-desktop:20261209','codex-lui-packaging-recipient:20261209','ubuntu:24.04')){
    $Images[$Image]=(& $Docker image inspect $Image --format '{{.Id}}').Trim();if($LASTEXITCODE){throw '[LUI:Packaging] ImageReceiptFailed'}
}
$LinuxInstall=& $Docker run --rm --cpus 1 --memory 128m --network none --label codex.managed=true --label codex.project=lui-application-packaging --entrypoint cat codex-lui-packaging-desktop:20261209 /opt/lui-dotnet/PackagingInstall.json
if($LASTEXITCODE){throw '[LUI:Packaging] LinuxSdkReceiptFailed'}
$Containers=@(& $Docker ps --filter label=codex.project=lui-application-packaging --format '{{.Names}}')
if($Containers.Count){throw '[LUI:Packaging] OwnedContainerStillActive'}
$Os=Get-CimInstance Win32_OperatingSystem
@{ObservedUtc=[DateTime]::UtcNow.ToString('o');Os=$Os.Caption;OsVersion=$Os.Version;RuntimeSha256=$RuntimeHash;
  BenchmarkC3Sha256=(Get-FileHash -LiteralPath (Join-Path $Artifacts 'MatchedC3/LuiApplicationBenchmark.exe')).Hash;
  BenchmarkHeapSha256=(Get-FileHash -LiteralPath (Join-Path $Build 'LuiApplicationBenchmark.exe')).Hash;
  OwnedProcesses=@();OwnedContainers=@();RemovedTaskNames=$TaskNames;Images=$Images;LinuxSdkInstall=($LinuxInstall|ConvertFrom-Json);
  ProtectedContainers=@(& $Docker ps --format '{{.Names}}')
}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $Artifacts 'WorkerState.json')
Write-Output '[LUI:Packaging] Worker idle, owned tasks removed, runtime artifact unchanged'
