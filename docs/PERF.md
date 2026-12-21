# Rendering performance (Phase 0 of BREACH_Graphics_Plan)

## Screen AO accounting candidate - 2026-11-17

Opaque depth and opt-in screen AO now have separate `depth` and `ao` GPU timer
fields. Older logs included depth in `world`; `report-graphics.py` compares
`world + depth` and treats missing fields as zero. This changes accounting,
not measured speed. The parser was checked against existing logs without running
new GPU benchmarks. Those remain deferred at the user's request.

AO defaults remain disabled. LOW is baked-only; MEDIUM/HIGH use six/twelve
half-resolution samples and ULTRA sixteen full-resolution samples. Two RG16F
targets allocate eight bytes per AO pixel combined (about 3.96 MiB half-resolution
or 15.82 MiB full-resolution at 1920x1080, excluding driver overhead).
[Native evidence and limitations](images/graphics/screen-ao/README.md) are
functional checks, with no new frame-time, resident VRAM or preset acceptance.

Measured on the dev PC: **Intel UHD Graphics 730** (integrated, driver 30.0.101.1109), Windows 11, GL 3.3 core.
All numbers come from `Breach.exe --bench` (below) at **1920x1080** (window larger than the 1366x768 screen, so it is a real 1080p load),
vsync off (`MW4_NOVSYNC`), 14 passive soldiers placed 5-17 m around the spawn, 90 warm-up + 360 measured frames per map.
The machine was shared with other agents (builds, other game windows), so every figure is the **best of 2-4 runs**; single runs jitter by 3-5 %.
"Before" is the renderer as it was at the start of this work (same binary instrumented with the bench / timers only).

## Tools

| Tool | How |
|---|---|
| Benchmark | `Breach.exe --bench [maps]` (default maps 0-4). Fixed 360 degree camera sweep per map, no firing. Writes one `bench:` line per map to `mw4.log`: avg / p95 / p99 / worst frame ms, draw calls, triangles, GPU ms per pass. Quits when done. Combine with `--quality N --scale S`. `MW4_RES=1920x1080` sets the window size. |
| GPU timers | `GL_TIME_ELAPSED` query ring (12 deep, never stalls) around shadow / world / enemy / sky / fx / viewmodel / post. On with the graph, `MW4_PERF=1` or `--bench`. `perf:` lines (every 240 frames) now include draws, tris and the per-pass table. |
| Frametime graph | **F3** in game (or `MW4_GRAPH=1`): 240-frame bar graph with a 16.7 ms line, draw calls, triangles, render scale, per-pass GPU ms. |
| Deterministic screenshots | `--shot` now uses a fixed 1/60 s step (override `MW4_SHOTDT`), `--static` = demo without auto-fire. |
| A/B aids | `MW4_NOFIT=1` static shadow box, `MW4_UBER=1` single all-features scene shader, `MW4_SCENEFS` / `MW4_SKYFS` / `MW4_COMPFS` = load that GLSL file instead of the built-in one (shader iteration without rebuilding). |

## What changed

1. **Instrumentation**: `gfx_perf.cpp/.h` (timers, counters, graph, bench, GPU detection + self test), `Mesh::draw` and the particle / decal / post batches count draw calls and triangles.
2. **Scene shader** (`game_shaders.h`):
   - fixed exponents `pow` -> multiply chains (fresnel ^5, sun glint ^24, fog scatter ^5), final `pow(col, uTonemap ? 0.4545 : 1.0)` (3 pow per pixel even when post is on) -> a real branch;
   - one `length()` / `normalize` of the view vector instead of three, light / bounce direction normalised once on the CPU, shadow texel size / span / LOD distances / bump and detail distances are uniforms (per quality tier);
   - **4 compiled variants** of one source (`F_NORMAL`, `F_OPSURF`, `F_LIGHTS`): world meshes lose the skin / fabric / face-mask code, characters and props lose normal / roughness / micro-detail, and day maps (no point lights, flashlight off) lose the whole light loop. `Game::sceneSelect` swaps the program inside `sceneShader`, so no draw code elsewhere changed;
   - sky: sun halo terms behind `sd > 0.8`, tonemap pow as a branch. (A `cov > 0` branch around the second cloud noise evaluation saved time but **miscompiled on this Intel driver** - polygonal cloud artefacts - and was reverted.)
3. **Enemies**: view-frustum culling of every enemy (colour pass, face pass and shadow pass; the shadow pass tests the shadow box), per-slot material uniforms only re-sent when the slot changes, gloves / metal / gear skipped beyond 45 m, boots / accent / gun left out of the shadow beyond 40 m.
4. **Camera-fit shadow map**: per frame a (2R)^2 ortho box (R = 36 / 40 / 48 / 58 m for LOW / MEDIUM / HIGH / ULTRA) centred on the player, shifted 0.3 R forward, **snapped to whole shadow texels in light space** (no shimmer), soft fade towards the box edge. 4.7 cm/texel at HIGH (was 5.7), 7.8 cm at MEDIUM (was 11.3). Small maps and indoor maps keep their static fit; big maps no longer need a bigger shadow map.
5. **Bloom**: 9-tap gaussian x2 at 1/2 or 1/4 res -> **dual filter** (4-tap prefilter, 5-tap down chain, 8-tap tent up chain, additive). HIGH/ULTRA 5 levels starting at 1/2 res, MEDIUM 3 levels starting at 1/4 res.
6. **Dynamic resolution**: scene colour / depth, bloom chain and the LDR target are allocated once at the window size; `post.setRect(rw, rh)` only changes the viewport (and a scissored clear). A governor step used to delete and recreate 3 FBOs + 5 textures; now it creates nothing, so steps are 0.05 (0.10 when more than 24 ms) with a 2 s cool-down. Upscaled output (scale < 1, or ULTRA) is sharpened inside the composite from the FXAA neighbourhood (contrast-adaptive, no extra pass or fetch). A separate bilinear + CAS upscale pass exists (`post.upscaleOn`) but is **off**: on this iGPU one extra full-screen pass costs about 1 ms at 1080p, more than it saves at 0.85 scale.
7. **GPU preset + ULTRA**: on the first run (no `breach.cfg`) `GL_RENDERER` is classified (`gfxClassifyGpu`): Intel UHD / Iris / Xe / HD / Arc-integrated and AMD Vega / "Radeon Graphics" / 6xxM-8xxM -> **MEDIUM, render scale 0.85, governor on** (saved to `breach.cfg`); software renderers -> LOW 0.70; everything else stays HIGH. Explicit `--quality / --scale / --noscale / --bench` win. **ULTRA is now quality tier 3**: 4096 shadow map, 58 m box (2.8 cm/texel), bump mapping to 50 m / detail to 40 m, 5-level bloom, sharpened native output. `quality=0..3` in `breach.cfg`; the menu preset selector reaches it.

