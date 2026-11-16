[CmdletBinding()]
param(
    [string]$BuildDir = 'build',
    [string]$Output = '',
    [string]$Python = '',
    [string]$Archive = '',
    [switch]$NoSync,
    [switch]$CheckOnly,
    [switch]$Force
)
# Installs the original map locally. No map data is uploaded or committed.
# Python's official build-tool distribution is private to this checkout:
# https://docs.python.org/3/using/windows.html#the-nuget-org-packages
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
function Absolute-Path([string]$Path) {
    if ([IO.Path]::IsPathRooted($Path)) { return [IO.Path]::GetFullPath($Path) }
    return [IO.Path]::GetFullPath((Join-Path $root $Path))
}
if (!$Output) { $Output = 'assets/maps/pool_day' }
$mapDir = Absolute-Path $Output
$buildPath = Absolute-Path $BuildDir
$runtimeFiles = @('world.bin', 'surfaces.bin', 'atlas0.png', 'atlas1.png', 'sky.png')

function Map-Problem([string]$Directory) {
    foreach ($name in $runtimeFiles) {
        $path = Join-Path $Directory $name
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { return "Missing $name" }
        $file = Get-Item -LiteralPath $path
        if ($file.Length -lt 32) { return "Truncated $name" }
        $stream = [IO.File]::OpenRead($path)
        try {
            $header = New-Object byte[] 24
            if ($stream.Read($header, 0, 24) -ne 24) { return "Truncated $name" }
        } finally { $stream.Dispose() }
        if ($name -eq 'world.bin' -and [Text.Encoding]::ASCII.GetString($header,0,8) -ne 'D2WORLD1') { return 'Invalid world.bin' }
        if ($name -eq 'surfaces.bin' -and [Text.Encoding]::ASCII.GetString($header,0,8) -ne 'BSPFX001') { return 'Invalid surfaces.bin' }
        if ($name.EndsWith('.png')) {
            if ([BitConverter]::ToString($header,0,8) -ne '89-50-4E-47-0D-0A-1A-0A') { return "Invalid $name" }
            $w = [int64]$header[16]*16777216 + [int64]$header[17]*65536 + [int64]$header[18]*256 + $header[19]
            $h = [int64]$header[20]*16777216 + [int64]$header[21]*65536 + [int64]$header[22]*256 + $header[23]
            if ($name -eq 'sky.png') { if ($w -ne 1560 -or $h -ne 260) { return 'Invalid sky atlas dimensions' } }
            elseif ($w -ne 4096 -or $h -ne 4096) { return "Invalid $name dimensions" }
        }
    }
    $provenance = Join-Path $Directory 'provenance.json'
    if (Test-Path -LiteralPath $provenance) {
        try {
            $metadata = Get-Content -LiteralPath $provenance -Raw | ConvertFrom-Json
            if ($metadata.bsp_sha256 -ne 'fb22ba78a20d762a7114bdd56d62ec01794695ac48c6777f1bbd676ab769d208') { return 'Unexpected source map' }
            if ($metadata.runtime_sha256) {
                foreach ($name in $runtimeFiles) {
                    $expected = $metadata.runtime_sha256.$name
                    if (!$expected -or (Get-FileHash -LiteralPath (Join-Path $Directory $name) -Algorithm SHA256).Hash -ne $expected) { return "Checksum mismatch: $name" }
                }
            }
        } catch { return 'Invalid map provenance or unreadable map data' }
    }
    return ''
}

