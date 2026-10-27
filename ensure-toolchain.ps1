# Makes sure a g++ toolchain exists; if not, downloads w64devkit (portable MinGW-w64) into %USERPROFILE%\tools\w64devkit.
$ErrorActionPreference = "Stop"
$dest = Join-Path $env:USERPROFILE "tools\w64devkit"
if (Test-Path (Join-Path $dest "bin\g++.exe")) { Write-Host "Toolchain OK: $dest"; exit 0 }
if (Get-Command g++ -ErrorAction SilentlyContinue) { Write-Host "Toolchain OK: g++ found on PATH"; exit 0 }

Write-Host "No g++ toolchain found. Downloading w64devkit (about 80 MB)..."
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$rel = Invoke-RestMethod "https://api.github.com/repos/skeeto/w64devkit/releases/latest" -Headers @{ "User-Agent" = "breach-build" }
$asset = $rel.assets | Where-Object { $_.name -match '^w64devkit-x64-[\d.]+\.zip$' } | Select-Object -First 1
$sfx = $false
if (-not $asset) { $asset = $rel.assets | Where-Object { $_.name -match '^w64devkit-x64-[\d.]+\.7z\.exe$' } | Select-Object -First 1; $sfx = $true }
if (-not $asset) { throw "Could not find a w64devkit download. Install it manually from https://github.com/skeeto/w64devkit/releases" }

$tools = Join-Path $env:USERPROFILE "tools"
New-Item -ItemType Directory -Force -Path $tools | Out-Null
$file = Join-Path $env:TEMP $asset.name
Invoke-WebRequest $asset.browser_download_url -OutFile $file -UseBasicParsing
if ($sfx) { & $file "-o$tools" -y | Out-Null } else { Expand-Archive $file -DestinationPath $tools -Force }
Remove-Item $file -ErrorAction SilentlyContinue
if (-not (Test-Path (Join-Path $dest "bin\g++.exe"))) { throw "Install finished but $dest\bin\g++.exe is missing." }
Write-Host "Installed toolchain: $dest"
