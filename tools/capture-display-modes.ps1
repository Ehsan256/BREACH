param(
    [Parameter(Mandatory=$true)][string]$Build,
    [Parameter(Mandatory=$true)][string]$OutDir
)
# Review saved startup modes without a resolution override or user input.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'graphics-common.ps1')
Add-Type -AssemblyName System.Drawing
$workspace=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd([char]92)
$runtime=(Resolve-Path -LiteralPath $Build).Path
if(!$runtime.StartsWith($workspace+'\',[StringComparison]::OrdinalIgnoreCase) -or $runtime -eq (Join-Path $workspace 'build')){throw 'Choose an isolated runtime inside this workspace.'}
$out=[IO.Path]::GetFullPath($OutDir)
if(!$out.StartsWith($workspace+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Review output must remain inside this workspace.'}
New-Item -ItemType Directory -Path $out -Force | Out-Null
$sourceBitmaps=Join-Path $out 'source-bitmaps';New-Item -ItemType Directory -Path $sourceBitmaps -Force | Out-Null
$engine=Join-Path $runtime 'mw4_engine.dll';$exe=Join-Path $runtime 'Breach.exe';$config=Join-Path $runtime 'breach.cfg'
$original=if(Test-Path -LiteralPath $config){[IO.File]::ReadAllBytes($config)}else{$null}
$before=if($null -ne $original){(Get-FileHash -LiteralPath $config).Hash}else{'absent'}
$text=if($null -ne $original){[Text.Encoding]::UTF8.GetString($original)}else{"quality=0`r`nvery_low=1`r`nrender_scale=0.65`r`nauto_scale=0`r`n"}
function ConfigKey([string]$inputText,[string]$key,[string]$value) {
    $pattern='(?m)^'+[regex]::Escape($key)+'=[^\r\n]*'
    if([regex]::IsMatch($inputText,$pattern)){return [regex]::Replace($inputText,$pattern,$key+'='+$value)}
    return $inputText.TrimEnd()+"`r`n$key=$value`r`n"
}
$desktopName='BreachDisplay_'+[guid]::NewGuid().ToString('N')
$lock=[IO.File]::Open((Join-Path $runtime '.qa.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$desktop=[IntPtr]::Zero;$records=@()
try {
    $desktop=[BreachGraphicsCapture]::Open($desktopName)
    foreach($mode in @('windowed','fullscreen')) {
        $prepared=ConfigKey $text 'fullscreen' $(if($mode -eq 'fullscreen'){'1'}else{'0'})
        foreach($pair in @(@('very_low','1'),@('quality','0'),@('render_scale','0.65'),@('auto_scale','0'))){$prepared=ConfigKey $prepared $pair[0] $pair[1]}
        [IO.File]::WriteAllText($config,$prepared,[Text.UTF8Encoding]::new($false))
        $sourceConfig=Join-Path $out ('saved-'+$mode+'.cfg');Copy-Item -LiteralPath $config -Destination $sourceConfig -Force
        $token=[guid]::NewGuid().ToString('N');$bmpName="display-$mode-$token.bmp";$bmp=Join-Path $runtime $bmpName
        $arguments="--demo --static --noai --map 2 --weapon 0 --frames 90 --shot $bmpName --mute"
        $environment='MW4_RES=;MW4_VERYLOW=0;MW4_PAUSE=2;MW4_MENUPAGE=3,2,0'
        $log=Join-Path $runtime 'mw4.log';if(Test-Path -LiteralPath $log){Clear-Content -LiteralPath $log}
        $code=[BreachGraphicsCapture]::Run($desktopName,$exe,$arguments,$runtime,$environment)
        $savedLog=Join-Path $out ('saved-'+$mode+'.log');Copy-Item -LiteralPath $log -Destination $savedLog -Force
        if($code -ne 0 -or !(Test-Path -LiteralPath $bmp)){throw "Saved $mode startup failed: $code"}
        if($mode -eq 'fullscreen' -and !(Select-String -LiteralPath $savedLog -SimpleMatch '[display] mode=fullscreen')){throw 'Saved fullscreen preference was not applied'}
        $png=Join-Path $out ('saved-'+$mode+'.png');$bitmap=[Drawing.Image]::FromFile($bmp)
        try{$resolution="$($bitmap.Width)x$($bitmap.Height)";$bitmap.Save($png,[Drawing.Imaging.ImageFormat]::Png)}finally{$bitmap.Dispose()}
        Move-Item -LiteralPath $bmp -Destination (Join-Path $sourceBitmaps $bmpName)
        $records+=[ordered]@{Pose='saved-'+$mode;Tier='VeryLow';Map=2;Quality=0;Scale='0.65';Screenshot=(Split-Path -Leaf $png);Log=(Split-Path -Leaf $savedLog);Resolution=$resolution;Arguments=$arguments;Environment=$environment;EngineSHA256=(Get-FileHash -LiteralPath $engine).Hash;ConfigSHA256=(Get-FileHash -LiteralPath $sourceConfig).Hash;Assets=(Get-GraphicsAssetHashes $runtime)}
        $records|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $out 'captures.json') -Encoding UTF8
        Write-Output "Saved $mode preference: $resolution on an inactive private desktop"
    }
} finally {
    if($null -ne $original){[IO.File]::WriteAllBytes($config,$original)}
    elseif(Test-Path -LiteralPath $config){Move-Item -LiteralPath $config -Destination (Join-Path $out ('generated-test-config-'+[guid]::NewGuid().ToString('N')+'.cfg'))}
    if($desktop -ne [IntPtr]::Zero){[BreachGraphicsCapture]::Close($desktop)}
    $lock.Dispose()
}
$after=if(Test-Path -LiteralPath $config){(Get-FileHash -LiteralPath $config).Hash}else{'absent'}
if($before -ne $after){throw 'Private runtime configuration was not restored exactly'}
[ordered]@{ConfigBefore=$before;ConfigAfter=$after;Records=$records.Count;ResolutionOverride=$false;Policy='Only the private runtime configuration was changed temporarily; every source bitmap preserved'}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $out 'config-restoration.json') -Encoding UTF8
