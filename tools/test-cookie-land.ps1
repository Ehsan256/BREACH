param([string]$Compiler='g++')
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
if(-not (Get-Command $Compiler -ErrorAction SilentlyContinue)) {
    $Compiler=Join-Path $env:USERPROFILE 'tools/w64devkit/bin/g++.exe'
    if(-not (Test-Path -LiteralPath $Compiler)){throw 'A MinGW g++ compiler is required.'}
}
$out=Join-Path $root 'build_christmas_rules'
New-Item -ItemType Directory -Force -Path $out | Out-Null
$exe=Join-Path $out 'cookie-land-test.exe'
Push-Location $root
try {
    & $Compiler -std=c++17 -O1 -fwhole-program -Isrc tools/test_cookie_land.cpp -o $exe
    if($LASTEXITCODE -ne 0){throw 'Cookie Land geometry test compilation failed.'}
    & $exe
    if($LASTEXITCODE -ne 0){throw 'Cookie Land geometry checks failed.'}
} finally {Pop-Location}
