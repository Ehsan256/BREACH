param([string]$OutDir = "dist")
# Release packaging: clean build -> dist\Breach (Breach.exe, mw4_engine.dll, assets\, README.txt, firewall script) -> dist\Breach.zip
#   powershell -NoProfile -File package.ps1
# The package never contains shots\, build_*\, logs or breach.cfg.
$ErrorActionPreference = "Stop"

$root  = Split-Path -Parent $MyInvocation.MyCommand.Path
$dist  = [IO.Path]::GetFullPath((Join-Path $root $OutDir))
$workspace = [IO.Path]::GetFullPath($root).TrimEnd([char]92) + '\'
if (!$dist.StartsWith($workspace, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Package output must be a directory inside this workspace.'
}
$pkg   = Join-Path $dist "Breach"
$stage = Join-Path $dist "_build"        # compile output (objects, import lib, legacy MW4.exe) - not shipped
$zip   = Join-Path $dist "Breach.zip"

# Validate the final cleanup targets and their existing ancestors before any
# recursive delete. Refuse junctions so an output path cannot escape workspace.
function Assert-PackagePath([string]$Path) {
    $absolute = [IO.Path]::GetFullPath($Path)
    if (!$absolute.StartsWith($dist.TrimEnd([char]92) + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw "Cleanup target is outside package output: $absolute"
    }
    $ancestor = $absolute
    while ($ancestor.StartsWith($workspace, [StringComparison]::OrdinalIgnoreCase)) {
        if (Test-Path -LiteralPath $ancestor) {
            $item = Get-Item -LiteralPath $ancestor -Force
            if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Package path contains a junction or link: $ancestor" }
        }
        $ancestor = Split-Path -Parent $ancestor
    }
}
foreach ($p in @($stage, $pkg, $zip)) { Assert-PackagePath $p }
foreach ($p in @($stage, $pkg, $zip)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Recurse -Force } }
New-Item -ItemType Directory -Force -Path $dist | Out-Null

Write-Host "== clean build into $stage"
& powershell -NoProfile -File (Join-Path $root "build.ps1") -Out $stage -SkipOptionalMaps -Release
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
foreach ($d in @("brand", "pbr", "sfx", "operators", "extraction", "tuning")) {
    $src = Join-Path $root "assets\$d"
    if (Test-Path $src) { Copy-Item $src (Join-Path $assetsOut $d) -Recurse }
}
# UI atlases are baked by build.ps1 into the build output, not tracked in the repo.
Copy-Item -LiteralPath (Join-Path $stage 'assets/ui') -Destination (Join-Path $assetsOut 'ui') -Recurse
# Ship the tracked classic map and its sky needed by local Pool Day setup.
# Pool Day's locally converted third-party files are intentionally not packaged.
$dustSource = Join-Path $root 'assets/maps/dust2'
if (!(Test-Path -LiteralPath $dustSource -PathType Container)) { throw 'Tracked Dust II assets are missing.' }
$mapsOut = Join-Path $assetsOut 'maps'
New-Item -ItemType Directory -Force -Path $mapsOut | Out-Null
Copy-Item -LiteralPath $dustSource -Destination (Join-Path $mapsOut 'dust2') -Recurse
foreach ($file in @('install-pool-map.ps1', 'install-pool-map.bat', 'install-shipment-map.ps1', 'install-shipment-map.bat')) {
    Copy-Item -LiteralPath (Join-Path $root $file) -Destination $pkg
}
$repairTools = Join-Path $pkg 'tools'
New-Item -ItemType Directory -Force -Path $repairTools | Out-Null
foreach ($file in @('import_pool.py', 'import_dust2.py', 'import_shipment.js')) {
    Copy-Item -LiteralPath (Join-Path $root ('tools/' + $file)) -Destination $repairTools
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

POOL DAY MAP
  On EACH player's PC, double-click install-pool-map.bat in this folder, then restart Breach.
  First-time setup downloads the original map and prepares its tools locally; internet is required.
  No rebuild or Counter-Strike installation is needed. Existing valid map files are reused.
  Pool Day retains its original geometry and textures; the bundled Dust II sky is a background fallback.
  The third-party Pool Day map is installed locally rather than redistributed in this archive.
  Select Evolution (or another compatible PvP mode), then Map > Pool Day - Classic.

SHIPMENT - SOURCE MAP
  Optional: this map needs the Call of Duty mp_shipment Radiant map source archive.
  Put mp_shipment_map_source.rar in Downloads (or pass -Archive <file.rar>) and double-click
  install-shipment-map.bat in this folder, then restart Breach. It needs Node.js (nodejs.org)
  and uses the Windows tar tool to unpack the archive. Converted files stay local.
  The original CLAMP YARD map is separate and keeps the "shipment" map key.
  Select Team Deathmatch or Free For All, then Map > SHIPMENT - SOURCE.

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
Assert-PackagePath $stage
Remove-Item -LiteralPath $stage -Recurse -Force

$files = Get-ChildItem $pkg -Recurse -File
$mb = [math]::Round((($files | Measure-Object Length -Sum).Sum) / 1MB, 1)
$zmb = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Host "Package: $pkg ($($files.Count) files, $mb MB) -> $zip ($zmb MB)"
