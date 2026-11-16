param(
    [Parameter(Mandatory=$true)][string]$Build,
    [string]$OutDir='docs/images/graphics/materials',
    [int[]]$Materials=@(7..28),
    [ValidateSet('Medium','Ultra')][string[]]$Tiers=@('Medium'),
    [ValidatePattern('^\d+x\d+$')][string]$Resolution='1920x1080',
    [ValidateSet('close','mid','far')][string[]]$OnlyPose=@('close','mid','far'),
    [string]$ExtraEnvironment='',
    [switch]$Fallback
)
# Isolated one-metre cube/sphere/plane, reviewed from close, mid and far poses.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'graphics-common.ps1')
Add-Type -AssemblyName System.Drawing
$buildRoot=(Resolve-Path -LiteralPath $Build).Path
$executable=Join-Path $buildRoot 'Breach.exe'
$engine=Join-Path $buildRoot 'mw4_engine.dll'
$hash=(Get-FileHash -LiteralPath $engine -Algorithm SHA256).Hash
$null=New-Item -ItemType Directory -Path $OutDir -Force
$manifest=Join-Path $OutDir 'captures.json'
$records=@()
if(Test-Path -LiteralPath $manifest){$records=Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json}
$desktopName='BreachMaterials_'+[guid]::NewGuid().ToString('N')
$desktop=[BreachGraphicsCapture]::Open($desktopName)
$poses=@(
    @{Name='close';Eye=@(2.8,1.0,1.2);Focus=@(2.0,0.5,0)},
    @{Name='mid';Eye=@(6.5,3.2,7.2);Focus=@(0,0.65,0)},
    @{Name='far';Eye=@(-32,10,48);Focus=@(0,0.65,0)}
)
try {
    foreach($material in $Materials) {
        if($material -lt 0 -or $material -gt 28){throw "Invalid material id $material"}
        foreach($tier in $Tiers) {
            $quality=if($tier -eq 'Ultra'){3}else{1}
            $scale=if($tier -eq 'Ultra'){'1.0'}else{'0.85'}
            foreach($pose in $poses) {
                if($pose.Name -notin $OnlyPose){continue}
                $aim=Get-GraphicsAim $pose.Eye $pose.Focus
                $camera=[string]::Format([Globalization.CultureInfo]::InvariantCulture,'{0},{1},{2},{3}',$pose.Eye[0],$pose.Eye[1],$pose.Eye[2],$aim)
                $stem='material-{0:d2}-{1}-{2}{3}' -f $material,$pose.Name,$tier.ToLowerInvariant(),$(if($Fallback){'-fallback'}else{''})
                $arguments="--demo --static --noai --map 2 --quality $quality --scale $scale --frames 30 --freecam $camera --shot $stem.bmp --mute"
                $environment="MW4_RES=$Resolution;MW4_MATERIALCHECK=$material;MW4_DBG=112;MW4_WEATHER=0"
                if($Fallback){$environment+=';MW4_NODDS=1'}
                if($ExtraEnvironment){$environment+=';'+$ExtraEnvironment}
                $log=Join-Path $buildRoot 'mw4.log'
                if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
                $started=[datetime]::UtcNow
                $exitCode=[BreachGraphicsCapture]::Run($desktopName,$executable,$arguments,$buildRoot,$environment)
                if(Test-Path -LiteralPath $log){Copy-Item -LiteralPath $log -Destination (Join-Path $OutDir "$stem.log") -Force}
                if($exitCode -ne 0){throw "Material $material failed: exit $exitCode"}
                $bitmapPath=Join-Path $buildRoot "$stem.bmp"
                if(!(Test-Path -LiteralPath $bitmapPath) -or (Get-Item -LiteralPath $bitmapPath).LastWriteTimeUtc -lt $started){throw "No fresh material capture $stem"}
                $bitmap=[Drawing.Image]::FromFile($bitmapPath)
                try{$bitmap.Save((Join-Path $OutDir "$stem.png"),[Drawing.Imaging.ImageFormat]::Png)}finally{$bitmap.Dispose()}
                Remove-Item -LiteralPath $bitmapPath -Force
                $records=@($records | Where-Object {$_.Name -ne $stem})
                $records+=[pscustomobject][ordered]@{Name=$stem;Material=$material;Tier=$tier;Pose=$pose.Name;Fallback=[bool]$Fallback;Arguments=$arguments;Environment=$environment;EngineSHA256=$hash;Assets=(Get-GraphicsAssetHashes $buildRoot);StartedUtc=$started.ToString('o');Screenshot="$stem.png"}
                $records | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifest -Encoding UTF8
                Write-Output "Captured $stem"
            }
        }
    }
} finally {[BreachGraphicsCapture]::Close($desktop)}
