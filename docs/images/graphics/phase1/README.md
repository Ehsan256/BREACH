# PBR material foundation

This checkpoint implements the material pipeline and Desert assignments. It is
not the completed Desert vertical slice or the completed graphics overhaul.

- All **47 suites pass**, including 21 material/tangent/model-reader checks:
  [validation](validation.txt).
- All four tiers, five maps, 1920x1080: [report](report.md),
  [CSV](benchmarks.csv), raw logs/JSON with engine/config/shader/manifest hashes.
- MEDIUM **71–78 FPS**, GPU **10.48–11.65 ms**. Desert: **10.48 ms GPU**,
  **+0.11 ms** versus updated main; largest MEDIUM GPU delta is **+0.47 ms**.
- Eighteen scene images and 54 separate material/fallback images:
  [scene review](review.md), [material review](../materials/review.md).
- The authoritative native audit now has **783 map/material rows**:
  [native-material-audit.csv](../../../maps/native-material-audit.csv).

The first dual-map stochastic implementation exceeded the cost limit. Fragment
and vertex programs are now specialized, immutable world depth passes use an
identical position-only stream, and MEDIUM uses smooth macro albedo over coherent
fine relief/roughness for homogeneous sand/soil/plaster. Patterned rock/masonry
and HIGH/ULTRA retain full two-patch map blending. A pixel-stochastic trial was
rejected because it produced visible grain. Trial measurements and the LOW
outlier/audit-overlap runs remain only in ignored build diagnostics; the final
LOW rows were rerun after those tasks finished.

`MW4_OLDPBR=1` restores the old scene shader and Desert material palette.
Narrow controls: `MW4_OLDMATERIALS`, `MW4_NODDS`, `MW4_NOTILING`,
`MW4_FULLTILING`, `MW4_NOTANGENTS`, `MW4_NODEPTHSTREAM`.

Remaining slice work includes actual vegetation placement, terrain/rock geometry
and triplanar mapping, sky/IBL, shadows/AO, water and environmental dressing.
Actors/viewmodels and the 50 additional weapons have separate later passes.