## Results (before -> after, best of N runs, 1080p)

### HIGH, render scale 1.0 (quality 2)

| Map | before ms | after ms | draws | triangles | notes |
|---|---|---|---|---|---|
| 0 Blackout Street | 13.12 | 12.96 | 767 -> 524 | 898K -> 680K | |
| 1 Dockyard | 13.26 | 13.01 | 759 -> 517 | 864K -> 647K | |
| 2 Desert Outpost | 13.13 | 12.60 | 758 -> 518 | 825K -> 608K | |
| 3 Night Depot | 14.36 | 13.54 | 817 -> 576 | 925K -> 708K | |
| 4 Breach Tower | 13.93 | 13.40 | 643 -> 397 | 632K -> 412K | |

p95 improves by the same amount (13.9 -> 13.7 ms on map 0). GPU pass sums, map 0: enemies 0.77 -> 0.54 ms, post 4.44 -> 4.11 ms, sky 1.86 -> 1.76 ms, world about equal (4.13 vs 4.40 ms, see "findings").

### MEDIUM, render scale 0.85 (the iGPU default), quality 1

| Map | before ms | after ms | draws | post ms |
|---|---|---|---|---|
| 0 | 11.39 | 11.15 | 765 -> 514 | 3.14 -> 3.35 |
| 1 | 11.20 | 10.88 | 757 -> 510 | 3.09 -> 3.33 |
| 2 | 10.48 | 10.20 | 757 -> 508 | 3.35 -> 3.51 |
| 3 | 10.84 | 11.20 | 813 -> 567 | 2.74 -> 2.96 |
| 4 | 11.10 | 11.24 | 640 -> 389 | 3.05 -> 3.31 |

MEDIUM is a wash (+-3 %): the cheaper world / enemy passes are paid back by the sharpening and the extra bloom levels. That is intentional: the sharper upscale is what makes 0.85 look close to native. Both are about 90 fps at 1080p on this UHD 730, so the 60 fps target holds with margin; the governor only has to act on weaker iGPUs.

### LOW (0.75) and ULTRA, maps 0 / 1 / 3

| | before | after |
|---|---|---|
| LOW 0.75 | 8.45 / 8.29 / 9.50 ms | 8.03 / 7.75 / 9.16 ms |
| ULTRA (tier 3) | = HIGH (13.8 / 13.6 / 14.5 ms) | 14.6 / 15.3 / 16.7 ms (shadow pass 2.3-4.1 ms: a real, heavier tier) |

## Findings worth keeping

- **The shadow filter is the single biggest scene-shader cost**: removing `shadowCalc` drops the world pass from 5.9 to 3.3 ms at 1080p (8 taps of hardware PCF, UHD 730 is sampler bound). MEDIUM's 4 taps is why it is much cheaper.
- **GLSL structure matters on this compiler**: the same maths written with an `if / else` and a result variable around the tap loop made the world pass 20 % slower (5.94 vs 4.91 ms). `shadowCalc` carries a comment; keep its shape.
- Adaptive PCF (stop after 4 taps when they agree) was **slower** (5.18 vs 4.91 ms). Replacing the sin-hash dither, or `pow` by `sqrt` polynomials in the composite, changed nothing measurable (ALU is not the limit; a trivial full-screen pass at 1080p already costs about 1.4 ms here, memory bound).
- Shader variants and `pow` hygiene together measured as noise (+-0.05 ms) on this GPU; they are kept because they cannot hurt and they help ALU-bound GPUs and the CPU side, but they are not where the time goes.
- Culling matters in proportion to the enemy count: 14 enemies in a ring cost 360-720K triangles per frame (a soldier is 25 K triangles / 31 draws, drawn twice with shadows); the bench path sees about half of them at a time.
- Remaining cost at 1080p HIGH (map 0): world 4.4, post 4.1, sky 1.8, shadow 1.0, enemies 0.5, viewmodel 0.3. Next candidates: cheaper sky clouds (second noise evaluation, needs a miscompile-safe form), FXAA edge search, 6-tap shadow filter on HIGH, level chunk culling (all 7 level draws are still submitted every frame).

## Visual comparison

Fixed-pose screenshots (`--demo --static --freecam ... --shot`, 1280x720, 5 maps x 3 yaws) before vs after at HIGH: mean absolute error **0.75 / 255** (PSNR 43.7 dB); two runs of the *same* binary already differ by 0.52 (the dither) so the real difference is about 0.2 grey levels, concentrated on shadow edges (finer texels) and the bloom falloff. At MEDIUM / 0.85 and HIGH / 0.7 the difference is MAE 1.7-2.0 (PSNR 31-32 dB), confined to edge pixels: that is the sharpening. Frames where the weapon attachments or viewmodel animation timing differ (not a renderer change) were excluded from the judgement by eye.