function Private-Python {
    $version = '3.13.17'
    $expected = 'DCE409744B088F94C6E37BA41F8100C384C27E029E843237364C602D30D475E5'
    $cache = Join-Path $root '.tools/pool-map'
    $runtime = Join-Path $cache ('python-'+$version)
    $exe = Join-Path $runtime 'tools/python.exe'
    if (!(Test-Path -LiteralPath $exe)) {
        Write-Host 'Preparing private map tools (Python download, about 15 MB)...'
        New-Item -ItemType Directory -Force -Path $cache | Out-Null
        $zip = Join-Path $cache ('python-'+$version+'.zip')
        if (!(Test-Path -LiteralPath $zip) -or (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $expected) {
            [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
            $oldProgress = $ProgressPreference
            $ProgressPreference = 'SilentlyContinue'
            try {
                Invoke-WebRequest -Uri ('https://api.nuget.org/v3-flatcontainer/python/'+$version+'/python.'+$version+'.nupkg') -OutFile $zip -UseBasicParsing -TimeoutSec 120
            } finally { $ProgressPreference = $oldProgress }
        }
        if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $expected) { throw 'Python download checksum mismatch. No downloaded program was executed.' }
        Expand-Archive -LiteralPath $zip -DestinationPath $runtime -Force
    }
    if (!(Test-Path -LiteralPath $exe)) { throw 'Private Python setup did not produce python.exe.' }
    & $exe -I -c "import importlib.util, sys; sys.exit(0 if importlib.util.find_spec('numpy') and importlib.util.find_spec('PIL') else 1)"
    if ($LASTEXITCODE -ne 0) {
        Write-Host 'Installing map converter dependencies into the private tools folder...'
        & $exe -I -m pip --isolated install --disable-pip-version-check --no-input --only-binary=:all: --index-url https://pypi.org/simple 'numpy==2.5.5' 'Pillow==13.0.0' | Out-Host
        if ($LASTEXITCODE -ne 0) { throw 'Map converter dependency installation failed. Check internet access to pypi.org, then retry.' }
    }
    return $exe
}

$problem = Map-Problem $mapDir
if ($CheckOnly) {
    if ($problem) { throw "POOL DAY is unavailable in '$mapDir': $problem. Run install-pool-map.bat, then restart the game." }
    Write-Host "POOL DAY ready: $mapDir"
    return
}
if ($problem -or $Force) {
    Write-Host ('Installing POOL DAY locally'+$(if ($problem) {': '+$problem} else {''}))
    if ($Python) {
        # An explicit interpreter is read-only: never pip-install into its environment.
        $Python = (Get-Command $Python -ErrorAction Stop).Source
        & $Python -I -c "import importlib.util, sys; sys.exit(0 if importlib.util.find_spec('numpy') and importlib.util.find_spec('PIL') else 1)"
        if ($LASTEXITCODE -ne 0) { throw 'The explicit Python interpreter needs numpy and Pillow. Omit -Python to use automatic private tools.' }
    } else { $Python = Private-Python }
    $importArgs = @((Join-Path $root 'tools/import_pool.py'), '--output', $mapDir, '--quiet')
    if ($Archive) { $importArgs += @('--archive', (Absolute-Path $Archive)) }
    else { $importArgs += '--download' }
    # Isolated mode excludes the script directory; this importer imports its
    # sibling converter, so run normally with user-site packages disabled.
    & $Python -s @importArgs
    if ($LASTEXITCODE -ne 0) { throw 'Pool Day installation failed. Existing installed map files were preserved. Check the error above and rerun install-pool-map.bat.' }
    $problem = Map-Problem $mapDir
    if ($problem) { throw "Pool Day conversion did not produce a usable map: $problem" }
} else { Write-Host 'POOL DAY already installed; no download needed.' }

if (!$NoSync -and (Test-Path -LiteralPath $buildPath -PathType Container)) {
    $target = Join-Path $buildPath 'assets/maps/pool_day'
    if ([IO.Path]::GetFullPath($target).TrimEnd('\') -ne $mapDir.TrimEnd('\')) {
        New-Item -ItemType Directory -Force -Path $target | Out-Null
        # Copy only converted data and its attribution, never source archives/tools.
        foreach ($name in $runtimeFiles + @('provenance.json','vertex-audit.json','LOCAL-IMPORT.txt','original-map-readme.txt')) {
            $source = Join-Path $mapDir $name
            if (Test-Path -LiteralPath $source -PathType Leaf) { Copy-Item -LiteralPath $source -Destination (Join-Path $target $name) -Force }
        }
        $problem = Map-Problem $target
        if ($problem) { throw "Map copy into '$target' failed validation: $problem" }
        Write-Host "POOL DAY copied into $target"
    }
}
Write-Host 'POOL DAY ready. Close and restart BREACH before joining the match.'
