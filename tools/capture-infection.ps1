param(
    [Parameter(Mandatory=$true)][string]$Build,
    [int[]]$Maps=@(3),
    [ValidateSet('heart','heart-run','heart-ground','heart-zombie','heart-lit','heart-lit-zombie','bell','bell-prompt','bell-ring','bell-ring-team','bell-ring-zombie','bell-silenced','bell-silenced-zombie','hour','hour-zombie','hour-soon','hook-room','hook-roof','bots','bots-air','shifter','shifter-side','shifter-back','shifter-human','shifter-ping','shifter-fp','shifter-gameplay','shifter-ghost','shifter-soap','shifter-farah','shifter-gun','shifter-last-tab','shifter-last-glitch','shifter-last-owner','shifter-last-owner-tab','shifter-last-reveal','mind','mind-side','mind-back','mind-cast','mind-red','mind-gameplay','mind-ready','swapper','swapper-cast','leash','leash-channel','leash-chain','musicbox-carry','musicbox-ground','musicbox-fp','musicbox-flash','leash-pair','leash-flight','leash-fp','swapper-fp','paranoia','city-overview','city-street','city-room','city-room-off','city-window','city-lift','stalker-gameplay','stalker-wall','stalker','stalker-side','stalker-back','stalker-ceiling','stalker-pounce','stalker-entry','survivor','infected','attack','nightvision','flares','picker','scream','poison','poison-ready','poison-windup','poison-recharge','poison-hit','poison-fade','flight','teleport','teleport-ready','teleport-blink','teleport-blocked','recharge','knightmare','grapple','grapple-human','grapple-window','frame-ready','frame-armed','frame-queued','frame-ambush','frame-vault','knightmare-far','knightmare-back','knightmare-side','harpy','teleporter-face','teleporter-side','teleporter-back','knightmare-50','knightmare-55','knightmare-50-back','harpy-face','harpy-side','harpy-back','knightmare-face','proportions')][string]$View='infected',
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(1,900)][int]$Frames=90,
    [ValidateSet('','idle','walk','run','attack','death','vault')][string]$Pose='',
    [ValidateRange(0,1)][float]$Phase=.25
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath $Build).Path
. (Join-Path $PSScriptRoot 'graphics-common.ps1')
Add-Type -AssemblyName System.Drawing
$directory=Join-Path $root 'infection-captures'
New-Item -ItemType Directory -Path $directory -Force | Out-Null
$desktopName='BreachInfection_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachGraphicsCapture]::Open($desktopName)
$lock=[IO.File]::Open((Join-Path $root '.qa.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$results=@()
try {
    foreach($map in $Maps){
        $name="infection-$map-$View";if($Quality -ne 1){$name+="-q$Quality"}
        if($Pose){$name+="-$Pose-"+$Phase.ToString('0.00',[Globalization.CultureInfo]::InvariantCulture)}
        $arguments="--demo --static --noai --map $map --mode 2 --quality $Quality --scale 1 --noscale --frames $Frames --shot $name.bmp --mute"
        $environment="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_INFECTION_FORMS=$View"
        if($Pose){$environment+=";MW4_INFECTED_POSE=$Pose;MW4_INFECTED_PHASE="+$Phase.ToString([Globalization.CultureInfo]::InvariantCulture)}
        $runtimeLog=Join-Path $root 'mw4.log'
        $logStart=if(Test-Path -LiteralPath $runtimeLog){([IO.File]::ReadAllText($runtimeLog)).Length}else{0}
        $code=[BreachGraphicsCapture]::Run($desktopName,(Join-Path $root 'Breach.exe'),$arguments,$root,$environment,180000)
        $log=Join-Path $directory "$name.log"
        $logText=[IO.File]::ReadAllText($runtimeLog)
        if($logText.Length -lt $logStart){$logStart=0}
        [IO.File]::WriteAllText($log,$logText.Substring($logStart))
        $image=Join-Path $root "$name.bmp"
        $png=Join-Path $directory "$name.png"
        if($code -ne 0 -or !(Test-Path -LiteralPath $image)){throw "Capture $name failed: exit $code. See $log"}
        $bitmap=[Drawing.Bitmap]::FromFile($image)
        try{$bitmap.Save($png,[Drawing.Imaging.ImageFormat]::Png)}finally{$bitmap.Dispose()}
        $results+=[pscustomobject]@{Map=$map;View=$View;Exit=$code;Screenshot=$png;Log=$log;Arguments=$arguments;Environment=$environment;EngineSHA256=(Get-FileHash -LiteralPath (Join-Path $root 'mw4_engine.dll')).Hash}
        Write-Output $png
    }
}finally{[BreachGraphicsCapture]::Close($desktop);$lock.Dispose()}
$manifest=if($Pose){"manifest-$View-$Pose-"+$Phase.ToString('0.00',[Globalization.CultureInfo]::InvariantCulture)+'.json'}else{"manifest-$View.json"}
$results | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $directory $manifest)
