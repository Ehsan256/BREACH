[CmdletBinding()]
param(
    [string]$BuildDir = 'build',
    [string]$Output = '',
    [string]$Archive = '',
    [string]$Source = '',
    [switch]$NoSync,
    [switch]$CheckOnly,
    [switch]$Force
)
# Installs the original mp_shipment Radiant map source locally and converts it to
# BREACH-native geometry. Nothing is downloaded, uploaded or committed: the .rar
# is third-party brush work supplied by the player, and the converted payload
# stays in git-ignored assets/maps/mp_shipment/.
#
#   install-shipment-map.bat                     # use %USERPROFILE%\Downloads\mp_shipment_map_source.rar
#   install-shipment-map.bat -Archive <file.rar> # use a specific archive
#   install-shipment-map.bat -Source <dir>       # convert an already extracted map_source folder
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
function Absolute-Path([string]$Path) {
    if ([IO.Path]::IsPathRooted($Path)) { return [IO.Path]::GetFullPath($Path) }
    return [IO.Path]::GetFullPath((Join-Path $root $Path))
}
if (!$Output) { $Output = 'assets/maps/mp_shipment' }
$mapDir = Absolute-Path $Output
$buildPath = Absolute-Path $BuildDir
$runtimeFiles = @('world.bin', 'meta.json')
$cacheDir = Join-Path $root '.tools/shipment-map'

function Map-Problem([string]$Directory) {
    foreach ($name in $runtimeFiles) {
        $path = Join-Path $Directory $name
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { return "Missing $name" }
    }
    $world = Join-Path $Directory 'world.bin'
    if ((Get-Item -LiteralPath $world).Length -lt 16) { return 'Truncated world.bin' }
    $stream = [IO.File]::OpenRead($world)
    try {
        $header = New-Object byte[] 16
        if ($stream.Read($header, 0, 16) -ne 16) { return 'Truncated world.bin' }
    } finally { $stream.Dispose() }
    if ([Text.Encoding]::ASCII.GetString($header, 0, 8) -ne 'SHIPW001') { return 'Invalid world.bin (bad magic)' }
    try {
        $meta = Get-Content -LiteralPath (Join-Path $Directory 'meta.json') -Raw | ConvertFrom-Json
        if (!$meta.spawns -or !$meta.spawns.teamA -or !$meta.spawns.teamB -or !$meta.spawns.ffa) { return 'Invalid meta.json (no spawn table)' }
        if (!($meta.colliders -gt 0) -or !($meta.triangles -gt 0)) { return 'Invalid meta.json (empty conversion)' }
    } catch { return 'Invalid meta.json' }
    return ''
}

if ($CheckOnly) {
    $problem = Map-Problem $mapDir
    if ($problem) { throw "SHIPMENT - SOURCE is unavailable in '$mapDir': $problem. Run install-shipment-map.bat with the map source .rar, then restart the game." }
    Write-Host "SHIPMENT - SOURCE ready: $mapDir"
    return
}

