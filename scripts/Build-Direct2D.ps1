# Run on a Windows build worker with a configured x64 LUI CMake tree.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Build,
    [Parameter(Mandatory)][string]$Output,
    [ValidateSet('Debug','Release')][string]$Configuration = 'Release',
    [ValidateRange(1,64)][int]$Jobs = 3,
    [string]$CMake = 'cmake',
    [string]$Dotnet = 'dotnet',
    [string]$ShellGuard,
    [switch]$NativeOnly,
    [switch]$NoRestore
)
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Build = (Resolve-Path -LiteralPath $Build).Path
$Output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
$Cache = Join-Path $Build 'CMakeCache.txt'
$Source = (Get-Content -LiteralPath $Cache | Where-Object { $_.StartsWith('CMAKE_HOME_DIRECTORY:INTERNAL=') }) -replace '^CMAKE_HOME_DIRECTORY:INTERNAL=', ''
if (-not $Source -or (Resolve-Path -LiteralPath $Source).Path -ne $Root) {
    throw '[LUI:Direct2D] Configure the CMake tree from this checkout first'
}
if ($ShellGuard) { $ShellGuard = (Resolve-Path -LiteralPath $ShellGuard).Path }
$Release = Join-Path $Build $Configuration
$Native = Join-Path $Output 'Native'
$Desktop = Join-Path $Output 'Direct2D'
& $CMake --build $Build --config $Configuration --parallel $Jobs --target LuiDirect2DNative LuiDirect2DTests
if ($LASTEXITCODE) { throw '[LUI:Direct2D] Native build failed' }
& (Join-Path $Release 'LuiDirect2DTests.exe')
if ($LASTEXITCODE) { throw '[LUI:Direct2D] Private desktop check failed' }
New-Item -ItemType Directory -Path $Native -Force | Out-Null
foreach ($File in @('Lui.Direct2D.Native.exe','LuiDirect2D.dll','LuiRuntime.dll')) {
    Copy-Item -LiteralPath (Join-Path $Release $File) -Destination $Native -Force
}
if (-not $NativeOnly) {
    $Arguments = @('build', (Join-Path $Root 'backends/direct2d/Lui.Direct2D.csproj'),
        '-c', $Configuration, '-p:Platform=x64', '--self-contained', 'true',
        "-p:LuiNativeDll=$Release\LuiRuntime.dll", "-m:$Jobs", '-nr:false',
        '-p:UseSharedCompilation=false', '-o', $Desktop)
    if ($NoRestore) { $Arguments += '--no-restore' }
    if ($ShellGuard) { $Arguments += "-p:LuiShellGuard=$ShellGuard" }
    & $Dotnet @Arguments
    if ($LASTEXITCODE) { throw '[LUI:Direct2D] Windows desktop adapter build failed' }
    foreach ($File in @('LuiDirect2D.dll','LuiRuntime.dll')) {
        if ((Get-FileHash -LiteralPath (Join-Path $Native $File)).Hash -ne
            (Get-FileHash -LiteralPath (Join-Path $Desktop $File)).Hash) {
            throw "[LUI:Direct2D] Mismatched artifact $File"
        }
    }
}
Write-Host "[LUI:Direct2D] Staged $Configuration under $Output"
