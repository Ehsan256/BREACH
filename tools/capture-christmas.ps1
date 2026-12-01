param(
    [Parameter(Mandatory=$true)][string]$Build,
    [string[]]$Only=@(),
    [ValidateRange(0,3)][int]$Quality=1,
    [ValidateRange(0.4,1.0)][double]$Scale=1.0,
    [ValidateRange(120,300)][int]$Frames=120
)
# The actual engine renders original geometry on a private inactive desktop.
# Fixed-time captures are visual evidence, not frame-rate or LAN benchmarks.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'graphics-common.ps1')
$resolved=(Resolve-Path -LiteralPath $Build).Path
$buildRoot=if(Test-Path -LiteralPath $resolved -PathType Container){$resolved}else{Split-Path -Parent $resolved}
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
if(!(Test-Path -LiteralPath $executable) -or !(Test-Path -LiteralPath $engine)){throw 'Build must contain Breach.exe and mw4_engine.dll.'}
function Get-ChristmasHash([string]$Path){
    $stream=$null;$sha=$null
    try {
        $stream=[IO.FileStream]::new($Path,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read,8MB,[IO.FileOptions]::SequentialScan)
        $sha=[Security.Cryptography.SHA256]::Create()
        return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','')
    } finally {if($sha){$sha.Dispose()};if($stream){$stream.Dispose()}}
}
$cases=@('valley','departure','shelter','house-exterior','house-interior','cookie-front','cookie-side','cookie-route','cookie-powers','sleigh','santa-close','santa-fps','blur-clear','blur-hit','shelter-intact','shelter-bullets','shelter-rpg','shelter-destroyed','freight','market','mill','siege-blaster','siege-repeater','siege-launcher','siege-reload','siege-santa','siege-house','kingdom','kingdom-gate','kingdom-lake','kingdom-win','arrival')
$requested=@($Only|ForEach-Object {$_ -split ','}|Where-Object {$_})
if(!$requested.Count){$requested=$cases}
foreach($name in $requested){if($name -notin $cases){throw "Unknown scene: $name. Available: $($cases -join ', ')"}}
$lock=[IO.File]::Open((Join-Path $buildRoot '.qa.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$desktopName='BreachChristmas_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachGraphicsCapture]::Open($desktopName)
$binaryHash=Get-ChristmasHash $engine
$binaryStamp=Get-Item -LiteralPath $engine
$prefix="christmas-q$Quality"
$suffix=if($Frames -eq 120){''}else{"-f$Frames"}
$manifest=Join-Path $buildRoot "$prefix-captures$suffix.json"
$results=@()
if(Test-Path -LiteralPath $manifest){$existing=Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json;$results=@($existing|ForEach-Object {$_})}
$assetHashes=@{}
$assetRoot=Join-Path $buildRoot 'assets/christmas'
if(Test-Path -LiteralPath $assetRoot){Get-ChildItem -LiteralPath $assetRoot -File -Recurse | ForEach-Object {$assetHashes[$_.FullName.Substring($assetRoot.Length)]=Get-ChristmasHash $_.FullName}}
try {
    foreach($name in $requested){
        $other=@(Get-Process Breach -ErrorAction SilentlyContinue|Select-Object -ExpandProperty Id)
        if($other.Count){throw "Native capture deferred while another Breach instance runs (PID $($other -join ', ')); it was left untouched."}
        $shot="$prefix-$name$suffix.bmp";$log=Join-Path $buildRoot 'mw4.log'
        if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        $settings="MW4_RES=1280x720;MW4_VMDBG=nofire;MW4_CHRISTMAS_PROBE=$name;MW4_SHOTDT=0.016666667"
        if($name -notin @('santa-fps','blur-clear','blur-hit','cookie-route','cookie-powers','siege-blaster','siege-repeater','siege-launcher','siege-reload','kingdom','kingdom-lake','kingdom-win','arrival')){$settings+=';MW4_DBG=32'}
        $scaleText=$Scale.ToString('0.00',[Globalization.CultureInfo]::InvariantCulture)
        $arguments="--demo --static --noai --mode 2 --map 30 --weapon 0 --quality $Quality --noscale --scale $scaleText --frames $Frames --shot $shot --mute"
        $started=Get-Date
        Write-Output "Capturing Christmas/$name on a private inactive desktop"
        $exitCode=[BreachGraphicsCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$settings,180000)
        $resultLog=Join-Path $buildRoot "$prefix-$name$suffix.log"
        if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination $resultLog -Force}
        $shotPath=Join-Path $buildRoot $shot
        if($exitCode -ne 0){throw "Christmas/$name native exit $exitCode"}
        if(!(Test-Path -LiteralPath $shotPath) -or (Get-Item -LiteralPath $shotPath).LastWriteTime -lt $started){throw "No fresh screenshot for Christmas/$name"}
        $saved=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern "Screenshot saved: $shot"|ForEach-Object {$_.Line})
        $evidence=@(Select-String -LiteralPath $resultLog -SimpleMatch -Pattern '[christmasnative]'|ForEach-Object {$_.Line})
        if(!$saved.Count -or @($evidence|Where-Object {$_ -match '\bFAIL\b'}).Count -or !($evidence -match 'PASS final mode=')){throw "Christmas/$name native fixture failed: $($evidence -join ' | ')"}
        $current=Get-Item -LiteralPath $engine
        if($current.Length -ne $binaryStamp.Length -or $current.LastWriteTimeUtc -ne $binaryStamp.LastWriteTimeUtc){throw 'Engine changed during capture batch.'}
        $results=@($results|Where-Object {$_.Name -ne $name})+@{
            Name=$name;ExitCode=$exitCode;Screenshot=$shotPath;Log=$resultLog;Arguments=$arguments;Settings=$settings;
            EngineSHA256=$binaryHash;Assets=$assetHashes;Evidence=$evidence;Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2)
        }
        $results|ConvertTo-Json -Depth 6|Set-Content -LiteralPath $manifest -Encoding UTF8
        Write-Output "Christmas/$name captured: $shotPath"
    }
    if((Get-ChristmasHash $engine) -ne $binaryHash){throw 'Engine changed during native capture batch.'}
} finally {[BreachGraphicsCapture]::Close($desktop);$lock.Dispose()}