## Not done in this pass

Items of the plan that were out of reach for a measured pass: GPU skinning / enemy merge (draw count per enemy is still 31, only culled), level chunk culling, UBO of per-frame constants, static shadow cache, texture compression, particle atlas, baked AO. The point-light cap per tier, matcap / gun materials and the other visual items of sections C-E are untouched.

## Wave 2 (gfx agent): baked AO, weather, FSR gate, chunking experiment

Measured on a busy shared PC (other agents building/running), 1080p MEDIUM 0.85, `--bench` maps 0-4; **wall ms were too noisy to compare (p95 12 -> 40 ms between identical runs), GPU pass ms are the usable signal**.

- **Baked contact AO** (`level_bake.cpp`, called from `LevelKit::finish`): triangles longer than 3 m that lie within 1.4 m of a collider (or a wall near the ground) are split (max 3 levels), then every vertex colour is multiplied by an analytic box-distance occlusion (max -42 %, skips its own surface, MAT_WHITE/emissive untouched). Render uses the split+AO copy for the depth pre-pass and colour pass; the **shadow pass keeps the plain meshes**. Bake cost per map 10-70 ms (typ. 30-60), verts 250K -> 450K on street. Triangles +18-24 % (677K -> 800K street). World pass GPU +0.0 to +1.3 ms (noisy; map 0 3.40 -> 3.90 best-of-2). `MW4_NOAO=1` disables for A/B. The PCF loop was NOT reduced (no baked sun visibility yet).
- **Chunk culling**: implemented (28 m cells per material, AABB frustum test, `MW4_CHUNK=1`) but **measured worse on the bench maps** (draws 517 -> 708, no triangle reduction, shadow pass 0.87 -> 1.24 ms), so it is **off by default**. Enemy draw merge (31 -> 12) was not attempted.
- **Weather** (`weather.cpp`, keyed by `MapDef::key`): rain (street, dock, oldquarter), snow (night, summit), dust (desert, rust, nuketown), wet-surface specular up / roughness down, fog multiplier per map. Screen-space additive overlay, 1/2/3 layers for MEDIUM/HIGH/ULTRA, off on LOW or when render scale < 0.7. Cost about +0.4 ms (fx pass 0.08 -> 0.5 ms) on weather maps. `MW4_WEATHER=0` off, `=1` forces rain.
- **Upscale pass**: `post.upscaleOn` now turns on automatically when render scale < 0.84 (off again above 0.87); the composite sharpening is skipped while it is on (no double sharpen). `MW4_FSR=0/1` forces. Cost not separately measured (previous estimate about 1 ms at 1080p).

## Graphics overhaul - Phase 0 reference (2026-11-15)

Intel UHD Graphics 730, driver 30.0.101.1109, GL 3.3 core. One serial run per tier at
1920x1080, 90 warm-up + 360 measured frames per map, fixed camera sweep and 14 passive
soldiers. The other game instance was closed before these accepted runs; all four JSON
files record an empty concurrent-game PID list. Builds, captures and tests were not
running during collection. Earlier shared-load/unsynchronized trials are excluded.

The harness now disables demo movement/autofire, completes GPU work after each benchmark
frame, and uses raw wall-clock deltas instead of the simulation's 100 ms clamp. Private
desktops otherwise let the CPU queue far ahead and report impossible wall FPS. This
synchronization is benchmark-only and makes wall times conservative by removing CPU/GPU
overlap; normal play is unchanged. Compare future work against this corrected baseline,
not the historical tables above. GPU pass times remain the primary rendering metric.

LOW requests scale 0.75, but its existing direct-render path ignores that value because
post processing is disabled: it renders at native 1920x1080. MEDIUM uses 1632x918 (0.85),
and HIGH/ULTRA use native resolution. Vsync and the governor are disabled.

Raw logs, commands, engine/config hashes and CSV: [baseline artifacts](images/graphics/baseline/README.md).
CPU submit includes driver work/query collection, excludes swaps and the benchmark GPU
completion wait. GPU sums can differ from the rounded pass columns.


### Frame statistics and submitted geometry

