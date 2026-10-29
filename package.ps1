param([string]$OutDir = "dist")
# Release packaging: clean build -> dist\Breach (Breach.exe, mw4_engine.dll, assets\, README.txt, firewall script) -> dist\Breach.zip
#   powershell -NoProfile -File package.ps1
# The package never contains shots\, build_*\, logs or breach.cfg.
$ErrorActionPreference = "Stop"

$root  = Split-Path -Parent $MyInvocation.MyCommand.Path
$dist  = Join-Path $root $OutDir
$pkg   = Join-Path $dist "Breach"
$stage = Join-Path $dist "_build"        # compile output (objects, import lib, legacy MW4.exe) - not shipped
$zip   = Join-Path $dist "Breach.zip"

foreach ($p in @($stage, $pkg, $zip)) { if (Test-Path $p) { Remove-Item $p -Recurse -Force } }
New-Item -ItemType Directory -Force -Path $dist | Out-Null

Write-Host "== clean build into $stage"
& powershell -NoProfile -File (Join-Path $root "build.ps1") -Out (Join-Path $OutDir "_build")
if ($LASTEXITCODE -ne 0) { throw "build failed" }
foreach ($f in @("Breach.exe", "mw4_engine.dll")) {
    if (!(Test-Path (Join-Path $stage $f))) { throw "missing build output: $f" }
}

Write-Host "== assemble $pkg"
New-Item -ItemType Directory -Force -Path $pkg | Out-Null
Copy-Item (Join-Path $stage "Breach.exe") $pkg
Copy-Item (Join-Path $stage "mw4_engine.dll") $pkg
# drop the debug symbols (the build uses -g): the DLL shrinks from ~29 MB to a few MB
$strip = Join-Path $env:USERPROFILE "tools\w64devkit\bin\strip.exe"
if (Test-Path $strip) {
    & $strip --strip-unneeded (Join-Path $pkg "mw4_engine.dll")
    & $strip --strip-unneeded (Join-Path $pkg "Breach.exe")
}

# Runtime artwork, materials and sound.
$assetsOut = Join-Path $pkg "assets"
New-Item -ItemType Directory -Force -Path $assetsOut | Out-Null
foreach ($d in @("brand", "pbr", "sfx", "operators", "extraction")) {
    $src = Join-Path $root "assets\$d"
    if (Test-Path $src) { Copy-Item $src (Join-Path $assetsOut $d) -Recurse }
}
$faces = Join-Path $root "assets\faces.png"
if (Test-Path $faces) { Copy-Item $faces $assetsOut }
foreach ($doc in @("CREDITS.md")) { $dp = Join-Path $root $doc; if (Test-Path $dp) { Copy-Item $dp $pkg } }

# one-time firewall helper that points at THIS folder's Breach.exe
$fw = @'
# Allows Breach LAN play through Windows Firewall. Run once as Administrator (right-click -> Run with PowerShell).
$ErrorActionPreference = "Stop"
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host "This script must run as Administrator." -ForegroundColor Yellow
    exit 1
}
foreach ($name in @("Breach LAN (UDP 25900)", "Breach LAN (UDP 25900 out)")) {
    Remove-NetFirewallRule -DisplayName $name -ErrorAction SilentlyContinue
}
New-NetFirewallRule -DisplayName "Breach LAN (UDP 25900)" -Direction Inbound -Action Allow -Protocol UDP -LocalPort 25900 -Profile Private,Domain | Out-Null
New-NetFirewallRule -DisplayName "Breach LAN (UDP 25900 out)" -Direction Outbound -Action Allow -Protocol UDP -RemotePort 25900 -Profile Private,Domain | Out-Null
Write-Host "Firewall rules added for UDP 25900 (Private and Domain networks)."
'@
Set-Content -Path (Join-Path $pkg "allow-lan-firewall.ps1") -Value $fw -Encoding ASCII

$readme = @'
BREACH - tactical shooter (Windows, OpenGL 3.3)
================================================

START
  Double-click Breach.exe. Keep Breach.exe, mw4_engine.dll and the assets folder together.
  Settings (sensitivity, FOV, volumes, key bindings, crosshair ...) are saved to breach.cfg
  next to Breach.exe; delete that file to reset everything.

DEFAULT CONTROLS (all rebindable in Settings > Controls)
  W A S D        move                 Mouse         look
  Shift          sprint               Left button   fire
  Ctrl / C       crouch               Right button  aim down sights
  Space          jump                 R             reload
  G              throw frag grenade   V             knife
  1-9, 0         select weapon        Q / wheel     next weapon
  Esc            pause menu           F11           fullscreen
  Tab            scoreboard (LAN)
  X              weapon quick menu    I  inspect weapon      B  cycle optic
  N              suppressor           H  foregrip            F  flashlight
  M24 sniper: wheel switches 4x / 8x, hold Shift to hold your breath.

MENU
  Play        solo match (mode, map, start weapon, difficulty)
  Extraction Mode  Blackwater Quarantine campaign, solo or LAN co-op
  Multiplayer host or join a LAN match (leave the address empty to auto-find a host)
  Settings    controls, audio, video, gameplay
  Keyboard: arrows or W/S select, A/D or arrows change, Enter confirm, Esc back. The mouse works too.

LAN PLAY / FIREWALL
  Breach uses UDP port 25900. The first time Windows asks, allow Breach.exe on Private networks,
  or run allow-lan-firewall.ps1 once as Administrator. Both PCs need the firewall rule.
  If auto-discovery finds nothing, type the host's IPv4 address in Multiplayer > Join.

COMMAND LINE (optional)
  --map 0-22  --mode 0-4  --extraction  --diff 0-3  --weapon 0-13  --quality 0-3  --net host|join  --ip <addr>
  --noscale  --scale 0.4-1.0  --mute  --menu

EXTRACTION
  Hold E at the field radio, terminals and caches. Follow the amber lamps.
  F toggles the flashlight; hold F near a downed teammate to revive.
  Clear three containment bosses, call rescue, defend, then board together.
  For LAN co-op, host with MODE: EXTRACTION MODE. All PCs need this same build.

THIRD-PARTY CONTENT AND LICENSES
  assets\extraction\ Poly Haven materials, CC0 1.0 (see assets\extraction\LICENSES.txt)
  assets\pbr\      ambientCG textures, CC0 1.0 public domain (see assets\pbr\LICENSES.txt)
  stb_image        public domain (Sean Barrett), compiled into the engine
  assets\sfx\      gun / footstep / explosion recordings from OpenGameArt, all CC0 (see assets\sfx\LICENSES.txt);
                   remaining sounds are synthesized at startup. Full list: CREDITS.md
  Enemy faces      emotion reference sheet (RAYAN NPC), assets\faces.png
  Breach logo and icon (assets\brand) are original artwork for this project.
'@
Set-Content -Path (Join-Path $pkg "README.txt") -Value $readme -Encoding ASCII

Write-Host "== zip"
Compress-Archive -Path $pkg -DestinationPath $zip -CompressionLevel Optimal
Remove-Item $stage -Recurse -Force

$files = Get-ChildItem $pkg -Recurse -File
$mb = [math]::Round((($files | Measure-Object Length -Sum).Sum) / 1MB, 1)
$zmb = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Host "Package: $pkg ($($files.Count) files, $mb MB) -> $zip ($zmb MB)"
