param([Parameter(Mandatory=$true)][string]$Model)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$installer=Join-Path $root 'install-cs16-ak.ps1'
$scratch=Join-Path $root ('.tools/classic-ak-setup/'+[guid]::NewGuid().ToString('N'))
$output=Join-Path $scratch 'import with spaces'
$build=Join-Path $scratch 'review build'
New-Item -ItemType Directory -Force -Path $build | Out-Null
$passed=0;$failed=0
function Check([string]$Name,[bool]$Result){
    if($Result){$script:passed++;Write-Output "[classicaksetup] PASS $Name"}
    else{$script:failed++;Write-Output "[classicaksetup] FAIL $Name"}
}
function Rejected([hashtable]$Parameters){
    try{& $installer @Parameters | Out-Null;return $false}catch{return $true}
}
& $installer -Model $Model -Output $output -BuildDir $build | Out-Host
$copied=Join-Path $build 'assets/weapons/cs16_ak47'
$same=$true
foreach($file in @('pack.bin','atlas.png','provenance.json')){
    $same=$same -and (Test-Path -LiteralPath (Join-Path $copied $file))
    if($same){$same=(Get-FileHash -LiteralPath (Join-Path $output $file)).Hash -eq (Get-FileHash -LiteralPath (Join-Path $copied $file)).Hash}
}
Check 'explicit local import and build sync preserve all runtime files through spaces in paths' $same
& $installer -Output $output -CheckOnly | Out-Host
Check 'installed pack passes checksum and header validation' $true
$before=(Get-FileHash -LiteralPath (Join-Path $output 'pack.bin')).Hash
& $installer -Output $output -Optional -NoSync | Out-Host
Check 'valid cache is reused without altering imported geometry' ((Get-FileHash -LiteralPath (Join-Path $output 'pack.bin')).Hash -eq $before)
$broken=Join-Path $copied 'pack.bin'
$bytes=[IO.File]::ReadAllBytes($broken);$bytes[0]=0;[IO.File]::WriteAllBytes($broken,$bytes)
Check 'modified model pack is rejected by check-only' (Rejected @{Output=$copied;CheckOnly=$true})
& $installer -Output $output -BuildDir $build | Out-Host
Check 'repair restores a damaged build copy from the validated local cache' ((Get-FileHash -LiteralPath $broken).Hash -eq $before)
$badSource=Join-Path $scratch 'invalid.mdl';[IO.File]::WriteAllBytes($badSource,[byte[]](0,1,2,3))
Check 'invalid source model is rejected' (Rejected @{Model=$badSource;Output=$output;NoSync=$true})
Check 'failed conversion leaves the previous valid import intact' ((Get-FileHash -LiteralPath (Join-Path $output 'pack.bin')).Hash -eq $before)
$missing=Join-Path $scratch 'not-installed'
Check 'explicit missing source is not silently replaced by another installation' (Rejected @{Model=(Join-Path $scratch 'missing.mdl');Output=$missing;NoSync=$true;Optional=$true})
$old=[Environment]::GetEnvironmentVariable('BREACH_CS16_AK_MODEL','Process')
try {
    [Environment]::SetEnvironmentVariable('BREACH_CS16_AK_MODEL',(Join-Path $scratch 'absent-local-game.mdl'),'Process')
    & $installer -Output $missing -Optional -NoSync | Out-Host
    Check 'fresh checkout without optional source remains buildable and does not invent assets' (!(Test-Path -LiteralPath (Join-Path $missing 'pack.bin')))
    [Environment]::SetEnvironmentVariable('BREACH_CS16_AK_MODEL',$badSource,'Process')
    $automatic=Join-Path $scratch 'incompatible automatic source'
    & $installer -Output $automatic -Optional -NoSync | Out-Host
    Check 'fresh optional auto-import tolerates an incompatible local model without producing assets' (!(Test-Path -LiteralPath $automatic))
    Check 'explicit incompatible source remains an error with Optional enabled' (Rejected @{Model=$badSource;Output=$automatic;NoSync=$true;Optional=$true})
    Check 'forced optional auto-import remains an error for an incompatible local model' (Rejected @{Output=$automatic;NoSync=$true;Optional=$true;Force=$true})
    $damaged=Join-Path $scratch 'damaged existing import'
    New-Item -ItemType Directory -Path $damaged -Force | Out-Null
    [IO.File]::WriteAllBytes((Join-Path $damaged 'pack.bin'),[byte[]](0,1,2,3))
    Check 'existing corrupt pack is not silently accepted after an optional conversion failure' (Rejected @{Output=$damaged;NoSync=$true;Optional=$true})
    [Environment]::SetEnvironmentVariable('BREACH_CS16_AK_MODEL',(Join-Path $scratch 'absent-local-game.mdl'),'Process')
    Check 'existing corrupt pack remains an error when its source is unavailable' (Rejected @{Output=$damaged;NoSync=$true;Optional=$true})
} finally {[Environment]::SetEnvironmentVariable('BREACH_CS16_AK_MODEL',$old,'Process')}
Check 'check-only correctly rejects a missing asset pack' (Rejected @{Output=$missing;CheckOnly=$true})
Write-Output "[classicaksetup] $passed passed, $failed failed; evidence: $scratch"
if($failed){exit 1}
exit 0
