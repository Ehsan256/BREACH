[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Source,
    [Parameter(Mandatory=$true)][string]$Destination,
    [Parameter(Mandatory=$true)][string]$Receipt,
    [switch]$StripDebug
)
# Copy an isolated review runtime or promote one without touching player config.
# Explicit file targets avoid Copy-Item's surprising existing-directory nesting.
$ErrorActionPreference='Stop'
$workspace=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd([char]92)
function WorkspacePath([string]$value) {
    $full=[IO.Path]::GetFullPath($(if([IO.Path]::IsPathRooted($value)){$value}else{Join-Path $workspace $value})).TrimEnd([char]92)
    if(!$full.StartsWith($workspace+'\',[StringComparison]::OrdinalIgnoreCase)){throw "Runtime operation must remain inside this workspace: $full"}
    return $full
}
function EnsureDirectory([string]$path) {
    if(Test-Path -LiteralPath $path){if(!(Test-Path -LiteralPath $path -PathType Container)){throw "Expected a directory; preserve or rename the existing file first: $path"}}
    else{New-Item -ItemType Directory -Path $path -Force | Out-Null}
}
$from=WorkspacePath $Source;$to=WorkspacePath $Destination;$receiptPath=WorkspacePath $Receipt
if($from -eq $to){throw 'Source and destination must be different runtime folders.'}
if($to.StartsWith($from+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Destination cannot be nested inside the source runtime.'}
foreach($name in @('Breach.exe','mw4_engine.dll')){if(!(Test-Path -LiteralPath (Join-Path $from $name) -PathType Leaf)){throw "Missing source runtime: $name"}}
foreach($process in @(Get-Process Breach -ErrorAction SilentlyContinue)) {
    if($process.Path -eq (Join-Path $to 'Breach.exe')){throw 'Destination runtime is running; leave it untouched.'}
}
$assets=Join-Path $from 'assets'
if(!(Test-Path -LiteralPath $assets)){$assets=Join-Path $workspace 'assets'}
if(!(Test-Path -LiteralPath $assets -PathType Container)){throw 'Source assets must be a directory.'}
if($to.StartsWith($assets+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Destination cannot be nested inside source assets.'}
EnsureDirectory $to;EnsureDirectory (Join-Path $to 'assets');EnsureDirectory (Split-Path -Parent $receiptPath)
$config=Join-Path $to 'breach.cfg'
$before=if(Test-Path -LiteralPath $config){(Get-FileHash -LiteralPath $config -Algorithm SHA256).Hash}else{'absent'}
Copy-Item -LiteralPath (Join-Path $from 'Breach.exe') -Destination (Join-Path $to 'Breach.exe') -Force
# Strip before copying large asset trees, so debug sections do not consume the
# scratch space needed for those assets. The original builder DLL stays intact.
if($StripDebug) {
    $strip=Join-Path $env:USERPROFILE 'tools/w64devkit/bin/strip.exe'
    if(!(Test-Path -LiteralPath $strip)){throw 'Debug stripper unavailable; copied DLL remains unstripped.'}
    & $strip --strip-debug --preserve-dates -o (Join-Path $to 'mw4_engine.dll') (Join-Path $from 'mw4_engine.dll')
    if($LASTEXITCODE -ne 0){throw 'Debug stripping failed.'}
}
else {Copy-Item -LiteralPath (Join-Path $from 'mw4_engine.dll') -Destination (Join-Path $to 'mw4_engine.dll') -Force}
$files=@(Get-ChildItem -LiteralPath $assets -Recurse -File | Sort-Object FullName)
$set=[Text.StringBuilder]::new()
foreach($file in $files) {
    $relative=$file.FullName.Substring($assets.Length+1);$target=Join-Path (Join-Path $to 'assets') $relative
    EnsureDirectory (Split-Path -Parent $target);Copy-Item -LiteralPath $file.FullName -Destination $target -Force
    $expected=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
    if((Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash -ne $expected){throw "Copied asset differs: $relative"}
    $null=$set.Append($relative.Replace('\','/')).Append(':').Append($expected).Append("`n")
}
$peReceipt=[IO.Path]::ChangeExtension($receiptPath,'.pe.json')
& python (Join-Path $PSScriptRoot 'verify-pe-runtime.py') (Join-Path $from 'mw4_engine.dll') (Join-Path $to 'mw4_engine.dll') --out $peReceipt
if($LASTEXITCODE -ne 0){throw 'Copied runtime PE comparison failed.'}
$peMetadata=[IO.File]::ReadAllText($peReceipt) | ConvertFrom-Json
if((Get-FileHash (Join-Path $from 'Breach.exe')).Hash -ne (Get-FileHash (Join-Path $to 'Breach.exe')).Hash){throw 'Copied launcher differs.'}
$after=if(Test-Path -LiteralPath $config){(Get-FileHash -LiteralPath $config -Algorithm SHA256).Hash}else{'absent'}
if($before -ne $after){throw 'Destination player configuration changed.'}
$sha=[Security.Cryptography.SHA256]::Create()
try{$setHash=([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($set.ToString())))).Replace('-','')}finally{$sha.Dispose()}
[ordered]@{Source=$from;Destination=$to;EngineSHA256=(Get-FileHash (Join-Path $to 'mw4_engine.dll')).Hash;
    ConfigBefore=$before;ConfigAfter=$after;VerifiedLocalAssetFiles=$files.Count;AssetSetSHA256=$setHash;
    RuntimePEReceipt=(Split-Path -Leaf $peReceipt);DebugStripped=[bool]$peMetadata.copy.debug_stripped;DebugStripRequested=[bool]$StripDebug;
    AssetPolicy='Every source asset copied and hashed at its exact destination; no parent-folder fallback required'} |
    ConvertTo-Json -Depth 3 | Set-Content -LiteralPath $receiptPath -Encoding UTF8
Write-Output "Copied and verified $($files.Count) local assets; player configuration preserved: $before"
