# AC-130 validation — 3 November 2026

The Windows C++17/OpenGL build completed in `build_ac130_review`. Native captures use Intel UHD Graphics 630 on an Intel Core i5-9600K. Network protocol is 27.

The delivery engine SHA-256 is `92EF0429CDA9B00BA1734544EF674F0C02C99B82DBF6B43C9757ED1B197434FA`. The broad regression run and fourteen single-strike screenshots used `B31E660D939DD369AFA3196451972DBFDEC7F9842C692B2DCB09D7757EC436FE`. Subsequent C++ changes are limited to the Castel test fixture's spawn-readiness check and the multiple-strike HUD priority correction described below. Combat, networking and audio behavior are identical. The capture helper's operational deadline was also increased from 60 to 120 seconds after GPU contention caused timeouts; simulation, graphics quality and capture assertions were retained.

## Functional and regression results

The final `--alltests --mute` run completed **31 of 32 suites successfully**: **3,422 passing assertions and two failing assertions**, both in the existing Zombie T46 timing test. This is not a clean all-suite pass. The earlier integration run also failed that timing test, once, with 3,423 passing assertions.

Passing suites include collision, reloads, traversal, PvP, menus/HUD, lobby, bots, mode rules, progression, Extraction, WWII, armory, air support, C130, anti-air, Wooden Palace, Castel, hazards, combat reactions, Hunt, world/audio checks and first-person handling. In particular:

| Check | Passed | Failed |
| --- | ---: | ---: |
| C130 gameplay, collision and mesh regression | 96 | 0 |
| Airstrike FX, cleanup and actual mixed PCM audio | 29 | 0 |
| Purple air support | 48 | 0 |
| Anti-air gameplay | 51 | 0 |
| Extraction gameplay | 202 | 0 |
| Hunt rules and gameplay | 124 | 0 |
| First-person handling | 140 | 0 |
| Weapon reloads | 295 | 0 |

The C130 suite checks release transforms, gravity/velocity, actual collision timing, valid cover, falloff, authority, one-hit limits, aircraft destruction, cancellation and sortie behavior. The FX suite exercises the shipping mixer into PCM buffers: distant impact/engine attenuation, covered-impact attenuation and frequency loss, and stereo positioning. It also invokes 32 simultaneous three-bomb strikes to verify bounded particle, sound, light, debris and shock state, then advances the real cleanup path until it expires. Those are headless checks, not a claim of rendered 96-bomb performance or speaker audition.

The final results across **15 real UDP/network suites total 634 passing checks and zero failing checks**. The table uses the verified rerun for Castel/C130 and the isolated rerun for grenade reconciliation; earlier failed attempts are described below. C130's 58 UDP checks and the 29 FX/audio checks were also rerun after the Castel fixture correction. The delivery DLL's final HUD-only correction was followed by another successful 96-check C130 gameplay run and 29-check FX/audio run, plus a native multiple-strike recapture.

| Network suite | Passed |
| --- | ---: |
| C130 | 58 |
| Purple air support | 25 |
| Anti-air | 39 |
| LAN movement/grenades | 59 |
| PvP | 46 |
| PvP social/results | 25 |
| PvP drones | 36 |
| Evolution | 51 |
| WWII | 20 |
| Castel | 21 |
| Palace hazards | 21 |
| Hunt | 37 |
| Extraction campaign | 103 |
| Extraction combat | 22 |
| Core networking/rendezvous | 71 |

Local raw logs remain under `build_ac130_review` with `ac130-targeted`, `ac130-final`, `ac130-delivery`, `ac130-isolated`, `ac130-diagnostic` and `ac130-verified` prefixes. `ac130-network-results.json` identifies the selected final network logs. Failed runs were retained rather than replaced with successful output.

## Issues found and corrected during validation

