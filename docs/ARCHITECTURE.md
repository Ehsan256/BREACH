# BREACH architecture

Native C++17 / OpenGL 3.3, Win32 + WGL, no engine dependency. `build.ps1` compiles every `src/*.cpp` except `host.cpp` into
`mw4_engine.dll` (export `MW4_Run`); `Breach.exe` (`host.cpp`) only loads the DLL and calls it.

## Source map (src/)

| Area | Files |
|---|---|
| Game object, enums, tables (`WEAPONS`, `MAP_NAMES`, `EnemyType`, `ZombieKind`) | `game.h` (everything shares one `Game` class) |
| Startup, window, main loop, `Game::run`, command line flags, `logLine` | `game_setup.cpp` |
| Per-frame update, input, weapons, pickups | `game_update.cpp`, `weapon_logic.cpp/.h` |
| Enemy AI, navigation | `game_ai.cpp`, `nav.cpp/.h` |
| Enemy types, boss, projectiles | `enemy_types.cpp/.h` |
| Zombie mode | `zombie.cpp`, `zombie_ext.cpp` |
| Levels | `game_level.cpp` (dispatch), `level_street/dock/desert/night/indoor.cpp`, `level_kit.*`, `level_props.cpp` |
| Collision and movement | `collision.cpp/.h`, `locomotion.cpp/.h` (replicable `LocoState`, tuning from `assets/tuning/movement.json`, Ctrl+F5 reloads; `--movetest`) |
| Rendering | `render.cpp/.h`, `game_render.cpp`, `game_shaders.h`, `tex_gen.cpp`, `gl_loader.*` |
| Models | `models.cpp`, `models_prims.h`, `models_operators.h`, `models_weapons.cpp` |
| First person weapon | `viewmodel.cpp` |
| HUD effects, menus | `hud_fx.*`, `menu.cpp` |
| UI foundation: theme and one scale rule, HUD context, projection, SDF text / icons | `ui/ui_theme.h`, `ui/hud_context.h`, `ui/ui_project.h`, `hud_layout.h`, `ui_atlas.cpp`, `ui_icons.cpp`; atlases baked by `tools/bake-ui.ps1` (run by `build.ps1`), icon sources in `assets/ui/icons` |
| Audio (synth plus `assets/sfx` samples) | `audio.cpp/.h` |
| Settings (`breach.cfg`, key bindings) | `settings.cpp/.h` |
| LAN networking (UDP 25900) | `net.cpp/.h`, `game_net.cpp` |
| Loadouts: saved classes (`armory.*`), mode policy and the one apply path (`loadout.*`: `loadoutPolicy`, `applyLoadout`) | `armory.cpp/.h`, `loadout.cpp/.h` |
| Crash log and memory log | `crash.cpp` |
| Headless tests | `collision_test.cpp`, `weapon_test.cpp`, `zombie_test.cpp`, `settings_test.cpp`, `stair_test.cpp`, `alltests.cpp` |

## Frame flow

`Game::run` -> `initApp` (window, GL, assets, `buildLevel`) -> loop { messages, `update(dt)`, `render()` }.
`buildLevel()` picks the map by `mapIndex` and fills `colliders`, props and navigation data.
The headless flags (`--reloadtest` etc.) return from `Game::run` before any window is created.

## Tests

`Breach.exe --alltests --mute` runs coltest, reloadtest, zombietest, settingstest and stairtest in one process and returns 0 only if
all pass (summary lines tagged `[alltests]` in `mw4.log`). Single suites: `--coltest --reloadtest --zombietest --settingstest --stairtest`
(`--coltest` alone opens the window; only `--alltests` runs it headless).
`Breach.exe` is a GUI exe: from PowerShell use `Start-Process -Wait -PassThru` to get the exit code.
New logic should come with a headless test line in the matching `*_test.cpp` (log `[tag] PASS name (detail)` or `FAIL`). `--alltests`
counts those lines and also requires at least one PASS per suite.

## How to add a weapon

1. `game.h`: raise `WEAPON_COUNT`, append a name to `WEAPON_SHORT`, append a `WeaponDef` row to `WEAPONS` (append only: the index is
   saved in `breach.cfg` as `primary` and sent over LAN). Arrays sized `WEAPON_COUNT` (`attMountP`, `attMuzzleP`, `attGripP`) grow with it.