| Tier | Map | Avg ms | FPS | p95 ms | p99 ms | Worst ms | GPU ms | Draws | Triangles K | CPU update ms | CPU submit ms |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Low | 0 | 10.78 | 93 | 11.66 | 12.19 | 12.27 | 8.91 | 589 | 1529 | 0.103 | 1.457 |
| Low | 1 | 10.77 | 93 | 11.86 | 13.51 | 13.82 | 8.92 | 583 | 1527 | 0.103 | 1.444 |
| Low | 2 | 9.96 | 100 | 10.87 | 11.41 | 11.74 | 8.15 | 583 | 1406 | 0.100 | 1.408 |
| Low | 3 | 12.77 | 78 | 13.76 | 14.29 | 14.36 | 10.86 | 640 | 1608 | 0.101 | 1.511 |
| Low | 4 | 11.63 | 86 | 12.71 | 13.26 | 13.34 | 9.95 | 392 | 832 | 0.100 | 1.319 |
| Medium | 0 | 13.00 | 77 | 14.04 | 14.43 | 14.95 | 10.89 | 596 | 1529 | 0.102 | 1.485 |
| Medium | 1 | 13.09 | 76 | 13.96 | 14.84 | 17.11 | 10.95 | 590 | 1527 | 0.102 | 1.532 |
| Medium | 2 | 12.93 | 77 | 13.68 | 14.42 | 15.20 | 10.74 | 590 | 1406 | 0.102 | 1.592 |
| Medium | 3 | 14.55 | 69 | 15.31 | 15.74 | 16.90 | 12.42 | 647 | 1608 | 0.101 | 1.565 |
| Medium | 4 | 12.84 | 78 | 13.76 | 14.29 | 14.76 | 11.00 | 398 | 832 | 0.101 | 1.282 |
| High | 0 | 15.78 | 63 | 16.54 | 16.86 | 17.12 | 13.86 | 600 | 1529 | 0.101 | 1.496 |
| High | 1 | 16.18 | 62 | 16.81 | 17.17 | 19.87 | 14.20 | 594 | 1527 | 0.099 | 1.564 |
| High | 2 | 16.09 | 62 | 16.87 | 17.22 | 17.84 | 14.10 | 594 | 1406 | 0.101 | 1.579 |
| High | 3 | 18.32 | 55 | 19.15 | 19.55 | 19.91 | 16.39 | 651 | 1608 | 0.102 | 1.527 |
| High | 4 | 15.75 | 63 | 16.96 | 17.28 | 18.45 | 13.93 | 402 | 832 | 0.102 | 1.427 |
| Ultra | 0 | 17.27 | 58 | 18.19 | 18.57 | 18.96 | 15.34 | 600 | 1529 | 0.102 | 1.467 |
| Ultra | 1 | 18.15 | 55 | 19.08 | 19.45 | 20.22 | 16.17 | 594 | 1527 | 0.100 | 1.561 |
| Ultra | 2 | 17.79 | 56 | 18.77 | 19.11 | 19.34 | 15.85 | 594 | 1406 | 0.100 | 1.508 |
| Ultra | 3 | 21.61 | 46 | 22.81 | 23.65 | 24.14 | 19.62 | 651 | 1608 | 0.102 | 1.583 |
| Ultra | 4 | 15.89 | 63 | 16.85 | 17.14 | 17.43 | 14.09 | 402 | 832 | 0.103 | 1.401 |

### GPU pass times (ms)

| Tier | Map | Shadow | World | Enemy | Sky | FX | Viewmodel | Post |
|---|---|---|---|---|---|---|---|---|
| Low | 0 | 0.96 | 4.45 | 1.02 | 1.85 | 0.00 | 0.63 | 0.00 |
| Low | 1 | 0.94 | 4.66 | 1.03 | 1.67 | 0.00 | 0.63 | 0.00 |
| Low | 2 | 0.84 | 3.96 | 1.01 | 1.70 | 0.00 | 0.63 | 0.00 |
| Low | 3 | 1.05 | 6.58 | 1.18 | 1.41 | 0.00 | 0.64 | 0.00 |
| Low | 4 | 0.00 | 8.68 | 0.65 | 0.03 | 0.00 | 0.59 | 0.00 |
| Medium | 0 | 0.99 | 3.82 | 0.96 | 1.29 | 0.41 | 0.47 | 2.96 |
| Medium | 1 | 1.00 | 4.06 | 0.84 | 1.17 | 0.41 | 0.45 | 3.02 |
| Medium | 2 | 1.02 | 3.43 | 0.73 | 1.19 | 0.49 | 0.45 | 3.43 |
| Medium | 3 | 1.09 | 5.40 | 0.98 | 0.99 | 0.49 | 0.46 | 3.01 |
| Medium | 4 | 0.00 | 6.32 | 0.94 | 0.02 | 0.00 | 0.46 | 3.27 |
| High | 0 | 1.17 | 4.94 | 1.06 | 1.79 | 0.84 | 0.57 | 3.49 |
| High | 1 | 1.48 | 5.21 | 0.82 | 1.61 | 0.83 | 0.56 | 3.69 |
| High | 2 | 1.35 | 4.47 | 0.87 | 1.64 | 1.09 | 0.56 | 4.12 |
| High | 3 | 1.50 | 6.90 | 1.21 | 1.36 | 1.09 | 0.59 | 3.73 |
| High | 4 | 0.00 | 8.75 | 0.62 | 0.03 | 0.00 | 0.55 | 3.99 |
| Ultra | 0 | 2.22 | 5.03 | 1.06 | 1.79 | 1.12 | 0.58 | 3.55 |
| Ultra | 1 | 3.66 | 4.74 | 0.76 | 1.61 | 1.12 | 0.57 | 3.71 |
| Ultra | 2 | 2.47 | 4.53 | 0.96 | 1.64 | 1.50 | 0.58 | 4.17 |
| Ultra | 3 | 4.37 | 6.82 | 1.01 | 1.36 | 1.51 | 0.58 | 3.96 |
| Ultra | 4 | 0.00 | 8.92 | 0.62 | 0.03 | 0.00 | 0.55 | 3.98 |

### Loading and upload accounting

Resident VRAM is **unavailable**: this driver exposes neither NVX nor ATI memory-info
extensions. Upload counters are not live allocations: deletions are not subtracted,
and render targets/specialized uploads are excluded. World texture uploads include mips.
The shader value below is cumulative compile/link time at the final map.


| Tier | Material load ms | World texture upload MiB | Cumulative shader compile ms |
|---|---|---|---|
| Low | 552.0 | 72.00 | 587.8 |
| Medium | 480.9 | 72.00 | 721.3 |
| High | 467.8 | 72.00 | 702.3 |
| Ultra | 491.6 | 72.00 | 735.0 |

Last build per map in the benchmark run (initial menu/demo builds excluded):

