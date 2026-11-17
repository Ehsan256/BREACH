[CmdletBinding()]
param(
    [string]$Model='', [string]$GameDir='', [string]$BuildDir='build',
    [string]$Output='assets/weapons/cs16_ak47', [string]$Python='',
    [switch]$NoSync, [switch]$CheckOnly, [switch]$Optional, [switch]$Force
)
# Import local game data only. No model or texture is downloaded or uploaded.
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
function Absolute-Path([string]$Value) {
    if([IO.Path]::IsPathRooted($Value)){return [IO.Path]::GetFullPath($Value)}
    return [IO.Path]::GetFullPath((Join-Path $root $Value))
}
$assetDir=Absolute-Path $Output
$files=@('pack.bin','atlas.png','provenance.json')
function Pack-Problem([string]$Directory) {
    foreach($file in $files){if(!(Test-Path -LiteralPath (Join-Path $Directory $file) -PathType Leaf)){return "Missing $file"}}
    try {
        $packPath=Join-Path $Directory 'pack.bin'
        $atlasPath=Join-Path $Directory 'atlas.png'
        $metadataPath=Join-Path $Directory 'provenance.json'
        # Bound allocations before reading untrusted local files. These model
        # and image limits match the native runtime loader.
        $packLength=(Get-Item -LiteralPath $packPath).Length
        $atlasLength=(Get-Item -LiteralPath $atlasPath).Length
        $metadataLength=(Get-Item -LiteralPath $metadataPath).Length
        if($packLength -lt 224 -or $packLength -gt 16MB){return 'Invalid model pack size'}
        if($atlasLength -lt 33 -or $atlasLength -gt 32MB){return 'Invalid texture atlas size'}
        if($metadataLength -lt 1 -or $metadataLength -gt 1MB){return 'Invalid source provenance size'}
        $pack=[IO.File]::ReadAllBytes($packPath)
        if([Text.Encoding]::ASCII.GetString($pack,0,8) -ne 'CSAK0001' -or [BitConverter]::ToUInt32($pack,8) -ne 5){return 'Invalid model pack header'}
        $atlas=[IO.File]::ReadAllBytes($atlasPath)
        if([BitConverter]::ToString($atlas,0,8) -ne '89-50-4E-47-0D-0A-1A-0A' -or [BitConverter]::ToString($atlas,8,4) -ne '00-00-00-0D' -or [Text.Encoding]::ASCII.GetString($atlas,12,4) -ne 'IHDR'){return 'Invalid texture atlas'}
        if($atlas[24] -ne 8 -or $atlas[25] -ne 6 -or $atlas[26] -ne 0 -or $atlas[27] -ne 0 -or $atlas[28] -ne 0){return 'Unsupported texture atlas encoding'}
        $width=[int64]$atlas[16]*16777216+[int64]$atlas[17]*65536+[int64]$atlas[18]*256+$atlas[19]
        $height=[int64]$atlas[20]*16777216+[int64]$atlas[21]*65536+[int64]$atlas[22]*256+$atlas[23]
        if($width -ne [BitConverter]::ToUInt32($pack,12) -or $height -ne [BitConverter]::ToUInt32($pack,16) -or $width -lt 16 -or $width -gt 4096 -or $height -lt 16 -or $height -gt 4096 -or $width*$height -gt 4194304){return 'Atlas dimensions do not match the model or runtime limits'}
        $metadata=Get-Content -LiteralPath $metadataPath -Raw | ConvertFrom-Json
        if($metadata.format -ne 'CSAK0001' -or $metadata.source_sha256 -notmatch '^[0-9a-fA-F]{64}$'){return 'Invalid source provenance'}
        foreach($file in @('pack.bin','atlas.png')) {
            $expected=$metadata.runtime_sha256.$file
            if($expected -notmatch '^[0-9a-fA-F]{64}$' -or (Get-FileHash -LiteralPath (Join-Path $Directory $file) -Algorithm SHA256).Hash -ne $expected){return "Checksum mismatch: $file"}
        }
    } catch {return 'Unreadable model data or provenance'}
    return ''
}
function Find-Model {
    $explicit=if($Model){$Model}elseif($env:BREACH_CS16_AK_MODEL){$env:BREACH_CS16_AK_MODEL}else{''}
    if($explicit){return Absolute-Path $explicit}
    $game=if($GameDir){Absolute-Path $GameDir}elseif($env:BREACH_CS16_DIR){$env:BREACH_CS16_DIR}else{''}
    $candidates=New-Object 'System.Collections.Generic.List[string]'
    if($game){
        foreach($relative in @('cstrike/models/v_ak47.mdl','models/v_ak47.mdl','v_ak47.mdl')){
            $candidate=Join-Path $game $relative
            if(Test-Path -LiteralPath $candidate -PathType Leaf){return $candidate}
        }
        return ''
    }
    $steamRoots=New-Object 'System.Collections.Generic.List[string]'
    foreach($registry in @('HKCU:\Software\Valve\Steam','HKLM:\SOFTWARE\WOW6432Node\Valve\Steam')) {
        if(Test-Path -LiteralPath $registry){$settings=Get-ItemProperty -LiteralPath $registry -ErrorAction SilentlyContinue;foreach($name in @('SteamPath','InstallPath')){if($settings.$name){$steamRoots.Add([string]$settings.$name)}}}
    }
    foreach($location in @("${env:ProgramFiles(x86)}\Steam","$env:ProgramFiles\Steam")){if(Test-Path -LiteralPath $location){$steamRoots.Add($location)}}
    foreach($steam in @($steamRoots.ToArray())) {
        $libraryFile=Join-Path $steam 'steamapps/libraryfolders.vdf'
        if(Test-Path -LiteralPath $libraryFile){
            foreach($match in [regex]::Matches((Get-Content -LiteralPath $libraryFile -Raw),'"path"\s+"([^"]+)"')){$steamRoots.Add($match.Groups[1].Value.Replace('\\','\'))}
        }
    }
    foreach($steam in @($steamRoots.ToArray() | Select-Object -Unique)){$candidates.Add((Join-Path $steam 'steamapps/common/Half-Life/cstrike/models/v_ak47.mdl'))}
    # Bounded discovery: common game-library roots and their immediate folders.
    # Never recursively search personal folders or the entire disk.
    foreach($drive in Get-PSDrive -PSProvider FileSystem) {
        foreach($folder in @('Games','SteamLibrary')) {
            $library=Join-Path $drive.Root $folder
            if(!(Test-Path -LiteralPath $library -PathType Container)){continue}
            $candidates.Add((Join-Path $library 'steamapps/common/Half-Life/cstrike/models/v_ak47.mdl'))
            foreach($directory in Get-ChildItem -LiteralPath $library -Directory -ErrorAction SilentlyContinue | Where-Object {$_.Name -match '(?i)counter.?strike|half.?life|^cs.?1[._ -]?6'}) {
                $candidates.Add((Join-Path $directory.FullName 'cstrike/models/v_ak47.mdl'))
            }
        }
    }
    foreach($candidate in $candidates){if(Test-Path -LiteralPath $candidate -PathType Leaf){return $candidate}}
    return ''
}
function Find-Python {
    $candidates=New-Object 'System.Collections.Generic.List[string]'
    if($Python){$candidates.Add((Absolute-Path $Python))}
    $command=Get-Command python.exe -ErrorAction SilentlyContinue
    if($command -and $command.Source -notmatch '\\WindowsApps\\'){$candidates.Add($command.Source)}
    foreach($private in @('.tools/pool-map/python-3.13.17/tools/python.exe','.tools/classic-ak/python-3.13.17/tools/python.exe')){
        $candidate=Join-Path $root $private
        if(Test-Path -LiteralPath $candidate -PathType Leaf){$candidates.Add($candidate)}
    }
    foreach($candidate in $candidates){
        if(!(Test-Path -LiteralPath $candidate -PathType Leaf)){continue}
        $result=& $candidate -I -c "import sys; print('BREACH_PY_OK' if sys.version_info >= (3,9) else 'OLD')" 2>$null
        if($LASTEXITCODE -eq 0 -and $result -contains 'BREACH_PY_OK'){return $candidate}
    }
    if($Python){throw 'The requested Python executable is unavailable or older than 3.9.'}
    # Official private build-tool runtime, checksum pinned to the same package
    # used by Pool Day setup. No machine-wide install or PATH changes.
    $version='3.13.17';$sha='DCE409744B088F94C6E37BA41F8100C384C27E029E843237364C602D30D475E5'
    $cache=Join-Path $root '.tools/classic-ak';$runtime=Join-Path $cache ('python-'+$version)
    $exe=Join-Path $runtime 'tools/python.exe'
    if(!(Test-Path -LiteralPath $exe)) {
        New-Item -ItemType Directory -Force -Path $cache | Out-Null
        $zip=Join-Path $cache ('python-'+$version+'.zip')
        if(!(Test-Path -LiteralPath $zip) -or (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $sha){
            Write-Host 'Preparing private Python tools for the local AK import...'
            [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
            Invoke-WebRequest -Uri ('https://api.nuget.org/v3-flatcontainer/python/'+$version+'/python.'+$version+'.nupkg') -OutFile $zip -UseBasicParsing -TimeoutSec 120
        }
        if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $sha){throw 'Python download checksum mismatch; nothing was executed.'}
        Expand-Archive -LiteralPath $zip -DestinationPath $runtime -Force
    }
    if(!(Test-Path -LiteralPath $exe)){throw 'Private Python setup did not produce python.exe.'}
    return $exe
}
$problem=Pack-Problem $assetDir
$allowFreshOptionalFallback=$Optional -and !$Model -and !$GameDir -and !$Force -and !(Test-Path -LiteralPath (Join-Path $assetDir 'pack.bin'))
if($CheckOnly){if($problem){throw "Classic AK unavailable: $problem"};Write-Host "Classic CS1.6 AK ready: $assetDir";return}
if($problem -or $Force -or $Model -or $GameDir) {
    $source=Find-Model
    if(!$source -or !(Test-Path -LiteralPath $source -PathType Leaf)) {
        if($allowFreshOptionalFallback){Write-Host 'Classic CS1.6 AK not installed; using the built-in AK. Run install-cs16-ak.bat with your local v_ak47.mdl to enable it.';return}
        throw 'Local v_ak47.mdl not found. Use -Model <file>, -GameDir <Counter-Strike folder>, or BREACH_CS16_DIR. No game model is downloaded.'
    }
    try {
        $pythonExe=Find-Python
        & $pythonExe -I (Join-Path $root 'tools/import_cs16_ak.py') $source --output $assetDir
        if($LASTEXITCODE -ne 0){throw 'Classic AK conversion failed; no ready import was confirmed.'}
        $problem=Pack-Problem $assetDir
        if($problem){throw "Classic AK validation failed: $problem"}
    } catch {
        if(!$allowFreshOptionalFallback){throw}
        Write-Warning ("Optional local CS1.6 AK import failed: {0} Using the built-in AK. Run install-cs16-ak.bat explicitly to diagnose the local model or Python setup." -f $_.Exception.Message)
        return
    }
}
if(!$NoSync) {
    $build=Absolute-Path $BuildDir
    if(Test-Path -LiteralPath $build -PathType Container) {
        $target=Join-Path $build 'assets/weapons/cs16_ak47'
        if([IO.Path]::GetFullPath($target) -ne $assetDir){
            New-Item -ItemType Directory -Force -Path $target | Out-Null
            foreach($file in $files){Copy-Item -LiteralPath (Join-Path $assetDir $file) -Destination (Join-Path $target $file) -Force}
            $problem=Pack-Problem $target;if($problem){throw "Build copy validation failed: $problem"}
        }
    }
}
Write-Host "Classic CS1.6 AK ready: $assetDir"
Write-Host 'Restart BREACH to load the imported weapon. Original game assets remain local.'
