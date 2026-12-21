param(
    [Parameter(Mandatory=$true)][string]$HostDirectory,
    [string]$MakePriPath = ''
)
$ErrorActionPreference = 'Stop'
$HostRoot = (Resolve-Path -LiteralPath $HostDirectory).Path
$Pri = Join-Path $HostRoot 'Lui.WinUI.pri'
if (!(Test-Path -LiteralPath $Pri -PathType Leaf)) { throw '[LUI:Package] WinUI application PRI is missing' }
if (!$MakePriPath) {
    # MakePri is already a source-build prerequisite of the WinUI XAML compiler.
    $SdkBin = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/bin'
    $Tool = Get-ChildItem -LiteralPath $SdkBin -Directory | Where-Object { $_.Name -match '^10\.0\.[0-9]+\.0$' } |
        Sort-Object { [Version]$_.Name } -Descending | ForEach-Object { Join-Path $_.FullName 'x64/makepri.exe' } |
        Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    if (!$Tool) { throw '[LUI:Package] Existing Windows SDK MakePri is required to validate build output' }
    $MakePriPath = $Tool
}
if (!(Test-Path -LiteralPath $MakePriPath -PathType Leaf)) { throw '[LUI:Package] MakePri executable is missing' }
$Temporary = Join-Path ([IO.Path]::GetTempPath()) ('LUI-ResourceCheck-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $Temporary | Out-Null
try {
    $Dump = Join-Path $Temporary 'Resources.xml'
    try {
        & $MakePriPath dump /if $Pri /of $Dump /dt detailed *> (Join-Path $Temporary 'MakePri.log')
    } catch {
        throw '[LUI:Package] WinUI PRI inspection failed; preserve the package for diagnosis'
    }
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $Dump -PathType Leaf)) {
        throw '[LUI:Package] WinUI PRI inspection failed; preserve the package for diagnosis'
    }
    [xml]$Resources = [IO.File]::ReadAllText($Dump)
    foreach ($Name in @('App.xbf', 'Microsoft.UI.Xaml/Themes/generic.xbf', 'Microsoft.UI.Xaml/Themes/themeresources.xbf')) {
        $Uri = 'ms-resource://Lui.WinUI/Files/' + $Name
        $Resource = $Resources.SelectSingleNode("//NamedResource[@uri='$Uri']")
        if (!$Resource -or !$Resource.SelectSingleNode('Candidate')) {
            throw "[LUI:Package] Required WinUI resource is absent: $Name"
        }
    }
    Write-Output '[LUI:Package] Application XAML and self-contained WinUI theme resources verified'
} finally {
    # Only the unique directory created by this invocation is removed.
    $ResolvedTemporary = (Resolve-Path -LiteralPath $Temporary).Path
    $ExpectedParent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd([char[]]'\/')
    if ([IO.Path]::GetDirectoryName($ResolvedTemporary) -ine $ExpectedParent -or
        [IO.Path]::GetFileName($ResolvedTemporary) -notmatch '^LUI-ResourceCheck-[a-f0-9]{32}$') {
        throw '[LUI:Package] Temporary cleanup path differs from the owned resource check directory'
    }
    Remove-Item -LiteralPath $Temporary -Recurse -Force
}
