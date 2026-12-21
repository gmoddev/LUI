param([Parameter(Mandatory=$true)][string]$Sdk,[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
$Root='C:\Sandbox\Codex'
$Source=Join-Path $Root 'Workspaces/LUIApplicationPackaging-20261209/tests/project'
$Native=Join-Path $Root 'Builds/LUIApplicationPackaging-20261209/Windows/Release'
$Current=[Security.Principal.WindowsIdentity]::GetCurrent().Name
if((Get-CimInstance Win32_ComputerSystem).UserName -ine $Current){throw '[LUI:Packaging] MatchingInteractiveUserRequired'}
$Absolute=[IO.Path]::GetFullPath($Output)
if(!$Absolute.StartsWith((Join-Path $Root 'Artifacts/LUIApplicationPackaging-20261209/Continuation')+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) {throw '[LUI:Packaging] InvalidOutput'}
$Control=$Absolute+'.Control'
if((Test-Path -LiteralPath $Absolute) -or (Test-Path -LiteralPath $Control)){throw '[LUI:Packaging] PreserveExistingAttempt'}
New-Item -ItemType Directory -Path $Control | Out-Null
$Name='Codex-LuiPackaging-'+[Guid]::NewGuid().ToString('N')
$Worker=Join-Path $Source 'PackagingContinuationQualification.py'
$Python=Join-Path $Root 'Tools/python-3.12.6-controlled-v1/python.exe'
$Child=@"
`$ErrorActionPreference='Stop'
try {
  `$Process=Start-Process -FilePath '$Python' -ArgumentList @('"$Worker"','--sdk','"$Sdk"','--native','"$Native"','--output','"$Absolute"') -WindowStyle Hidden -PassThru -Wait -RedirectStandardOutput '$Control/Worker.stdout' -RedirectStandardError '$Control/Worker.stderr'
  @{ExitCode=`$Process.ExitCode}|ConvertTo-Json|Set-Content -LiteralPath '$Control/Result.json'
} catch { @{Failure=`$_.Exception.GetType().Name}|ConvertTo-Json|Set-Content -LiteralPath '$Control/Result.json' }
"@
$Exe='C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe'
$Arguments='-NoProfile -NonInteractive -WindowStyle Hidden -EncodedCommand '+[Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($Child))
$Action=New-ScheduledTaskAction -Execute $Exe -Argument $Arguments -WorkingDirectory $Control
$Principal=New-ScheduledTaskPrincipal -UserId $Current -LogonType Interactive -RunLevel Limited
$Settings=New-ScheduledTaskSettingsSet -ExecutionTimeLimit (New-TimeSpan -Minutes 3) -Hidden -MultipleInstances IgnoreNew
$Created=$false
try {
    Register-ScheduledTask -TaskName $Name -Action $Action -Principal $Principal -Settings $Settings | Out-Null;$Created=$true
    @{Task=$Name;User=$Current;WorkerSha256=(Get-FileHash -LiteralPath $Worker -Algorithm SHA256).Hash;NoDesktopSwitch=$true;NoGlobalInput=$true}|ConvertTo-Json|Set-Content -LiteralPath "$Control/Launch.json"
    Start-ScheduledTask -TaskName $Name
    $Deadline=[DateTime]::UtcNow.AddSeconds(170)
    while(!(Test-Path -LiteralPath "$Control/Result.json") -and [DateTime]::UtcNow -lt $Deadline){Start-Sleep -Milliseconds 300}
    if(!(Test-Path -LiteralPath "$Control/Result.json")){throw '[LUI:Packaging] InteractiveAttemptTimedOut'}
    $Result=Get-Content -LiteralPath "$Control/Result.json" -Raw|ConvertFrom-Json
    Get-Content -LiteralPath "$Control/Result.json"
    if($Result.ExitCode -ne 0 -or $Result.Failure){Get-Content -LiteralPath "$Control/Worker.stderr";throw '[LUI:Packaging] InteractiveQualificationFailed'}
} finally {
    if($Created) {
        $Task=Get-ScheduledTask -TaskName $Name
        if(@($Task.Actions).Count -ne 1 -or $Task.Actions[0].Execute -ne $Exe -or $Task.Actions[0].Arguments -ne $Arguments){throw '[LUI:Packaging] OwnedTaskIdentityChanged'}
        if($Task.State -eq 'Running'){Stop-ScheduledTask -TaskName $Name}
        Unregister-ScheduledTask -TaskName $Name -Confirm:$false
        @{Task=$Name;Removed=$true}|ConvertTo-Json|Set-Content -LiteralPath "$Control/Cleanup.json"
    }
}
