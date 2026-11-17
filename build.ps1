param([string]$Out = "build", [ValidateRange(1,32)][int]$MaxJobs = 3, [switch]$SkipOptionalMaps)
# Incremental build: only recompiles .cpp files newer than their .o (or when any header changed). Use -Out <dir> for a private output dir.
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
if ($SkipOptionalMaps) {
    Write-Warning 'Optional map setup skipped. Pool Day multiplayer requires its files on every PC.'
} else {
    & (Join-Path $root 'install-pool-map.ps1') -NoSync
}
# Import an installed CS1.6 AK locally when available; keep fresh checkouts
# playable without a third-party game installation.
& (Join-Path $root 'install-cs16-ak.ps1') -Optional -NoSync
$gpp = Join-Path $env:USERPROFILE "tools\w64devkit\bin\g++.exe"
if (!(Test-Path $gpp)) { $gpp = "g++" }

$src = Join-Path $root "src"
$out = if ([IO.Path]::IsPathRooted($Out)) { [IO.Path]::GetFullPath($Out) } else { [IO.Path]::GetFullPath((Join-Path $root $Out)) }
New-Item -ItemType Directory -Force -Path $out | Out-Null

$common = @(
    "-std=c++17", "-O2", "-g", "-w",
    "-Wno-unused-parameter", "-Wno-missing-field-initializers",
    "-static", "-static-libgcc", "-static-libstdc++"
)

# every engine .cpp except the exe host
$sources = Get-ChildItem $src -Filter *.cpp | Where-Object { $_.Name -ne "host.cpp" } | Sort-Object Name
$newestHeader = (Get-ChildItem $src -Filter *.h | Measure-Object LastWriteTime -Maximum).Maximum
$handFallback = Join-Path $src 'tactical_hand_fallback.inl'
$objDir = Join-Path $out "obj"
New-Item -ItemType Directory -Force -Path $objDir | Out-Null

$jobs = @(); $objects = @()
foreach ($s in $sources) {
    $obj = Join-Path $objDir ($s.BaseName + ".o")
    $objects += $obj
    $stale = !(Test-Path $obj) -or ((Get-Item $obj).LastWriteTime -lt $s.LastWriteTime) -or ((Get-Item $obj).LastWriteTime -lt $newestHeader)
    if (!$stale -and $s.BaseName -eq 'tactical_hands' -and (Test-Path -LiteralPath $handFallback)) {
        $stale = (Get-Item -LiteralPath $obj).LastWriteTime -lt (Get-Item -LiteralPath $handFallback).LastWriteTime
    }
    if ($stale) {
        Write-Host "CC $($s.Name)"
        while (@($jobs | Where-Object { !$_.Process.HasExited }).Count -ge $MaxJobs) { Start-Sleep -Milliseconds 100 }
        $compileLog = Join-Path $objDir ($s.BaseName + '.compile.log')
        $compileArgs = $common + @('-c', ('"' + $s.FullName + '"'), '-o', ('"' + $obj + '"'))
        $compileProcess = Start-Process -FilePath $gpp -ArgumentList $compileArgs -WindowStyle Hidden -PassThru -RedirectStandardError $compileLog
        # Cache the process handle before fast compiles exit so ExitCode remains
        # available when the completed processes are collected below.
        $null = $compileProcess.Handle
        $jobs += [pscustomobject]@{ Process = $compileProcess; File = $s.FullName; Log = $compileLog }
    }
}
$failed = $false
foreach ($j in $jobs) {
    $j.Process.WaitForExit()
    if ((Get-Item -LiteralPath $j.Log).Length) { Get-Content -LiteralPath $j.Log | Write-Host }
    if ($j.Process.ExitCode -ne 0) { $failed = $true; Write-Host "COMPILE FAILED: $($j.File)" }
}
if ($failed) { throw "compile failed" }

Write-Host "Linking mw4_engine.dll..."
& $gpp @common "-shared" "-o" (Join-Path $out "mw4_engine.dll") $objects `
    "-lopengl32" "-lgdi32" "-lwinmm" "-luser32" "-lole32" "-lgdiplus" "-lws2_32" "-liphlpapi" `
    "-Wl,--out-implib,$(Join-Path $out 'libmw4_engine.a')"
if ($LASTEXITCODE -ne 0) { throw "dll link failed" }

