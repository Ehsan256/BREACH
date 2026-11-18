# BREACH Graphics Overhaul Plan (Serious Sam 4 quality target)

Audience: the implementing agent. Read this whole file, then `docs/ARCHITECTURE.md` and `docs/PERF.md` before touching code.
Goal: lift BREACH toward the *visual quality bar* of Serious Sam 4 (rich PBR materials, dense believable outdoor
environments, strong lighting, powerful combat FX) while staying playable on integrated GPUs.
Serious Sam 4 is a **reference for quality only**. Never copy or import its assets, maps, textures or designs.
All new assets must be CC0 / CC-BY / self-made and recorded in `CREDITS.md` + the per-folder `LICENSES.txt`/`sources.json`
(follow the existing `assets/pbr/LICENSES.txt` pattern).

## Status log (update as you go)

- **Delivery cutoff (2026-11-17):** the user explicitly ended further testing and requested finalization within ten minutes. The implemented 77-weapon/Very Low/display build, merged with latest main `2504a7d` under combined protocol 45, is delivered in this folder. The combined build passes all 59 suites / 5,686 checks before a test-only air-support fixture correction; the corrected fixture passes 27 checks. Further native review and GPU acceptance are stopped/deferred. This is a delivery of current work, not completion of this entire plan. [Integration record](MAIN_GRAPHICS_INTEGRATION.md), [explicit remaining work](GRAPHICS_REMAINING.md).

- **Display/Very Low functional checkpoint (2026-11-17):** saved Fullscreen/Windowed, repeat-safe Alt+Enter/F11 and placement restoration are implemented, along with a separate basic-material profile, smaller textures, cheap terrain/water and retained vegetation geometry. Original quality IDs remain compatible. The corrected build passes all 51 suites / 5,366 checks, 80 network and 201 standalone zombie checks. Native review caught and fixed unstable sharpening poles after profile changes; 66 native records include the three rejected Medium diagnostics, corrected four-tier cycles, 27 map spawns, representative weapons and saved startup modes. Forced-upscale Medium before/after cycling and Very Low fort/oasis controls match exactly. GPU benchmarks remain deferred; no performance acceptance or primary-runtime promotion is claimed. [Implementation notes](DISPLAY_GRAPHICS_OPTIONS.md), [evidence](images/graphics/display-very-low/README.md).

- **Broadleaf art checkpoint (2026-11-17):** two original metric variants have authored LODs (7,793/4,789/2,844 and 9,776/6,004/3,558 triangles), connected scaffolds and curved leaf cards. Attributed CC0 leaf maps are clipped by two-dimensional source UV coverage, without importing source 3D positions/normals. Native review reshaped conical crowns and corrected height-based scaling; existing pine/dead stages are rechecked. The build passes 94 graphics checks, all 51 suites / 5,360 checks, 80 networking and 201 standalone zombie checks. All 53 native records validate and are reviewed (45 current/control, eight diagnostic), including motion and a pixel-identical uniform-draw fallback. Fifteen runtime/provenance files regenerate exactly. The manifest contains 71 models; all 328 attributed payloads validate. Ordinary map rollout, trunk collision, impostors and deferred GPU acceptance remain open. [Evidence](images/graphics/broadleaf/README.md).

- **Dead-tree art checkpoint (2026-11-17):** original bare pine snag and spreading dead-tree meshes have three authored LODs (2,476/1,708/850 and 2,516/1,697/990 triangles), using attributed CC0 bark without imported tree geometry. The build passes 92 graphics checks, all 51 suites / 5,358 checks, 80 networking and 201 standalone zombie checks. All 47 native records are reviewed (39 current/control, eight diagnostic), including four presets, motion, forced LODs and a pixel-identical uniform-draw fallback. Native validation corrected near-only bounds, and generator review corrected far-LOD RNG drift. Ten runtime/provenance files regenerate exactly; existing pine payloads remain unchanged. The manifest contains 69 static models and all 320 attributed payloads validate. Ordinary map placement, trunk collision, broadleaf species, far impostors and deferred GPU acceptance remain open. [Evidence](images/graphics/dead-trees/README.md).

- **Screen AO functional/visual checkpoint (2026-11-17):** opt-in depth-derived ambient occlusion and bilateral filtering pass 90 graphics / 72 settings checks, all 51 suites / 5,356 checks, 80 networking and 201 standalone zombie checks. All 66 native records are reviewed, including twelve finite non-white raw AO readbacks, four presets, odd dimensions, motion, handling and an unchanged Armory preview. Three original pre-AO disabled pairs are exact; the Medium oasis capture's 21-pixel patch difference is retained, while independent pre-AO/post-fix controls match the original reference exactly. Two forced-failure pairs and two post-network-fix enabled references are exact. Review corrected viewport mapping, foreground rejection and independent baked contacts. Full regression exposed a separately fixed late authenticated HELLO reserving healthy players; the deterministic failure and passing correction remain archived. AO stays opt-in while GPU benchmarks are deferred; no preset or performance acceptance is claimed. Depth/AO have separate timer passes, and historical world comparisons include depth. [Implementation notes](SCREEN_AO_NOTES.md), [evidence](images/graphics/screen-ao/README.md). Other graphics phases, tree map rollout and deferred arsenal performance acceptance remain open.

- **Temperate pine art checkpoint (2026-11-17):** two original metric pine variants and their attributed photographic needle atlas pass 86 graphics checks, all 51 suites / 5,351 checks, 80 networking and 201 standalone zombie checks. All 55 native records are reviewed (43 current/control, 12 diagnostic), including four presets, close/mid/far views, two continuous LOD sequences and a pixel-identical instancing fallback. Native review corrected regular branch shelves and first-LOD density loss. The shared manifest now contains 67 static models / 318 attributed payloads; regeneration reproduces all 15 affected runtime/provenance files exactly. These trees are available in an isolated review stage; ordinary map rollout, other species, far impostors and deferred GPU acceptance remain open. The primary runtime and separate main folder remain untouched. [Evidence](images/graphics/temperate-pines/README.md).

- **All fifty gameplay additions integrated (2026-11-17):** the 77-weapon build compiles and passes all 51 suites / 5,349 checks, 80 standalone network and 201 standalone zombie checks. Final-batch focused checks pass (575 weapon, 501 hand, 182 Armory, 96 profile, 84 graphics, 67 LAN, 36 combat-reaction and 485 experience), with 60 native views and four emission/legacy controls reviewed. A stale PvP protocol assertion was corrected to the deliberate protocol 44; only its test object changed from the captured build. GPU benchmarks remain deferred; continuous motion/performance acceptance and the broader graphics phases remain open. Two original pine model candidates are prepared for the next environment pass, with native validation and map rollout pending. The primary runtime and separate main folder remain untouched. [Final arsenal batch](weapons/batch-10.md).

- **Final gameplay batch candidate (2026-11-17):** Pilgrim, Javelin, Cyclone, Quake and Asterion are registered in source at IDs 72-76 (all 50 additions / 77 total), profile version 13 and protocol 44. Front-loaded projectile, lateral feed modules, rotary cluster, energy emission/report and authenticated launcher provenance are implemented in source. The first build, focused checks, native review and full suite are pending; registration is not completion. The preceding 72-weapon checkpoint passes all 51 suites / 5,265 checks plus 80 networking and 201 standalone zombie checks with 60 corrected native views reviewed. GPU benchmarks remain deferred, and other graphics phases remain open. The main folder is untouched.


- **Ninth gameplay batch candidate (2026-11-17):** Outrider, Palisade, Outlaw, Sundown and Kingsnake are registered in source at IDs 67-71 (45 additions / 72 total), profile version 12. Revolver cylinders remain attached, swing clear on a crane and rotate during firing; separate hammers and held speedloaders share FP/world presentation. The build and focused checks pass (534 weapon, 471 hand, 181 Armory, 94 profile and 84 graphics); the first Outlaw review exposed a missing visible cylinder crane, now added in source with an independent pose and fixed hinge; the corrected build passes 540 weapon, 471 hand, 84 graphics and 136 Hunt world checks, and three corrected Outlaw views are reviewed. All 60 corrected native views are reviewed, and the quiet full run passes all 51 suites / 5,265 checks plus 80 networking and 201 standalone zombie checks. Outgoing holster crane continuity awaits final integration. Five authored models remain unregistered. GPU benchmarks remain deferred, and the separate main folder stays untouched.


- **Eighth gameplay batch candidate (2026-11-16):** Bulwark, Viper, Cobalt, Hammerfall and Specter are registered in source at IDs 62-66 (40 additions / 67 total), profile version 11. Compact pistol support, authored slide travel, moving sight/optic ownership and class attachment zones are implemented; the build and focused checks pass (498 weapon, 441 hand, 180 Armory, 92 profile and 84 graphics); 60 native views are reviewed, and the quiet full run passes all 51 suites / 5,175 checks plus 80 networking and 201 standalone zombie checks. Ten authored models remain unregistered. The preceding 62-weapon build passes all 51 suites / 5,097 checks plus 80 networking and 201 standalone zombie checks. GPU benchmarks remain deferred, and the separate main folder stays untouched.


