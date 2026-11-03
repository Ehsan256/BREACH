# Hunt and first-person handling validation

Validated on Windows with the native C++17/OpenGL build on 3 November 2026. Rendering used Intel UHD Graphics 630. The review executable is produced by `build.ps1 -Out build_hunt_review`.

## Automated results

| Check | Result |
| --- | --- |
| Hunt rules and actual game integration | 112 passing checks |
| Hunt authored maps, supplies and world interactions | 56 passing checks |
| First-person handling | 137 passing checks |
| Existing reload and weapon operations | 295 passing checks |
| Hunt real UDP session | 31 passing checks |
| General network transport | 71 passing checks |
| Full offline runner | 30 of 31 suites passed; 3,289 passing assertions, one zombie timing assertion failed |

The Hunt UDP test creates a host and two full game clients, then adds five transport peers to exercise a full eight-player roster. It checks startup roles, finite host-owned ammunition, real shot damage and armor, reloads, duplicate requests, rejected legacy damage claims, teleport correction, wall occlusion, downing, a held revive, permanent elimination, spectator keepalives, extraction victory, remote ready/map-vote requests, automatic rematching, reordered epoch transitions, fair Hunter rotation and late joining.

Existing LAN regression suites also passed:

| Suite | Passing checks |
| --- | ---: |
| PvP | 46 |
| PvP results and rematches | 25 |
| PvP drones | 36 |
| Evolution | 51 |
| WWII | 20 |
| Air support | 25 |
| C130 | 38 |
| Anti-air | 39 |
| Castel | 20 |
| Palace hazards | 21 |
| Extraction campaign/ammunition | 103 |
| Extraction combat | 22 |

These sessions used actual UDP sockets on one PC. They do not establish behavior across separate physical machines or replace a human LAN playtest.

## Native renderer checks

Captured all twenty weapons in the gameplay camera, plus M4/G22 aiming, M4 sprinting, M320/Bastion reloads and the Kar98 bolt action. The all-weapon numerical tests cover M4, G22, M134, M24, Katana, SPAS-12, M320, MP7, AK-47, Deagle, Spectre, Bastion, Thunder, Sandstorm, Garand, Thompson, M1911, Kar98, MP40 and P38. See [before/after screenshots and handling details](first-person-handling.md).

Eight scripted Hunt scenes use the real renderer, game state and combat functions with articulated visual proxies: armored Hunter, thermal, damage, Survivor, rescue, devices, extraction and Recon. The damage scene logs an actual host shot reducing a 20-HP Survivor into the 30-HP downed state, spending one round. The rescue and extraction captures show progress (66.1% and 35.2% at the logged frame), not completion. Completed revival and extraction are verified separately by the UDP test. Recon consumes one of two charges and displays its three-dimensional drone for a seven-second deployment.

## Remaining timing issue

The existing zombie T46 stress assertion requires every individual update to remain below 25 ms. The final combined run recorded a 37.267 ms worst update on map 4. No functional zombie assertion failed.

An isolated comparison also reproduced this issue in the pre-Hunt executable: its worst updates were 27.678, 60.088 and 74.639 ms. The new executable recorded 38.816, 7.593 and 39.562 ms, with exactly the same per-map kill counts, bounded corpse counts and zero frozen enemies. Diagnostic-only thread-cycle sampling was added without changing the original interval or threshold. The slowest wall-clock samples do not coincide with the highest thread-cycle counts; scheduling interference is evident, although these measurements do not establish a hard real-time guarantee.

The performance assertion remains unresolved and has not been weakened or reported as passing. Other presentation boundaries are listed in [Hunt mode](hunt-mode.md).
