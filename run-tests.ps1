param([string]$Out = "build", [ValidateRange(0,64)][int]$Jobs = 0, [string[]]$Suites = @(), [int]$SuiteTimeoutSec = 900)
# Parallel --alltests: one Breach.exe process per suite, $Jobs at a time (default: one per CPU core).
# Same suites, same PASS/FAIL rules as `Breach.exe --alltests --mute` (each process runs `--alltests --suites <name>`).
#   .\run-tests.ps1                         every suite
#   .\run-tests.ps1 -Suites zombietest,pvptest
# Each suite runs in its own folder (build\test-run\<suite>) holding hard links to Breach.exe/mw4_engine.dll and an
# assets junction, so mw4.log, breach.cfg, rpg.cfg and profile files never collide between processes.
# Suites that open sockets share fixed UDP ports, so they take a machine-wide lock (MW4_TEST_NETLOCK) and run one
# at a time; all other suites run fully in parallel. Slowest suites (from the last run) start first.
$ErrorActionPreference = 'Stop'
if ($Jobs -le 0) { $Jobs = [Environment]::ProcessorCount }
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$out = if ([IO.Path]::IsPathRooted($Out)) { [IO.Path]::GetFullPath($Out) } else { [IO.Path]::GetFullPath((Join-Path $root $Out)) }
$exe = Join-Path $out 'Breach.exe'; $dll = Join-Path $out 'mw4_engine.dll'; $assets = Join-Path $out 'assets'
foreach ($p in @($exe, $dll, $assets)) { if (!(Test-Path -LiteralPath $p)) { throw "Missing $p - run build.ps1 first." } }
$runDir = Join-Path $out 'test-run'
$timingPath = Join-Path $runDir 'timings.json'
# Refuse to run against an engine that is being relinked right now.
try { $lock = [IO.File]::Open((Join-Path $out '.build.lock'), 'OpenOrCreate', 'ReadWrite', 'None'); $lock.Dispose() }
catch { throw "A build is running in $out. Wait for it to finish, then run the tests." }

function New-SuiteDir([string]$Name) {
    $dir = Join-Path $runDir $Name
    if (Test-Path -LiteralPath $dir) {
        # junction first (removing it never touches the real assets), then everything else from the last run
        $j = Join-Path $dir 'assets'
        if (Test-Path -LiteralPath $j) { [IO.Directory]::Delete($j, $false) }
        Remove-Item -LiteralPath $dir -Recurse -Force
    }
    New-Item -ItemType Directory -Path $dir | Out-Null
    New-Item -ItemType HardLink -Path (Join-Path $dir 'Breach.exe') -Target $exe | Out-Null
    New-Item -ItemType HardLink -Path (Join-Path $dir 'mw4_engine.dll') -Target $dll | Out-Null
    New-Item -ItemType Junction -Path (Join-Path $dir 'assets') -Target $assets | Out-Null
    return $dir
}
function Remove-SuiteBinaries([string]$Dir) {
    # keep only the logs: a stale Breach.exe in test-run must never be mistaken for the current build
    foreach ($f in @('Breach.exe', 'mw4_engine.dll')) { Remove-Item -LiteralPath (Join-Path $Dir $f) -Force -ErrorAction SilentlyContinue }
    $j = Join-Path $Dir 'assets'
    if (Test-Path -LiteralPath $j) { [IO.Directory]::Delete($j, $false) }
}