2. `models_weapons.cpp`: write `buildMyGun(b)` and add a `case N:` to the weapon model switch (next to `case 9: buildDeagle`).
3. `viewmodel.cpp`: add the raise-time case (next to `case 9: return 0.14f`) and, for firearms, attachment mount points.
4. `audio.cpp`: map the weapon to a fire sound group (`rifle_`, `pistol_`, `shotgun_`, `smg_`) in the sound tuning.
5. `menu.cpp` weapon pickers read `WEAPONS[]`, so they update themselves. Check the number-key / X weapon menu layout still fits.
6. Tests: `weapon_test.cpp` loops over `WEAPON_COUNT`; run `--alltests`.
7. Bump `NET_PROTO` only if you change a packet layout (see below).

## How to add a map

1. `game.h`: add an id before `MAP_COUNT` in `MapId` and a name in `MAP_NAMES` (append only).
2. New `level_<name>.cpp` with `void Game::buildLevelMyMap()`; declare it in `game.h` next to `buildLevelDock()`. Use `level_kit.h` helpers
   for walls, floors, stairs and props; register every solid in `colliders`.
3. `game_level.cpp`, `Game::buildLevel()`: add `else if (mapIndex == MAP_MYMAP) buildLevelMyMap();`.
4. Set spawn points, enemy spawn / patrol points, lighting and sky in your builder like the existing maps do.
5. Tests: `stair_test.cpp` and `collision_test.cpp` iterate the maps; run `--alltests`.
6. Menus list maps from `MAP_NAMES`; LAN sends the map as an int, so no protocol change is needed.

## How to add an enemy type

Soldiers: add an id before `ET_COUNT` in `EnemyType` (append only), then set stats and behaviour in `enemy_types.cpp`
(`applyEnemyType` and the per-type hooks), the look in `models.cpp`, and the spawn weighting in the wave code (`game_ai.cpp`).
Zombies: add a `ZombieKind` before `ZK_COUNT` (append only; the kind is part of the LAN snapshot, so bump `NET_PROTO`), implement spawn
and behaviour in `zombie.cpp` / `zombie_ext.cpp`, and add cases to `zombie_test.cpp`.

## Network protocol versions

`NET_PROTO` in `net.h`. The host rejects a HELLO with a different number, and a client rejects a WELCOME with a different number
(`mw4.log`: "net: host protocol X != Y, refusing"). Bump it whenever a packet layout or an enum carried on the wire changes.

