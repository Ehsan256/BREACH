param([string]$MapPath = '', [string]$Python = '')
# Tests the real Windows installer entry point in disposable private folders.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$MapPath) { $MapPath = Join-Path $root 'assets/maps/pool_day' }
$MapPath = (Resolve-Path -LiteralPath $MapPath).Path
$testRoot = Join-Path $root ('build_pool_setup_validation/setup-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $testRoot | Out-Null
$map = Join-Path $testRoot 'map with spaces'
$build = Join-Path $testRoot 'friend build'
New-Item -ItemType Directory -Force -Path $map,$build | Out-Null
$names = @('world.bin','surfaces.bin','atlas0.png','atlas1.png','sky.png','provenance.json')
foreach ($name in $names) { Copy-Item -LiteralPath (Join-Path $MapPath $name) -Destination $map }
$installer = Join-Path $root 'install-pool-map.ps1'
$pass = 0
function Check([string]$Name, [bool]$Ok) {
    if (!$Ok) { throw "FAIL: $Name (logs: $testRoot)" }
    $script:pass++
    Write-Host "PASS: $Name"
}
function Run-Installer([string]$Name, [string[]]$Options) {
    $args = @('-NoProfile','-ExecutionPolicy','Bypass','-File',('"'+$installer+'"')) + $Options
    $p = Start-Process -FilePath powershell.exe -ArgumentList $args -WindowStyle Hidden -PassThru -Wait -RedirectStandardOutput (Join-Path $testRoot ($Name+'.out')) -RedirectStandardError (Join-Path $testRoot ($Name+'.err'))
    return $p.ExitCode
}
$quoted = '"'+$map+'"'
$before = (Get-FileHash -LiteralPath (Join-Path $map 'world.bin')).Hash
Check 'existing complete map validates without Python or a download' ((Run-Installer 'valid' @('-Output',$quoted,'-CheckOnly','-NoSync','-Python','missing-python.exe')) -eq 0)
Check 'existing install copies successfully to a build with spaces' ((Run-Installer 'copy' @('-Output',$quoted,'-BuildDir',('"'+$build+'"'),'-Python','missing-python.exe')) -eq 0)
Check 'all five copied runtime files match' (@($names | Where-Object {
    !(Test-Path -LiteralPath (Join-Path $build ('assets/maps/pool_day/'+$_))) -or
    (Get-FileHash -LiteralPath (Join-Path $map $_)).Hash -ne (Get-FileHash -LiteralPath (Join-Path $build ('assets/maps/pool_day/'+$_))).Hash
}).Count -eq 0)
$empty = Join-Path $testRoot 'absent'
Check 'missing map is an explicit nonzero result' ((Run-Installer 'missing' @('-Output',('"'+$empty+'"'),'-CheckOnly','-NoSync')) -ne 0)
[IO.File]::WriteAllText((Join-Path $map 'world.bin'),'truncated')
Check 'corrupt world data is rejected' ((Run-Installer 'corrupt' @('-Output',$quoted,'-CheckOnly','-NoSync')) -ne 0)
Copy-Item -LiteralPath (Join-Path $MapPath 'world.bin') -Destination $map -Force
Check 'restored map validates' ((Run-Installer 'restored' @('-Output',$quoted,'-CheckOnly','-NoSync')) -eq 0)
if ($Python) {
    $archive = Join-Path $testRoot 'bad.rar'
    [IO.File]::WriteAllText($archive,'not the pinned archive')
    Check 'invalid source fails without replacing the working map' ((Run-Installer 'bad-source' @('-Output',$quoted,'-NoSync','-Force','-Archive',('"'+$archive+'"'),'-Python',('"'+$Python+'"'))) -ne 0 -and (Get-FileHash -LiteralPath (Join-Path $map 'world.bin')).Hash -eq $before)
}
Write-Host "$pass setup checks passed. Evidence: $testRoot"