| Tier | Map | Build ms | Mesh upload KiB | Cumulative texture upload MiB |
|---|---|---|---|---|
| Low | 0 | 104.0 | 34754 | 83 |
| Low | 1 | 89.5 | 33678 | 102 |
| Low | 2 | 63.8 | 24282 | 102 |
| Low | 3 | 100.8 | 39222 | 102 |
| Low | 4 | 90.7 | 31243 | 102 |
| Medium | 0 | 82.6 | 34754 | 83 |
| Medium | 1 | 92.2 | 33678 | 102 |
| Medium | 2 | 60.7 | 24282 | 102 |
| Medium | 3 | 86.6 | 39222 | 102 |
| Medium | 4 | 107.4 | 31243 | 102 |
| High | 0 | 81.3 | 34754 | 83 |
| High | 1 | 86.5 | 33678 | 102 |
| High | 2 | 60.1 | 24282 | 102 |
| High | 3 | 99.8 | 39222 | 102 |
| High | 4 | 102.5 | 31243 | 102 |
| Ultra | 0 | 86.7 | 34754 | 83 |
| Ultra | 1 | 81.8 | 33678 | 102 |
| Ultra | 2 | 59.3 | 24282 | 102 |
| Ultra | 3 | 98.1 | 39222 | 102 |
| Ultra | 4 | 101.4 | 31243 | 102 |

### Acceptance and remaining limits

- MEDIUM: **69-78 FPS**, GPU totals **10.74-12.42 ms**, p95 frame time **13.68-15.31 ms**.
  The reference benchmark meets 60 FPS on all five maps. Desert Outpost's Phase 1 GPU
  comparison starts at **10.74 ms**, with world pass **3.43 ms**.
- HIGH Night Depot already costs **18.32 ms wall / 16.39 ms GPU**. Optimize it before
  adding a full-screen pass or promoting expensive effects beyond ULTRA.
- ULTRA ranges from **46 to 63 FPS**; Night Depot shadows alone cost **4.37 ms**.
- The native material audit covers **189 map/material slots across 27 maps**, with
  source IDs/URLs, dimensions, missing optional AO and procedural fallbacks. Specialized
  imported/character/FX textures still need a complete per-surface audit.
- All 96 reference PNGs have per-image review notes. Primitive vegetation, material
  reuse, tiling, flat water, conspicuous weather and HUD/viewmodel obstruction remain.
- Build succeeds. Full tests were **44/46** initially and **43/46** on the final rerun.
  Existing PvP spawn/reconnect failures reproduce with pre-change implementations;
  the rerun also reports the T44 map-0 zombie movement audit. The green-test phase
  gate remains open. See [validation](images/graphics/baseline/validation.txt).


## Graphics overhaul - updated main reference (2026-11-16)

Clean merged build `765c302` includes origin/main `3432ac4`, PR #28 culling/scaling/profiling and PR #29 Evolution models. All **46 suites pass**. The mixed-object post-merge crash is excluded; incremental builds now use source/header content fingerprints and reject edits during compilation.

Twenty accepted serial 1080p benchmark rows and 18 reviewed Desert Outpost captures: [reference report](images/graphics/post-main/report.md), [CSV](images/graphics/post-main/benchmarks.csv), [validation](images/graphics/post-main/validation.txt), [visual review](images/graphics/post-main/review.md). These replace the older Phase 0 reference for subsequent deltas. LOW now actually uses 0.75 scale. MEDIUM uses 0.85 and achieves **69-80 FPS**, GPU **10.21-12.03 ms**; Desert Outpost is **12.77 ms wall / 10.37 ms GPU / 2.98 ms world**. HIGH Night Depot remains above the desired budget (**17.83 ms wall / 15.55 ms GPU**), so new passes need measurement. Resident VRAM remains unavailable.


## Graphics overhaul - material foundation (2026-11-16)

All 47 suites pass, including 21 material/tangent/model-reader checks. The final
20-row 1080p measurement set, load/upload accounting, raw commands and binary /
shader / manifest hashes are in the [phase report](images/graphics/phase1/report.md)
and [CSV](images/graphics/phase1/benchmarks.csv). The reference is the merged-main
set above; passive actors, camera sweep, scale, configuration and synchronization
are unchanged.

MEDIUM holds **71-78 FPS** across all five maps. Desert is **12.85 ms wall /
10.48 ms GPU / 3.28 ms world**, versus **12.77 / 10.37 / 2.98** on updated main.
Its total GPU delta is **+0.11 ms**; the largest MEDIUM GPU delta is **+0.47 ms**
(Street), within the material-pass limit. HIGH Desert is 14.83 ms GPU; HIGH Night
is 16.02 ms, so additional HIGH passes still need optimization. ULTRA Night is
18.79 ms GPU; expensive later effects remain gated.

The first material trial reached 13.01 ms GPU on MEDIUM Desert. Separate legacy /
PBR vertex and fragment programs and immutable position-only world depth streams
reduced overhead. Full two-patch map sampling remains costly on this iGPU;
MEDIUM's homogeneous sand/soil/plaster uses smooth two-scale macro albedo over
coherent fine normals/ORM, while patterned rock/masonry and HIGH/ULTRA keep the
full map blend. A single-patch pixel-stochastic alternative was visually rejected
because it produced grain. `MW4_FULLTILING`, `MW4_NOTILING`,
`MW4_NODEPTHSTREAM` and `MW4_OLDPBR` support narrower comparisons.

The first LOW measurement had a large transient on Night; the next overlapped
the material audit and is excluded. Both remain in ignored build diagnostics.
The accepted LOW rows were rerun after those tasks finished. Resident driver VRAM
is still unavailable. New-material logs report actual texture payload residency
plus a separately labelled 72 MiB legacy-material estimate, not total VRAM.

The full Desert art gate remains open: native vegetation/rock silhouettes,
projection seams, water, patterned shadow edges and weather still need their
planned passes. [Visual review](images/graphics/phase1/review.md).

## Graphics overhaul - Desert vegetation foundation (2026-11-16)

