param(
    [Parameter(Mandatory=$true)][string]$Build,
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(120,900)][int]$TimeoutSeconds=420,
    [switch]$Impaired,
    [switch]$Lifecycle
)
# Three normal or four lifecycle processes/GL contexts use real localhost UDP.
# The lifecycle scenario adds mixed lethal results, recovery, late join and PN
# rematch. No visible desktop, physical input injection or saved user profile.
$ErrorActionPreference='Stop'
$buildRoot=(Resolve-Path -LiteralPath $Build).Path
$playBuild=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../build'))
if($buildRoot.TrimEnd([char]92) -eq $playBuild.TrimEnd([char]92)){throw 'Use an isolated review build.'}
if(@(Get-Process Breach -ErrorAction SilentlyContinue).Count){throw 'Another Breach process is running; leave it untouched and retry after it exits.'}
$lock=[IO.File]::Open((Join-Path $buildRoot '.qa.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$id=[guid]::NewGuid().ToString('N')
$resultRoot=Join-Path $buildRoot ('christmas-lan-native-'+$id.Substring(0,10))
$syncRoot=Join-Path $resultRoot 'sync'
$null=New-Item -ItemType Directory -Path $syncRoot -Force
$hash=(Get-FileHash -LiteralPath (Join-Path $buildRoot 'mw4_engine.dll')).Hash
$roles=if($Lifecycle){@('host','client1','client2','client3')}else{@('host','client1','client2')}
$evidenceTag=if($Lifecycle){'[christmas-lifecycle]'}else{'[christmas-soak]'}
$port=Get-Random -Minimum 31000 -Maximum 45000
$helper=Join-Path $resultRoot 'runner.ps1'
$helperText=@'
param([string]$Config)
$ErrorActionPreference='Stop'
$c=Get-Content -LiteralPath $Config -Raw|ConvertFrom-Json
. $c.GraphicsHelper
$desktopName='BreachChristmasLan_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachGraphicsCapture]::Open($desktopName)
try {
    $result=[BreachGraphicsCapture]::Run($desktopName,$c.Executable,$c.Arguments,$c.Directory,$c.Settings,$c.Timeout)
    Write-Output "NativeExit=$result"
} finally {[BreachGraphicsCapture]::Close($desktop)}
'@
[IO.File]::WriteAllText($helper,$helperText,[Text.UTF8Encoding]::new($false))
$runs=@();$samples=@();$results=@();$success=$false
try {
    foreach($role in $roles){
        $runtime=Join-Path $resultRoot $role
        $null=New-Item -ItemType Directory -Path $runtime
        Get-ChildItem -LiteralPath $buildRoot -File|Where-Object {$_.Extension -in @('.exe','.dll')}|ForEach-Object {Copy-Item -LiteralPath $_.FullName -Destination $runtime}
        $null=New-Item -ItemType Junction -Path (Join-Path $runtime 'assets') -Target (Join-Path $buildRoot 'assets')
        $config=Join-Path $runtime 'launch.json'
        $exe=Join-Path $runtime 'Breach.exe'
        $frameLimit=if($Lifecycle){16000}else{5000}
        $args="--demo --static --noai --mode 2 --map 30 --weapon 0 --quality $Quality --noscale --scale 1 --frames $frameLimit --shot christmas-lan-$role.bmp --mute"
        $settings="MW4_RES=960x540;MW4_VMDBG=nofire;MW4_SHOTDT=0.1;MW4_DBG=32;MW4_CHRISTMAS_SOAK=$role;MW4_CHRISTMAS_SOAK_PORT=$port;MW4_CHRISTMAS_SOAK_SYNC=$syncRoot;MW4_CHRISTMAS_SOAK_IMPAIRED=$([int]$Impaired.IsPresent);MW4_CHRISTMAS_LIFECYCLE=$([int]$Lifecycle.IsPresent)"
        @{GraphicsHelper=(Join-Path $PSScriptRoot 'graphics-common.ps1');Executable=$exe;Directory=$runtime;Arguments=$args;Settings=$settings;Timeout=($TimeoutSeconds*1000)}|ConvertTo-Json|Set-Content -LiteralPath $config -Encoding UTF8
        $stdout=Join-Path $runtime 'runner.out';$stderr=Join-Path $runtime 'runner.err'
        $process=Start-Process -FilePath (Get-Command pwsh.exe).Source -ArgumentList "-NoProfile -File `"$helper`" -Config `"$config`"" -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
        $runs+=@{Role=$role;Directory=$runtime;Executable=$exe;Process=$process;Out=$stdout;Err=$stderr}
        Write-Output "Started native LAN $role on private desktop; UDP $port"
    }
    $deadline=(Get-Date).AddSeconds($TimeoutSeconds+20)
    while(@($runs|Where-Object {-not $_.Process.HasExited}).Count){
        foreach($run in $runs){
            foreach($process in @(Get-Process Breach -ErrorAction SilentlyContinue|Where-Object {$_.Path -eq $run.Executable})){
                $samples+=@{Role=$run.Role;Utc=(Get-Date).ToUniversalTime().ToString('o');PrivateBytes=$process.PrivateMemorySize64;WorkingSet=$process.WorkingSet64}
                if($process.PrivateMemorySize64 -gt 3GB){Stop-Process -Id $process.Id;throw "Owned $($run.Role) exceeded the 3GB safety bound."}
            }
        }
        if((Get-Date) -gt $deadline){throw 'Native LAN fixture timed out.'}
        Start-Sleep -Milliseconds 750
    }
    foreach($run in $runs){
        $log=Join-Path $run.Directory 'mw4.log'
        $lines=if(Test-Path -LiteralPath $log){@(Get-Content -LiteralPath $log)}else{@()}
        $evidence=@($lines|Where-Object {$_.Contains($evidenceTag)})
        $exit=Get-Content -LiteralPath $run.Out -Raw
        $passed=$exit -match 'NativeExit=0' -and @($evidence|Where-Object {$_ -match '\bFAIL\b'}).Count -eq 0 -and @($evidence|Where-Object {$_ -match '\bPASS final role='}).Count -eq 1
        $results+=@{Role=$run.Role;Passed=$passed;EngineSHA256=$hash;Log=$log;Screenshot=(Join-Path $run.Directory "christmas-lan-$($run.Role).bmp");Evidence=$evidence}
        Write-Output "$($run.Role): $passed"
        $evidence|Where-Object {$_ -match 'final role=|\bFAIL\b'}|Write-Output
    }
    $success=@($results|Where-Object {-not $_.Passed}).Count -eq 0
} finally {
    foreach($run in $runs){
        Get-Process Breach -ErrorAction SilentlyContinue|Where-Object {$_.Path -eq $run.Executable}|ForEach-Object {Stop-Process -Id $_.Id -ErrorAction SilentlyContinue}
        if(-not $run.Process.HasExited){Stop-Process -Id $run.Process.Id -ErrorAction SilentlyContinue}
    }
    @{EngineSHA256=$hash;Port=$port;Quality=$Quality;Lifecycle=$Lifecycle.IsPresent;Participants=$roles.Count;Impaired=$Impaired.IsPresent;OutgoingLoss=$(if($Impaired){0.10}else{0});OutgoingDuplicate=$(if($Impaired){0.12}else{0});Passed=$success;Results=$results;MemorySamples=$samples;Note='Independent rendered processes on localhost; production controls/health/UDP; placements and deadlines are scripted. Lifecycle adds a14.5-second outgoing blackout, fresh late join and actual rematch launch. Not a separate-PC LAN, full human playthrough or FPS benchmark.'}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $resultRoot 'manifest.json') -Encoding UTF8
    $lock.Dispose()
    Write-Output "Native LAN receipt: $resultRoot\manifest.json"
}
if(-not $success){throw 'At least one rendered LAN peer failed; inspect its log.'}