| NET_PROTO | Introduced by | Notes |
|---|---|---|
| 82 | Third-person body (cod/body) | `P` appends the owner's `LocoState` block (state, time, velocity, stance, tactical charge, gait phase, mantle / slide endpoints) and is sent at 30 Hz; operator bot `B` lines append `L` pitch, presentation flags / reload progress and the same block. Presentation only: it never grants movement, ammo or damage. Loadout descriptor (cod/netloadout): at spawn and on a grace swap the owner sends `MI LD epoch life req grace operator token` (both weapon builds, melee, lethal, tactical, field upgrade, perks, streaks); the host validates it against `loadoutPolicy`, answers everyone with `LD id epoch life req token` (reliable, repeated with the 0.5 s roster stats) and takes `MI R` perks / streaks from it. XP unlocks are not host-verifiable. |
| 84 | Overhaul merged with Ceiling Stalker | Combines the 82 wire changes (locomotion block, loadout descriptor) with the 83 Ceiling Stalker state (IF19). All peers must update. |
| 41 | Graphics arsenal branch | Includes main protocol 40 Hunt props/scans plus append-only arsenal IDs; HELLO/WELCOME require a matching ARSENAL count during staged production. |
| 42 | Arsenal storage expansion | 96-entry upgrade tables and three-word shop handoff ownership; preserves the Hunt and arsenal roster checks from 41. |
| 43 | Graphics arsenal merge | Main's form-bound Hunt prop rotation plus expanded arsenal ownership/upgrades and the staged roster guard. |
| 44 | Arsenal launcher identity | Authenticated source weapon in throwable state and expanded arsenal storage. |
| 45 | Main mode integration | Combines the 77-weapon roster/launcher identity with main's Juggernaut Relay and Rocket Riot state, objectives, blast impulses and destructible cover. Older 43/44 peers are refused. |
| 46 | Evolution rotations | Host selects 20/30/40 guns per rotation; lobby flags and Evolution snapshot carry the size. Two full-roster random rotations precede the final katana. |
| 47 | Combined graphics / Rocket Riot integration | Full-arsenal Evolution rotations plus main's shared Rocket Riot events, kill scoring and projectile rules. Rejects both older protocol families. |
| 44 | Specialty launcher identity | Authenticated firing weapon retained in throwable snapshots, exact launcher refunds and delayed blast credit; preserves expanded arsenal ownership and roster guards. |
| 3 | Plan 2 commit `7b5179b` | team power-ups (Q), drops (D), replicated enemy projectiles (E); HELLO/WELCOME carry the version |
| 7 | Blackwater Quarantine | campaign, creature and hazard snapshots |
| 8 | LAN synchronization | sequenced player motion and host-owned throwables |
| 9 | Combat and supply update | finite campaign ammo accounts, cumulative grants, corrections and support caches |
| 10 | Blackwater rescue | authoritative vitals, twenty-second rescue deadlines and finite medicine |
| 11 | Blackwater combat | attack events, toxic flights and emergency supply metadata |
| 12 | PvP combat polish | match/life-bound hits and spawns, authoritative PvP vitals and confirmed feedback |
| 13 | PvP recon drone | host-owned drone requests, life-bound scan events, acknowledgements and fourth PvP gadget |
| 14 | Held weapon presentation and katana cleave | P snapshots add validated handling flags, camo, reload phase/progress/shell count, action progress and shot counter; HP/HB accept an explicit cleave flag with host range, cone, cover, cooldown and deduplication checks |
| 15 | Radar uncertainty and drone inventory | three drones per life, four-second scans, revisioned charge acknowledgements and accepted request metadata |
| 19 | Air support | marker life tokens and authoritative strike snapshots |
| 20 | C130 gunship branch | GR requests, GS flight snapshots, GA acknowledgements, seated operator locks, red strike flag in TX |
| 21 | Armory and C130 integration | Combines validated active weapon builds and at-fire HP/HB configuration/life binding with C130 flight authority; refuses both incompatible protocol 20 branches |
| 22 | C130 rebalance | GS snapshots append authoritative remaining sorties; two sorties per life, two strikes each, and five times C130 damage |
| 23 | Aircraft defense | Host-owned AR requests, AS launcher snapshots and AM guided missiles; GS adds health, destruction, unique owner color and threat indicators; destroyed C130 stays disabled until match reset |
| 24 | Wooden Palace and Castel | PV adds two flag carrier IDs; PH adds accepted impact strength and headshot flag; WR/WS/WX carry authenticated hazard shots, host snapshots and deduplicated detonations |
| 30 | Evolution remix | Evolution PV snapshots append the shared shuffled-ladder seed and bounded combo, comeback and reward state; healing uses existing host-owned PH vitals |
| 33 | Zombie squad and trials | Bot snapshots include companion identity; match snapshots carry optional wave trial position, progress, time and reward generation. |
| 34 | Squad support and transport recovery | Authenticated resume credentials, reserved damageable bodies, squad/team support extension messages and frozen adaptive wave snapshots. Named reliable controls are distinct from nested envelopes. All LAN peers must use the same protocol. |
| 40 | Hunt disguise variety | Appended map-prop IDs, 32 authored fixture states per Hunt map and six match-owned Hunter scans. Older builds reject these expanded enums and limits, so every peer must update. |
| 41 | Hunt object rotation (current) | Form-bound absolute rotation input with independent ordering; existing HU yaw carries accepted angles. Every peer must update. |
| 96 | Death Race circuit | Death Race routes, hazards and crew equipment; vehicle snapshots append the fixed-width circuit suffix in `death_race_wire.cpp` (Hot Potato, hook/oil timers, slicks). |
| 97 | Dropkick | Sprint+jump+melee dropkick: presentation flag, host-validated kick damage/launch, stamina rules. |
| 98 | Dropkick knockdown + host setting; Death Race ammo/cooldown | `WP_KNOCKDOWN` pose, reliable `DK` knockdown arm, host DROPKICK OFF/NORMAL/HEAVY bits in `LCFG`. The Death Race circuit suffix also carries per-car launcher ammo and fair-reset cooldown (suffix 91 -> 97 chars), folded into 98 before it shipped rather than bumping again. |

| 100 | Mode cleanup + host config (current) | Search & Destroy / Castel / The Train removed (ids tombstoned, `pvpModeRemoved` gate); lobby `LCFG` appends the host-config `HC1:key=value,...` token (`src/host_config.h`, docs/host-config.md). |
| 99 | Flint-Knock pistol | Weapon id 87 appended after the arsenal batches (`WEAPON_COUNT` 88); self-knockback impulse and enemy shove are host-validated, older builds reject the new weapon id at the handshake. |