All 47 suites pass, including eight new vegetation checks for culling, shared
alpha source, deterministic queues, original RNG/triangle preservation, collider
flags/materials, sampled bullet hits, proxy exclusion and map-switch cleanup.
The stripped frozen validation copy and benchmark binary have identical mapped
runtime sections/ABI fields: [validation](images/graphics/vegetation/validation.txt).

The final 20-row full sweep is retained: [report](images/graphics/vegetation/report.md),
[CSV](images/graphics/vegetation/benchmarks.csv). MEDIUM across maps 0-4 is
**62-76 FPS**. Desert is **16.18 ms wall / 13.25 ms GPU / 4.42 ms world**, with
p95/p99 **18.49 / 19.15 ms**. Its GPU delta against the material foundation is
**+2.77 ms**, consuming most remaining MEDIUM headroom. The average 60 FPS target
passes, but percentile smoothness and the full slice performance gate remain
open. HIGH Desert is **15.64 ms GPU / 54 FPS**; ULTRA **17.54 ms / 49 FPS**;
LOW **7.26 ms / 102 FPS**. No midrange discrete GPU result is inferred from the iGPU.

The first renderer trial fell to 37 FPS. Buffer-store renaming and caching
Windows CRT environment lookups outside the placement loop removed a large CPU
stall. Narrow pre-clump trials reached 72-74 FPS; the final denser full sweep above
is the conservative accepted reference, not a substituted favorable rerun.
GPU timings vary across unrelated passes too, so subsequent work must compare
all passes and recover budget before adding effects. Sky/cloud and weather cost
are immediate optimization candidates.

MEDIUM uses 630 placements / 13 cells / 14 mesh variants / six atlases; LOW uses
nine variants / four atlases and no grass. Material payload residency is about
40.7 MiB plus the separately labelled 72 MiB legacy estimate, not driver VRAM.
All 61 prepared model files decode; eight rock shapes are prepared but unplaced.
The native audit remains 783 slots, with a separate 16-binding instance audit.

There are 48 logged/hashed images covering scene, distances, all tiers, wind and
resource/draw fallbacks: [review](images/graphics/vegetation/review.md). The tent
camera now clears an existing canopy post; fresh updated-main references are
included for that changed pose. The complete Desert slice, species/impostors,
shared weather wind, terrain/rock geometry, sky/IBL, water and remaining phases
are still open. Sky/IBL and weather optimization follow this foundation before
further terrain/rendering cost, consistent with the early sky/IBL delivery priority.

## Graphics overhaul - sky, shared wind and Desert ambient (2026-11-16)

All 47 suites pass (4,350 PASS lines), including 32 graphics and eight vegetation
checks. An initial zombie T46 failure, successful isolated rerun and complete
quiet rerun are retained in [validation](images/graphics/sky-ibl/validation.txt).
The test reporter now uses plain CLR log strings, avoiding recursive provider
metadata. Material capture manifests also retain flat arrays when appended;
all 54 older material records were recovered and validated without rerendering.

The final serial 20-row sweep is in [report](images/graphics/sky-ibl/report.md)
and [CSV](images/graphics/sky-ibl/benchmarks.csv). MEDIUM across five maps is
**64-80 FPS**. Desert is **13.45 ms wall / 10.53 ms GPU / 4.41 ms world**, with
p95/p99 **16.88 / 17.82 ms**. Its GPU delta against the vegetation checkpoint is
-2.72 ms, but unrelated passes also vary; that full delta is not attributed to
the implementation. The percentile gate remains open.

The [same-binary Desert control](images/graphics/sky-ibl/ab-enabled/report.md)
records **10.83 -> 10.04 ms GPU**, or **0.79 ms saved including IBL**. Sky falls
**1.17 -> 0.36 ms**, FX **0.49 -> 0.00 ms** (rounded), and world rises
**3.56 -> 3.99 ms** from sky-driven diffuse/GGX specular. Shadows, enemies and
viewmodel timings match to two decimals. Clouds use an ~85 KiB precomputed R8
field; Desert dust draws depth-tested motes instead of a fullscreen noise pass.

LOW Desert is **5.97 ms GPU / 115 FPS**; HIGH **14.19 ms / 58 FPS**; ULTRA
**15.81 ms / 53 FPS**. HIGH fits the 16 ms GPU budget, but synchronized wall
time is above 16.7 ms on this iGPU. No discrete-GPU result is inferred.
The IBL cube payload is 0/64/256/1024 KiB across LOW/MEDIUM/HIGH/ULTRA (LOW SH
only). Driver resident VRAM remains unavailable.

Night MEDIUM is 13.07 ms GPU in the full sweep (+1.41 ms versus vegetation).
A [same-binary sky-only night control](images/graphics/sky-ibl/ab-night-enabled/report.md)
records **11.93 -> 11.25 ms**, entirely from sky (0.99 -> 0.31 ms); world,
enemies and weather are unchanged to about 0.02 ms. Both results are retained.

There are [34 reviewed PNGs](images/graphics/sky-ibl/review.md), including metal
IBL controls, LOW/HIGH, weather, night and an intentional sky compile failure
that restores the old sky/ambient safely. All 299 attributed payloads and
packaged shader fallbacks validate. The Desert slice, terrain/rocks, shadows/AO,
art/FX/post, other-map weather/material rollout and all 50 additions remain open.

### Desert heightfield and rigid rock checkpoint (2026-11-16)

All **47 suites / 4,364 checks pass**. The frozen stripped review DLL preserves
all mapped runtime sections of the tested development build. Thirty-two reviewed
1080p captures, asset/model receipts, raw test logs and the complete 20-row sweep
are in [terrain-rocks](images/graphics/terrain-rocks/README.md).