- **Seventh gameplay batch candidate (2026-11-16):** the first five LMGs are registered in source at IDs 57-61 (35 additions / 62 total), with profile version 10. Top-box lifting, underside box/drum removal and class attachment compatibility are implemented; build and focused checks pass (468 weapon, 411 hand, 179 Armory, 91 profile and 83 graphics checks), with 60 native views reviewed and archived. The quiet full run passes all 51 suites / 5,097 checks, 80 networking checks and 201 standalone zombie checks. GPU acceptance remains deferred. Fifteen authored models remain unregistered. Three new Riptide views confirm the visible-side pouch contact exposes the glove and held shell.

- **Sixth gameplay batch candidate (2026-11-16):** Glacier, Monarch, Nightjar, Peregrine and Colossus are registered in source at IDs 52-56 (30 additions / 57 total), with profile version 9. Build and focused checks pass (438 weapon, 381 hand, 178 Armory, 90 profile and 83 graphics checks), and 60 native views are reviewed and archived. The quiet full run passes all 51 suites / 5,020 checks and 80 networking checks; standalone horde behavior matches, with a retained CPU wall-time outlier. GPU acceptance remains deferred. This includes three bolt-action precision rifles across batches 5-6 and three semi-automatic rifles with distinct capacities, rates and handling mass. Twenty authored models remain unregistered.

- **Fifth gameplay batch candidate (2026-11-16):** Riptide, Ironclad, Undertow, Thunderhead and Longview are registered at IDs 47-51, bringing source gameplay registration to 25 additions / 52 total. Shell-fed semi-automatic, box-fed semi-automatic, pump and detachable-box bolt handling are distinct. The build passes 411 weapon, 351 hand, 177 Armory and 83 graphics checks; 60 native views plus three Riptide pose candidates are archived. A full 4,933-check run passes before the later screamer correction; the subsequent quiet run passes all 51 suites / 4,946 checks, 80 networking checks and 201 standalone zombie checks. Riptide loading-port visibility and final acceptance remain open. Historical batch-03 captures are now archived as diagnostic evidence. Source profile version 8 migrates the prior 47-weapon roster. The latest `origin/main` fetch has no unmerged commits. GPU benchmarks remain deferred at the user's request, and the separate main folder stays untouched.

- **All fifty model designs authored (2026-11-16):** all 50 original models / 150 LODs pass 83 graphics checks and are packaged with sockets/material metadata. Last-batch side/three-quarter review and a 1,225-pair whole-arsenal comparison are recorded in [batch 10](weapons/batch-10.md). The comparison exposed a near-duplicate shotgun outline; Undertow was revised. Gameplay remains twenty additions / 47 total, with thirty authored models awaiting integration. This completes source geometry production, not the fifty-weapon gameplay deliverable or the graphics overhaul. Zombie T44, deferred GPU benchmarks, remaining gameplay/visual acceptance and the other graphics phases stay open. No primary promotion or changes to the separate main folder occurred.

- **Ninth art batch authored (2026-11-16):** Outrider, Palisade and the first three revolvers bring source/packaged art to 45 models / 135 LODs, passing 83 graphics checks. Five-view sheets and contact/proportion corrections are recorded in [batch 09](weapons/batch-09.md). Gameplay remains twenty additions / 47 weapons; 25 authored models await registration and five designs remain unbuilt. A fresh fetch still finds main fully merged. Zombie T44, deferred GPU acceptance and remaining graphics phases stay open; the primary runtime and separate main folder are untouched.

- **Forty authored models / fourth gameplay batch reviewed (2026-11-16):** source registers twenty additions / 47 weapons. Its full run passes 50 of 51 suites with 4,855 PASS lines; the remaining failure is zombie T44. All 80 standalone network checks pass. The corrected shotgun reloads pass 381 weapon checks; sixty effective FP/world/preview cases are reviewed, with seven superseded captures retained. Forty models / 120 LODs pass 83 graphics checks; twenty models are unregistered and ten designs remain unbuilt. LMG and pistol silhouettes were revised after review. Benchmarks remain deferred at the user's request, no primary promotion occurred, and the separate main folder is untouched. [Batch 04 evidence](weapons/batch-04.md).

- **Shadow recovery and fourth arsenal batch (2026-11-16):** explicit base-LOD atlas comparison restores Desert CSM output in twelve reviewed captures across all presets plus two held-weapon world captures. The legacy material table overrun is fixed; two shader-failure/legacy pairs are pixel-identical. A fresh fetch confirms `origin/main` is already merged. Thirty original models / 90 LODs pass 82 graphics checks; source now registers twenty additions / 47 total, with the fourth gameplay batch still building and unvalidated. Ten authored models are unregistered and twenty designs remain unbuilt. An intermittent zombie movement audit remains open. At the user's explicit request the separate main game stays running and GPU benchmarks are deferred; prior corrupt Desert rows remain withdrawn, and no primary-build promotion occurred. [Recovery evidence](images/graphics/arsenal/csm-recovery/README.md).

- **Arsenal scene regression under investigation (2026-11-16):** the 42-weapon build passes 4,781 full-suite checks and 80 network checks; 60 SMG captures validate on map 0. Native Desert scene review exposes corrupt/black CSM output in PBR arsenal candidates, while the frozen CSM/first legacy-rifle checkpoint and single-shadow control render correctly. Affected Desert benchmark rows are diagnostic and do not count as acceptance; no promotion occurred. A separate legacy-material prewarming overrun is fixed and two shader-failure/legacy pairs are pixel-identical. Twenty-four source models / 72 LODs pass geometry checks; nine remain unregistered, and 26 designs are still unbuilt. Clean-build and GL-state diagnosis continue.


- **Third arsenal batch in validation (2026-11-16):** main `0e974a1` is merged. Source registers 15 additions / 42 total weapons; 15 original models / 45 LODs pass native geometry checks. The 42-weapon build passes all 51 suites / 4,781 checks plus 80 standalone network checks; SMG capture/performance acceptance continues. The preceding 37-weapon renderer adds named optic glass and safe shared scalar-uniform caching; four native pairs are pixel-identical. A quiet five-map 1080p MEDIUM sweep reaches 63-79 FPS; percentile smoothness and HIGH headroom stay open. A subsequent full suite has one zombie movement audit failure; its standalone rerun passes, and both are retained. Thirty-five weapon designs and the remaining graphics phases are unfinished. `BREACH-main` remains untouched.