- The first real UDP run lost immutable plans on a late join. The reliable transport acknowledged them, but subsequent PvP initialization cleared their applied state. The client now retains the bounded authenticated queue across initialization and waits for the appropriate match epoch. The final C130 UDP suite passes all **58 checks**, including the original late-observer case and the new real PvP round-transition scenario.
- The added round-transition test initially used a co-op transport, which correctly ignores PvP snapshots. The fixture was corrected to create and verify an actual non-coop lobby before testing reordered messages; production behavior was not changed to satisfy that invalid setup.
- Initial native images showed red marker smoke obscuring the fireball, a target label covering the target, and a sensor warning overlapping controls. The final build reduces C130 marker smoke, stops new marker emission at first impact, enlarges/lifts the initial fireball, lifts the label and separates the sensor panel from its footer.
- The final multiple-strike image revealed that the banner could show a nearer, later impact while a different strike was already imminent. Nearby ground warnings now prioritize actual exposure, then earliest impact; sensor selection and single-strike behavior are unchanged.
- The original night fixture selected a map that cannot start PvP. It was rejected rather than counted as successful. The corrected fixture uses the supported Saint-Martin battlefield with the existing Night Depot environmental preset; it does not claim that Night Depot itself now supports PvP.
- The Castel rematch regression initially moved the client before its new spawn grant arrived. Instrumentation showed applied life and host-acknowledged life both zero at that point; the later valid grant correctly returned the player home. The fixture now waits up to five seconds for both clients' real spawn grants and the host's acknowledgments before the original flag-pickup assertions. The final rerun passes 21 checks; no Castel production behavior or health/life values were changed.
- One grenade reconciliation checkpoint failed during concurrent capture load; its later authoritative detonation/health checks passed. The same unchanged suite passed all 59 checks in the subsequent isolated run. These intermediate failures remain recorded in the local logs.

## Remaining timing failure

Zombie T46 runs 9,000 measured AI/spawn steps on each of three maps. On the final run, its 25 ms maximum wall-time guard failed on maps 2 and 4 (38.533 and 82.896 ms); map 0 peaked at 13.808 ms. There were no frozen enemies, unbounded corpses or pending spawns. The earlier run's worst sample was 391.363 ms.

The measured interval calls `updateWaves`, `flushPendingSpawns` and `updateEnemies`; it does not call the new bomb simulation, rendering, effects or synthesis. Those AI/spawn/test sources are unchanged. Some wall-time spikes consumed little thread CPU time, suggesting scheduling or waiting contributed, but not proving that every expensive update is external. Similar failures and a later passing run are recorded in [the earlier Hunt validation](hunt-validation.md). The threshold has not been weakened, the failure remains unresolved, and this report makes no universal frame-rate guarantee.

## Scope of evidence

The [screenshot gallery](images/ac130/README.md) contains **two preserved before images and fifteen after images**, with lossless PNG exports and pixel/hash verification in `captures.json`. The after set covers acquisition, release, separation, falling, imminent impact, impact, peak, aftermath, thermal sensor, roof cover, two designations, nighttime warning/impact, 1024×768 and 1920×810. The final multiple-strike recapture uses the delivery DLL and confirms the primary warning now shows the earliest 0.1-second impact.

Native logs show target health at 100 before impact, then 0 with one death at impact; the roof-protected target remains at 100. The aftermath includes the mode's ordinary respawn. Recorded scene maxima were 90 particles, 15 debris objects and three lights. Successful captures contain raw GPU query samples from 4.20 to 186.69 ms under uncontrolled concurrent workload; additional attempts timed out at 60 seconds and were retained before successful retries. These results validate the rendered sequence and bounded resources, **not stable frame rates on this PC**. The last multi-strike query was 7.07 ms, which does not erase the earlier outliers.

Network tests use actual UDP sockets between independent game instances on this PC. They do not establish separate-device LAN/Wi-Fi behavior. Native captures use the actual renderer, maps, gunship commands, simulation, collision and authoritative health in deterministic fixtures; they are not manual human matches. Capture simulation uses a fixed 1/60-second timestep, so its printed “60 fps” text is **not a measured frame rate**. GPU query samples and resource counts are reported separately.

Before images come from the preserved prior engine and its available aircraft/impact fixtures. After images use expanded phase-specific fixtures on Saint-Martin; these are behavioral and presentation comparisons, not identical-camera pixel comparisons. No before images were fabricated for phases the old fixture did not expose. Captures are muted. Offline PCM tests validate the signal, but device playback and a subjective listening session remain unverified.
