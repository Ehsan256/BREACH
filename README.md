# BREACH

Native C++17 / OpenGL 3.3 tactical shooter for Windows (Win32 + WGL, no engine dependency).
Solo survival / deathmatch / practice / zombie modes, plus LAN co-op over UDP (port 25900).
Architecture and how-to guides: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Asset licences: [CREDITS.md](CREDITS.md).
Menu navigation and shortcuts: [docs/menu.md](docs/menu.md).

If `git pull origin main` produces many conflicts after the history cleanup,
use the [one-time main recovery guide](docs/git-recovery.md). It preserves local
work and restores normal fast-forward pulls. New contributors can run
`repair-main.bat` on main to install the same local pull and push safeguards.

The [redesigned menus](docs/MENU_REDESIGN_2026_11.md) keep modes inside Play and
Multiplayer. Loadouts opens your kit first; Customize Weapon separates
attachments from appearance. Hover highlights only: click to select a change,
then **Save Changes** to keep it.

This working folder's delivered build is `build/Breach.exe`: 88 weapons
(`WEAPON_COUNT` in `src/weapon_roster.h`, including the Flint-Knock pistol).
Settings → Video includes **Display Mode** and
**Very Low**; **F11** or **Alt+Enter** switches fullscreen/windowed.
[Delivery cutoff and remaining graphics work](docs/GRAPHICS_REMAINING.md).

[Shotgun Knockout](docs/SHOTGUN_KNOCKOUT.md) adds a red-versus-blue RPG ball match in
**Thunderdome Stadium**. Select **Play → Game Mode → Shotgun Knockout**, choose your
team, then deploy with bots or host a LAN match. Goals score five points and
kills score one; bigger rocket jumps and all ten Rocket Riot events keep the
five-minute round moving. LAN players need matching rebuilt versions.

[Christmas Nightmare](docs/CHRISTMAS_NIGHTMARE.md) adds an enormous snowy escape
route: one Santa hunts from an autonomous reindeer sleigh while gingerbread
players sprint between shelters, throw snowballs to blur his view, and reach a
warm Christmas house. Everyone takes a Santa turn; individual points decide the
winner. Select **Play → Game Mode → Christmas Nightmare**, or host it over LAN.

Evolution hosts can choose **20, 30 or 40 guns per rotation** in
**Match Settings → Match** before deploying. Two random rotations draw from the
full gun roster, followed by the final Katana stage (41/61/81 stages total).

First-person [operator hands](docs/operator-hands.md) include distinct articulated
gloves and sleeves for Ghost, Price, Soap and Farah. The armored Juggernaut and
WWII soldiers use neutral service gloves. Meshes and materials ship with normal
builds; no Counter-Strike installation is needed for the hands.