$exe = Join-Path $out "Breach.exe"
$rc = Join-Path $src "breach.rc"
$res = Join-Path $objDir "breach_res.o"
$windres = Join-Path $env:USERPROFILE "tools\w64devkit\bin\windres.exe"
if (!(Test-Path -LiteralPath $windres)) { $windres = 'windres' }
$ico = Join-Path $root "assets\brand\breach.ico"
$exeTime = if (Test-Path $exe) { (Get-Item $exe).LastWriteTime } else { [datetime]::MinValue }
$hostStale = ($exeTime -lt (Get-Item (Join-Path $src "host.cpp")).LastWriteTime) -or ($exeTime -lt (Get-Item $rc).LastWriteTime) -or ((Test-Path $ico) -and ($exeTime -lt (Get-Item $ico).LastWriteTime))
if ($hostStale) {
    Write-Host "Building Breach.exe..."
    Push-Location $src
    try {
        & $windres "breach.rc" -O coff -o $res
        $rcCode = $LASTEXITCODE
    } finally { Pop-Location }
    if ($rcCode -ne 0) { throw "resource compile failed" }
    & $gpp @common "-mwindows" "-o" $exe (Join-Path $src "host.cpp") $res
    if ($LASTEXITCODE -ne 0) { throw "host link failed" }
}
# rendezvous server (tools/rendezvous.cpp): small console program for internet play, built next to the game
$rdvExe = Join-Path $out "rendezvous.exe"
$rdvSrc = Join-Path $root "tools/rendezvous.cpp"
if ((Test-Path $rdvSrc) -and (!(Test-Path $rdvExe) -or ((Get-Item $rdvExe).LastWriteTime -lt (Get-Item $rdvSrc).LastWriteTime) -or ((Get-Item $rdvExe).LastWriteTime -lt (Get-Item (Join-Path $src "netx.cpp")).LastWriteTime) -or ((Get-Item $rdvExe).LastWriteTime -lt (Get-Item (Join-Path $src "rdv_proto.h")).LastWriteTime) -or ((Get-Item $rdvExe).LastWriteTime -lt (Get-Item (Join-Path $src "net.h")).LastWriteTime))) {
    Write-Host "Building rendezvous.exe..."
    & $gpp @common "-o" $rdvExe $rdvSrc (Join-Path $src "netx.cpp") "-lws2_32"
    if ($LASTEXITCODE -ne 0) { throw "rendezvous build failed" }
}
# legacy alias so older scripts that call MW4.exe keep working
Copy-Item $exe (Join-Path $out "MW4.exe") -Force

# Include the same runtime assets for direct PowerShell and double-click builds.
# Never mirror/delete here: user-installed optional content may be in the output.
$assetSource = [IO.Path]::GetFullPath((Join-Path $root 'assets'))
$assetTarget = [IO.Path]::GetFullPath((Join-Path $out 'assets'))
if (!(Test-Path -LiteralPath $assetSource -PathType Container)) { throw "Runtime assets are missing: $assetSource" }
if ($assetTarget -ne $assetSource) {
    if ($assetTarget.StartsWith($assetSource.TrimEnd([char]92) + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw 'The build output cannot be inside the source assets directory.'
    }
    Write-Host 'Copying runtime assets...'
    & robocopy $assetSource $assetTarget /E /XD (Join-Path $assetSource 'maps/pool_day/source') /R:2 /W:1 /NFL /NDL /NJH /NJS /NP
    if ($LASTEXITCODE -ge 8) { throw "Runtime asset copy failed (robocopy exit $LASTEXITCODE)." }
}
if (!$SkipOptionalMaps) {
    & (Join-Path $root 'install-pool-map.ps1') -Output (Join-Path $assetTarget 'maps/pool_day') -CheckOnly -NoSync
}
if ($out -ne $root) {
    foreach ($file in @('install-pool-map.ps1', 'install-pool-map.bat')) {
        Copy-Item -LiteralPath (Join-Path $root $file) -Destination $out -Force
    }
    foreach ($file in @('install-cs16-ak.ps1', 'install-cs16-ak.bat')) {
        Copy-Item -LiteralPath (Join-Path $root $file) -Destination $out -Force
    }
    $repairTools = Join-Path $out 'tools'
    New-Item -ItemType Directory -Force -Path $repairTools | Out-Null
    foreach ($file in @('import_pool.py', 'import_dust2.py')) {
        Copy-Item -LiteralPath (Join-Path $root ('tools/' + $file)) -Destination $repairTools -Force
    }
    Copy-Item -LiteralPath (Join-Path $root 'tools/import_cs16_ak.py') -Destination $repairTools -Force
}
Write-Host "Build complete: $out"
