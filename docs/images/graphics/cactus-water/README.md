# Desert cactus and oasis surface checkpoint

Three original ribbed cactus variants replace the old ground-textured tubes.
They use an attributed CC0 authored cactus skin, opaque geometry, rounded tips,
curved arms and near-range spines. The oasis uses scanned bottom colour, water
Fresnel response, depth-dependent absorption, sky reflections and gentle ripples.
This is part of the Desert slice; the complete graphics plan and all 50 weapon
additions remain unfinished.

There are **38 reviewed 1920x1080 PNGs**, each with a log and capture metadata:
[review](review.md), [coverage/hashes](capture-validation.json). All normal
capture-time asset fingerprints match the restored frozen assets; the single
intentional invalid water shader is documented in [asset-restoration.json](asset-restoration.json).

| Desert tier | FPS | GPU ms | World ms | p95 wall ms | p99 wall ms |
|---|---:|---:|---:|---:|---:|
| LOW | 112 | 6.02 | 2.70 | 9.87 | 10.22 |
| MEDIUM | 65 | 12.14 | 5.63 | 21.90 | 24.93 |
| HIGH | 53 | 15.52 | 8.02 | 20.77 | 21.55 |
| ULTRA | 49 | 17.41 | 8.96 | 23.49 | 24.33 |

The [20-row full sweep](report.md) spans **65-82 FPS on MEDIUM**. Desert adds
0.65 ms GPU / 0.29 ms world versus the preceding full sweep, while HIGH happens
to measure 2.72 ms faster. These cross-run deltas include timing variation;
the same-binary control below estimates the added work more directly. MEDIUM's
average passes 60 FPS, but p95/p99 are above 16.7 ms and remain open. HIGH's
15.52 ms leaves little room for additional full-screen work. No discrete-GPU
result is inferred. Complete pass/CPU/draw/load/upload data are in the report.

All **47 suites pass: 4,368 checks, zero failures**, including 58 graphics checks.
See [validation](validation.txt), [raw run](alltests.log) and
[manifest](alltests.json). All **65 static models** parse and **310 attributed
payloads** validate: [asset receipt](asset-validation.json).

The [frozen runtime](runtime-copy.json) verifies all **680 local asset files**.
Its stripped DLL preserves all ten mapped runtime sections and ABI header fields
of the tested development build: [PE comparison](runtime-copy.pe.json).
[Source fingerprints](source-inputs.json) identify the complete build inputs.
`tools/copy-graphics-runtime.ps1` copies files to exact destinations, verifies
their hashes, preserves player configuration, and refuses paths outside this
workspace. Asset-path fallback cannot conceal an incomplete runtime copy.
The playable `build/` now uses this frozen runtime and complete local assets;
[promotion.json](promotion.json) preserves its player-configuration hash and
[promotion.pe.json](promotion.pe.json) confirms the copied runtime. A private
desktop smoke capture rendered the new water after promotion. `BREACH-main`
working files remain untouched.

The [same-development-binary A/B](ab-enabled/report.md) changes only
`MW4_OLDWATER=1;MW4_NOCACTI=1` versus replacement enabled. MEDIUM is
**11.49 -> 11.83 ms GPU**, world **5.31 -> 5.47 ms**; HIGH is
**15.27 -> 15.40 ms GPU**, world **7.92 -> 7.98 ms**. The control is in
[ab-native](ab-native/report.md). The runtime PE receipt links this unstripped
development binary to the frozen review binary; their whole-file hashes differ
because of debug stripping. These narrow results do not replace the final sweep.

The selected Desert seed places **six cacti**, with two of the three declared
variants chosen: 656 total plant/rock/cactus placements, 15 cells, 24 selected
models and ten atlases at MEDIUM. Each cactus has 6,170 / 1,600 / 620 triangles;
spines appear only at LOD0. The skin adds 2.67 MiB at 1K including mips (one
quarter at LOW). Its authored source is credited to Katsukagi / 3DTextures.me,
with pinned source hashes, licence and normal/UV conversion in
`assets/foliage/cactus_001/`. It is not described as a scan.

The 80-triangle water disk stays at native Y=0.0275. Its analytic visual basin
is up to 1.1 m deep and affects colour only. The original pond cylinder still
supplies its original collider and ballistic triangles; swimming and simulation
depth do not change. Reflection is sky/ambient only; dynamic scene reflections
and screen-space refraction remain later work. No full-screen pass is added.
The dedicated bed allocation reuses the already attributed dry-soil scan and
its shared material loader/budget policy.

`MW4_NOCACTI` restores native cacti, `MW4_OLDWATER`/`MW4_NOWATER` restore the
old pond, `MW4_NOIBL` exercises ambient reflection, `MW4_NOWIND` freezes ripple
travel, and the existing DDS/instancing controls exercise image/draw fallbacks.
Shader/resource failure selects the native pond before map geometry is built;
failed quality reloads keep valid previous resources.

The intentional shader failure is confined to the frozen review copy. Its valid
water shader is restored to SHA256
`25c8bfb3f40f737ef942433fe6881780897045c6a611c0509520e7ccdf8ffb85`.
The [wind comparison](wind-comparison.json) compares frames 30 and 120 in a
fixed water ROI with post grain still enabled: 33.38% of pixels change by more
than eight RGB levels with wind, versus 0.0115% with `MW4_NOWIND=1`. These are
separate fixed-frame processes, not proof of continuous temporal stability.

The initial graphics-only check failed because the old model test classified
every plant part except palm bark as leaf cutouts. Opaque cactus skin/spines
are now explicitly required to be one-sided, opaque and zero-wind; all existing
leaf assertions remain intact. The initial log is retained in
[initial-opaque-cactus-test.log](initial-opaque-cactus-test.log).

Remaining work includes more woody shrubs/tree species and impostors, continuous
LOD/wind/shadow QA, CSM/SSAO and HIGH budget recovery, buildings/props, characters,
weapon art and all 50 additions, FX/post and other-map rollout. Cactus visual
arms approximate retained old bullet proxies, as do the imported plants/rocks.
The cheap water path does not reflect nearby palms/walls; that limitation is
visible at grazing angles. The Desert slice is not complete.
