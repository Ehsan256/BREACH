param(
    [Parameter(Mandatory=$true)][string]$Build,
    [string]$OutDir,                       # default: repo docs/images/graphics/<phase>
    [ValidateSet('VeryLow','Low','Medium','High','Ultra')][string[]]$Tiers=@('Medium'),
    [string[]]$Only=@(),                   # subset of pose names (comma separated allowed)
    [ValidateRange(0,28)][int[]]$Maps=@(),  # includes Pool Day and main's Blast Foundry
    [ValidateRange(0,76)][int]$Weapon=0,
    [ValidatePattern('^\d+x\d+$')][string]$Resolution='1280x720',
    [ValidateRange(2,600)][int]$Frames=90,
    [ValidateRange(1,48)][int]$SequenceFrames=1,
    [ValidateRange(1,4)][int]$SequenceStep=1,
    [double[]]$CameraMotion=@(0,0,0,0,0), # world metres / radians per rendered frame: x,y,z,yaw,pitch
    [string]$ExtraEnvironment=''
)
# Fixed-pose screenshot harness for the graphics overhaul (Phase 0 baseline and per-phase A/B).
# Modeled on capture-weapons.ps1: one private desktop, one process per shot, no configuration changes.
# Poses come from the [load] spawn line (maps 0-4) or absolute coordinates (Desert Outpost subjects).
$ErrorActionPreference='Stop'
if($CameraMotion.Count -ne 5){throw 'CameraMotion requires x,y,z,yaw,pitch.'}
for($i=0;$i -lt 5;$i++){
    if([double]::IsNaN($CameraMotion[$i]) -or [double]::IsInfinity($CameraMotion[$i]) -or [math]::Abs($CameraMotion[$i]) -gt $(if($i -lt 3){1}else{.2})){throw 'Camera motion must be finite and bounded to 1 metre / 0.2 radians per frame.'}
}
$resolved=(Resolve-Path -LiteralPath $Build).Path
$buildRoot=if(Test-Path -LiteralPath $resolved -PathType Container){$resolved}else{Split-Path -Parent $resolved}
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build must contain Breach.exe and mw4_engine.dll.'}
if(!$OutDir){
    $repoRoot=Split-Path -Parent $buildRoot
    if(!(Test-Path -LiteralPath (Join-Path $repoRoot 'docs'))){$repoRoot=(Split-Path -Parent $repoRoot)}
    $OutDir=Join-Path $repoRoot 'docs\images\graphics\capture'
}
if(!(Test-Path -LiteralPath $OutDir)){New-Item -ItemType Directory -Path $OutDir -Force | Out-Null}

. (Join-Path $PSScriptRoot 'graphics-common.ps1')
Add-Type -AssemblyName System.Drawing

# quality tier -> --quality / --scale (matches the presets in breach.cfg and docs/PERF.md)
$tierArgs=@{VeryLow=@(0,'0.65');Low=@(0,'0.75');Medium=@(1,'0.85');High=@(2,'1.0');Ultra=@(3,'1.0')}
# Resolution defaults to compact baseline PNGs; use 1920x1080 for material acceptance.