- **Main refreshed again (2026-11-16):** merged `origin/main` at `0e974a1`, preserving continuous Hunt disguise rotation and the Pool installer launcher fixes alongside the graphics/arsenal work. Combined protocol is 43; main is 41. Ten added rifles are registered in source (37 total), with merged functional, visual and performance checks pending. All work remains inside `D:\Game\BREACH`.
- **Arsenal expansion / second rifle batch in validation (2026-11-16):** ten original rifle designs now have 30 authored LODs, named assemblies and packaged authoring/socket metadata. The second five are registered in source as IDs 32–36; their merged build/gameplay/visual acceptance is pending. The preceding 32-weapon checkpoint passes 4,620 full checks plus 80 networking checks. Its full 1080p MEDIUM sweep is 60–76 FPS; Desert 16.62 ms wall / 12.34 ms GPU and Tower 16.44 / 12.72 ms. HIGH Tower remains 17.41 ms GPU; smoothness and wider graphics work remain open. Inventory/XP/upgrades reserve 96 entries; ownership and compatibility use three words, with versioned save migration and protocol 42. Current side/reload smoke captures and live previews pass; complete capture/fallback evidence is being finalized. Forty further weapon designs remain unimplemented. Latest main `0e974a1` is fetched and will be merged after the current build; the separate main folder remains untouched.
- **Main refreshed / first rifle batch still in validation (2026-11-16):** merged `origin/main` at `4366dc2`, including local Pool Day installation and expanded Hunt props/scans. Preserved build dependency fingerprints and physical rifle rendering. Combined network protocol is 41; main uses 40. Before this merge all 51 suites / 4,586 checks passed, including corrected reload handling and a zombie watchdog retry regression. Five additional rifles are implemented; their final visual/performance acceptance and the remaining 45 weapons remain open. The separate main working folder is untouched.
- **Main refreshed / rifle integration in validation (2026-11-16):** fetched and merged `origin/main` at `a1462ef` (Pool Day, Hunt refactor and Evolution arcade). Preserved the expanded runtime vertex format in both classic BSP opaque and translucent readers. First five original rifle models and gameplay bindings are implemented in source, pending build, gameplay, visual and performance acceptance. Combined network protocol is 40 with an explicit roster-count guard; main uses 39. No new rifle batch is accepted or promoted yet; all remaining graphics and arsenal work stays open.
- **CSM foundation validated (2026-11-16):** Desert has stable 2/3/4-cascade atlases, overlap blends, spatial static-depth batches and conservative caster culling. All 47 suites / 4,381 checks pass; 126 images and three pixel-identical recovery pairs validate. Full MEDIUM is 63?77 FPS; Desert GPU 12.41 ms MEDIUM / 16.91 ms HIGH. HIGH and smoothness budgets remain open. Playable build updated with settings preserved. See `docs/images/graphics/csm/`. The 50-brief production catalog reserves IDs 27?76, but no new playable weapons are registered. SSAO, remaining art/lighting/FX/post/global rollout and all 50 additions remain pending.
- **Shared frame-data foundation validated (2026-11-16):** one 768-byte std140 buffer supplies physical world/terrain/foliage/rock/water camera, lighting, shadow and sky-probe data; legacy/custom shader uniform paths remain compatible. All 47 suites pass (4,371 checks); 28 images validate and five interface/recovery pairs are pixel-identical. Full MEDIUM is 69-82 FPS, Desert 11.50 ms GPU / p95 15.80 ms. HIGH is 18.00 ms in the full sweep; headroom remains open. Same-binary controls show +0.25/+0.28 ms GPU at MEDIUM/HIGH and no clear CPU gain: shared infrastructure, not a claimed speedup. Fixed an old UBO target enum; all 51 manual GL constants match Khronos. See `docs/images/graphics/frame-ubo/`. CSM/SSAO, more art/species, temporal QA/global rollout and all 50 additions remain open.
- **Cactus/oasis foundation validated (2026-11-16):** three original ribbed cactus variants (6,170/1,600/620 triangles) with an attributed authored CC0 skin, and a cheap sky-reflected/absorbing/rippled pond surface. Native RNG/colliders/ballistic proxies and pond height remain intact. All 47 suites pass (4,368 checks), 65 models / 310 payloads and 38 images validate. Full 1080p MEDIUM is 65-82 FPS; Desert 12.14 ms GPU, p95 21.90 ms (smoothness still open); HIGH 15.52 ms GPU. Same-binary added GPU cost is 0.34 ms MEDIUM / 0.13 ms HIGH. Frozen runtime verifies 680 local assets; a reusable copy tool prevents asset-path fallback from hiding incomplete copies. See `docs/images/graphics/cactus-water/`. More species/impostors, continuous QA, CSM/SSAO, remaining art/global rollout and all 50 additions remain open; no full Desert-slice completion is claimed.
- **Terrain/rigid-rock foundation validated (2026-11-16):** Desert now uses a shared 385-square heightfield, three mesh LODs/skirts, four scanned material-array layers, triplanar rigid rocks/plateau, ambient ground contact shading and shared local lights. All 47 suites pass (4,364 checks); 62 models, 300 attributed payloads and 32 images validate. Full 1080p MEDIUM sweep is 68-86 FPS; Desert 11.49 ms GPU / p95 16.22 ms. HIGH Desert is 18.24 ms in the initial full sweep, 16.09 ms in a complete same-binary repeat versus 14.03 ms native control: headroom remains open. Six separate generic map-audit failures reproduce in the previous frozen build and are retained. See `docs/images/graphics/terrain-rocks/`. Missing species/cactus/water, temporal LOD/shadow QA, CSM/SSAO, remaining art/FX/post/global rollout and all 50 additions remain open; this is not completion of the full Desert slice.
- **Sky/ambient/weather checkpoint validated (2026-11-16):** cached four-octave cloud density, shared integrated wind, depth-tested Desert dust, and Desert sky-captured SH/GGX ambient for physical world materials and foliage. All 47 suites pass (4,350 checks), 299 payloads and 34 images validate. Full 1080p sweep: MEDIUM 64-80 FPS; Desert 74 FPS / 10.53 ms GPU / p95 16.88 ms. Same-binary Desert control saves 0.79 ms GPU including IBL; night sky saves 0.68 ms. An initial zombie T46 failure and successful isolated/full reruns are retained. See `docs/images/graphics/sky-ibl/`. Terrain/real rocks, CSM/SSAO, remaining art/weather rollout, temporal QA and all 50 additions remain open. This is not completion of the full Desert slice.
- **Phase 0 harness and references implemented (2026-11-15; validation gate open):** corrected yaw/pitch and blocked camera poses; 96 reviewed 1280x720 PNGs (24 poses x four tiers), including enemy/explosion fixtures, in `docs/images/graphics/baseline/`. Added serial benchmark/review tools, subset-safe manifests and engine/config hashes.
- **Phase 0 measurements recorded:** all four tiers x maps 0-4 at 1920x1080 in `docs/PERF.md`, with GPU passes, raw wall percentiles, CPU update/submit split, load times and upload accounting. MEDIUM: 69-78 FPS, GPU 10.74-12.42 ms after the main game was closed. Benchmark-only GPU completion prevents private-desktop queueing from falsifying FPS; demo autofire is disabled. LOW currently ignores its requested render scale because post is off.
- **Phase 0 audit/architecture:** native CSV extended to 189 material slots across 27 maps, with actual file dimensions, provenance, optional AO and fallback/mismatch notes. `docs/graphics-architecture.md` records the pipeline decisions and memory-counter limits; resident VRAM is unavailable on this Intel driver.
- **Validation still required before closing Phase 0:** build passes; first full tests 44/46, final full run 43/46. PvP reconnect/spawn failures reproduce with pre-change implementations. The additional T44 zombie movement audit passes standalone in both builds but failed once in the full suite. Details: `docs/images/graphics/baseline/validation.txt`. Gameplay, networking and protocol 34 are unchanged.
- **Main integrated (2026-11-15):** fetched origin and merged `origin/main` (`3432ac4`) as `765c302`, retaining PR #28 graphics performance/reconnect fixes and PR #29's six Evolution weapons. Current existing roster is 27 and protocol is 36. Local duplicate reconnect work was superseded by upstream. Fresh merged validation is running; Phase 1 material source preparation is underway.
- **Phase 5W (new, see below):** 50-weapon arsenal from `docs/WEAPON_ARSENAL_SPEC.md`. Not started.
- **Updated main validation (2026-11-16):** clean merged build passes all 46 suites. The first post-merge crash was a mixed-header object build and is excluded; content fingerprints now guard incremental builds. Fresh 1080p references in `docs/images/graphics/post-main/`: 20 benchmark rows, 18 reviewed Desert Outpost PNGs. MEDIUM 69-80 FPS; Desert GPU 10.37 ms, world 2.98 ms. LOW now honors 0.75 scale. This supersedes the earlier Phase 0 test/scaling limitations.
- **Phase 1 implementation in progress:** 20 attributed scanned CC0 sets with BC1/BC5 mip chains and image fallbacks; material table and separate physical surface parents; tangent/AO vertex extension with compatible Dust II disk decoding; modular GGX shader and Desert palette; compressed loader/residency policy; graphics headless checks. First PBR build/visual/performance validation remains pending. Vegetation, IBL, full surface migration and the 50 additions are not yet complete.
- **Material foundation validated (2026-11-16):** 22 physical sets (20 new scans + two dedicated existing canvas/plank exports), all 47 suites pass, 783 native audit rows, 18 scene + 54 isolated material/fallback images reviewed. MEDIUM 71-78 FPS; Desert 10.48 ms GPU (+0.11 ms), largest MEDIUM GPU delta +0.47 ms. See `docs/images/graphics/phase1/`. Shader specialization, position-only world depth streams and tiered smooth macro/full map blending meet the cost gate; a noisy pixel-stochastic trial was rejected. This is a foundation checkpoint, not completion of the full slice: triplanar rock, vegetation, terrain, lighting, remaining surfaces and all 50 weapons remain.
- **Plant import preparation:** 51 Poly Haven variants plus two original-trunk/CC0-frond palms are converted with three LOD ranges and wind weights. All 53 files pass the model-reader validation; source/runtime hashes and licences are recorded. The instancing/foliage renderer is being wired into Desert; no placed-vegetation upgrade is claimed yet.

- **Vegetation foundation validated (2026-11-16):** imported Desert palms, five-stem leaf clumps, dry shrubs and grass now render with instancing, three LOD ranges, alpha cutouts, wind, shadows and native-resource/draw fallbacks. Original RNG, colliders and bullet triangles are retained; all 47 suites pass. MEDIUM: 630 placements / 13 cells / 14 variants / six atlases. Final full sweep: 62-76 FPS across maps, Desert 13.25 ms GPU / 16.18 ms wall (p95 18.49 ms); headroom and percentile smoothness still need work. Forty-eight reviewed/logged captures and 20 benchmark rows are in `docs/images/graphics/vegetation/`. Eight original rock shapes are prepared and parsed, not yet placed. The full Desert slice, shared weather wind, missing species/impostors, terrain/rocks, lighting and all 50 weapons remain open. Sky/IBL + weather optimization comes next to recover budget before further rendering cost.

## 0. Ground rules

