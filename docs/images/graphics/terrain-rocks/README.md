# Desert terrain and rigid rock checkpoint

The Desert now has a continuous seeded heightfield, four blended scanned ground
layers in compressed texture arrays, instanced triplanar rocks and an eroded
walkable plateau. Ground contact shading and point/spot lighting support the new
surfaces. Existing compound heights, collider policies, RNG calls and native
ballistic proxies are retained. This is a foundation checkpoint within the
Desert slice; the whole graphics plan and all 50 additions remain unfinished.

- All **47 suites pass: 4,364 checks, zero failures**. The graphics suite includes
  54 checks. See [validation](validation.txt), [raw run](alltests.log), and
  [test manifest](alltests.json).
- All **62 static models** parse, and **300 attributed payloads** plus embedded
  shader freshness checks validate: [asset receipt](asset-validation.json).
- **32 reviewed 1920x1080 PNGs**, each with log and provenance:
  [review](review.md), [coverage and hashes](capture-validation.json).
- **20 serial benchmark rows** cover all four tiers and maps 0-4:
  [report](report.md), [CSV](benchmarks.csv).
- The frozen stripped DLL preserves all ten mapped runtime sections and ABI
  header fields: [comparison](runtime-copy.json). Its source fingerprints are
  recorded in [source-inputs.json](source-inputs.json).

| Desert tier | FPS | GPU ms | World ms | p95 wall ms | p99 wall ms |
|---|---:|---:|---:|---:|---:|
| LOW | 92 | 7.77 | 3.65 | 12.13 | 12.49 |
| MEDIUM | 68 | 11.49 | 5.34 | 16.22 | 17.09 |
| HIGH | 46 | 18.24 | 9.38 | 27.31 | 28.19 |
| ULTRA | 49 | 17.10 | 8.80 | 23.54 | 24.10 |

MEDIUM spans **68-86 FPS** across the five maps. Desert adds 0.96 ms GPU and
0.93 ms world versus the preceding full sky/IBL sweep; differences on untouched
maps show why cross-checkpoint deltas are not purely attributable to new code.
MEDIUM average and p95 meet 60 FPS / 16.7 ms in this sweep; p99 remains above
16.7 ms. No discrete-GPU result is inferred from this integrated GPU.

HIGH headroom remains open. The initial full sweep above records higher shadow,
world and post times on Desert than its isolated development measurement
(15.24 ms GPU). A second complete five-map HIGH sequence using the same frozen
binary measured **14.03 ms GPU / 6.72 ms world** with native terrain/rocks, then
**16.09 ms GPU / 8.34 ms world** with replacement enabled. That adds **2.06 ms
GPU / 1.62 ms world**; [control](ab-native/report.md) and
[enabled repeat](high-repeat/report.md) preserve both complete sequences.
The original 18.24 ms result remains the full-sweep reference. The repeat is
still above 16 ms; do not add a new HIGH full-screen pass without recovering
budget and measuring it. CSM/AO and CPU submission optimization remain next.

The four 1K BC1/BC5 material-array layers occupy **10.67 MiB** including mips.
`image-fallback/` disables DDS and successfully uses **16.00 MiB** of 512-square
RGB arrays instead. LOW drops one mip. The compound R8 contact texture costs
16/64/256/256 KiB by tier and darkens indirect light only. These are allocation
payloads, not measured driver-resident VRAM.

`MW4_NOTERRAIN`, `MW4_NOARRAYS`, `MW4_NOTERRAINAO` and `MW4_NOROCKS` are
comparison switches. The intentional invalid shader in `shader-fallback/`
restores native geometry/ground behavior. Only the frozen review copy was
modified for this case; its valid terrain shader was restored exactly to SHA256
`CD06AF33D6EAC3D597C98325D49C470AD313E3EE737063566D1EB51FBFF90CBE`.
The intentional error and differing capture-time shader hash remain in metadata.

The separate generic `--maptest` has six pre-existing failures on maps 25/26.
All six reproduce identically in the frozen sky/IBL build: blocked/unreachable
Sirocco spawns, stair connectivity and its generic sightline criterion, plus
the empty Girderline objective check. [Candidate audit](map-audit.log) and
[baseline audit](map-audit-baseline.log) retain these results. They are not part
of the passing 47-suite `--alltests` runner and are not hidden or weakened.

Remaining work includes smoother terrain LOD transitions, additional species
and original cactus art, physical water, better distant geology, CSM/SSAO and
shadow stability, buildings/props, character and weapon art, FX/post and other
map rollout. Rock visual silhouettes approximate retained old physics proxies;
they do not exactly match every original bullet triangle. Palm fronds still
contain legacy baked shading despite runtime colour calibration.
