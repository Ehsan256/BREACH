# Desert vegetation foundation

This checkpoint activates imported palms, shrub clumps, dry shrubs and grass on
Desert Outpost. It does not complete the Desert slice or graphics overhaul.

- **47 suites pass**, including 22 material/model checks and eight vegetation
  checks: [validation](validation.txt). The stripped test copy preserves all ten
  mapped runtime sections and ABI fields: [comparison](runtime-copy.json).
- **20 serial 1080p benchmark rows**: [report](report.md), [CSV](benchmarks.csv).
  MEDIUM across five maps: **62-76 FPS**. Desert's final full sweep is retained
  conservatively; earlier narrower trials were faster and are not substituted.
- **48 logged/hashed PNGs**: 18 scene images, 16 plant distance/tier images,
  eight wind controls, four fallback images and two updated-main tent references.
  [Capture validation](capture-validation.json), [visual review](review.md).
- **630 placements / 13 cells / 14 loaded variants / six material atlases** at
  MEDIUM. LOW excludes grass and loads nine variants / four atlases.
  [Instance material audit](../../../maps/instance-material-audit.csv).
- All **61 prepared static model files** decode with the native parser:
  [receipt](model-validation.txt). Eight original rock shapes are prepared for
  the next geometry pass; they have not replaced placed rocks yet.

| Desert tier | Average FPS | GPU ms | World ms | p95 wall ms |
|---|---:|---:|---:|---:|
| LOW | 102 | 7.26 | 2.75 | 11.39 |
| MEDIUM | 62 | 13.25 | 4.42 | 18.49 |
| HIGH | 54 | 15.64 | 6.03 | 20.90 |
| ULTRA | 49 | 17.54 | 6.06 | 23.23 |

The average MEDIUM threshold passes, but its p95 exceeds 16.7 ms. Performance
headroom must be recovered before further expensive passes. Driver resident
VRAM remains unavailable; the MEDIUM tracked material payload is approximately
40.7 MiB plus the separately labelled 72 MiB legacy estimate.

Original map RNG calls, walker bounds and ballistic triangles remain intact.
Grass is independently seeded visual scatter. Missing/invalid foliage resources
restore native plant geometry, verified with an intentional shader compile
failure in `native-fallback/`; the valid shader was restored and hash-checked.
`image-fallback/` forces JPG/PNG, and `draw-fallback/` forces per-object draws.
`wind-*` versus `still-*` records two fixed frame counts with/without wind.

Controls: `MW4_NOVEG`, `MW4_NOGRASS`, `MW4_NOWIND`, `MW4_NOLODFADE`,
`MW4_NOINSTANCING`, `MW4_NODDS`, `MW4_NOBUFFERORPHAN`.
The tent camera moved from x=12 to x=13 to clear an existing canopy post; compare
that pose against `before-main/`, not the older occluded camera.

Remaining work includes the shared weather-wind connection, more species and
impostors, terrain/rock replacement and triplanar mapping, sky/IBL, shadows/AO,
water, weather/dressing, global rollout and all 50 additional weapons.
