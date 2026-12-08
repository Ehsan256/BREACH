param([string]$Out = "build", [ValidateRange(0,64)][int]$MaxJobs = 0, [switch]$SkipOptionalMaps, [switch]$Release, [switch]$NoPch, [switch]$NoCcache, [switch]$UsePch, [switch]$StripDebug)
# Incremental build: content fingerprints + compiler-recorded transitive headers. Use -Out <dir> for a private output dir.
# Defaults are tuned for fast iteration:
#   -MaxJobs 0 (default) = CPU cores minus a reserve (1/4 of cores, at least 1 kept free) so weak machines stay responsive.
#   Dev profile (default) = -O1, no debug info. -Release = -O2 -g (what package.ps1 ships).
#   The game.h precompiled header is on by default (-NoPch to disable; -UsePch is kept as a no-op alias).
#   ccache (bundled with w64devkit) caches objects across branches/output dirs when found (-NoCcache to disable).
if ($MaxJobs -le 0) { $c = [Environment]::ProcessorCount; $MaxJobs = [Math]::Max(1, $c - [Math]::Max(1, [int][Math]::Floor($c / 4))) }
$UsePch = !$NoPch
$ErrorActionPreference = "Continue"

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
if ($SkipOptionalMaps) {
    Write-Warning 'Optional map setup skipped. Pool Day and SHIPMENT - SOURCE need their local files on every PC.'
} else {
    & (Join-Path $root 'install-pool-map.ps1') -NoSync
    # Converts the locally supplied mp_shipment source when present; a missing
    # archive only hides the map, so a fresh checkout still builds.
    try { & (Join-Path $root 'install-shipment-map.ps1') -NoSync } catch { Write-Warning $_ }
}
# Import an installed CS1.6 AK locally when available; keep fresh checkouts
# playable without a third-party game installation.
& (Join-Path $root 'install-cs16-ak.ps1') -Optional -NoSync
$gpp = Join-Path $env:USERPROFILE "tools\w64devkit\bin\g++.exe"
if (!(Test-Path $gpp)) { $gpp = (Get-Command g++ -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source }

$src = Join-Path $root "src"
$out = if ([IO.Path]::IsPathRooted($Out)) { [IO.Path]::GetFullPath($Out) } else { [IO.Path]::GetFullPath((Join-Path $root $Out)) }
New-Item -ItemType Directory -Force -Path $out | Out-Null
try {
    $buildLock = [System.IO.File]::Open((Join-Path $out '.build.lock'), [System.IO.FileMode]::OpenOrCreate, [System.IO.FileAccess]::ReadWrite, [System.IO.FileShare]::None)
} catch { throw "Build output is already locked or unavailable: $out. $($_.Exception.Message)" }
try {

$profileFlags = if ($Release) { @("-O2", "-g") } else { @("-O1") }
$common = @("-std=c++17") + $profileFlags + @(
    "-w",
    "-Wno-unused-parameter", "-Wno-missing-field-initializers",
    "-static", "-static-libgcc", "-static-libstdc++"
)
Write-Host "Profile: $(if($Release){'release (-O2 -g)'}else{'dev (-O1)'}), jobs: $MaxJobs, PCH: $UsePch"

# ccache: reuse identical compiles across branch switches and output folders.
$ccache = $null
if (!$NoCcache) {
    $bundled = Join-Path (Split-Path -Parent $gpp) 'ccache.exe'
    if (Test-Path -LiteralPath $bundled) { $ccache = $bundled }
    elseif ($found = Get-Command ccache -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1) { $ccache = $found.Source }
}
if ($ccache) {
    # Correctness first: no mtime/ctime sloppiness, so a header edited during a build is always re-read.
    # ccache keys on the full preprocessed content, so any change to a source or header is a cache miss.
    Remove-Item Env:CCACHE_SLOPPINESS -ErrorAction SilentlyContinue
    $env:CCACHE_BASEDIR = $root
    Write-Host "ccache: $ccache"
}

# every engine .cpp except the exe host
$sources = Get-ChildItem $src -Filter *.cpp | Where-Object { $_.Name -ne "host.cpp" } | Sort-Object Name
# Content fingerprints survive checkout timestamps and detect source edits during compilation.
# An object completed after a header changes can otherwise look fresh while using an old Game layout.
function Get-BuildInputs {
    $inputs = @{}
    Get-ChildItem $src -File -Recurse -ErrorAction Stop | Where-Object { $_.Extension -in '.h', '.cpp', '.inl' } | ForEach-Object {
        $inputs[$_.Name] = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256 -ErrorAction Stop).Hash
    }
    return $inputs
}
$inputPath = Join-Path $out '.build-inputs.json'
$previousInputs = @{}
if (Test-Path -LiteralPath $inputPath) {
    (Get-Content -LiteralPath $inputPath -Raw | ConvertFrom-Json).PSObject.Properties | ForEach-Object { $previousInputs[$_.Name] = $_.Value }
}
$buildInputs = Get-BuildInputs
$compilerPath = (Get-Command $gpp -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$compilerHash = (Get-FileHash -LiteralPath $compilerPath -Algorithm SHA256).Hash
$compilerOptions = $common -join ' '
$headersChanged = $previousInputs.Count -eq 0
foreach ($name in $buildInputs.Keys) {
    if (($name.EndsWith('.h') -or $name.EndsWith('.inl')) -and $buildInputs[$name] -ne $previousInputs[$name]) { $headersChanged = $true }
}
foreach ($name in $previousInputs.Keys) {
    if (($name.EndsWith('.h') -or $name.EndsWith('.inl')) -and !$buildInputs.ContainsKey($name)) { $headersChanged = $true }
}
function Read-BuildDependencies([string]$DependencyPath) {
    if (!(Test-Path -LiteralPath $DependencyPath)) { return @() }
    $content = [System.IO.File]::ReadAllText($DependencyPath) -replace '\\\r?\n', ' '
    $content = $content -replace '^object:\s*', ''
    $dependencies = @()
    foreach ($token in [regex]::Matches($content, '(?:\\.|[^\s])+')) {
        $path = $token.Value -replace '\\ ', ' ' -replace '\\#', '#' -replace '\\:', ':'
        $name = [System.IO.Path]::GetFileName($path)
        if ($buildInputs.ContainsKey($name) -or $previousInputs.ContainsKey($name)) { $dependencies += $name }
    }
    return $dependencies
}
$objDir = Join-Path $out "obj"
New-Item -ItemType Directory -Force -Path $objDir | Out-Null

# Optional output-local PCH, only where game.h is already the first include.
$pchHeader='';$pchDependencies=@()
if($UsePch) {
    $pchDirectory=Join-Path $objDir 'pch'
    New-Item -ItemType Directory -Force -Path $pchDirectory | Out-Null
    $pchHeader=Join-Path $pchDirectory 'game_pch.h'
    $pchBinary=$pchHeader+'.gch';$pchDependencyPath=$pchHeader+'.d';$pchReceiptPath=$pchHeader+'.inputs.json'
    $pchContent='#include "'+(Join-Path $src 'game.h').Replace('\','/')+'"'+"`n"
    if(!(Test-Path -LiteralPath $pchHeader) -or [IO.File]::ReadAllText($pchHeader) -ne $pchContent){[IO.File]::WriteAllText($pchHeader,$pchContent)}
    # Only headers actually included by game.h invalidate its PCH. Unrelated
    # headers must not trigger a new PCH on every small feature change.
    $pchInputs=@{}
    foreach($name in @(Read-BuildDependencies $pchDependencyPath)) {
        if($buildInputs.ContainsKey($name)){$pchInputs[$name]=$buildInputs[$name]}
    }
    $pchFresh=$false
    if((Test-Path -LiteralPath $pchBinary) -and (Test-Path -LiteralPath $pchReceiptPath)) {
        try {
            $savedPch=Get-Content -LiteralPath $pchReceiptPath -Raw | ConvertFrom-Json
            $pchFresh=$savedPch.Compiler -eq $compilerHash -and $savedPch.Options -eq $compilerOptions -and $savedPch.Header -eq $pchContent -and @($savedPch.Inputs.PSObject.Properties).Count -eq $pchInputs.Count
            foreach($pchInput in $savedPch.Inputs.PSObject.Properties){if($pchInputs[$pchInput.Name] -ne $pchInput.Value){$pchFresh=$false;break}}
            if($pchFresh){$pchFresh=(Get-FileHash -LiteralPath $pchBinary -Algorithm SHA256).Hash -eq $savedPch.BinarySHA256}
        }catch{$pchFresh=$false}
    }
    if(!$pchFresh) {
        Write-Host 'PCH game.h...'
        & $gpp @common '-x' 'c++-header' '-c' '-MMD' '-MF' $pchDependencyPath '-MT' 'object' $pchHeader '-o' $pchBinary
        if($LASTEXITCODE -ne 0){throw 'Precompiled game header failed; retry without -UsePch for the ordinary compiler path.'}
        $pchInputs=@{}
        foreach($name in @(Read-BuildDependencies $pchDependencyPath)) {
            if($buildInputs.ContainsKey($name)){$pchInputs[$name]=$buildInputs[$name]}
        }
        @{Compiler=$compilerHash;Options=$compilerOptions;Header=$pchContent;Inputs=$pchInputs;BinarySHA256=(Get-FileHash -LiteralPath $pchBinary -Algorithm SHA256).Hash} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $pchReceiptPath -Encoding UTF8
    }
    $pchDependencies=@(Read-BuildDependencies $pchDependencyPath)
    if(!($pchDependencies -contains 'game.h')){throw 'Precompiled header dependency receipt is incomplete.'}
}

$jobs = @(); $objects = @()
foreach ($s in $sources) {
    $pchEligible=$UsePch -and [IO.File]::ReadAllText($s.FullName).TrimStart([char]0xfeff) -match '^(?:\s|//[^\r\n]*\r?\n|/\*[\s\S]*?\*/)*#\s*include\s+"[Gg]ame\.h"'
    $objectOptions=$compilerOptions+$(if($pchEligible){' | PCH '+$pchHeader}else{''})
    $obj = Join-Path $objDir ($s.BaseName + ".o")
    $objects += $obj
    $dependencyPath = $obj + '.d'
    $objectInputPath = $obj + '.inputs.json'
    $dependencies = @(Read-BuildDependencies $dependencyPath)
    $stale = !(Test-Path $obj) -or !$dependencies.Count -or $buildInputs[$s.Name] -ne $previousInputs[$s.Name]
    if ($headersChanged) {
        foreach ($name in $dependencies) {
            if ($buildInputs[$name] -ne $previousInputs[$name]) { $stale = $true; break }
        }
    }
    # Receipts belong to individual successful compiles, even when another
    # source fails or DLL linking fails. This avoids repeating an entire header
    # rebuild after fixing one compiler error. Never infer freshness from time.
    if (Test-Path -LiteralPath $objectInputPath) {
        try {
            $receipt = Get-Content -LiteralPath $objectInputPath -Raw | ConvertFrom-Json
            $matches = $receipt.Compiler -eq $compilerHash -and $receipt.Options -eq $objectOptions -and (Test-Path -LiteralPath $obj)
            $saved = @($receipt.Inputs.PSObject.Properties)
            if (!$saved.Count -or !($saved.Name -contains $s.Name)) { $matches = $false }
            foreach ($savedInput in $saved) {
                if ($buildInputs[$savedInput.Name] -ne $savedInput.Value) { $matches = $false; break }
            }
            $stale = !$matches
        } catch { $stale = $true }
    }
    if ($stale) {
        Write-Host "CC $($s.Name)"
        while (@($jobs | Where-Object { !$_.Process.HasExited }).Count -ge $MaxJobs) { Start-Sleep -Milliseconds 100 }
        $compileLog = Join-Path $objDir ($s.BaseName + '.compile.log')
        $compileArgs = $common + $(if($pchEligible){@('-include',('"'+$pchHeader+'"'),'-fpch-deps')}else{@()}) + @('-MMD', '-MF', ('"' + $dependencyPath + '"'), '-MT', 'object', '-c', ('"' + $s.FullName + '"'), '-o', ('"' + $obj + '"'))
        # ccache cannot preprocess through the game.h PCH safely (GCC needs -fpch-preprocess, which crashes
        # GCC 16.2 here), so PCH sources always go straight to the compiler; the PCH is their speed-up.
        if ($ccache -and !$pchEligible) {
            $compileProcess = Start-Process -FilePath $ccache -ArgumentList (@('"' + $gpp + '"') + $compileArgs) -WindowStyle Hidden -PassThru -RedirectStandardError $compileLog; try { $compileProcess.PriorityClass = 'BelowNormal' } catch {}
        } else {
            $compileProcess = Start-Process -FilePath $gpp -ArgumentList $compileArgs -WindowStyle Hidden -PassThru -RedirectStandardError $compileLog; try { $compileProcess.PriorityClass = 'BelowNormal' } catch {}
        }
        # Cache the process handle before fast compiles exit so ExitCode remains
        # available when the completed processes are collected below.
        $null = $compileProcess.Handle
        $jobs += [pscustomobject]@{ Process = $compileProcess; File = $s.FullName; Log = $compileLog; Object = $obj; Dependencies = $dependencyPath; Receipt = $objectInputPath; Options=$objectOptions; Pch=$pchEligible }
    }
}
$failed = $false
foreach ($j in $jobs) {
    $j.Process.WaitForExit()
    if ((Get-Item -LiteralPath $j.Log).Length) { Get-Content -LiteralPath $j.Log | Write-Host }
    if ($j.Process.ExitCode -ne 0) { $failed = $true; Write-Host "COMPILE FAILED: $($j.File)" }
}
$finishedInputs = Get-BuildInputs
if ($finishedInputs.Count -ne $buildInputs.Count) { throw 'Sources changed during compilation. Run the build again before testing.' }
foreach ($name in $buildInputs.Keys) {
    if ($buildInputs[$name] -ne $finishedInputs[$name]) { throw "Source changed during compilation: $name. Run the build again before testing." }
}
foreach ($j in $jobs) {
    if ($j.Process.ExitCode -ne 0) {
        # An old object may survive an unsuccessful compiler invocation.
        @{ Compiler='FAILED'; Options=$j.Options; Inputs=@{} } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $j.Receipt -Encoding UTF8
        continue
    }
    $objectInputs = @{}
    $dependencies = @(Read-BuildDependencies $j.Dependencies)
    if($j.Pch){$dependencies+=@($pchDependencies)}
    if (!$dependencies.Count) { throw "Compiler dependencies unavailable: $($j.File)" }
    foreach ($name in $dependencies) { $objectInputs[$name] = $buildInputs[$name] }
    $objectInputs[[IO.Path]::GetFileName($j.File)] = $buildInputs[[IO.Path]::GetFileName($j.File)]
    @{ Compiler=$compilerHash; Options=$j.Options; Inputs=$objectInputs } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $j.Receipt -Encoding UTF8
}
if ($failed) { throw "compile failed" }

$cachedCount=@($sources).Count-@($jobs).Count
Write-Host "C++ files: $(@($jobs).Count) compiled, $cachedCount reused."
$enginePath=Join-Path $out 'mw4_engine.dll'
$importLibrary=Join-Path $out 'libmw4_engine.a'
$linkReceiptPath=Join-Path $out '.engine-link.json'
$linkLibraries=@('-lopengl32','-lgdi32','-lwinmm','-luser32','-lole32','-lgdiplus','-lws2_32','-liphlpapi')
# Optional distribution build: preserve exports and runtime code, omit bulky DWARF sections.
if($StripDebug){$linkLibraries+= '-Wl,--strip-debug'}
# Include the ordered object list: adding/removing a .cpp also changes the link.
# File metadata detects replaced objects without hashing gigabytes on each run.
function Link-FileStamp([string]$Path) {
    $file=Get-Item -LiteralPath $Path -ErrorAction Stop
    return "$($file.FullName)|$($file.Length)|$($file.LastWriteTimeUtc.Ticks)"
}
$objectStamps=@($objects | ForEach-Object {Link-FileStamp $_})
$linkInputs=(@($compilerHash,$compilerOptions,'-shared',($linkLibraries -join ' '),$enginePath,$importLibrary)+$objectStamps) -join "`n"
$linkFresh=$false
if(!$jobs.Count -and (Test-Path -LiteralPath $enginePath) -and (Test-Path -LiteralPath $importLibrary) -and (Test-Path -LiteralPath $linkReceiptPath)) {
    try {
        $savedLink=Get-Content -LiteralPath $linkReceiptPath -Raw | ConvertFrom-Json
        $linkFresh=$savedLink.Inputs -eq $linkInputs -and $savedLink.Engine -eq (Link-FileStamp $enginePath) -and $savedLink.ImportLibrary -eq (Link-FileStamp $importLibrary)
    } catch {$linkFresh=$false}
}
if(!$linkFresh) {
    Write-Host 'Linking mw4_engine.dll...'
    # Hundreds of absolute object paths exceed Windows' command-line limit
    # in longer review/worktree paths. GCC reads the same list from a response file.
    $linkObjectList=Join-Path $objDir 'link-objects.rsp'
    [IO.File]::WriteAllLines($linkObjectList,@($objects | ForEach-Object {'"'+$_.Replace('\','/')+'"'}),[Text.UTF8Encoding]::new($false))
    & $gpp @common '-shared' '-o' $enginePath ('@'+$linkObjectList) @linkLibraries "-Wl,--out-implib,$importLibrary"
    if ($LASTEXITCODE -ne 0) { throw 'dll link failed' }
    @{Inputs=$linkInputs;Engine=(Link-FileStamp $enginePath);ImportLibrary=(Link-FileStamp $importLibrary)} | ConvertTo-Json | Set-Content -LiteralPath $linkReceiptPath -Encoding UTF8
} else {
    Write-Host 'Engine unchanged; linking skipped.'
}
$buildInputs | ConvertTo-Json | Set-Content -LiteralPath $inputPath -Encoding UTF8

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
# The old MW4.exe alias is no longer produced; remove a stale copy so it cannot run an outdated host.
Remove-Item -LiteralPath (Join-Path $out "MW4.exe") -Force -ErrorAction SilentlyContinue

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
# UI distance field atlases (font + icons). Failure is not fatal: the game falls back to GDI text.
$uiTarget = Join-Path $assetTarget 'ui'
$uiInputs = @(Join-Path $root 'tools/bake-ui.ps1') + @(Get-ChildItem (Join-Path $root 'assets/ui/icons') -Filter *.svg | Sort-Object Name | ForEach-Object { $_.FullName })
$uiStamp = ($uiInputs | ForEach-Object { (Get-FileHash -LiteralPath $_ -Algorithm SHA256).Hash }) -join ''
$uiReceipt = Join-Path $uiTarget 'bake.receipt'
$uiFresh = (Test-Path -LiteralPath $uiReceipt) -and (Test-Path -LiteralPath (Join-Path $uiTarget 'font.png')) -and (Test-Path -LiteralPath (Join-Path $uiTarget 'icons.png')) -and ([IO.File]::ReadAllText($uiReceipt) -eq $uiStamp)
if (!$uiFresh) {
    try {
        & (Join-Path $root 'tools/bake-ui.ps1') -Out $uiTarget
        [IO.File]::WriteAllText($uiReceipt, $uiStamp)
    } catch { Write-Warning "UI atlas bake failed: $_" }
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
} finally { $buildLock.Dispose() }