$problem = Map-Problem $mapDir
if (!$problem -and !$Force) {
    Write-Host 'SHIPMENT - SOURCE already installed; no conversion needed.'
} else {
    Write-Host ('Installing SHIPMENT - SOURCE locally' + $(if ($problem) { ': ' + $problem } else { '' }))
    $node = Get-Command node -ErrorAction SilentlyContinue
    if (!$node) { throw 'Node.js is required to convert the map source. Install it from https://nodejs.org (LTS), then rerun install-shipment-map.bat.' }
    $importer = Join-Path $root 'tools/import_shipment.js'
    if (!(Test-Path -LiteralPath $importer -PathType Leaf)) { throw "Missing converter: $importer" }

    # 1. locate the Radiant source (an already extracted folder wins).
    if (!$Source) {
        $extracted = Join-Path $cacheDir 'source'
        $found = Get-ChildItem -LiteralPath $extracted -Filter 'mp_shipment.map' -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { $Source = $found.DirectoryName }
    }
    if (!$Source) {
        if (!$Archive) {
            $candidates = @(
                (Join-Path $env:USERPROFILE 'Downloads/mp_shipment_map_source.rar'),
                (Join-Path $root 'mp_shipment_map_source.rar')
            )
            $Archive = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
            if (!$Archive) {
                Write-Warning ("SHIPMENT - SOURCE map source not found. Put mp_shipment_map_source.rar in " +
                    "$env:USERPROFILE\Downloads or pass -Archive <file.rar>. The map stays hidden until it is installed.")
                return
            }
        }
        $archivePath = Absolute-Path $Archive
        if (!(Test-Path -LiteralPath $archivePath -PathType Leaf)) { throw "Map source archive not found: $archivePath" }
        Write-Host "Extracting $archivePath"
        New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null
        $extract = Join-Path $cacheDir 'source'
        if (Test-Path -LiteralPath $extract) { Remove-Item -LiteralPath $extract -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $extract | Out-Null
        # Windows ships bsdtar, which reads .rar archives; no extra tool is needed.
        & tar -xf $archivePath -C $extract 2>&1 | Out-Host
        if ($LASTEXITCODE -ne 0) { throw 'Could not extract the map source archive. If Windows tar cannot read it, extract the .rar manually and pass -Source <extracted map_source folder>.' }
        $found = Get-ChildItem -LiteralPath $extract -Filter 'mp_shipment.map' -File -Recurse | Select-Object -First 1
        if (!$found) { throw 'The archive does not contain mp_shipment.map. Check that this is the Call of Duty mp_shipment map source.' }
        $Source = $found.DirectoryName
    } else {
        $Source = Absolute-Path $Source
        if (!(Test-Path -LiteralPath (Join-Path $Source 'mp_shipment.map'))) {
            throw "Not a map_source folder (mp_shipment.map missing): $Source"
        }
    }

    # 2. convert into the git-ignored runtime folder.
    New-Item -ItemType Directory -Force -Path $mapDir | Out-Null
    & $node.Source $importer --source $Source --out $mapDir | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'Map conversion failed. The error above explains which source brush could not be converted.' }
    $problem = Map-Problem $mapDir
    if ($problem) { throw "Map conversion did not produce a usable world: $problem" }

    # 3. record where this local payload came from (never committed).
    @(
        'SHIPMENT - SOURCE local import',
        '',
        'Generated by tools/import_shipment.js from the Call of Duty / Radiant map source',
        'archive "mp_shipment_map_source.rar" supplied by the player.',
        '',
        'The archive contains brush work only (no BSP, textures or models). The converter',
        'emits BREACH-native triangles, AABB collision and the authored spawn table; the',
        'game draws them with its own procedural materials.',
        '',
        'These files are third-party map data and are excluded from Git. They are not',
        'redistributed with BREACH. Keep the original archive for provenance.',
        ''
    ) | Set-Content -LiteralPath (Join-Path $mapDir 'LOCAL-IMPORT.txt') -Encoding UTF8
}

if (!$NoSync -and (Test-Path -LiteralPath $buildPath -PathType Container)) {
    $target = Join-Path $buildPath 'assets/maps/mp_shipment'
    if ([IO.Path]::GetFullPath($target).TrimEnd('\') -ne $mapDir.TrimEnd('\')) {
        New-Item -ItemType Directory -Force -Path $target | Out-Null
        foreach ($name in $runtimeFiles + @('LOCAL-IMPORT.txt')) {
            $source = Join-Path $mapDir $name
            if (Test-Path -LiteralPath $source -PathType Leaf) { Copy-Item -LiteralPath $source -Destination (Join-Path $target $name) -Force }
        }
        $problem = Map-Problem $target
        if ($problem) { throw "Map copy into '$target' failed validation: $problem" }
        Write-Host "SHIPMENT - SOURCE copied into $target"
    }
}
Write-Host 'SHIPMENT - SOURCE ready. Close and restart BREACH before playing it.'