- **Do not rewrite working systems.** Gameplay, physics, networking (`NET_PROTO` 36), weapons, animation, menus, tests stay intact.
  Rendering changes must never alter the wire format or simulation. No `NET_PROTO` bump should be needed.
- **Stack is fixed: C++17, Win32/WGL, OpenGL 3.3 core, no engine.** Anything above 3.3 must be a *runtime-detected extension with a fallback*
  (check `glGetString(GL_EXTENSIONS)` / `GL_NUM_EXTENSIONS`, log the result). `glDrawElementsInstanced`, `glVertexAttribDivisor`, UBOs and
  `glTexImage2D` with compressed formats are core 3.1/3.3 or widely available but are **not yet loaded** in `gl_loader.cpp` - add them there.
- **Every expensive feature = quality-tier switch + cheaper fallback + env-var A/B kill switch** (house style: `MW4_NOAO`, `MW4_FSR`, `MW4_WEATHER`).
- **Measure before and after** with the existing tools (`--bench`, F3 graph, `MW4_PERF=1`, `--shot` with `--static`). The dev machine is an
  Intel UHD 730 iGPU, MEDIUM tier, 0.85 render scale, ~90 fps at 1080p. Use GPU pass ms, not wall ms (machine is noisy). Budget: **MEDIUM must stay
  >= 60 fps at 1080p on that iGPU**; HIGH/ULTRA may spend more.
- Respect `docs/PERF.md` findings: do not restructure `shadowCalc` (Intel compiler penalty), avoid the `cov > 0` branch around cloud noise
  (miscompiles on Intel), full-screen passes cost ~1-1.4 ms each at 1080p on the iGPU, so every new full-screen pass needs a justification.
