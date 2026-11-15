# PvP frame pacing validation — 2026-11-15

Base: `553c36eccfdc7caa93d3d37f544f08b12b72724e` (main).

## Causes and changes

- LOW disabled the render target, so the resolution slider and governor did nothing. Separately, loading settings raised a saved 50% scale to 90%. Supported 40–100% scales now survive restart; scaled LOW uses a simple bilinear resolve, keeps its original tonemapping, and leaves the HUD at output resolution. Bloom, grading, FXAA and sharpening remain disabled on LOW. Native-resolution LOW bypasses the resolve.
- Character meshes, operator textures and weapon materials were prepared during their first visible draw. Profiling caught a 2.08-second actor-stage stall. Shared equipment and character assets now prepare behind the loading screen. Generation logs distinguish loading from runtime work.
- Remote operators submitted all their parts outside the camera view and repeatedly rebound unchanged materials. Conservative view culling now runs after animation/audio/rescue updates; material state is reused. Death, rescue and launch poses bypass the conservative cull. No character detail levels were removed.
- Dense worlds were uploaded as whole-material meshes with effectively infinite bounds. Foundry and Palace now use existing spatial chunks with bounds covering every triangle vertex. Compact/sparse worlds retain material batches; forcing spatial chunks on classic Dust II was slower. Geometry, AO vertex attributes, collision and navigation are preserved.
- Idle DShK equipment broadcast one UDP packet per owner at 10 Hz. Idle repair heartbeats now run at 1 Hz, unchanged records share bounded datagrams, and deployed equipment retains 10 Hz updates. Mutations, new lives and joins publish immediately.
- Reconnect messages could acknowledge a spawn that the owner had not consumed, while pending spawns reused corpse coordinates. Reclaims now respect the applied life/round; granted positions remain authoritative until acknowledgment, and interpolation history resets across lives. Delayed alive reclaims cannot relocate a confirmed corpse.

## Measured rendering

Intel UHD Graphics 630, OpenGL 3.3 / driver 31.0.101.2140; 1280×720 output, LOW, configured 50% scale, seven deterministic remote-operator render fixtures, 90 warm-up and 360 sampled frames per map. No bots, network transport or screenshot timestep in these rendering measurements.

Both comparison runs used `MW4_FXTIME=1`, the existing GPU-synchronizing diagnostic, to bound the queued GPU work. This adds synchronization overhead and is **not** the normal gameplay configuration or a promise of displayed FPS. No compile, second benchmark or test suite ran concurrently.

| Map | Average frame, before → after | p95, before → after | Submitted triangles/frame, before → after |
| --- | --- | --- | --- |
| Foundry Crossing | 10.75 → 6.95 ms | 17.89 → 9.62 ms | 978K → 521K |
| Dust II Classic | 5.13 → 5.13 ms | 6.09 → 5.67 ms | 714K → 372K |
| Wooden Palace | 14.63 → 8.39 ms | 17.38 → 12.08 ms | 2,037K → 1,095K |

The former build reported scale 0.50 but rendered LOW at native resolution. The final build's queried GL viewport is **640×360**, with a 1280×720 output. Native LOW separately reported 1280×720 and HDR off. Foundry and Palace logged spatial chunk selection; classic Dust logged material batches. A separate Blackout Street native-resolution comparison measured 8.57 → 7.13 ms after spatial culling.

Ordinary uncapped private-desktop runs also exposed intermittent delays inside `SwapBuffers`, including a 1.62-second outlier. Those presentation delays are not claimed fixed. Tail timings vary between runs; the deterministic geometry reduction, removal of loading work from player draws, and actual viewport checks are stronger evidence than a universal FPS claim.

Instrumented pre-fix DLL SHA256: `0E184DCD26448112C3FEAAA614E04E2CCFD24EDA80A47CA48D9D30079A9D071F`.

Final review DLL SHA256: `464BB461EFC5B50539B9375C3B3E33D75CF79D166F6DDE73BC3484412D7EAEFC`.

## Gameplay and visual checks

- Real UDP PvP suite: 70 passed; PvP suite including lifecycle checks: 442 passed. Tests cover missing/repeated spawn grants, reconnecting before a grant, old epochs/lives, nearby new-life interpolation with an unchanged movement sequence, and confirmed death handling.
- DShK suite: 50 passed. Actual idle sends were 10 datagrams / 20 decoded owner states over ten simulated seconds with two participants. The previous 200 datagrams is an analytical count of the old loop, not a recorded runtime measurement. Tests cover dropped-update repair, active cadence, late joins, firing/ammo, respawn and departure cleanup.
- Settings suite: 72 passed, including file round-trips for 40/50/70/100% across all quality/governor combinations and malformed/nonfinite input handling.
- CPU fixture exercises real `Game::update` on TDM Foundry/Dust, Castel Palace, Evolution and WWII, each with zero/seven real bots, and verifies movement, path planning and live simulation. These CPU-only checks do not claim rendered FPS or LAN synchronization.
- Native captures were inspected at LOW 50% and LOW 100%, with normal and thermal operators. HUD text remains at output resolution. Palace before/after spatial-culling captures retain the visible walls, building, shadows, weapon and operator.

The final full run passed **44 of 46 suites**, not the entire suite. Zombie T46 exceeded its update-time budget (43.6 ms worst; the baseline also failed this timing check at 30.8 ms). The PvP aggregate failed its included co-op packet-loss reconnect check at the fixture's fixed 2.2-second boundary: the client had restored its identity/health but the host's acknowledgement was still pending. A focused rerun on the **same final DLL** passed all 442 checks, including that reconnect scenario with the host acknowledgement received. These full-run failures remain recorded; neither was hidden by changing its timeout or assertion. The separate real-UDP PvP suite passed all 70 checks in the final full run, and all ten CPU scenarios passed 53 invariants afterward.

All native GUI checks ran on a private inactive Windows desktop. Real multi-PC LAN play, WAN conditions and a full human match were unavailable; loopback tests and rendering proxies are identified separately.

## Reproduction

Build into an isolated folder beside the repository assets, then run:

```powershell
.\build.ps1 -Out build_perf_review
.\tools\run-headless-tests.ps1 -Build build_perf_review -Label review -Suites alltests,pvp-perf-test
.\tools\benchmark-pvp.ps1 -Build build_perf_review -Label review -Maps 11,23,25 -Quality 0 -Scale .5 -Mode 1 -Environment @{MW4_BENCH_PLAYERS='7';MW4_FXTIME='1'}
.\tools\capture-evolution.ps1 -Build build_perf_review -Quality 0 -Scale .5 -Only katana-beacon,katana-thermal
```

Omit `MW4_FXTIME` to observe ordinary uncapped wall timing. `MW4_PERF` logs input/update/render/presentation time and the actual GL viewport; the benchmark records binary hashes and command lines. Captures use a fixed timestep and must never be interpreted as frame-rate measurements. `MW4_CHUNK=1` forces spatial chunks for diagnosis; `MW4_NOCHUNK=1` selects the legacy unchunked path.

Detailed local artifacts are in `build_perf_review/` (`benchmark-final-pvp`, `benchmark-final-spatial-native`, `headless-*`, and the `pvp-low-*` / `palace-*` captures). Pre-fix artifacts are in `build_perf_instrumented_before/`.
