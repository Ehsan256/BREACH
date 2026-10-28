# Rendering performance (Phase 0 of BREACH_Graphics_Plan)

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