New-Item -ItemType Directory -Force -Path $runDir | Out-Null
# Ask the build itself for its suite list so this script never drifts from alltests.cpp.
$listDir = New-SuiteDir '_list'
$p = Start-Process -FilePath (Join-Path $listDir 'Breach.exe') -ArgumentList '--alltests', '--list-suites', '--mute' -WorkingDirectory $listDir -PassThru -Wait -WindowStyle Hidden
$all = @(Get-Content -LiteralPath (Join-Path $listDir 'mw4.log') | ForEach-Object { if ($_ -match '^\[alltests\] suite (\S+)$') { $matches[1] } })
Remove-SuiteBinaries $listDir; Remove-Item -LiteralPath $listDir -Recurse -Force
if ($p.ExitCode -ne 0 -or !$all.Count) { throw 'Could not list the test suites (is the build older than --list-suites?).' }
if ($Suites.Count) {
    $Suites = @($Suites | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
    foreach ($s in $Suites) { if ($all -notcontains $s) { throw "Unknown suite '$s'. Known: $($all -join ', ')" } }
    $all = $Suites
}

$timings = @{}
if (Test-Path -LiteralPath $timingPath) { (Get-Content -LiteralPath $timingPath -Raw | ConvertFrom-Json).PSObject.Properties | ForEach-Object { $timings[$_.Name] = [double]$_.Value } }
$queue = [Collections.Generic.Queue[string]]::new()
$all | Sort-Object { if ($timings.ContainsKey($_)) { -$timings[$_] } else { -1e9 } } | ForEach-Object { $queue.Enqueue($_) }

Write-Host "Running $($all.Count) suites, $Jobs at a time (network suites take turns)..."
$env:MW4_TEST_NETLOCK = '1'
$wall = [Diagnostics.Stopwatch]::StartNew()
$running = @(); $results = @()
try {
    while ($queue.Count -or $running.Count) {
        while ($queue.Count -and $running.Count -lt $Jobs) {
            $name = $queue.Dequeue()
            $dir = New-SuiteDir $name
            $proc = Start-Process -FilePath (Join-Path $dir 'Breach.exe') -ArgumentList '--alltests', '--suites', $name, '--mute' -WorkingDirectory $dir -PassThru -WindowStyle Hidden
            $null = $proc.Handle   # keep ExitCode readable after a fast exit
            $running += [pscustomobject]@{ Name = $name; Dir = $dir; Proc = $proc; Clock = [Diagnostics.Stopwatch]::StartNew() }
        }
        Start-Sleep -Milliseconds 50
        $still = @()
        foreach ($r in $running) {
            $timedOut = !$r.Proc.HasExited -and $r.Clock.Elapsed.TotalSeconds -gt $SuiteTimeoutSec
            if ($timedOut) { try { $r.Proc.Kill() } catch {}; $r.Proc.WaitForExit() }
            if (!$r.Proc.HasExited) { $still += $r; continue }
            $r.Proc.WaitForExit()
            $log = Join-Path $r.Dir 'mw4.log'
            $line = if (Test-Path -LiteralPath $log) { Select-String -LiteralPath $log -Pattern ("^\[alltests\] " + [regex]::Escape($r.Name) + "\s+(OK|FAIL)\s+\((\d+) pass, (\d+) fail, rc=(-?\d+)\)") | Select-Object -Last 1 } else { $null }
            $ok = !$timedOut -and $r.Proc.ExitCode -eq 0 -and $line -and $line.Matches[0].Groups[1].Value -eq 'OK'
            $why = if ($timedOut) { "timed out after $SuiteTimeoutSec s" } elseif (!$line) { "crashed or quit early (exit $($r.Proc.ExitCode))" } else { "$($line.Matches[0].Groups[2].Value) pass, $($line.Matches[0].Groups[3].Value) fail, rc=$($line.Matches[0].Groups[4].Value)" }
            $sec = $r.Clock.Elapsed.TotalSeconds
            $results += [pscustomobject]@{ Name = $r.Name; Ok = $ok; Why = $why; Sec = $sec; Log = $log }
            $timings[$r.Name] = [Math]::Round($sec, 2)
            Write-Host ("{0} {1,-22} {2,6:N1}s  {3}" -f $(if ($ok) { 'OK  ' } else { 'FAIL' }), $r.Name, $sec, $why) -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
            Remove-SuiteBinaries $r.Dir
        }
        $running = $still
    }
} finally {
    foreach ($r in $running) { try { $r.Proc.Kill() } catch {}; Remove-SuiteBinaries $r.Dir }
    Remove-Item Env:MW4_TEST_NETLOCK -ErrorAction SilentlyContinue
}
$timings | ConvertTo-Json | Set-Content -LiteralPath $timingPath -Encoding UTF8
$bad = @($results | Where-Object { !$_.Ok })
Write-Host ''
Write-Host ("{0}: {1} of {2} suites failed in {3:N1}s wall time ({4:N1}s of suite time)." -f $(if ($bad.Count) { 'FAILED' } else { 'ALL PASSED' }), $bad.Count, $results.Count, $wall.Elapsed.TotalSeconds, ($results | Measure-Object Sec -Sum).Sum) -ForegroundColor $(if ($bad.Count) { 'Red' } else { 'Green' })
foreach ($b in $bad) { Write-Host "  FAIL $($b.Name): $($b.Why)  -> $($b.Log)" -ForegroundColor Red }
exit $bad.Count