[Movement and deployment loadouts](docs/SLIDE_AND_DEPLOY_LOADOUTS.md): **C** slides
from a grounded sprint, firing returns the gun to ready while running, and the
Armory has a denser collection and **/** name search. In modes with editable
loadouts, **L** opens the Armory while dead; **Esc** returns to spectating and
**Space** requests deployment. The default throwing knife is now **L** during
play. **X**, then **Q/E**, browses field weapons by category.

Squad support: tap **Mouse 3** to ping a visible threat/location, hold it to
request ammunition; the binding is editable in Controls. Teammate health,
downed status and rescue distance appear below the minimap. Brief transport
interruptions attempt authenticated reconnect in the running client, retaining
the existing vulnerable body and equipment. Explicit Leave revokes that reclaim.

Zombie and Survival use smooth per-wave damage calibration and bounded adaptive
wave budgets; purchased level-five damage is now double base damage. Zombie adds
seeded plated, fog and blackout encounters plus warned elites. Its green support
station offers a paid team sentry, repairs and team ammunition through **E**.
Details: [balance](docs/combat-balance.md), [Zombie support](docs/zombie-support.md),
[network validation](docs/multiplayer-validation.md).

Hold **P** for companion orders. The support station's Fieldwork page offers
barricades, arc traps, repair and clearance. Boss plates, interruptible windups
and destructible summon sources provide aimed counterplay. Cleared-wave
checkpoints preserve the local operator's depleted equipment and run progress;
the host can explicitly transfer a safe co-op lobby/intermission to another
connected player. See [companion tactics](docs/coop-tactics.md),
[checkpoints and recaps](docs/run-checkpoints.md),
[host transfer](docs/host-transfer.md), and [DShK controls](docs/dshk-overhaul.md).

Menu rebuild: choose a game mode directly, then choose a compatible map using
battlefield thumbnails. LAN players wait in the lobby until the host selects
Start Match. The host can edit match rules and manage PvP bots. Both peers need
network protocol **100**. Ordinary PvP respawn requires **Space** after the cooldown; **Y** on
the death screen opens the illustrated three-gadget selector. Save gadgets with
Enter, then press Space to return to the match. Hunt and round-based modes retain
their own life rules. Juggernaut Relay and Rocket Riot automatically respawn players after two seconds.

Controller death-screen controls are **A** to request respawn/select a gadget,
**X** to save the gadget kit, **Y** to open/cancel the picker, and **B** to cancel.
Gadget kits save with each Armory loadout (or the Arsenal fallback) and restore
on later deployments. Existing profile versions 1 and 2 migrate to version 3.
In supported team modes, **Match Settings > Teams** requests a host-approved
team change when Allow Team Switching is enabled; Hunt keeps its own team rules. Joining humans replace bots as needed to
respect the combined player limit. LAN supports up to 8 humans and 16 total
participants, subject to the host's configured limit.

## Build

Needs the w64devkit toolchain at `%USERPROFILE%\tools\w64devkit` (or `g++`/`windres` on PATH).
Double-click `build.bat` to install the toolchain if needed and build the game.
It calls `install-pool-map.bat` automatically before compiling, without an
extra keypress, and converts the `mp_shipment` Radiant source when that archive
is present locally. Friends only need to run `build.bat`; map setup failure stops
the build and reports an error.

    powershell -File build.ps1            # builds build\Breach.exe + build\mw4_engine.dll
    powershell -File build.ps1 -Out mybuild

Incremental builds reuse the output folder's `obj` cache: only changed/new C++
files and files depending on changed headers compile. An unchanged engine skips
linking; runtime assets already copy only when changed. Keep using the same
output folder and the same `-UsePch` option. Deleting `obj`, switching output
folders, changing compiler options or editing widely included headers can
require a larger rebuild.

This graphics working folder already has its compiler cache in `build_depth`.
Reuse it with:

    powershell -File build.ps1 -Out build_depth -UsePch

That updates `build_depth\Breach.exe`. The separately delivered `build` runtime
does not contain this compiler cache; building there for the first time needs
an initial full compile.

Both build commands install Pool Day locally when missing and copy runtime
assets into the output folder. First-time map setup requires internet access;
existing valid map files are reused. It uses the original map's embedded data
with the bundled Dust II sky as a background fallback, so no Counter-Strike
installation is needed. See [Pool Day setup](docs/pool-day-map.md) for original
sky import and asset details.

If an already built game says Pool Day must be installed, run
`install-pool-map.bat` on **each player's PC**, then restart the game. This
repairs and copies the map without recompiling. Developers can explicitly skip
optional setup with `build.ps1 -SkipOptionalMaps` or
`build.bat --skip-optional-maps`; that does not install missing map files.

**SHIPMENT - SOURCE** is the other optional local map: put
`mp_shipment_map_source.rar` in `Downloads` and run
`install-shipment-map.bat`. The archive carries Radiant brush work only, so the
installer extracts it with the Windows `tar` tool and converts it with
`node tools/import_shipment.js` into BREACH-native triangles, collision and
spawns. Converted files stay in git-ignored `assets/maps/mp_shipment/`, and the
map simply stays hidden when the archive is missing. See
[SHIPMENT - SOURCE](docs/shipment-source-map.md).

Run `build\Breach.exe` (keep its `assets\` folder beside the exe).
CI (`.github/workflows/ci.yml`) builds on Windows with MSYS2 g++ and runs `--alltests`.

## Game modes and maps

- Modes: Survival, Deathmatch, Practice, Zombie (rounds with shambler / runner / brute and special zombies, boss waves), **Extraction Mode**, and **Gauntlet** (seven-wave boss rush, solo or LAN co-op). Deathmatch offers 21 PvP modes: Team Deathmatch, Free-for-All, Domination, Kill Confirmed, Hardpoint, Evolution, World War 2, Hunt, Throwing Knives, Juggernaut Relay, Rocket Riot, Shotgun Knockout, Christmas Nightmare, Infection, Death Race, High Value Target, Skyfall, Prop Panic, Demolition Derby, Loot Run and Evolve! (see [docs/NEW_MODES.md](docs/NEW_MODES.md); each of the five newest has a default-ON host toggle). (Search & Destroy, Castel and The Train were removed; their maps stay playable in the surviving modes, and old favourites/recents/Quick Play ticks referencing them are dropped on load.)
- [Blackwater Quarantine](docs/extraction-mode.md): a seven-sector solo/LAN co-op horror campaign with nine creatures, three bosses, optional team caches and helicopter extraction. Launch with `--extraction` or the main menu entry. Hold E to operate mission terminals.
- [World War 2](docs/world-war-2.md): Allies versus Axis team PvP, six exclusive period weapons, faction uniforms and the Saint-Martin 1944 village map. Open **WORLD WAR 2** from the main menu, choose a faction and host or join a LAN match.
- [Wooden Palace](docs/wooden-palace.md): two opposing four-floor castles, sniper windows, traps and powder kegs (the Castel flag mode was removed; the map remains). Air strikes work in the courtyard only. The map supports the PvP modes, Survival, Zombie and Practice.
- [The Train](docs/THE_TRAIN.md): twelve moving carriages, roofs and catwalks (the Train objective mode was removed; the map remains for TDM/FFA/Infection and Practice, with offline bots and LAN teams).
- [Juggernaut Relay](docs/juggernaut-relay.md): choose **JUGGERNAUT RELAY** on the main menu, then select an arena and offline bots or a LAN lobby. Earn one point per second as the armored Juggernaut and 25 points for defeating the current owner; the highest personal score after five minutes wins. All 88 weapons and ten gadget choices are available. Challengers cooperate until the role changes; deaths have a two-second automatic respawn.
- [Rocket Riot](docs/rocket-riot.md): launcher-only free-for-all on **BLAST FOUNDRY**, with replenishing ammunition, rocket jumps and destructible wooden cover. Most kills after five minutes wins, with overtime for ties. Ten shared arena events include blackout, low gravity and rocket rain; normal RPG blasts reach 9 metres with unchanged damage. Supports offline bots and LAN lobbies.
- [Air support](docs/air-support.md): one purple-smoke marker per spawn, a four-second warning and a 10-metre bombardment zone. Available in supported PvP, WWII, Survival, Zombie, Practice and Extraction; excluded from Evolution and Rocket Riot.
- Maps: every battlefield is registered in `src/mapdef.cpp` and the menu lists the ones each mode can use (the original five — Blackout Street, Dockyard, Desert Outpost, Night Depot, Breach Tower — plus the mode arenas and imported maps below). No fixed map count is quoted here because the registry is the source of truth.
- [Pool Day - Classic](docs/pool-day-map.md): local import of Squall's original `fy_pool_day.bsp`, with original textures, pools and collision. Supports casual PvP, Evolution and practice. The build installs it on each PC; converted third-party map assets remain excluded from Git.
- [SHIPMENT - SOURCE](docs/shipment-source-map.md): the original Call of Duty `mp_shipment` Radiant brush source, converted locally into engine geometry and AABB collision (container lanes, walled yard). Supports Practice, Deathmatch, Team Deathmatch, Free For All, Kill Confirmed and Knives. The existing **CLAMP YARD** map keeps its own `shipment` key. Converted third-party map data stays excluded from Git.
- Difficulty: Recruit, Regular, Veteran, Elite. 88 weapons in the full roster (`WEAPON_COUNT`); the original number-key guns (M4A1, M134, M24, katana, SPAS, M320, MP7, AK47, Deagle) keep their stable slots.
- LAN co-op: host or join from the Multiplayer menu; both builds must have the same network protocol version (see docs).
- [LAN synchronization](docs/lan-synchronization.md): buffered teammate movement, host-owned grenades/flashbangs/smoke/M320 rounds, and an optional **F4** diagnostics overlay. All peers need matching builds; the current protocol is **100**.
  Allow UDP 25900 through the firewall (`allow-lan-firewall.ps1`, run once as admin).

## Controls (defaults, rebindable in Settings > Controls)

| Key | Action | Key | Action |
|---|---|---|---|
| W A S D | move | Mouse | look |
| Shift | sprint | Left button | fire |
| Ctrl / C | crouch | Right button | aim down sights |
| Space | jump | R | reload |
| G | frag grenade | V | knife stab / slash (katana cut) |
| Shift + Space + V (airborne) | dropkick: launches + knocks down enemies, costs half your stamina (host setting OFF/NORMAL/HEAVY) | | |
| 1-9, 0 | select weapon | Q / wheel | quick swap / next weapon |
| X | weapon quick menu | I | inspect weapon |
| B | cycle optic | N | suppressor on / off |
| H | foregrip on / off | F | flashlight / hold to operate Train controls |
| T | unlimited thermal vision on / off | K (hold) | push-to-talk |
| Esc | pause / back | F11 | fullscreen |
| Tab | scoreboard (LAN) | | |

## Useful flags

`--demo --mute --shot <png> --frames N --map 0-4 --weapon 0-9 --quality 0-2 --net host|join --ip <addr>`

Screenshot hooks: `MW4_MENUPAGE=page,tab,row` (pages: 0 home, 1 solo setup, 2 host setup, 3 settings,
4 Armory, 5 Join, 6 modes, 7 Profile, 8 multiplayer, 9 maps; settings tabs: 0 Controls,
1 Audio, 2 Video, 3 Gameplay, 4 Viewmodel, 5 HUD), `MW4_MENUANG=<rad>` (menu camera sweep),
`MW4_PAUSE=1|2` (pause menu / pause settings), `MW4_SHOTLOAD=1` (loading card).

## Tests

Headless, no window, no GPU needed:

    Breach.exe --alltests --mute          # all suites, one exit code (0 = pass); summary lines tagged [alltests] in mw4.log
    Breach.exe --reloadtest --mute        # weapons / reload / ammo / attachments
    Breach.exe --zombietest --mute        # zombie mode, power-ups, LAN encode / decode
    Breach.exe --settingstest --mute      # breach.cfg and key bindings
    Breach.exe --stairtest --mute         # stairs and landings on every map
    Breach.exe --maptest --mute           # map bounds, spawn clearance/reachability and PvP layouts
    Breach.exe --shipment-source-test --mute # imported mp_shipment colliders, starts, lanes and walls
    Breach.exe --menu-test --mute         # navigation, safe activation, scrolling and responsive menu targets
    Breach.exe --ww2-test --mute          # WWII loadouts, faction restrictions, weapons, map and round lifecycle
    Breach.exe --ww2-nettest --mute       # real loopback UDP combat with all six WWII weapons
    Breach.exe --juggernaut-test --mute   # scoring, ownership, respawns, complete arsenal and bounded snapshots
    Breach.exe --juggernaut-game-test --mute # runtime health, equipment and role-transfer integration
    Breach.exe --juggernaut-nettest --mute # real localhost UDP role, health, late-join and respawn synchronization
    Breach.exe --rocket-riot-test --mute # zone scoring, overtime, respawns and bounded mode snapshots
    Breach.exe --rocket-riot-game-test --mute # launcher damage, rocket jumping and offline bot gameplay
    Breach.exe --rocket-riot-arena-test --mute # roof routes, physical cover and destructible geometry
    Breach.exe --rocket-riot-nettest --mute # real localhost UDP objectives, blasts, cover and late joins
    Breach.exe --native-polish-test --mute # mesh/material audit, portrait mapping and mode regressions
    Breach.exe --experience-test --mute  # held weapons, Practice, field contracts, all-map supply placement and offline bots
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
The package includes tracked Dust II assets and standalone Pool Day and
SHIPMENT - SOURCE repair installers. Their locally converted files are excluded;
each player runs `install-pool-map.bat` (and, with the map source archive,
`install-shipment-map.bat`) from the extracted game folder before joining those
maps.

See [combat balance and Blackwater supplies](docs/combat-balance.md) for weapon roles, wave milestones, finite ammunition and the articulated first-person arms.

## Network protocol version

Current `NET_PROTO` is 101 (`src/net.h`): mutators + Chaos Playlist (host-selected, default-on master toggle; see [mutators](docs/MUTATORS.md)) on top of mode cleanup (Search & Destroy / Castel / The Train removed) plus the host-config `HC1` toggle token on the lobby `LCFG` line (see [host config](docs/host-config.md)), on top of the 88-weapon arsenal and authenticated launcher identity. Rocket Riot adds host-owned moving zones, launcher knockback and destructible cover. Juggernaut Relay includes host-owned role transfers, individual survival/takedown points and same-life armor grants. Hunt includes 24 map-prop disguises, continuous object rotation with RMB and mouse, and six Hunter scans per match; all players need the updated build. Lobby configuration, PvP bot identity, Zombie companions, wave trials, squad support and authenticated transport recovery are synchronized by the host. A host and client with different numbers refuse each other and log the reason in `mw4.log`.
The version table and bump rules are in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

See [PvP combat polish](docs/pvp-combat-polish.md) for two-second respawns, approximate enemy regions and a nearby-threat ring on the minimap, confirmed elimination feedback, 2.5x frag damage and three recon drones per life. Cycle gadgets with **Y**, then hold and release **G** to reveal exact enemy positions for four seconds.

C130 gunship support is available in supported gadget modes; Evolution, Hunt, Knives and Rocket Riot exclude it. Select **C130** with **Y**, press **G** to link, aim with the mouse and use **LMB** for each of two strikes. **RMB** or the wheel changes optical zoom; **Y** leaves the aircraft camera. Two sorties are issued per respawn. Red smoke warns everyone before the bombardment: its damage is five times the original C130 damage (475 against players), and it can kill teammates and the caller with one exposed hit. The seated operator remains vulnerable on the ground. See [WWII and support details](docs/world-war-2.md).

To counter aircraft, select **ANTI-AIR** with **Y**, equip with **G**, hold **RMB** on an aircraft to lock, and fire with **LMB**. Each life has three missiles; two hits destroy a C130. Each owner has a distinct aircraft color. The operator receives lock and incoming-missile warnings plus an airframe-health display. A destroyed aircraft leaves its owner's C130 gadget **BROKEN** for the rest of the match, including respawns. Starting a new match restores it. Friendly aircraft can also be shot down.

## Assets and licences

- `assets/sfx/` - recorded sound effects from OpenGameArt, all CC0 (`assets/sfx/LICENSES.txt`); the remaining sounds are synthesized at startup.
- `assets/extraction/audio/` - three CC0 recordings from OpenGameArt, mixed dynamically for Blackwater exploration, threats, bosses and evacuation (`LICENSES.txt` and `sources.json`).
- `assets/pbr/` - ambientCG textures, CC0 (`assets/pbr/LICENSES.txt`).
- `src/stb_image.h` - public domain (Sean Barrett).
- `assets/brand/` - Breach logo and icon (original artwork).
- `assets/faces.png`, `assets/operators/operators.png` - provenance still to be confirmed, see [CREDITS.md](CREDITS.md).

Blackwater rescue rules, controls and configurable medical supplies: [rescue and healing](docs/blackwater-rescue.md).


## OpenGL quality audit

The native quality pass validates all 24 registered maps and writes `build/map-material-audit.csv`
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
- **Field contracts** rotate every third solo Survival wave, starting at wave 2:
  - **Hold Supply** (waves 2, 8, ...): stay within 3 m for 12 uncontested seconds;
    earn **+150**, ammunition and up to 15 health. Hold progress survives retreating.
  - **Scavenger Run** (waves 5, 11, ...): recover three marked caches in sequence by
    standing within 1.5 m for 0.75 uninterrupted seconds each. Finish for **+250**,
    ammunition, up to 15 health and 25 armor, capped at normal limits.
  - Nearby enemies in the same room contest recovery. Walls and separate floors
    prevent remote captures or contests. Field cases, direction/distance labels,
    a countdown and a progress bar identify the current objective; **F2** explains it.
  - Contracts expire after 60 seconds or on wave clear and never delay the next wave.
    Locations are clearance/hazard checked and connected by complete navigation routes;
    cramped areas fall back to a hold contract when three distinct stops cannot fit.

- **Zombie wave trials** rotate relay holds, supply recovery and runner surges
  between boss rounds. They are optional, share progress in co-op, and award the
  squad ammunition and up to 35 health. Their timer, progress and destination are
  visible on the HUD and minimap. Zombie uses these trials instead of solo contracts.
  The host can add friendly AI teammates in Match Settings; downed allies return
  next round, and new humans take priority over bots when the roster fills.

Supply drops now use each map's actual bounds, reachable floor heights and nearby
positions, including Dust II's distant A/B sites. Offline grenades sweep against
imported walls instead of passing through them. Spent casings settle on elevated
floors rather than falling through any floor above 3 m.

New function-key shortcuts defer to custom gameplay bindings. Existing Settings
provide HUD scale/opacity, camera-effects strength, crosshair options, remapping and
hold/toggle controls. Grenade warnings and objective labels use shapes and words as
well as color. LAN play requires the current network protocol **100** on every PC; older builds are refused at the handshake.

Hitscan bullets and the weapon wall-clearance probe now intersect the visible
level triangles rather than broad walking boxes. Clear railing gaps and absent
rounded/rotated prop corners are shootable; actual posts, walls and vehicle bodies
remain solid. Authored shoot-through panes/fences and water surfaces retain their
policies. Movement and navigation continue to use their physical hulls.

Civilian vehicles have real side-window and windscreen apertures, including
wrecks, while roofs, pillars, bodywork, and APC armour remain solid. Open-frame
building windows reveal their interiors. The Street pickup sits fully on the
road; Blackwater's truck growth follows the vehicle's rotation and clears its cab.

Latest-main map-only validation: **20/20 suites**, **140/140 ballistic checks**,
and **304/304 map checks**, covering all **25 maps**, including WWII. Logs are in
`C:\Users\CNE\mw4-openings-current-worktree\build_openings_current`.
The separate Old Quarter 68.3 m sightline check is a reproduced pre-existing issue.

## Armory and Gunsmith

Open **ARMORY** from the main or pause menu. Browse eight categories, inspect
the actual weapon model, configure seven attachment slots, and select independent
skins and charms. Saving a primary or secondary also activates that named
loadout for the next deployment. Assign the selected gun to any number key in
Armory; assignments swap and persist, and the selection wheel follows that order.
RPG defaults to **0**. Three initial slots expand to twelve; existing XP and legacy
classes migrate with a version-1 profile backup.

Changes apply at deployment/respawn. WWII faction arsenals, Evolution's ladder,
and Extraction's supply rules retain precedence. Multiplayer requires protocol
**100** on every peer.

Controls, source architecture, persistence, extension instructions, and feature
limitations: [docs/armory.md](docs/armory.md).

Armory validation: **21/21 regression suites**, **477 focused Armory checks**,
and **27 visually reviewed GPU captures** at 1280x720, 1920x1080, and 1024x768.
The integrated build also passes all 25 maps and 140 ballistic-cover checks.
All **nine dedicated network suites** passed on the final linked build.
The verified runtime is installed in `C:\Users\CNE\mw4-opengl-improvements\build`;
binary-backup and checksum details are in the Armory documentation.

For a direct launch, use `Breach.exe --play --mode 2` for Practice, or
`Breach.exe --play --mode 1 --map 8` for an offline competitive match.

Map/contract pass validation: **18/18 regression suites**, **280/280 map checks**,
**29/29 focused Dust II checks** and **47/47 contract/supply checks** passed. The
three new Dust II regressions failed against the original implementation first.
Supply placement was checked across all 24 registered maps. Logs are in
`build_contracts_checks/{alltests,maptest}.log`; contract HUD/case renders at
1280x720 and 1920x1080 are in `build_contracts_verify/`. Screenshot captures used
an isolated Win32 desktop, without opening game windows on the user's desktop.

Earlier network validation recorded 40/40 real loopback PvP checks and three
five-minute zombie stress runs with no frozen walkers. Those runs were not
repeated for this pass; physical two-PC LAN and human balance playtests remain
outside this automated validation.
