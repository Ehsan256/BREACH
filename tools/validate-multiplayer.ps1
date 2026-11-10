param(
    [string]$Build=(Join-Path $PSScriptRoot '../build'),
    [string[]]$Suites=@('squad-test','wave-support-test','pve-balance-test','recovery-test','pvptest','pvp-nettest','extraction-nettest'),
    [ValidateRange(1,15)][int]$TimeoutMinutes=6
)
$ErrorActionPreference='Stop'
$buildRoot=(Resolve-Path -LiteralPath $Build).Path
$exe=Join-Path $buildRoot 'Breach.exe'
$dll=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $exe) -or !(Test-Path -LiteralPath $dll)){throw 'Build Breach.exe and mw4_engine.dll before running validation.'}
if(Get-Process Breach -ErrorAction SilentlyContinue){throw 'Close the running game before validation; native tests share mw4.log.'}
$allowed=@('sentry-test','dshk-test','coop-tactics-test','run-progress-test','host-handoff-test','squad-test','wave-support-test','pve-balance-test','recovery-test','pvptest','pvp-nettest','extraction-nettest','extraction-combat-nettest','nettest','train-nettest','ww2-nettest','armory-test','alltests')
foreach($suite in $Suites){if($suite -notin $allowed){throw "Unknown validation suite: $suite"}}
$folder=Join-Path $buildRoot ('validation-'+(Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $folder | Out-Null
$manifest=[ordered]@{EngineSha256=(Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash;Protocol=35;Machine=$env:COMPUTERNAME;Results=@()}
$bad=0
foreach($suite in $Suites) {
    $log=Join-Path $buildRoot 'mw4.log'
    if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
    $started=Get-Date
    $process=Start-Process -FilePath $exe -ArgumentList "--$suite --mute" -WorkingDirectory $buildRoot -WindowStyle Hidden -PassThru
    $null=$process.Handle
    $timedOut=!$process.WaitForExit($TimeoutMinutes*60000)
    if($timedOut){$process.Kill();$process.WaitForExit();$code=124}else{$code=$process.ExitCode}
    $saved=Join-Path $folder ($suite+'.log')
    if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $saved}
    $manifest.Results+=@{Suite=$suite;ExitCode=$code;Timeout=$timedOut;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2);Log=$saved}
    $manifest|ConvertTo-Json -Depth 5|Set-Content -LiteralPath (Join-Path $folder 'results.json') -Encoding UTF8
    Write-Output "$suite : exit $code"
    if($code -ne 0){$bad++}
}
Write-Output "Results: $folder"
if($bad){exit 1}