- Build: `powershell -File build.ps1`; tests: `Breach.exe --alltests --mute` must stay green after every phase. New logic gets a headless
  `[tag] PASS/FAIL` line in the matching `*_test.cpp`. Work in a feature branch; small commits per phase. **Commit messages must not mention
  Claude/Anthropic/AI and carry no co-author trailer** (user's global rule).
- Where the brief's ideal conflicts with reality (e.g. SSR, TAA, volumetrics on an iGPU) the rule is: implement it for HIGH/ULTRA only, or
  implement the cheapest faithful approximation, and say so in the phase report. Do not silently skip and do not fake it.

## 0b. Realistic limits (read before planning any work)

1. **Geometry is code-built.** Props, weapons and soldiers are assembled from primitives (`models.cpp`, `models_weapons.cpp`, `level_props.cpp`).
   Serious Sam 4 uses hand-sculpted studio art. Lighting, materials and textures will lift the look a lot, but **silhouettes only improve if real
   model files are brought in or far more detailed models are hand-built.** Therefore "new 3D art" is an explicit, separately tracked step (Phase 2.5
   and Phase 5), not an implied side effect of shader work. Do not claim a weapon/prop/character is "upgraded" if only its shader changed.
2. **Frame budget is nearly spent.** `docs/PERF.md`: about 13 ms/frame on HIGH at 1080p on the dev iGPU (UHD 730); 60 fps allows 16.7 ms, so only
   ~3 ms of headroom on HIGH. Therefore:
   - Cheap, high-impact work ships first and must fit inside MEDIUM/HIGH: PBR textures, vegetation/terrain/rocks, sky, IBL ambient, colour grade.
   - **Expensive effects are ULTRA-only by default: SSR, TAA, volumetric light shafts, motion blur, DoF, PCSS, heat distortion.** They may be promoted
     to HIGH only if measured within budget on the dev iGPU-class reference (state the numbers).
   - Any new full-screen pass must show its measured GPU ms; reject it if it pushes HIGH over 16 ms on the reference machine.
3. **OpenGL 3.3 core limits**: no compute shaders (so no compute-based culling, GPU particles via compute, or clustered lighting), no SSBOs, no
   `glMultiDrawIndirect`, no bindless textures, no tessellation. Use transform feedback / instancing / texture-based tricks instead, and gate anything
   newer behind runtime extension checks with a 3.3 fallback.
4. **Already done (don't redo):** HDR target, tonemap, soft-edged PCF shadows, bloom, sharpening, some real PBR texture sets, baked vertex AO.
   **Truly missing:** physically based shading model, vegetation, terrain blending, screen-space/ambient occlusion from the sky, better sky, real models.

**Delivery order is therefore: textures/materials -> sky + IBL ambient -> terrain + vegetation + rocks -> CSM/SSAO -> real-model art passes -> Ultra-only extras.**

## 1. Audit summary (what already exists, verified in the repo)

| Area | Current state | Where |
|---|---|---|
| API | GL 3.3 core via `wglCreateContextAttribsARB`, hand-rolled loader (42 entry points, **no instancing, no UBO, no compressed-texture entry points**) | `gl_loader.*`, `game_setup.cpp:231` |
| Scene shader | One uber shader, 4 compiled variants (`F_NORMAL`, `F_OPSURF`, `F_LIGHTS`). Blinn-Phong-style sun + hemispheric ambient + bounce, **not PBR**: `uRoughness`/`uSpecular` floats, roughness map, normal map via **screen-derivative TBN (no tangents)**, 12 point lights, flashlight cone, fog | `game_shaders.h` |
| Materials | 7 `MatId`s (ground, asphalt, concrete, metal, wood, sand, white). `assets/pbr/*` has 5 CC0 sets (color/normal/rough/ao, JPG, 1K-2K). Many props/guns/skins use **procedural generated textures** (`tex_gen.cpp`, `camo_gen.cpp`, `genGunMaps`). No metallic map, no AO map sampled in scene shader, no height/parallax | `tex_gen.cpp`, `render.cpp:470-500`, `assets/pbr` |
| Textures | RGBA8 / sRGB RGBA8 + mipmaps + anisotropy (`createTextureEx`). **No texture compression**, no streaming, no atlas/array | `render.cpp` |
| Shadows | Single 2048/4096 depth map, camera-fit ortho box (R 36-58 m), texel snapping, hardware PCF poisson (4-12 taps by tier). **No cascades**, no contact shadows | `render.cpp:1430+`, `PERF.md` |
| HDR / post | `R11F_G11F_B10F` scene FBO, dual-filter bloom, ACES tonemap, FXAA, vignette/grain, CAS sharpen, optional upscale pass, dynamic-resolution governor. **No SSAO, SSR, TAA, DoF, motion blur, grading LUT, god rays** | `PostPipeline` in `render.h`, `COMPOSITE_FS` |
| AO | Baked analytic vertex AO near colliders (`level_bake.cpp`) | `level_bake.cpp` |
| Sky | Procedural gradient + sun halo + 2-octave noise clouds; Dust2 uses a classic sky PNG | `SKY_FS` |
| Weather | Screen-space rain/snow/dust overlay, wet-surface spec | `weather.cpp` |
| Particles | CPU particles, camera-facing sprites + streaks, soft textures (generated), additive/alpha, decals (bullet hole atlas) | `render.cpp` `ParticleSystem` |
| Geometry | Levels are built from **primitives** (boxes, cylinders, lathe, capsules, rounded boxes) via `MeshBuilder`/`level_kit`. 20+ maps, 5 menu maps + many hidden. **No vegetation system, no terrain/heightmap, no instancing, no LOD, no mesh file importer for levels** (only `.bwm` creatures, `.obj` heads, BSP-style dust2 `world.bin`) | `level_*.cpp`, `models*.cpp` |
| Culling | Enemy frustum culling; level chunk culling exists but is **off** (measured worse) | `PERF.md` Wave 2 |
| Presets | `quality` 0-3 (LOW/MEDIUM/HIGH/ULTRA), render scale, auto governor, GPU auto-classify on first run | `gfx_perf.*`, `settings.*` |
| Instrumentation | GPU timer ring per pass, F3 graph, `--bench`, `--shot`, `--freecam`, `--static`, `--demo`, `MW4_RES` | `gfx_perf.*` |

### Biggest visual gaps (drive the priority order)
1. Surfaces are not physically based (no metallic, no energy-conserving spec, no IBL), and many materials are procedural noise.
2. Levels are primitive boxes - flat walls, no props density, no vegetation, no rocks/terrain, no real trees/grass.
3. Lighting: one shadow map, flat hemispheric ambient (no IBL/probe, no SSAO), no sky-driven ambient.
4. Viewmodels/enemies are low-poly procedural assemblies with generated textures.
5. FX are CPU sprites with generated blobs; no light from explosions on world besides point lights (verify), no heat/refraction.
6. No texture compression/streaming -> VRAM and load time will explode if textures are simply upscaled.

## 2. Architecture decisions (make these first, document in `docs/graphics-architecture.md`)

1. **Material system**: introduce `Material` struct (`albedo, normal(+optional packed), orm (R=AO,G=Roughness,B=Metallic), emissive, height?`,
   scalar fallbacks, `uvScale`, `detail`, flags). Keep the `MatId` enum as an index into a material table so all level code keeps working.
   Packing ORM into one texture cuts samplers and bandwidth (important for iGPU).
2. **Tangents**: add a tangent attribute to `Vertex`/`MeshBuilder` (or compute per-mesh at upload). Keep the derivative-TBN path as the
   fallback for meshes without tangents. Verify `Vertex` stride changes against every user of `Mesh::upload` (armory preview, viewmodel, extraction models).
3. **Shader structure**: split `game_shaders.h` into per-feature GLSL chunks (`pbr.glsl`, `shadow.glsl`, `ibl.glsl`, `fog.glsl`) assembled with `#define`
   variants. Keep `MW4_SCENEFS` hot-reload working. Add a shader-variant cache so only used permutations compile (startup time).
4. **Per-frame UBO** for constants (camera, sun, fog, shadow cascades, IBL params) to cut uniform churn.
5. **Render order** (target): shadow cascades -> depth pre-pass (already exists) -> [SSAO + blur at half res] -> opaque scene (PBR + IBL + CSM) ->
   sky -> transparents/particles/decals -> [SSR/volumetric HIGH+ only] -> viewmodel -> post (bloom, DoF?, motion blur?, TAA/FXAA, grade, tonemap).
6. **Asset pipeline**: keep loose files under `assets/`; add an offline `tools/` script (Python, like `convert_creature_textures.py`) that converts source
   PBR sets to **BC1/BC3/BC5/BC7 DDS with mips** (or at minimum KTX/DDS) plus packs ORM. Runtime loads DDS if `GL_EXT_texture_compression_s3tc`
   (+`GL_ARB_texture_compression_rgtc` for BC4/5) is present, else falls back to the JPG/PNG path with a lower mip bias. Write a small loader
   (no new heavy dependency; `stb_image.h` already vendored; `stb_dxt.h` is a small single-header acceptable for the offline tool).
7. **Mesh asset format**: reuse the existing `.bwm` pattern or add a compact `.bmesh` (positions, normals, tangents, uv, indices, LOD ranges, material ids)
   with an offline converter from glTF/OBJ. Needed for trees, rocks, props, weapons. `.obj` import already exists for heads (`models_operators.h`) - extend, don't duplicate.

## 3. Phased roadmap

Each phase ends with: green `--alltests`, bench numbers at LOW/MEDIUM/HIGH/ULTRA appended to `docs/PERF.md`, before/after screenshots in
`docs/images/graphics/<phase>/`, and a short note listing remaining weaknesses. Do the phases in this order (matches the brief's priority list).
Phases 1-3 are the core deliverable; later phases are only worth starting once those look right.

### Phase 0 - Baseline & harness (small, do first)
- Record baseline bench (all 4 tiers, maps 0-4) and screenshot set with fixed camera poses per map and per subject
  (terrain, vegetation-area, rocks, building, weapon, enemy, shadows, explosion, wide outdoor). Script it: `tools/capture-graphics.ps1`
  modeled on `tools/capture-weapons.ps1`. Commit baseline images (small, e.g. 1280x720 PNG) under `docs/images/graphics/baseline/`.
- Add VRAM + load-time reporting: log `GL_NVX_gpu_memory_info` / `GL_ATI_meminfo` when present, plus own texture/mesh byte counters, and time
  `buildLevel` + shader compile + texture load into `mw4.log` (`[load]` lines). Add CPU frame ms split (update vs render submit).
- Extend `gl_loader` with: instancing, UBO, `glCompressedTexImage2D`, `glTexStorage2D` (if available), `glBlitFramebuffer`, `glDrawBuffers` (MRT), `glFramebufferTexture` variants. Log an extension report at startup.
- Material audit: `docs/maps/native-material-audit.csv` already exists - extend it to list every texture/material per map, its source (CC0 file vs procedural), and resolution.

### Phase 1 - PBR materials & real textures (priority 1)
1. Implement the PBR shading model in the scene shader: GGX NDF, Smith-Schlick visibility, Schlick Fresnel, metallic workflow (F0 = mix(0.04, albedo, metallic)),
   energy-conserving diffuse. Linear-space throughout: albedo textures as sRGB (already supported by `createTextureEx`), vertex colours converted to linear
   once, output through the existing ACES path. Keep the old shader as `MW4_OLDPBR=1` A/B path for one release.
2. Material table + ORM packing; update `genMaterialMaps`/loaders; migrate the 7 `MatId`s to real PBR sets first, then split generic buckets:
   *do not reuse one texture for unrelated materials* - add distinct sets for brick, plaster/stucco, painted metal, rusted metal, corrugated sheet,
   asphalt, cracked concrete, gravel, dry soil, mud, sand, grass-dirt, rock, bark, wood planks, roof tiles, glass, rubber, fabric.
3. **Source textures**: pull CC0 sets (ambientCG / Poly Haven - both CC0) at 1K-2K, hero 4K only for terrain/rock/weapon. Record each in `sources.json`.
   If the agent has no internet access it must say so and use the best available existing sets rather than inventing noise textures.
4. Anti-tiling for large surfaces: world-space UV with **two-scale blend** (macro/detail) + per-tile random rotation/offset ("texture bombing" or hex tiling)
   in the shader behind a flag; low-frequency macro colour variation map to break repetition. Detail normal map at close range.
5. Parallax/height: only for hero surfaces on HIGH+ (cheap steep parallax with few steps) or skip; vertex displacement not needed yet.
6. Mipmaps + anisotropic (already) + mip bias per tier. Add DDS/BC compression path from section 2.6 and **texture memory budget** with a log of total VRAM.
7. Acceptance: no visible stretch on world-space-UV surfaces; roughness never uniform (maps carry variation); no surface brighter than physically plausible;
   side-by-side screenshots of concrete, metal, asphalt, wood, sand before/after; MEDIUM frame time within +0.5 ms of baseline.

### Phase 2 - Terrain, vegetation, rocks (priority 2; the biggest visual leap) - exact method in section 7
1. **Terrain system** (new `terrain.cpp/.h`): heightmap-based chunked mesh (e.g. 32 m chunks, 3 LODs, skirts), generated from a per-map definition
   (fractal + hand-placed features, seeded for determinism) or imported PNG height. Splat map (RGBA = 4 layers) blending 4 PBR layers with
   **height-based blending** (use each layer's height/AO for crisp transitions), world-space triplanar only on steep slopes. Must feed `colliders`
   / ground-height queries (`bounce` particles already ask for "real ground height"; `collision.cpp`) - reuse the existing ground-height hook; add a
   `terrain.heightAt(x,z)` and make collision/nav consult it. Keep flat-floor maps unchanged. Start with one outdoor map (Desert Outpost or a new map) as the proving ground.
2. **Instancing infrastructure**: `InstanceBatch` (per-mesh per-LOD buffer of mat4 + per-instance tint/seed), drawn with `glDrawElementsInstanced`.
   CPU frustum culling per chunk cell (28 m cells were measured *worse* for static level geometry, but instanced vegetation is different - cull cells, not objects, and measure).
   Distance-based density + LOD switching + dithered cross-fade; optional billboard impostors for far trees.
3. **Trees**: 4-6 species/variants (pine, broadleaf, dead tree, palm/scrub for desert) built as real meshes (CC0 meshes from Poly Haven/Quaternius, or generated with
   a procedural L-system tool in `tools/` that outputs `.bmesh` with trunk/branch/leaf-card submeshes). Leaf cards with alpha-tested + alpha-to-coverage
   (MSAA not available -> use hashed/dithered alpha), translucency term (back-lit foliage), vertex-colour wind weights, GPU wind in the vertex shader (global wind direction
   shared with `weather.cpp`), per-instance random scale/rotation/colour tint. 3 LODs + billboard.
4. **Grass & ground cover**: GPU-instanced crossed-quad or blade-cluster meshes (3-5 variants incl. flowers/dry tufts), density driven by a per-terrain
   density map and distance, colour variation from a low-frequency noise (and terrain albedo match), wind sway, fade/cull by distance. Strict budget on iGPU: LOW = off or sparse,
   MEDIUM = short range. Plus **scatter pass** for pebbles, debris, twigs, shrubs using the same instancing.
5. **Rocks/cliffs**: 6-10 sculpted-looking rock meshes (CC0 scans or generated by displaced icospheres with the displacement baked into real normals + detail) in several sizes,
   proper rock PBR set with triplanar/blend of moss/sand on up-facing normals (slope/normal-based material blend in shader). Larger cliff pieces for map borders so
   edges are never visible walls; distant mountain silhouettes (low-poly ring meshes with atmospheric fog).
6. Decals & contact shadows: ground-contact darkening under rocks/trees/props (bake-time AO decal or blob + the SSAO from Phase 3).
7. Collision: trees = capsule/cylinder colliders at the trunk, rocks = simplified hull/box set; register in `colliders`; extend `collision_test.cpp`/`stair_test.cpp` expectations (maps are iterated by tests - all must still pass).
8. Acceptance: a dedicated "vista" camera on the proving map shows varied (non-repeating-looking) vegetation, no obvious tiling; HIGH holds >= 60 fps on a mid GPU, MEDIUM >= 60 on the iGPU with reduced density; vegetation never blocks navigation (nav mesh tests `nav.cpp`).

### Phase 2.5 - New 3D art (explicit step; geometry won't improve without it)
- Build a model import path first (`.bmesh` + glTF/OBJ converter, section 2.7) and a **model manifest** (`assets/models/manifest.json`: name, source URL, licence, tri count, LODs).
- Source real CC0 / CC-BY meshes (Poly Haven, Quaternius, Kenney, Sketchfab CC0 where verifiable) for: trees, rocks/cliffs, shrubs, barrels/crates/pipes/vehicles,
  building modules. If internet access is unavailable, say so and hand-build the highest-impact items procedurally instead (trees via L-system, rocks via displaced icospheres).
- Replace the worst code-built props first, ranked by on-screen frequency per map; keep collider footprints identical so tests and nav don't change.
- Track progress as a count in the phase report ("N of M prop types replaced"), so shader-only changes are never reported as model upgrades.

### Phase 3 - Lighting & shadows (priority 3)
1. **Cascaded shadow maps**: replace the single camera-fit box by 3 cascades (2 on MEDIUM, 1 + fade on LOW) in a `sampler2DArrayShadow` or atlas, with
   stable texel-snapped cascades (reuse the snapping logic from `PERF.md` item 4), cascade blend band, and per-tier resolution. Keep PCF poisson with per-cascade tap counts
   (respect the `shadowCalc` structure warning). Static-geometry shadow caching optional (flagged "not done" in PERF.md).
2. **IBL / sky-driven ambient**: render the procedural sky into a small cube map (once on map load and when time-of-day changes), prefilter to a roughness-mip chain
   (GGX, cheap importance-sampled or convolution) plus 9-coefficient SH irradiance; replace the flat hemispheric `uAmbient`/bounce with
   `diffuse = irradiance(N)`, `spec = prefiltered(R, rough) * envBRDF` (analytic split-sum approximation, no LUT texture needed). Cost is mostly one cube fetch; per-tier size 32/64/128.
   Interiors/dark maps: per-map ambient probe colour override (a few hand-placed local probes or just a per-room tint) instead of the sky.
3. **SSAO** (GTAO-lite or HBAO-lite) at half-res on the existing depth texture (reconstruct view-space normals from depth or use the depth pre-pass),
   edge-aware blur (bilateral, 1 pass separable if budget allows), applied to *ambient/IBL only* (not direct sun). Tiers: LOW off (keep baked vertex AO), MEDIUM 6 samples half-res,
   HIGH 12 samples, ULTRA 16 + full-res blur. Remember "baked AO" already exists - avoid double-darkening (reduce bake strength when SSAO is on).
4. Soft shadows: contact-hardening PCSS only on ULTRA if cheap enough; otherwise tuned PCF radius per cascade.
5. Lights: keep the 12-point-light cap, but add per-tier caps; muzzle flash as a short-lived dynamic light (verify existing); explosions spawn an intense, fast-decaying
   point light + warm bounce on surroundings; flashlight spot with optional shadow on ULTRA only. Weapon light on viewmodel with its own cheap shadow/AO term.
6. **Fog & atmosphere** (cheap, all tiers): height fog + distance haze with sun in-scatter (extend existing exponential fog), aerial perspective that shifts colour toward sky horizon with distance
   (cheap analytic Rayleigh-ish gradient). **Volumetric light shafts** (ULTRA only): screen-space radial (god-ray) pass from the sun, quarter-res, skipped when the sun is off-screen.
7. SSR (ULTRA only): half-res, linear ray-march in view space limited to ~30-40 steps, fall back to IBL where rays miss; apply to wet/metal/glass surfaces only
   (roughness gate). On HIGH and below use IBL reflections plus a cheap fake for puddles/water. Promote to HIGH only if measured within budget.
8. Colour grading: add a small 3D LUT or analytic grade (lift/gamma/gain, saturation, subtle filmic contrast) into `COMPOSITE_FS`, per-map grade presets (desert warm, night cold, etc.).
   Avoid oversaturation and crushed black shadows - check histograms of screenshots.
9. Acceptance: shadows stable (no shimmer when rotating), no light leaks at walls, no black-pit interiors, no overexposure; HDR exposure auto/tuned per map.

### Phase 4 - Buildings & environmental detail (priority 4)
1. Upgrade `level_kit` helpers so walls/floors get: per-surface PBR material, bevels (use `addRoundedBox`-style small chamfers), trim pieces (baseboards, cornices),
   window frames with real glass material (glass = transparent PBR + SSR/IBL reflection), roof structures, parapets.
2. Prop library (`.bmesh`): pipes, cables, vents, AC units, barrels, crates, pallets, sandbags, barriers, tires, signs, lamps, debris piles. Place via data-driven scatter
   rules (`level_props.cpp` already has props; extend with density-based dressing so large flat walls/ground never stay empty). All props instanced where repeated.
3. Decal system upgrade: cracks, stains, dirt, graffiti, damage, burn marks, puddles (projected onto world via box decal or pre-baked quads); bullet holes already exist (extend to PBR-aware material look).
   Vertex-colour dirt/weathering variation baked at build time (generalize `level_bake.cpp`).
4. Destruction details where the game supports them (shootable props): reuse existing destruction hooks only; add debris particle spawns, don't change gameplay.
5. Acceptance: every map: no 4+ m x 4+ m flat untextured/uniform surface in the default player view; screenshot review per map.

### Phase 5 - Weapons & characters (priority 5)
1. Weapons (21 weapons in `models_weapons.cpp`, attachments in `viewmodel.cpp`): replace primitive assemblies with higher-poly meshes carrying ORM/normal textures.
   Realistic approach given no 3D art pipeline: (a) CC0/CC-BY weapon models converted to `.bmesh`, **or** (b) improved procedural modeling with bevels/more detail plus
   proper per-part PBR material sets (nitride steel, polymer, anodized alu, wood, rubber) and baked wear maps. Pick per weapon, keep silhouettes recognisable, keep attachment mount points (`attMountP` etc.).
   Viewmodel gets its own FOV, depth range, and lighting (IBL + a fixed fill light) so metal reads well; wear/scratch via detail normal + roughness variation.
2. FX on weapons: muzzle flash (multi-layer: flash cards + volumetric-ish smoke puff + dynamic light), shell ejection (physical casings with bounce/sound - verify existing),
   better recoil/reload animation polish only if cheap and without breaking `weapon_test.cpp` timings (animation timing is part of tests/net `reload phase`).
3. Characters/enemies: improve skin/fabric shading (subsurface-ish wrap lighting for skin, fabric sheen), higher-res albedo/normal for heads (`assets/operators`), armour/gear detail,
   cheaper LOD (enemy = 25K tris / 31 draws today: add LODs and a merged-draw path *before* adding detail). Keep skeletal/pose system and hit-reaction code; only add visual-only blends.
4. Acceptance: close-up weapon and enemy screenshots on all four tiers; enemy draw cost no worse than baseline at 14 enemies (LOD + merge pays for the detail).

### Phase 5W - 50-weapon arsenal (priority 5, runs with/after Phase 5 item 1; source: `docs/WEAPON_ARSENAL_SPEC.md`)
The spec describes 50 fictional weapons (10 AR, 8 SMG, 6 SG, 6 SR, 6 LMG, 6 pistols, 4 revolvers, 4 specialty/heavy). The game now has 27 (`WEAPON_COUNT`, `game.h`,
`models_weapons.cpp`). Read the spec fully before starting; its per-weapon shape briefs are the acceptance criteria. Treat each as its own design, never a recolor.
**Engine adaptation (the spec assumes Blender; we have none):**
- No Blender export: build every weapon procedurally in C++ with the existing `MeshBuilder` helpers (`exz`, `cylX`, `pil`, `loftPath`) in new files
  `src/models_arsenal_*.cpp` (split by class, e.g. rifles/smg/shotgun/sniper/lmg/pistol/revolver/heavy) so `models_weapons.cpp` does not balloon. Convert axes in code (spec: muzzle +X / top +Z).
- Use the shared PBR material set from Phase 1 (map spec materials `M_Metal_Black`, `M_Polymer_*`, `M_Rubber`, `M_Wood`, `M_Glass`, ... to engine material IDs); do not invent per-weapon textures.
- LODs: LOD0/LOD1/LOD2 by dropping small parts first (screws, grooves), keep silhouette. World/third-person model = simplified LOD0.
- Sockets (`Socket_Optic/Muzzle/Underbarrel/Side/Stock/Magazine`) map to existing `attMountP/attMuzzleP/attGripP`; extend arrays, do not break the attachment system.
**Integration constraints (do these first, they are the real work):**
1. Arrays sized by `WEAPON_COUNT` (`WEAPONS`, `WEAPON_SHORT`, `vmGun`, `vmMag`, `vmExtra`, `weaponIconUV`, `attMountP`...), `progression.h` `WPN_MAX=32`, `upgrade.h` `UPG_SLOTS=32`,
   `weapon_roster.h` (STANDARD/SIGNATURE/MODERN/WW2 counts), `pvp_evolution.h`, save profiles, and net serialization all assume <=32 weapons. Raising to 77 touches saves and netcode:
   add a save-version migration, bump the net protocol version, and keep `--alltests` green. Decide the roster layout in `docs/graphics-architecture.md` before coding.
2. Each new weapon needs a `WeaponDef` (damage/RPM/mag/recoil/reload timing) balanced against existing classes, HUD icon (auto-render from the model), pickup/loadout/armory UI entry,
   and viewmodel presentation (`weapon_presentation`: aim/reload/inspect/equip poses). Reuse class templates per family so animation timing stays within `weapon_test.cpp`.
3. Existing 27 weapons stay; spec weapons are additions (AR-01 etc. may replace placeholders only if the user approves).
**Process (from the spec, mandatory):** batches of 5 weapons. After each batch render a side-by-side silhouette sheet (flat black side view, via capture tooling) into
`docs/images/graphics/arsenal/batch-NN.png`, check no two silhouettes look alike, revise, and only then continue. One commit per batch.
**Per-weapon acceptance:** the spec's Quality checklist (distinct silhouette, no floating parts, correct scale/pivot, sockets named, LODs keep outline, FP and TP match),
plus `--alltests` green, a viewmodel screenshot at MEDIUM, and no frame-time regression vs baseline. Suggested batch order = spec order (ARs first, they validate the pipeline).
**Vertical slice first:** do batch 1 (AR-01..AR-05) end to end including roster/save/net changes, get user sign-off on art direction, then scale to the other 9 batches.

### Phase 6 - Combat FX & particles (priority 6)
1. Replace generated blob sprites with authored flipbook/atlas sheets (CC0 smoke/fire/explosion sheets), soft particles (depth-fade against scene depth), lit smoke (sample sun + ambient cheaply),
   heat distortion on explosions (HIGH+), proper additive fire + alpha smoke layering, sparks with streak + light, ground dust rings, debris meshes with bounce, rocket/grenade trails, blood (existing) refined.
2. Particle perf: batch by texture/blend (already batches), move large simulations to GPU only if CPU becomes the bottleneck (measure first; the iGPU may prefer CPU sim for small counts). Cap particles per tier.
3. Explosion lighting: strong short point light + brief exposure kick + screen shake hook (shake exists via `fxScale`) + scorch decals.
4. Acceptance: explosion screenshot sequence (t=0, 0.1, 0.4, 1.0 s) per tier; no frame spike > 4 ms on explosion at MEDIUM.

### Phase 7 - Sky, clouds, background (can run in parallel with Phase 3 after the cube map exists)
- Sky: Preetham/Hosek-style analytic sky or improved gradient with proper sun disk, Mie halo, horizon haze; layered clouds (2 noise layers + wind scroll + lit edges) with a
  cheaper variant for MEDIUM (precomputed cloud noise texture instead of per-pixel octaves - keep the Intel-safe code shape). Night maps: stars + moon.
- Distant landscape: mountain ring meshes with atmospheric tint, far haze layer, fog colour = sky horizon colour so there is no visible seam.
- Remove flat-colour sky usage on every map (audit per-map sky params in level builders).

### Phase 8 - Advanced post (ULTRA-only by default; see section 0b)
- Motion blur (per-object velocity is too costly; use camera-motion blur from depth reprojection, 4-8 taps, user toggle default off on LOW/MEDIUM).
- Depth of field: selective only (ADS/scope, death/cinematics), not always-on.
- TAA: needs velocity/jitter and a history buffer and handling of alpha-tested foliage and the viewmodel; **evaluate against FXAA+CAS quality first**.
  If implemented, ULTRA only, with FXAA as the fallback (no ghosting on viewmodel: render it outside the TAA resolve).
- Bloom tuning (avoid excessive bloom), lens dirt optional, chromatic aberration subtle at screen edges only for ULTRA.

### Phase 9 - Optimisation, presets, validation (continuous, final pass here)
- Culling: cell-based frustum culling for instanced content, software occlusion not required; consider portal/room culling for indoor maps if draw calls dominate.
- Static batching of level meshes by material (draw calls 517 -> lower), LOD for all new meshes, texture streaming at least as *mip-level budget by distance* + load textures on map load only for that map (unload previous - check leaks via `[mem]` logs).
- Texture compression (Phase 1) and, if possible, `GL_ARB_texture_storage`; PBO async uploads optional.
- **Presets** (extend the existing four tiers, same menu selector and `quality=0..3` in `breach.cfg`; add a "Custom" row exposing the toggles if not present):

| Feature | LOW | MEDIUM | HIGH | ULTRA |
|---|---|---|---|---|
| Render scale / governor | 0.70-0.75 | 0.85 | 1.0 | 1.0 + sharpen |
| Texture res (mip bias) / aniso | -1 mip / 2x | 0 / 4x | 0 / 8x | 0 / 16x, 4K heroes |
| Shadows | 1 cascade, 1024, 2 taps | 2 casc, 2048, 4 taps | 3 casc, 2048, 8 taps | 4 casc, 4096, 12 taps |
| IBL | SH ambient only | 32 cube | 64 cube | 128 cube |
| SSAO | baked only | half-res 6 | half-res 12 | full 16 |
| SSR / god rays | off | off | off (IBL reflections) | on (half-res) |
| Vegetation | sparse, no grass | grass short range | full | full + long range |
| Terrain/props LOD bias | aggressive | normal | far | max |
| Particles cap / soft particles | low / off | mid / on | high / on | high / on + heat haze |
| Post | FXAA | FXAA+bloom+grade | FXAA+bloom+grade | + TAA, motion blur, selective DoF |

- `gfxPresetForGpu` keeps classifying iGPUs into MEDIUM; update its mapping if costs change; update `settings_test.cpp` expectations.
- Final validation per tier: FPS avg/p95/p99, GPU pass ms, draw calls/tris, VRAM, load time, CPU frame ms -> table in `docs/PERF.md` ("Graphics overhaul" section).
- Visual QA: fixed-pose screenshot set (same list as Phase 0) for every phase end + final. Review against Serious Sam 4 *general* look (saturated-but-natural outdoor lighting,
  dense detail, strong contrast, convincing foliage) using the authors' own memory/reference images; list remaining weaknesses honestly.

## 4. Priority/ordering (do not reorder without a reason)
1. Phase 0 harness -> 2. Phase 1 PBR/textures -> 3. Phase 2 terrain/vegetation/rocks -> 4. Phase 3 lighting/shadows/sky ambient -> 5. Phase 4 buildings/props ->
6. Phase 5 weapons/characters -> 7. Phase 6 FX -> 8. Phase 7 sky polish -> 9. Phase 8 post -> 10. Phase 9 final optimisation/validation.
Phase 3's CSM/IBL can start early if Phase 1 is blocked on asset downloads. Optimise as you go; do not leave all perf work to the end.

## 5. Risks & how to handle them
- **iGPU budget**: UHD 730 is sampler-bound. Every new texture fetch in the scene shader costs. Mitigate: ORM packing, fewer shadow taps, half-res SSAO, instanced vegetation with tight density limits, impostors.
- **Intel driver miscompiles**: test every new shader on the dev iGPU, keep structures simple, keep `MW4_*` kill-switches.
- **Asset sourcing / licensing**: only CC0 or properly attributed CC-BY; never ripped game assets. If downloads are impossible, report and use the best procedural/CC0 stock already in `assets/`.
- **Repo size**: textures are heavy. Keep source 4K files out of git (`.gitignore` a `assets_src/`), commit only the runtime-compressed outputs and the conversion scripts. `dist/` is already ignored.
- **Collision/nav regressions** from new geometry: tests iterate all maps; nav must treat vegetation as obstacles or non-blocking (decide per object type).
- **Network determinism**: vegetation/props placement must be seeded and identical on host/clients if they affect collision. Purely visual scatter may differ per client but must not touch colliders.
- **Menu thumbnails / armory preview / extraction renderer** use their own GL state and shaders (`armory_preview.cpp`, `extraction_render.cpp`, `hunt_result.cpp`): re-test them when the scene shader, vertex format or colour space changes.
- **TAA/SSR scope creep**: they are the riskiest items. Ship only if the quality bar is met; otherwise document why not.

## 6. Definition of done (per the brief)
- Terrain, trees, grass, rocks, buildings, weapons, characters, shadows, explosions and full outdoor scenes all have before/after screenshot pairs in `docs/images/graphics/`.
- PERF.md updated with FPS, GPU pass ms, draws/tris, VRAM, load time per preset; MEDIUM on the iGPU still >= 60 fps at 1080p.
- `--alltests --mute` passes; all existing maps/weapons/modes load; LAN protocol unchanged (36, except the deliberate Phase 5W arsenal expansion).
- Every new feature has a tier switch, a fallback and an env-var kill switch; `docs/graphics-architecture.md` describes the pipeline, materials, asset conversion tools and settings.
- A final "remaining weaknesses" list is written honestly (what still does not reach Serious Sam 4 quality and why).

## 7. Implementation playbook (HOW to do it correctly - follow literally)

### 7.1 What is wrong today (verified in `src/level_props.cpp`) - this is what must be replaced
- `LevelKit::bush` = 3-4 overlapping **ellipsoids** textured with the *ground* material (`MAT_GROUND`) and a flat tint. No leaves, no leaf texture.
- `LevelKit::rock` = one **noise-displaced ellipsoid** with the *concrete* material (`MAT_CONCRETE`). Smooth, painted-looking, wrong material.
- `LevelKit::palm` = lofted trunk with *wood* material + fronds as **flat-coloured strips with `MAT_WHITE`** (no texture, no alpha edge).
- `dryShrub`, `cactus` = ellipsoids / lofts with flat colour. There is **no bark, leaf, grass, rock, moss or foliage texture anywhere** in `assets/`
  (`assets/pbr` only has ground, asphalt, concrete, metal, wood, sand(fabric)), and `MatId` has only 7 entries.
- Every map places these by hand (`level_desert.cpp:164-225` etc.), so each map's dressing must be replaced, not only the engine.

So the "amateur" look is mostly **missing textures and primitive shapes**, not only lighting. Both must be fixed. Scope = yes: the plan covers trees, bushes,
rocks, ground and all map materials; this section says how.

### 7.2 Material replacement checklist (do per map, track in `docs/maps/native-material-audit.csv`)
For EVERY surface in a map, the CSV row must end with: albedo + normal + ORM from a real scanned CC0 set, correct physical scale, no reuse across unrelated materials.
New sets to source (ambientCG / Poly Haven, CC0, 1K-2K; 4K only for terrain/rock/bark heroes):

| Needed | Suggested search terms | Used for |
|---|---|---|
| Tree bark (pine, broadleaf, palm) | "Bark0xx", "palm bark" | trunks |
| Leaf / foliage atlas with alpha | Poly Haven foliage, Quaternius, Kenney nature packs | tree crowns, bushes, palm fronds |
| Grass blade / tuft atlas (alpha) | Poly Haven grass, Kenney, Quaternius | grass, ground cover |
| Rock (granite, sandstone, limestone, cliff) | "Rock0xx", "Cliff", "Sandstone" | rocks, cliffs |
| Soil / mud / gravel / forest floor / cracked earth / sand | "Ground0xx", "Gravel0xx", "Mud", "Sand" | terrain layers |
| Brick, plaster, stucco, tile, corrugated metal, rust, painted metal | "Bricks0xx", "Plaster", "Tiles", "Metal" | buildings, props |
| Moss / lichen / dirt overlay | "Moss", "Dirt" | blend layers on rocks and walls |

Rules: one folder per set under `assets/pbr/<name>/` with color, normal (OpenGL +Y), rough or orm, ao; add a row to `assets/pbr/LICENSES.txt`
(id, URL, CC0). Check the licence on the asset page: CC0 only, or CC-BY with attribution in `CREDITS.md`. Never use game rips or Serious Sam assets.

### 7.3 Getting textures right (order matters)
1. **Colour space**: albedo is sRGB; normal, rough, AO, metallic, height are LINEAR. Wrong space is the #1 cause of washed-out or too-dark results.
2. **Normal convention**: the engine uses OpenGL (+Y up). If bumps look inverted, flip the green channel in the converter.
3. **Physical scale**: set UV world size per material (brick ~1 m per repeat, bark ~1 m, rock ~2 m, ground ~4 m with a macro layer at ~20 m). Check with a 1 m reference cube.
4. **Anti-tiling** (mandatory for ground, asphalt, sand, large walls): blend two UV scales/rotations by low-frequency noise; verify from 30 m looking along the ground.
5. **Roughness must vary**: never constant; add subtle macro variation and darker crevices. Non-metals F0 about 0.04; metallic only where truly metal.
6. **No oversaturation**: foliage is olive/yellow-green, not pure green. Keep grass/leaf albedo around sRGB lightness 25-45 %.
7. **Convert and compress** with a script in `tools/` (Python 3.13 is installed): resize, pack ORM, mips, BC DDS; keep source files out of git.
8. **Verify each material in isolation** (sphere + plane + cube, e.g. `--map greybox`) under sun at 3 angles and in shade before placing it on a map.

### 7.4 Realistic trees, bushes, grass, rocks (never ellipsoid blobs again)
1. Use **real meshes with alpha-cutout leaf cards**. Either (a) import CC0 tree/bush/palm meshes (Quaternius, Poly Haven, Kenney) and convert to `.bmesh` with LODs,
   or (b) generate with `tools/gen_tree.py` (L-system / space colonisation -> tapered bark cylinders with UVs, leaves = 2-sided alpha cards using a real leaf-cluster atlas).
2. Each species needs: trunk (bark PBR, UV along length, taper, root flare), 2-3 branch levels, leaf cards in clusters (normals bent outward/up like a sphere for soft lighting, NOT the flat card normal),
   2-3 LODs, far billboard impostor, per-instance colour/scale/rotation variation.
3. Foliage shader: hashed/dithered alpha test, translucency (back-lit), wind (vertex colour R = branch weight, G = leaf flutter), fog and shadows working, backface culling off for leaves.
4. Species list (no single model reused everywhere): desert = 2 palms, 3 dry shrubs, 2 cacti, yucca, tumbleweed; temperate = pine, broadleaf, birch, dead tree, 3 bushes, ferns;
   urban = street trees, planters, hedges, weeds in cracks. Each map's `bush`/`palm`/`dryShrub`/`rock` call is replaced by the instanced scatter API with the same collider footprint.
5. **Grass**: 3-5 alpha tuft variants, instanced, density map, colour variation, distance fade; place around trees and along walls.
6. **Rocks**: at least 6 scanned/sculpted shapes (or high-res displaced icospheres) with real rock PBR + normal, triplanar, buried base, moss on up-facing faces. Never use the concrete texture for rock.
7. **Layout**: groups of 3-7, size variation 0.8-1.3x, random rotation and small tilt, bases buried, ground-cover and dirt decals around bases, no grids, no identical neighbours.

### 7.5 Quality gates - the agent must self-verify (compiling is not done)
After every material/asset batch:
1. Rebuild and run `Breach.exe --alltests --mute` (must pass).
2. Capture fixed-pose before/after screenshots (`--demo --static --freecam ... --shot`, see `tools/capture-weapons.ps1`) on each affected map at 1920x1080, MEDIUM and ULTRA.
3. **Open the PNGs with the Read tool** and write a verdict per image: visible tiling? stretched UVs? too shiny? too saturated? flat/painted? black shadows? floating objects? Fix and re-shoot until clean.
4. Check close (1.5 m), mid (10 m) and far (60 m) views; a texture that only works at one distance is wrong (mips, aniso, detail).
5. Run `--bench`; record GPU pass ms and VRAM; reduce or revert if MEDIUM exceeds budget.
6. Update the audit CSV; commit one small change set per material batch or per map.

### 7.6 Common mistakes (what a wrong implementation looks like)
- New PBR on a few props while the rest of the map stays procedural: looks worse than uniformly mediocre. Finish a whole map's surfaces before moving on.
- Tinting the ground or concrete texture as "leaves", "rock" or "bark". Every material needs its own correct source.
- Albedo loaded linear or normals loaded sRGB; flipped normal green; inverted roughness.
- Foliage with backface culling on, no alpha edge, or lit with the flat card normal (looks like paper); leaf colour too uniform or saturated.
- Wrong physical texture scale; visible repeat lines; stretched UVs on lofts/rotated meshes (check `uvWorld` in `level_kit`).
- Specular too strong on dirt, rock, foliage; wet look everywhere; overexposed sun with crushed shadows. Natural surfaces: roughness 0.6-0.95.
- 4K textures everywhere (VRAM and load time on the iGPU). Heroes only, BC-compressed, check the memory log.
- Breaking colliders or navigation: keep original footprints; run map and nav tests.
- Judging from one angle/distance, or skipping screenshots.
- Committing large source textures to git, or mentioning AI tools in commit messages (forbidden by the user's rule).
- Changing vertex format or colour space without re-testing armory preview, extraction renderer and menu thumbnails.

### 7.7 First deliverable: one vertical slice, then scale
Pick ONE map (Desert Outpost: palms, bushes, shrubs, rocks, oasis) and do the full slice: PBR shading model -> 10-15 new material sets -> real palm/shrub/bush/rock meshes + grass scatter ->
sky + IBL ambient -> shadows -> screenshots. Show before/after to the user for approval of the art direction. Only then roll out to the other maps, one map per commit series.
