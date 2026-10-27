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
| Collision and movement | `collision.cpp/.h` |
| Rendering | `render.cpp/.h`, `game_render.cpp`, `game_shaders.h`, `tex_gen.cpp`, `gl_loader.*` |
| Models | `models.cpp`, `models_prims.h`, `models_operators.h`, `models_weapons.cpp` |
| First person weapon | `viewmodel.cpp` |
| HUD effects, menus | `hud_fx.*`, `menu.cpp` |
| Audio (synth plus `assets/sfx` samples) | `audio.cpp/.h` |
| Settings (`breach.cfg`, key bindings) | `settings.cpp/.h` |
| LAN networking (UDP 25900) | `net.cpp/.h`, `game_net.cpp` |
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
| 3 | Plan 2 commit `7b5179b` (current) | team power-ups (Q), drops (D), replicated enemy projectiles (E); HELLO/WELCOME carry the version |

Older numbers predate the version check in git history and are not supported. Add a row for every future bump.

## Crash and memory logs

`crash.cpp`: `Game::run` creates a `CrashScope` that installs `SetUnhandledExceptionFilter`. On a crash `breach_crash.log` (next to the
exe) gets the exception code, module + offset, memory use and the last 40 lines of `mw4.log`. It also logs `[mem] start` / `[mem] exit`
lines (working set and peaks) to `mw4.log`; compare them after a long run to spot leaks. No minidump is written (kept dependency free).