# A difference measure proves the two recorded frames differ, not that the
# distortion is legible or attractive. Both actual screenshots must be viewed.
if('blur-clear' -in $requested -and 'blur-hit' -in $requested){
    Add-Type -AssemblyName System.Drawing
    $clear=@($results|Where-Object {$_.Name -eq 'blur-clear'})[0]
    $hit=@($results|Where-Object {$_.Name -eq 'blur-hit'})[0]
    $a=[Drawing.Bitmap]::FromFile($clear.Screenshot);$b=[Drawing.Bitmap]::FromFile($hit.Screenshot)
    try {
        if($a.Width -ne $b.Width -or $a.Height -ne $b.Height){throw 'Blur fixture dimensions differ.'}
        $sum=0.0;$count=0
        for($y=[int]($a.Height*.25);$y -lt [int]($a.Height*.75);$y+=4){
            for($x=[int]($a.Width*.20);$x -lt [int]($a.Width*.80);$x+=4){
                $p=$a.GetPixel($x,$y);$q=$b.GetPixel($x,$y)
                $sum+=[math]::Abs($p.R-$q.R)+[math]::Abs($p.G-$q.G)+[math]::Abs($p.B-$q.B);$count+=3
            }
        }
        @{EngineSHA256=$binaryHash;MeanAbsoluteChannelDifference=[math]::Round($sum/([math]::Max(1,$count)*255),6);
          Note='Identical fixed camera with and without a real snowball hit. Pixel difference is diagnostic; inspect images for actual blur quality.'}|
            ConvertTo-Json|Set-Content -LiteralPath (Join-Path $buildRoot "$prefix-blur-comparison$suffix.json") -Encoding UTF8
    } finally {$a.Dispose();$b.Dispose()}
}
