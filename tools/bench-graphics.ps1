param(
    [Parameter(Mandatory=$true)][string]$Build,
    [string]$OutDir,
    [ValidateSet('VeryLow','Low','Medium','High','Ultra')][string[]]$Tiers=@('Low','Medium','High','Ultra'),
    [ValidateRange(1,10)][int]$Runs=1,
    [ValidateRange(0,255)][int[]]$Maps=@(0,1,2,3,4),
    [string]$ExtraEnvironment='',
    [ValidateRange(0,76)][int]$Weapon=0,
    [ValidateRange(0,4)][int]$Mode=0
)
# Serial, isolated 1080p runs. Never run alongside captures or compilation when collecting results.
$ErrorActionPreference='Stop'
if(!$OutDir){$OutDir=Join-Path $PSScriptRoot '..\docs\images\graphics\baseline'}
. (Join-Path $PSScriptRoot 'graphics-common.ps1')
$resolved=(Resolve-Path -LiteralPath $Build).Path
$buildRoot=if(Test-Path -LiteralPath $resolved -PathType Container){$resolved}else{Split-Path -Parent $resolved}
$executable=Join-Path $buildRoot 'Breach.exe'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath (Join-Path $buildRoot 'mw4_engine.dll'))){throw 'Build must contain Breach.exe and mw4_engine.dll.'}
$null=New-Item -ItemType Directory -Path $OutDir -Force
$tierArgs=@{VeryLow=@(0,'0.65');Low=@(0,'0.75');Medium=@(1,'0.85');High=@(2,'1.0');Ultra=@(3,'1.0')}
$desktopName='BreachBench_'+[guid]::NewGuid().ToString('N')
$runtimeLock=[IO.File]::Open((Join-Path $buildRoot '.qa.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$desktop=[BreachGraphicsCapture]::Open($desktopName)
$log=Join-Path $buildRoot 'mw4.log'
try {
    foreach($tier in $Tiers){
        for($run=1;$run -le $Runs;$run++){
            $q,$scale=$tierArgs[$tier]
            $mapList=$Maps -join ','
            $arguments="--bench $mapList --weapon $Weapon --operator 0 --mode $Mode --pvp-mode 0 --quality $q --scale $scale --mute"
            $startedUtc=[datetime]::UtcNow.ToString('o')
            $otherInstances=@(Get-Process Breach -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
            if($otherInstances.Count){throw "GPU benchmark deferred: another Breach instance is running (PID $($otherInstances -join ', ')). Close it before measuring; it has been left untouched."}
            $config=Join-Path $buildRoot 'breach.cfg'
            $configHash=if(Test-Path -LiteralPath $config){(Get-FileHash -LiteralPath $config -Algorithm SHA256).Hash}else{'absent'}
            if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
            Write-Output "Benchmarking $tier, run $run/$Runs (1920x1080)"
            $environment='MW4_RES=1920x1080;MW4_NOVSYNC=1'
            if($tier -eq 'VeryLow'){$environment+=';MW4_VERYLOW=1'}
            if($ExtraEnvironment){$environment+=';'+$ExtraEnvironment}
            $assets=Get-GraphicsAssetHashes $buildRoot
            $exitCode=[BreachGraphicsCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$environment,300000)
            $instancesAtEnd=@(Get-Process Breach -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
            $stem="bench-$($tier.ToLowerInvariant())-$run"
            Copy-Item -LiteralPath $log -Destination (Join-Path $OutDir "$stem.log") -Force
            # ReadAllLines returns plain strings; Get-Content adds provider properties that
            # Windows PowerShell 5 otherwise serializes into each JSON result.
            $lines=@([IO.File]::ReadAllLines($log) | Where-Object {$_ -match '^bench: map='})
            if($exitCode -ne 0 -or $lines.Count -ne $Maps.Count -or !(Select-String -LiteralPath $log -SimpleMatch 'bench: done')){throw "$tier run $run failed: exit $exitCode, $($lines.Count)/$($Maps.Count) maps"}
            if($Weapon -ne 0 -and @(Select-String -LiteralPath $log -Pattern "^bench: map [0-9]+ .* start .* held=$Weapon(?: |$)").Count -ne $Maps.Count){throw 'Native benchmark did not confirm the requested held weapon on every map.'}
            $frameFallback=[bool](Select-String -LiteralPath $log -SimpleMatch '[frame-ubo] individual uniform fallback selected')
            [ordered]@{Tier=$tier;Run=$run;StartedUtc=$startedUtc;ConcurrentBreachPids=$otherInstances;ConcurrentBreachPidsAtEnd=$instancesAtEnd;Resolution='1920x1080';Arguments=$arguments;Environment=$environment;EngineSHA256=(Get-FileHash -LiteralPath (Join-Path $buildRoot 'mw4_engine.dll') -Algorithm SHA256).Hash;ConfigSHA256=$configHash;Assets=$assets;FrameUniformFallback=$frameFallback;Results=$lines} |
                ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $OutDir "$stem.json") -Encoding UTF8
            $lines | Write-Output
            if($frameFallback){throw 'Unexpected shared-frame shader fallback; raw measurements are retained for diagnosis and are not a full-feature performance acceptance.'}
            if($instancesAtEnd.Count){throw 'Another Breach instance started during measurement; the saved results are invalid for GPU acceptance.'}
        }
    }
} finally {[BreachGraphicsCapture]::Close($desktop);$runtimeLock.Dispose()}