> Gap note: rows 85-95 were never recorded in this table and are not reconstructed here; `src/net.h` history is the source of truth for those bumps. Add a row for every future bump (CI checks the README protocol number against `net.h`).

Older numbers predate the version check in git history and are not supported.

## Crash and memory logs

`crash.cpp`: `Game::run` creates a `CrashScope` that installs `SetUnhandledExceptionFilter`. On a crash `breach_crash.log` (next to the
exe) gets the exception code, module + offset, memory use and the last 40 lines of `mw4.log`. It also logs `[mem] start` / `[mem] exit`
lines (working set and peaks) to `mw4.log`; compare them after a long run to spot leaks. No minidump is written (kept dependency free).

## Dedicated server, internet play, voice, lobby control (netx.*, voice.*, server.cpp, tools/rendezvous.cpp)

No `NET_PROTO` bump: every addition is a new message name that older peers ignore (`AUTH`, `KICK`, `LRDY`, `LVOT`, `LSTA`, `NM`, `VC`, `RV*`, `PUNCH`)
or an optional third token on `HELLO`. Tests: `Breach.exe --netxtest --mute` (also run at the end of `--nettest`).

**Dedicated server** `Breach.exe --server [--port N --map K --mode M --name X --maxplayers N --password P --rotation 0,3,5 --matchtime S --votetime S --rdv ip:port --pvp]`.
It runs the normal game simulation with a minimised window and no drawing (`render()` / `SwapBuffers` skipped, loop sleeps), so it still needs an
OpenGL driver but no monitor. The host seat is an idle player that respawns by itself. Console: status line every 30 s, commands on stdin
(`help`, `status`, `players`, `kick`, `ban`, `unban`, `bans`, `map`, `password`, `maxplayers`, `quit`). Config `server.cfg` (key=value, written with defaults on the
first run; CLI wins). Bans persist in `bans.txt`. After `matchtime` seconds a vote opens (clients: NumPad 1..9 pick a map of the rotation), then the host sends
`NM <map>` and rebuilds on the winner; clients rejoin automatically. `--console` gives a normal (listen) game the same admin commands from the terminal.

**Lobby control** (`NetLobbyCtl`, host side): password (`HELLO name proto [proof]`; a locked host answers `AUTH <nonce>`, the client answers with
`sha256(nonce:PASSWORD)` truncated to 128 bit; wrong proofs get `DENY password`, 8 wrong per minute per IP are ignored; passwords are case-insensitive),
`kick` / `ban` (`KICK K|B reason`, IP ban list), `LRDY` ready flags + countdown, `LVOT` votes, `LSTA` state broadcast 4x/s, team auto-balance on join, case-insensitive
unique names, host side `maxplayers`. The password is only a join gate: game packets are not encrypted.

**Prediction / lag compensation** (`NetPredict`, `NetLagHist`): `NetPredict` is the reusable client side predict + reconcile + smoothing module, validated by the
tests. The shipped game still uses client authoritative positions ("P" messages), so it is not wired to player movement yet. Lag compensation IS live: the host keeps 1 s of
position history per player and every client reported hit (`HP`) must lie near the shooter's aim line at the target's position rewound by RTT/2 + 100 ms (max 250 ms)
or at its current position; only blatant misses are refused.

**Internet play**: `tools/rendezvous.cpp` (built to `rendezvous.exe` by build.ps1) is a stateless UDP matchmaker: hosts `RVREG` every 10 s from their game socket,
clients `RVLIST` / `RVCON ip:port`, both get `RVPUNCH` and punch the NAT. Host: `--rdv ip:port` (or `rdv=` in server.cfg). Direct IP join works with the join page's address
box, `--ip A.B.C.D`. Port forwarding: forward UDP 25900 (or your `--port`) to the host PC, allow Breach in the firewall (`allow-lan-firewall.ps1`), give players your public IP.
Limits: hole punching needs full/restricted cone NAT; symmetric NAT (many mobile and corporate networks) will not work and there is no relay fallback, game traffic is never relayed.

**Voice** (`voice.*`): hold K (rebindable in Controls); T toggles thermal vision. F8 toggles ALL / TEAM, F9 mutes the last speaker. 8 kHz mono, IMA ADPCM, 40 ms frames of 163 bytes (~4.1 kB/s per talker),
`VC <ch> <seq> <base64> [src]` through the host, which rate limits to 25 frames/s (burst 8) and relays (team channel only to the speaker's team). Receive: per speaker
jitter buffer (2 frame prefill, reorder, duplicates, concealment) -> mixer -> `Audio::pushVoiceChat`.