| Desert tier | FPS | GPU ms | World ms | p95 wall ms | p99 wall ms |
|---|---:|---:|---:|---:|---:|
| LOW | 92 | 7.77 | 3.65 | 12.13 | 12.49 |
| MEDIUM | 68 | 11.49 | 5.34 | 16.22 | 17.09 |
| HIGH | 46 | 18.24 | 9.38 | 27.31 | 28.19 |
| ULTRA | 49 | 17.10 | 8.80 | 23.54 | 24.10 |

MEDIUM spans **68-86 FPS** across maps 0-4. Desert adds 0.96 ms GPU / 0.93 ms
world versus the preceding full sweep, while reaching p95 below 16.7 ms in this
run. The [full report](images/graphics/terrain-rocks/report.md) includes all GPU
passes, draws, triangles, CPU update/submit, map-build times and upload bytes.

HIGH headroom remains open. Its initial full Desert sample above is slower than
the isolated development run (15.24 ms GPU), including elevated shadow/post
times. A complete five-map HIGH control/repeat with the same frozen binary
measures **14.03 -> 16.09 ms GPU**, world **6.72 -> 8.34 ms**, with native
terrain/rocks then replacement enabled. Both full sequences and the original
full-sweep sample remain recorded: [native control](images/graphics/terrain-rocks/ab-native/report.md),
[enabled repeat](images/graphics/terrain-rocks/high-repeat/report.md). The repeat
does not supersede the initial 18.24 ms value and still exceeds 16 ms. Recover
budget before adding a HIGH full-screen lighting pass.

Three compressed arrays hold four 1K scanned layers in 10.67 MiB including mips.
LOW drops one mip; the tested uncompressed image fallback occupies 16 MiB at
512 square. Flat central patches compile out relief/triplanar work; other patches
use tiered layer/normal sampling, three grid LODs, bounds culling and position-only
depth streams. The contact texture adds 16/64/256/256 KiB across tiers. These are
payload allocations, not measured resident VRAM. Temporal terrain/shadow QA,
remaining Desert art, CSM/SSAO and the rest of the plan remain unfinished.

### Cactus and oasis surface checkpoint (2026-11-16)

All **47 suites / 4,368 checks pass**. The frozen runtime matches all mapped PE
sections and verifies 680 local assets. There are [38 reviewed 1080p captures](images/graphics/cactus-water/review.md),
65 parsed models and 310 validated attributed payloads. The full four-tier,
five-map [report](images/graphics/cactus-water/report.md) includes every GPU pass,
draw/triangle count, CPU update/submit, map-build time and upload accounting.

| Desert tier | FPS | GPU ms | World ms | p95 wall ms | p99 wall ms |
|---|---:|---:|---:|---:|---:|
| LOW | 112 | 6.02 | 2.70 | 9.87 | 10.22 |
| MEDIUM | 65 | 12.14 | 5.63 | 21.90 | 24.93 |
| HIGH | 53 | 15.52 | 8.02 | 20.77 | 21.55 |
| ULTRA | 49 | 17.41 | 8.96 | 23.49 | 24.33 |

MEDIUM spans **65-82 FPS**. The Desert average meets 60 FPS; p95/p99 remain
above 16.7 ms. The full-sweep step adds 0.65 ms GPU / 0.29 ms world at MEDIUM,
while HIGH measures 2.72 ms faster than the previous noisy full-sweep sample.
Do not attribute the latter to the new art. A same-development-binary
[native/enabled comparison](images/graphics/cactus-water/ab-enabled/report.md)
isolates **11.49 -> 11.83 ms GPU** on MEDIUM (world 5.31 -> 5.47) and
**15.27 -> 15.40 ms GPU** on HIGH (world 7.92 -> 7.98). The PE receipt links
that development binary to the stripped frozen review copy.

Six cacti use existing cell/LOD/instance batching; the selected seed loads two
of three variants. Opaque skin adds 2.67 MiB at 1K including mips (one quarter
at LOW). Water is one 80-triangle disk plus its depth prepass, using analytic
normal derivatives and the existing sky probe. Its dry-soil bed uses the shared
material loader/budget. It adds no full-screen scene-colour copy or post pass.
Driver resident VRAM remains unavailable. HIGH still has little room for new
full-screen work; CSM/AO and CPU submission optimization come next. Continuous
temporal QA, more species/props, remaining graphics and all 50 additions are open.

### Shared surface frame constants (2026-11-16)

All **47 suites / 4,371 checks pass**. The driver validates a 768-byte std140
block for physical world, terrain, foliage/rocks and water. Twenty-eight PNGs
validate; five default/uniform/recovery/custom-source pairs are pixel-identical.
The complete four-tier/five-map [report](images/graphics/frame-ubo/report.md)
retains every pass, CPU/draw/triangle count, load time and upload total.

| Desert tier | FPS | GPU ms | World ms | p95 wall ms | p99 wall ms |
|---|---:|---:|---:|---:|---:|
| LOW | 108 | 6.18 | 2.92 | 10.23 | 10.98 |
| MEDIUM | 69 | 11.50 | 5.36 | 15.80 | 17.34 |
| HIGH | 47 | 18.00 | 9.36 | 26.15 | 30.00 |
| ULTRA | 48 | 17.73 | 9.18 | 23.21 | 24.26 |

MEDIUM spans **69-82 FPS**. Desert meets the average/p95 targets in this run;
p99 and HIGH headroom remain open. The full step is -0.64 ms MEDIUM / +2.48 ms
HIGH GPU versus cactus/water, including timing variation. Do not claim a speedup.
The [same-development-binary control](images/graphics/frame-ubo/ab-shared/report.md)
records **11.57 -> 11.82 ms GPU** at MEDIUM and **15.28 -> 15.56 ms** at HIGH.
CPU submit is **2.530 -> 2.529 ms** and **2.831 -> 2.838 ms** respectively:
no clear CPU gain. This completes shared-frame infrastructure ahead of CSM/AO.

