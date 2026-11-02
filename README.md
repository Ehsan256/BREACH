# BREACH

Native C++17 / OpenGL 3.3 tactical shooter for Windows (Win32 + WGL, no engine dependency).
Solo survival / deathmatch / practice / zombie modes, plus LAN co-op over UDP (port 25900).
Architecture and how-to guides: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Asset licences: [CREDITS.md](CREDITS.md).

## Build

Needs the w64devkit toolchain at `%USERPROFILE%\tools\w64devkit` (or `g++`/`windres` on PATH).

    powershell -File build.ps1            # builds build\Breach.exe + build\mw4_engine.dll
    powershell -File build.ps1 -Out mybuild

Run `build\Breach.exe` (keep `assets\` next to or one level above the exe).
CI (`.github/workflows/ci.yml`) builds on Windows with MSYS2 g++ and runs `--alltests`.

## Game modes and maps

- Modes: Survival, Deathmatch, Practice, Zombie (rounds with shambler / runner / brute and special zombies, boss waves), and **Extraction Mode**.
- [Blackwater Quarantine](docs/extraction-mode.md): a seven-sector solo/LAN co-op horror campaign with nine creatures, three bosses, optional team caches and helicopter extraction. Launch with `--extraction` or the main menu entry. Hold E to operate mission terminals.
- [World War 2](docs/world-war-2.md): Allies versus Axis team PvP, six exclusive period weapons, faction uniforms and the Saint-Martin 1944 village map. Open **WORLD WAR 2** from the main menu, choose a faction and host or join a LAN match.
- [Air support](docs/air-support.md): one purple-smoke marker per spawn, a four-second warning and a 10-metre bombardment zone. Available in PvP, WWII, Survival, Zombie, Practice and Extraction; excluded from Evolution.
- Maps: Blackout Street, Dockyard, Desert Outpost, Night Depot, Breach Tower.
- Difficulty: Recruit, Regular, Veteran, Elite. Ten weapons (M4A1, G22, M134, M24, katana, SPAS, M320, MP7, AK47, Deagle).
- LAN co-op: host or join from the Multiplayer menu; both builds must have the same network protocol version (see docs).
- [LAN synchronization](docs/lan-synchronization.md): buffered teammate movement, host-owned grenades/flashbangs/smoke/M320 rounds, and an optional **F4** diagnostics overlay. All peers need protocol **18**.
  Allow UDP 25900 through the firewall (`allow-lan-firewall.ps1`, run once as admin).

## Controls (defaults, rebindable in Settings > Controls)

| Key | Action | Key | Action |
|---|---|---|---|
| W A S D | move | Mouse | look |
| Shift | sprint | Left button | fire |
| Ctrl / C | crouch | Right button | aim down sights |
| Space | jump | R | reload |
| G | frag grenade | V | knife stab / slash (katana cut) |
| 1-9, 0 | select weapon | Q / wheel | quick swap / next weapon |
| X | weapon quick menu | I | inspect weapon |
| B | cycle optic | N | suppressor on / off |
| H | foregrip on / off | F | flashlight (not rebindable) |
| Esc | pause / back | F11 | fullscreen |
| Tab | scoreboard (LAN) | | |

## Useful flags

`--demo --mute --shot <png> --frames N --map 0-4 --weapon 0-9 --quality 0-2 --net host|join --ip <addr>`

Screenshot hooks: `MW4_MENUPAGE=page,tab,row` (page 0 main, 1 play, 2 multiplayer, 3 settings), `MW4_MENUANG=<rad>` (menu camera sweep),
`MW4_PAUSE=1|2` (pause menu / pause settings), `MW4_SHOTLOAD=1` (loading card).

## Tests

Headless, no window, no GPU needed:

    Breach.exe --alltests --mute          # all suites, one exit code (0 = pass); summary lines tagged [alltests] in mw4.log
    Breach.exe --reloadtest --mute        # weapons / reload / ammo / attachments
    Breach.exe --zombietest --mute        # zombie mode, power-ups, LAN encode / decode
    Breach.exe --settingstest --mute      # breach.cfg and key bindings
    Breach.exe --stairtest --mute         # stairs and landings on every map
    Breach.exe --maptest --mute           # map bounds, spawn clearance/reachability and PvP layouts
    Breach.exe --ww2-test --mute          # WWII loadouts, faction restrictions, weapons, map and round lifecycle
    Breach.exe --ww2-nettest --mute       # real loopback UDP combat with all six WWII weapons
    Breach.exe --native-polish-test --mute # mesh/material audit, portrait mapping and mode regressions
    Breach.exe --experience-test --mute  # held weapons, handling snapshots, Practice, hold objectives and offline bots
    Breach.exe --ballistic-cover-test --mute # visible cover, railing gaps, rotated props, glass/fences and water
    Breach.exe --katana-dash-test --mute # power cleave, stamina, cooldown, cover and physical dash

`--coltest` (collision) is included in `--alltests`; on its own it opens a window. Results go to `mw4.log` next to the exe.
Breach.exe is a GUI program, so from PowerShell use `Start-Process -Wait -PassThru` to read the exit code.

## Logs, crashes and memory

`mw4.log` next to the exe holds the run log, including `[mem]` lines with working set / peak memory at start and exit.
After a crash, `breach_crash.log` has the exception address and the last log lines; attach it to bug reports.

## Settings and release package

Humanoid enemies use anatomical head and uniform geometry, with the supplied 20-card face sheet projected onto the face. The portrait crops are registered per card, including rotated poses; Blackwater creatures keep their own surfaces. Operators add character-specific anatomical heads, surface textures, tailored proportions, and separate modeled headgear. Runtime assets live under `assets/operators/`; keep that directory in the package. Asset provenance and the export workflow are documented in `assets/operators/ASSET_SOURCES.md`.

Settings (sensitivity, FOV, volumes, quality, crosshair, key bindings, damage numbers, auto reload) live in `breach.cfg` next to the exe
(`key=value`, saved from the in-game Settings menu; delete it to reset). Code reads them through the global `g_set` (`src/settings.h`).
Choose Ghost, Captain Price, Soap, or Farah from **Settings > Gameplay > Multiplayer Character** or the multiplayer lobby's **Character** row;
the choice is shared with LAN players and changes appearance only.
`powershell -File package.ps1` makes a clean build and writes `dist\Breach\` + `dist\Breach.zip` (exe, dll, assets, README.txt, CREDITS.md, firewall script).

See [combat balance and Blackwater supplies](docs/combat-balance.md) for weapon roles, wave milestones, finite ammunition and the articulated first-person arms.

## Network protocol version

Current `NET_PROTO` is 20 (`src/net.h`). A host and client with different numbers refuse each other and log the reason in `mw4.log`.
The version table and bump rules are in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

See [PvP combat polish](docs/pvp-combat-polish.md) for two-second respawns, approximate enemy regions and a nearby-threat ring on the minimap, confirmed elimination feedback, 2.5x frag damage and three recon drones per life. Cycle gadgets with **Y**, then hold and release **G** to reveal exact enemy positions for four seconds.

C130 gunship support is available beside the other gadgets in every mode except Evolution. Select **C130** with **Y**, press **G** to link, aim with the mouse and use **LMB** for each of three strikes. **RMB** or the wheel changes optical zoom; **Y** leaves the aircraft camera. One sortie is issued per respawn. Red smoke warns everyone before the bombardment: it can hit teammates and the caller. The seated operator remains vulnerable on the ground. See [WWII and support details](docs/world-war-2.md).

## Assets and licences

- `assets/sfx/` - recorded sound effects from OpenGameArt, all CC0 (`assets/sfx/LICENSES.txt`); the remaining sounds are synthesized at startup.
- `assets/extraction/audio/` - three CC0 recordings from OpenGameArt, mixed dynamically for Blackwater exploration, threats, bosses and evacuation (`LICENSES.txt` and `sources.json`).
- `assets/pbr/` - ambientCG textures, CC0 (`assets/pbr/LICENSES.txt`).
- `src/stb_image.h` - public domain (Sean Barrett).
- `assets/brand/` - Breach logo and icon (original artwork).
- `assets/faces.png`, `assets/operators/operators.png` - provenance still to be confirmed, see [CREDITS.md](CREDITS.md).

Blackwater rescue rules, controls and configurable medical supplies: [rescue and healing](docs/blackwater-rescue.md).


## OpenGL quality audit

The native quality pass validates all 23 maps and writes `build/map-material-audit.csv`
from `--native-polish-test` (also included in `--alltests`). The report covers every
world material group: finite positions/normals/UVs, valid indices, nondegenerate
triangles, matching face winding, and noncollapsed UVs. Spawn reachability and
clearance remain separate `--maptest` and `--stairtest` checks. These are structural
checks, not a substitute for inspecting every room and combat route in game.

The checked-in [material audit](docs/maps/native-material-audit.csv) records this
pass: 23 maps, 161 material groups, and zero invalid, degenerate, reversed or
unmapped triangles. Validation passed all 17 regression suites (including 67 native
polish checks) and all 274 map checks. The native polish suite also checks every
navigation layer against the physical walker hull; these checks do not replace
human playtesting or testing larger enemy bodies.

Adjoining wall/floor texture coordinates now line up in world space; surface sounds
respect floor height; vehicle cab/cargo collision rotates with the vehicle. Street
sidewalks/kerbs have matching stepped collision. Background windows face outward
and include shallow modeled sills.

Selecting Survival, Zombie or Practice on a map with PvP rules now retains the chosen
mode. Competitive submodes are offered under Deathmatch. Offline Practice supplies
unlimited reserve ammunition while preserving magazines/reloads. Survival wave
rewards resupply all ammo-based weapon families within their normal caps.
See [combat balance](docs/combat-balance.md) for further mode-specific priorities.

## Player experience controls

- **F2** opens the field guide, using your current movement/combat key bindings.
- **Katana + right click** (your Aim binding): a 3.5 m power dash and frontal cleave
  for 220 base damage, 20% stamina and a five-second cooldown. Each enemy can be
  struck once per dash. Solid cover, ledges, teammates and spawn protection remain
  effective; LAN hosts validate area hits and cooldowns.
- Offline **Practice**: **F6** cycles 5/10/20/30/50 m, **F7** toggles moving targets,
  **F10** toggles armor, and **F12** places a target along your facing direction and
  resets the accuracy/recoil report. Blocked lanes are refused. Training targets
  grant no XP or loot; shotgun accuracy counts trigger pulls rather than pellets.
- Offline Deathmatch setup offers **OFFLINE BOTS (0–7)**. Bots share the match's
  health, armor, respawn, protection and score rules, and pursue mode objectives.
  LAN games retain the human roster.
- Every third solo Survival/Zombie wave beginning with wave 2 may offer a reachable
  optional supply point. Hold it uncontested for 12 seconds for +150 and resupply.
  Ignoring it never stops wave progression; it expires when the wave clears.

New function-key shortcuts defer to custom gameplay bindings. Existing Settings
provide HUD scale/opacity, camera-effects strength, crosshair options, remapping and
hold/toggle controls. Grenade warnings and objective labels use shapes and words as
well as color. LAN weapon presentation requires protocol **15** on every PC.

Hitscan bullets and the weapon wall-clearance probe now intersect the visible
level triangles rather than broad walking boxes. Clear railing gaps and absent
rounded/rotated prop corners are shootable; actual posts, walls and vehicle bodies
remain solid. Authored shoot-through panes/fences and water surfaces retain their
policies. Movement and navigation continue to use their physical hulls.

For a direct launch, use `Breach.exe --play --mode 2` for Practice, or
`Breach.exe --play --mode 1 --map 8` for an offline competitive match.

Current experience build validation: **18/18 regression suites**, **274/274 map
checks**, and **40/40 real loopback PvP network checks** passed. Focused coverage
includes 19 visible-cover checks, 33 katana gameplay checks, 25 katana network
checks and integrated bot objectives. The three five-minute zombie stress runs
finished with no frozen walkers. Physical two-PC LAN and human balance playtests
remain outside this automated validation.