# Absolute poses for map 2 (DESERT OUTPOST, spawn 0,0,28, walls +-35): subjects from level_desert.cpp
$poses=[ordered]@{}
$poses['settings-video']=@{Map=2;PlayerView=$true;Environment='MW4_PAUSE=2;MW4_MENUPAGE=3,2,0'}
# Main's deterministic gameplay probes share the same isolated capture/evidence path.
foreach($scene in @('challenger','armor_rear','owner')) {
    $poses["juggernaut-$scene"]=@{Map=11;PlayerView=$true;ExtraArguments='--mode 2';Environment="MW4_VMDBG=nofire;MW4_JUGGERNAUT_PROBE=$scene"}
}
foreach($scene in @('arena','breach','reload')) {
    $poses["riot-$scene"]=@{Map=28;PlayerView=$true;ExtraArguments='--mode 2';Environment="MW4_VMDBG=nofire;MW4_RIOT_PROBE=$scene"}
}
# Desert Outpost subjects (map 2)
$poses['d2-spawnview']  =@{Map=2;PlayerView=$true}                                                          # player view at spawn (includes viewmodel)
$poses['d2-oasis']      =@{Map=2;Eye=@(16.0,5.0,16.0);Focus=@(24.0,2.5,24.0)}                               # palms, pond, bushes
$poses['d2-rocks']      =@{Map=2;Eye=@(-24.0,2.2,-23.0);Focus=@(-30.0,1.2,-31.0)}                           # rock plateau + ramp + shrub
$poses['d2-market']     =@{Map=2;Eye=@(2.0,2.0,-15.0);Focus=@(-2.0,1.0,-22.0)}                              # stalls (wood + sand awnings)
$poses['d2-tents']      =@{Map=2;Eye=@(13.0,2.5,-10.0);Focus=@(23.0,1.5,-20.0)}                             # clear of the existing canopy post at 12,-10.5
$poses['d2-fort']       =@{Map=2;Eye=@(-4.0,3.0,0.0);Focus=@(-20.0,4.0,-13.0)}                               # fort house
$poses['d2-overview']   =@{Map=2;Eye=@(0.0,52.0,-60.0);Focus=@(0.0,2.0,5.0)}                                 # wide outdoor
$poses['d2-terrain-cliff']=@{Map=2;Eye=@(-43.0,10.0,-39.0);Focus=@(-61.0,15.0,-58.0);Environment='MW4_DBG=112;MW4_WEATHER=0'} # relief and signed triplanar seams
$poses['d2-cactus-close']=@{Map=2;Eye=@(-28.4,1.3,16.2);Focus=@(-30.0,1.25,14.0);Environment='MW4_DBG=112;MW4_WEATHER=0'} # opaque ribs, arms and near-range spines
$poses['d2-water-close']=@{Map=2;Eye=@(18.9,.85,21.4);Focus=@(24.0,.0275,24.0);Environment='MW4_DBG=112;MW4_WEATHER=0'} # clear of shoreline rocks; grazing reflection and bottom absorption
$poses['d2-enemy']      =@{Map=2;PlayerView=$true;ExtraArguments='--face 0'}                                  # existing passive close-up lineup
$poses['d2-explosion']  =@{Map=2;Eye=@(0.0,3.0,13.0);Focus=@(0.0,0.0,3.0);Environment='MW4_FXTEST=explode;MW4_FXAT=0'} # six frames after detonation
$poses['d2-plants-close']=@{Map=2;Eye=@(18.0,1.3,23.3);Focus=@(18.0,0.7,25.0);Environment='MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-palms-close'] =@{Map=2;Eye=@(17.5,8.0,20.0);Focus=@(19.0,8.0,21.0);Environment='MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-plants-mid']  =@{Map=2;Eye=@(16.0,5.0,16.0);Focus=@(24.0,2.5,24.0);Environment='MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-plants-far']  =@{Map=2;Eye=@(-16.0,20.0,-16.0);Focus=@(24.0,4.0,24.0);Environment='MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-tree-close']  =@{Map=2;Eye=@(-1.8,2.2,1.8);Focus=@(-3.0,2.3,0.0);Environment='MW4_TREECHECK=1;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-tree-mid']    =@{Map=2;Eye=@(0.0,5.0,18.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=1;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-tree-far']    =@{Map=2;Eye=@(0.0,8.0,64.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=1;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-tree-edge-medium']=@{Map=2;Eye=@(0.0,5.0,14.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=1;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-tree-edge-ultra']=@{Map=2;Eye=@(0.0,5.0,34.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=1;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-dead-close']  =@{Map=2;Eye=@(-1.8,2.2,1.8);Focus=@(-3.0,2.3,0.0);Environment='MW4_TREECHECK=dead;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-dead-crown']  =@{Map=2;Eye=@(7.8,3.1,6.2);Focus=@(3.0,3.9,0.0);Environment='MW4_TREECHECK=dead;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-dead-mid']    =@{Map=2;Eye=@(0.0,5.0,18.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=dead;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-dead-far']    =@{Map=2;Eye=@(0.0,8.0,64.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=dead;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-dead-edge-medium']=@{Map=2;Eye=@(0.0,5.0,14.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=dead;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-dead-edge-ultra']=@{Map=2;Eye=@(0.0,5.0,34.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=dead;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-broadleaf-close']=@{Map=2;Eye=@(-1.8,2.2,1.8);Focus=@(-3.0,2.3,0.0);Environment='MW4_TREECHECK=broadleaf;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-broadleaf-leaves']=@{Map=2;Eye=@(-.3,4.8,2.5);Focus=@(-3.0,4.5,0.0);Environment='MW4_TREECHECK=broadleaf;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-broadleaf-mid']=@{Map=2;Eye=@(0.0,5.0,18.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=broadleaf;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-broadleaf-far']=@{Map=2;Eye=@(0.0,8.0,64.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=broadleaf;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-broadleaf-edge-medium']=@{Map=2;Eye=@(0.0,5.0,14.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=broadleaf;MW4_DBG=112;MW4_WEATHER=0'}
$poses['d2-broadleaf-edge-ultra']=@{Map=2;Eye=@(0.0,5.0,34.0);Focus=@(0.0,4.0,0.0);Environment='MW4_TREECHECK=broadleaf;MW4_DBG=112;MW4_WEATHER=0'}
# spawn-relative poses for maps 0-4: the script probes the [load] spawn once per map
foreach($m in 0..4){
    $poses["m$m-spawnview"]=@{Map=$m;PlayerView=$true}
    $poses["m$m-field"]    =@{Map=$m;SpawnRel=$true;Eye=@(12.0,2.2,0.0);Focus=@(0.0,1.0,0.0)}                 # ground level toward spawn
    $poses["m$m-overview"] =@{Map=$m;SpawnRel=$true;Eye=@(24.0,42.0,24.0);Focus=@(0.0,0.0,0.0)}               # wide view of the spawn area
}
# Indoor map: stay in the double-height atrium instead of looking at walls or the outside roof.
$poses['m3-field']=@{Map=3;Eye=@(-6.0,2.2,27.0);Focus=@(-6.0,1.0,9.0)} # clear of the spawn-plaza flatbed truck
$poses['m4-field']=@{Map=4;Eye=@(4.5,1.7,0.0);Focus=@(-4.0,1.0,0.0)}
$poses['m4-overview']=@{Map=4;Eye=@(4.0,6.0,4.0);Focus=@(-2.0,0.5,-2.0)}
$requested=@($Only | ForEach-Object {$_ -split ','} | Where-Object {$_})
foreach($mapId in $Maps){$poses["map-$mapId-spawn"]=@{Map=$mapId;PlayerView=$true}}
if(!$requested.Count -and $Maps.Count){$requested=@($Maps | ForEach-Object {"map-$_-spawn"})}
if(!$requested.Count){$requested=@($poses.Keys)}
foreach($name in $requested){if(!$poses.Contains($name)){throw "Unknown pose: $name. Available: $($poses.Keys -join ', ')"}}

$desktopName='BreachGfx_'+[guid]::NewGuid().ToString('N')
$runtimeLock=[IO.File]::Open((Join-Path $buildRoot '.qa.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$desktop=[BreachGraphicsCapture]::Open($desktopName)
$log=Join-Path $buildRoot 'mw4.log'
$results=@()
$manifest=Join-Path $OutDir 'captures.json'
if(Test-Path -LiteralPath $manifest){$results=Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json}
$spawns=@{}
$engineHash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$config=Join-Path $buildRoot 'breach.cfg'
$configHash=if(Test-Path -LiteralPath $config){(Get-FileHash -LiteralPath $config -Algorithm SHA256).Hash}else{'absent'}
try {
    foreach($name in $requested) {
        $pose=$poses[$name]
        $map=[int]$pose.Map
        # probe the spawn point once per map (one short run, log is cleared first)
        if($pose.SpawnRel -and !$spawns.ContainsKey($map)){
            $probeArgs="--demo --static --noai --map $map --quality 1 --frames 2 --shot gfxprobe.bmp --mute"
            if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
            $probeExit=[BreachGraphicsCapture]::Run($desktopName,$executable,$probeArgs,$buildRoot,'MW4_RES=320x240')
            if($probeExit -ne 0){throw "Spawn probe failed for map $map (exit $probeExit)"}
            $spawnLine=@(Select-String -LiteralPath $log -SimpleMatch -Pattern '[load] map' | Select-Object -Last 1)
            if(!$spawnLine){throw "No [load] spawn line for map $map"}
            $m=[regex]::Match($spawnLine.Line,'spawn (-?[\d.]+), (-?[\d.]+), (-?[\d.]+)')
            if(!$m.Success){throw "Cannot parse spawn from: $($spawnLine.Line)"}
            $spawns[$map]=@($m.Groups[1..3] | ForEach-Object {[double]::Parse($_.Value,[Globalization.CultureInfo]::InvariantCulture)})
        }
        foreach($tier in $Tiers){
            $q=$tierArgs[$tier][0]; $scale=$tierArgs[$tier][1]
            $shot="gfx-$name-$($tier.ToLowerInvariant())"
            $freecamArg=''
            if($pose.PlayerView){ $freecamArg='' }
            elseif($pose.SpawnRel){
                $sx,$sy,$sz=$spawns[$map]
                $aim=Get-GraphicsAim @(($sx+$pose.Eye[0]),($sy+$pose.Eye[1]),($sz+$pose.Eye[2])) @(($sx+$pose.Focus[0]),($sy+$pose.Focus[1]),($sz+$pose.Focus[2]))
                $freecamArg=[string]::Format([Globalization.CultureInfo]::InvariantCulture,'--freecam {0},{1},{2},{3}',($sx+$pose.Eye[0]),($sy+$pose.Eye[1]),($sz+$pose.Eye[2]),$aim)
            } else {
                $aim=Get-GraphicsAim $pose.Eye $pose.Focus
                $freecamArg=[string]::Format([Globalization.CultureInfo]::InvariantCulture,'--freecam {0},{1},{2},{3}',$pose.Eye[0],$pose.Eye[1],$pose.Eye[2],$aim)
            }
            $arguments="--demo --static --noai --weapon $Weapon --operator 0 --map $map --quality $q --scale $scale --frames $Frames $freecamArg $($pose.ExtraArguments) --shot $shot.bmp --mute"
            $settings="MW4_RES=$resolution"
            if($tier -eq 'VeryLow'){$settings+=';MW4_VERYLOW=1'}
            if($SequenceFrames -gt 1){
                if(!$freecamArg){throw 'Continuous sequences require a free-camera pose.'}
                $motion=($CameraMotion | ForEach-Object {$_.ToString('R',[Globalization.CultureInfo]::InvariantCulture)}) -join ','
                $settings+=";MW4_CAPTURE_SEQUENCE=$SequenceFrames,$SequenceStep,$motion"
            }
            if($ExtraEnvironment){$settings+=';'+$ExtraEnvironment}
            if($pose.Environment){$settings+=';'+$pose.Environment}
            if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
            $started=Get-Date
            Write-Output "Capturing $name ($tier) on a private desktop"
            $exitCode=[BreachGraphicsCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings)
            $resultLog=Join-Path $OutDir "$shot.log"
            if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
            if($exitCode -ne 0){throw "$name ($tier) failed with native exit $exitCode"}
            $results=@($results | Where-Object {!($_.Pose -eq $name -and $_.Tier -eq $tier)})
            $sequenceCsv=$null
            if($SequenceFrames -gt 1){
                $sequenceCsv="$shot.sequence.csv";$trace=Join-Path $buildRoot $sequenceCsv
                if(!(Test-Path -LiteralPath $trace) -or (Get-Item -LiteralPath $trace).LastWriteTime -lt $started){throw 'Missing fresh continuous camera trace.'}
                Copy-Item -LiteralPath $trace -Destination (Join-Path $OutDir $sequenceCsv) -Force
            }
            for($sample=0;$sample -lt $SequenceFrames;$sample++){
                $sampleName=if($sample -eq 0){$shot}else{'{0}-seq{1:D3}' -f $shot,$sample}
                $shotPath=Join-Path $buildRoot "$sampleName.bmp"
                if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for $name ($tier), sequence $sample"}
                $png=Join-Path $OutDir "$sampleName.png"
                $bitmap=[System.Drawing.Image]::FromFile($shotPath)
                try {$bitmap.Save($png,[System.Drawing.Imaging.ImageFormat]::Png)} finally {$bitmap.Dispose()}
                if(Test-Path -LiteralPath $png){Remove-Item -LiteralPath $shotPath -Force; $shotPath=$png}
                $results+=[pscustomobject][ordered]@{Pose=$name;Tier=$tier;Map=$map;Quality=$q;Scale=$scale;Screenshot=[IO.Path]::GetFileName($shotPath);Log=[IO.Path]::GetFileName($resultLog);Resolution=$Resolution;Arguments=$arguments;Environment=$settings;EngineSHA256=$engineHash;ConfigSHA256=$configHash;Assets=(Get-GraphicsAssetHashes $buildRoot);SequenceIndex=$sample;SequenceCount=$SequenceFrames;SequenceCSV=$sequenceCsv;CaptureFrame=($Frames+6+$sample*$SequenceStep);Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)}
            }
            $results|ConvertTo-Json -Depth 4|Set-Content -LiteralPath $manifest -Encoding UTF8
            Write-Output "$name ($tier): $shotPath"
        }
    }
} finally {[BreachGraphicsCapture]::Close($desktop);$runtimeLock.Dispose()}
