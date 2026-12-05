param(
    [Parameter(Mandatory=$true)][string]$Build,
    [int[]]$Maps=@(3,25,26,31),
    [ValidateSet('survivor','infected','attack','nightvision','flares','picker','scream','poison','flight','teleport','recharge','knightmare','grapple','knightmare-far','knightmare-back','knightmare-side','harpy','teleporter-face','teleporter-side','teleporter-back','knightmare-50','knightmare-55','knightmare-50-back','harpy-face','harpy-side','harpy-back','knightmare-face','proportions')][string]$View='infected',
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(1,240)][int]$Frames=90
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
        $arguments="--demo --static --noai --map $map --mode 2 --quality $Quality --scale 1 --noscale --frames $Frames --shot $name.bmp --mute"
        $environment="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_INFECTION_FORMS=$View"
        $code=[BreachGraphicsCapture]::Run($desktopName,(Join-Path $root 'Breach.exe'),$arguments,$root,$environment,180000)
        $log=Join-Path $directory "$name.log"
        Copy-Item -LiteralPath (Join-Path $root 'mw4.log') -Destination $log -Force
        $image=Join-Path $root "$name.bmp"
        $png=Join-Path $directory "$name.png"
        if($code -ne 0 -or !(Test-Path -LiteralPath $image)){throw "Capture $name failed: exit $code. See $log"}
        $bitmap=[Drawing.Bitmap]::FromFile($image)
        try{$bitmap.Save($png,[Drawing.Imaging.ImageFormat]::Png)}finally{$bitmap.Dispose()}
        $results+=[pscustomobject]@{Map=$map;View=$View;Exit=$code;Screenshot=$png;Log=$log;Arguments=$arguments;Environment=$environment;EngineSHA256=(Get-FileHash -LiteralPath (Join-Path $root 'mw4_engine.dll')).Hash}
        Write-Output $png
    }
}finally{[BreachGraphicsCapture]::Close($desktop);$lock.Dispose()}
$results | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $directory "manifest-$View.json")
