# Hunt and first-person handling validation

Current prop disguises, scanner rules and lifecycle fixes are documented in [Hunt prop refactor](hunt-prop-refactor.md). The dated results below are historical and do not validate the current build.

## Escaper late joins — 4 November 2026

The protocol-30 build in `build_hunt_join_review` fixes the old policy that automatically started Hunt with two players and made subsequent arrivals spectators. The host now admits newcomers as living escapers and grants their spawn, movement authority, health and finite equipment without replacing the Hunter or restarting the clock. Existing eliminated identities cannot be readmitted; completed rounds still wait for rematch.

The focused runs passed 182 Hunt gameplay checks, 129 Hunt world/audio checks and 46 real UDP checks, all with exit 0. The network fixture starts with two full game instances, joins a third during preparation and a fourth during the active hunt, and confirms one Hunter plus three living escapers on all four instances. The late escaper moves through host validation, fires a real host-resolved shot, spends ammunition, uses the Scout ability and receives repeated snapshots without equipment refills. The remaining revive, elimination, extraction and rematch scenarios pass. Five later transport peers also join as escapers, reaching the eight-player limit.

The final full runner passed all 35 suites: 3,691 logged PASS lines, zero failures, exit 0. Logs are `hunt-join-*.log` and `hunt-join-final-alltests.log`; the result JSON files record process exit codes. Engine SHA256: `F6A60C4569D35E2FEB89C4952E4FF965BC66109D9C8E1CD9CAEB7579907B7217`.

These are local game instances using real UDP sockets, not separate physical LAN computers. No manual graphical playtest was performed for this fix. Network connections still receive fresh participant IDs on reconnect; there is no persistent reconnect identity in the existing protocol.

## Original validation — 3 November 2026

Validated on Windows with the native C++17/OpenGL build on 3 November 2026. Rendering used Intel UHD Graphics 630. The final review build uses network protocol 26 and is produced by `build.ps1 -Out build_hunt_review`.

## Automated results

| Check | Result |
| --- | --- |
| Hunt rules and actual game integration | 124 passing checks |
| Hunt authored maps, supplies, world interactions and result staging | 61 passing checks |
| Hunt audio events, privacy and offline PCM output | 68 passing checks |
| First-person handling and scope geometry | 140 passing checks |
| Existing reload and weapon operations | 295 passing checks |
| Hunt real UDP session | 37 passing checks |
| General network transport | 71 passing checks |
| Full offline runner | All 31 suites passed; 3,378 passing assertions, zero failures |

The Hunt UDP test creates a host and two full game clients, then adds five transport peers to exercise a full eight-player roster. It checks startup roles, finite host-owned ammunition, real shot damage and armor, reloads, duplicate requests, rejected legacy damage claims, teleport correction, wall occlusion, downing, a held revive, permanent elimination, spectator keepalives, extraction victory, remote ready/map-vote requests, automatic rematching, reordered epoch transitions, fair Hunter rotation and late joining. The final additions verify matching host/client scan accuracy, privacy of another player's statistics, named extractors, round resets and hidden-Hunter music privacy. The scan fixture moves its target through real positive-time gameplay; zero-time draining had previously stopped the target and correctly produced a scan miss.

Audio regression checks render actual stereo samples without opening a sound device. They establish that every cue produces output, acknowledgements do not repeat, and hidden positions do not change tension. They are not a subjective listening review.

All twelve existing LAN regression suites were rerun with protocol 26 and passed, totaling 446 checks:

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

After the completion audit, recaptured Sandstorm, M134 and Bastion ready poses, Sandstorm/M134 ADS and Bastion reload. The torn scope rim is corrected, the sniper view remains clear, and the heavy ready poses cover less of the screen. Heavy reloads still have substantial stock coverage.

Eight scripted Hunt scenes use the real renderer, game state and combat functions with articulated visual proxies: armored Hunter, thermal, damage, Survivor, rescue, devices, extraction and Recon. The damage scene logs an actual host shot reducing a 20-HP Survivor into the 30-HP downed state, spending one round. The rescue and extraction captures show progress (66.1% and 35.2% at the logged frame), not completion. Completed revival and extraction are verified separately by the UDP test. Recon consumes one of two charges and displays its three-dimensional drone for a seven-second deployment.

Seven additional captures inspect both role introductions, an accepted EMP with its radius acknowledgement, Hunter victory, Survivor extraction victory, local defeat, and the full summary/map vote after the 5.5-second scene. The result fixtures deliberately establish the outcome to inspect presentation; they do not count as combat or extraction completion tests. Unretouched native examples: [Hunter result](images/hunt/result-hunter.png), [Survivor result](images/hunt/result-survivor.png).

## Timing history and limitations

The existing zombie T46 stress assertion requires every individual update to remain below 25 ms. The final combined run passed, with worst updates of 12.807, 3.525 and 16.892 ms on maps 0, 2 and 4. No enemies froze and corpse counts remained bounded.

Earlier runs failed intermittently. An isolated comparison reproduced this in the pre-Hunt executable: its worst updates were 27.678, 60.088 and 74.639 ms. The earlier Hunt executable recorded 38.816, 7.593 and 39.562 ms, with exactly the same per-map kill counts, bounded corpse counts and zero frozen enemies. Diagnostic-only thread-cycle sampling was added without changing the original interval or threshold. Some long wall-clock samples showed scheduling interference; other expensive AI updates consumed substantial CPU cycles.

The final pass does not prove the historical timing variability is resolved or establish a hard real-time guarantee. No threshold was weakened. Other presentation boundaries are listed in [Hunt mode](hunt-mode.md).