One 768-byte current store replaces repeated common-data uploads; temporary
orphaned stores and driver resident VRAM are not measured. Sampler bindings and
surface-specific distances/material controls remain separate. Loader enum,
oversized-block and compile-error recovery, plus an old custom scene source,
are documented in [the checkpoint](images/graphics/frame-ubo/README.md).
More budget recovery is required before adding a HIGH full-screen pass.


### Desert CSM checkpoint ? 2026-11-16

[Full report](images/graphics/csm/report.md): final 20-row 1080p sweep, MEDIUM
63?77 FPS. Desert LOW/MEDIUM/HIGH/ULTRA GPU **10.16 / 12.41 / 16.91 / 17.97 ms**.
MEDIUM p95 **18.38 ms**, HIGH p95 **24.01 ms**: smoothness and the HIGH 16 ms budget
remain open. An earlier same-binary control adds **1.20 / 1.90 ms** MEDIUM/HIGH.
Caster culling and static batches reduce the first HIGH trial's 1,692 draws to
848 in the final sweep; no cross-run timing speedup is inferred from that count.

All 47 suites / 4,381 checks pass; 126 images validate, with continuous capture
and three pixel-identical single-map recovery pairs. [Checkpoint details](images/graphics/csm/README.md)
include smaller far tiles, retained fallback memory, rejected shader shapes,
full-clear behaviour and excluded concurrent-game measurements. More budget
recovery is required before adding a HIGH full-screen pass.


### Arsenal renderer checkpoint - 2026-11-16

**Recovery update:** explicit base-level atlas comparison restores normal
Desert rendering in twelve reviewed captures across all presets and two new
world-weapon scenes. [Evidence](images/graphics/arsenal/csm-recovery/README.md).
These functional captures do not replace measurements. The user explicitly
requested keeping the main game open and deferring GPU benchmarks; current
performance acceptance remains pending. Earlier corrupt rows remain withdrawn.

**Acceptance withdrawn for the Desert rows below:** later native scene review
finds corrupt/black output with CSM enabled in the arsenal PBR candidates.
The earlier frozen CSM and first legacy-rifle runtimes render correctly;
`MW4_NOCSM=1` restores the scene in the newer runtime. The issue is under
investigation. Counts/timings are retained diagnostically and are not accepted
full-feature graphics evidence. Other map-0 weapon captures remain valid.


Native 37-weapon/protocol-43 controls and evidence are in
[the arsenal reports](weapons/batch-02.md) and
[cache benchmark logs](images/graphics/arsenal/batch03/bench-value-cache-full/).
Intel UHD 730, driver 30.0.101.1109, serial private desktop, 1920x1080,
Medium quality / 0.85 scale, held AR-10; no concurrent game or build.

| Map | FPS | Wall avg / p95 / p99 ms | GPU ms | CPU submit ms | Draws / tris |
|---|---:|---|---:|---:|---|
| Blackout Street | 79 | 12.68 / 14.37 / 14.88 | 10.37 | 2.008 | 700 / 1354K |
| Dockyard | 76 | 13.23 / 15.36 / 17.15 | 10.68 | 2.295 | 673 / 1357K |
| Desert Outpost | 63 | 15.86 / 18.40 / 19.23 | 12.39 | 3.093 | 782 / 1338K |
| Night Depot | 64 | 15.59 / 18.31 / 20.51 | 12.58 | 2.790 | 786 / 1398K |
| Breach Tower | 63 | 15.76 / 18.16 / 19.12 | 13.01 | 2.440 | 397 / 814K |

The earlier complete sweep failed Desert at 57 FPS / 17.41 ms wall and is
retained. Matched scalar-cache ON/OFF CPU submissions are 2.724/2.980 ms
Desert and 1.972/2.220 ms Tower; GPU clocks/total wall vary, so the complete
frame gain is not attributed to caching. Four native image pairs are exactly
pixel-identical. Medium average target passes this sweep; percentile smoothness
and High headroom remain open. Resident VRAM is unavailable on this driver.
The 42-weapon source build is still under validation.

### Display / Very Low functional checkpoint (2026-11-17)

The 77-weapon candidate adds a separate Very Low material profile and saved
Fullscreen/Windowed controls. Logged upload payload for the six base world sets
is 6.00 MiB in Very Low versus 72.00 MiB in ordinary Low. The scanned-material
resident payload counter returns to zero during the live Very Low transition.
These counters describe texture payloads; they are not driver-resident VRAM.

Fixed-step native views validate resource restoration and map spawns 0–26.
Pool Day (27) was outside the old capture tool's range; it remains to be checked
in the main-integration checkpoint. Screenshot review caught and corrected an unstable sharpening weight
when changing scale enabled the separate upscale pass. GPU benchmarks remain
deferred at the user's request. No new FPS, GPU-time or low-end acceptance claim
is made. [Evidence](images/graphics/display-very-low/README.md).

### Phase 7 enemy draw-call merge (headless accounting, no FPS claim)

Soldier parts are grouped by (mesh, slot, texture, surface, heat,
quantized colour) into one instanced draw per group (`uInstanced` in
`SCENE_VS`, attributes 8-11; fragment paths unchanged), plus a 28 m
helm/boot/accent LOD cut. Pure-model counts (tests): 14 soldiers x 22
parts + 14 fallback = 322 -> 36 draws in the colour pass. The F3 graph
shows live `ENEMY before->after`. Shadow/face passes and net-player
bodies are not instanced yet. Measure on the dev PC with `--bench` and
the `enemy_batching` host toggle on/off; no frame-time claim is made
from the Linux harness. Asset compression tooling:
`tools/compress-assets.py` (audit / textures / audio, dry-run default,
never in place). See docs/PHASE7.md.
