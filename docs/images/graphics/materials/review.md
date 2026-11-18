# Isolated material review

Reviewed 48 cube/sphere/plane images as a contact sheet and representative close
images at full resolution, plus six forced-image-fallback captures. Close is
approximately 1.5 m, mid approximately 10 m, far approximately 60 m. These poses
change viewing direction; they do not constitute a three-sun-angle sweep.
All fixtures disable weather, actors, HUD and viewmodel. The cube is one metre.

| ID / material | Close, both tiers | Mid, both tiers | Far, both tiers |
|---|---|---|---|
| 07 desert sand | Fine, matte granular relief; smooth MEDIUM macro variation avoids the rejected dither grain. | No conspicuous periodic repeat in the fixture. | Mips remain stable in the still image; heavy haze limits detail assessment. |
| 09 stucco | Fine, subtle relief and matte response; deliberately low albedo contrast. | No stretched wall pattern. | Stable small surface; haze dominates. |
| 10 sandstone | Clear fissures and roughness; curved projection seams still need triplanar mapping. | Stone scale remains readable. | Stable silhouette; no far-detail claim. |
| 11 rock | Source relief/roughness visible without the rejected pixel grain; axis transitions remain a known limitation. | Natural variation; still a test sphere/cube, not new rock art. | Mips stable in stills. |
| 16 palm bark | Actual bark rings/scars rather than plank grain; sphere fixture is intentionally not a tree trunk. | Repeat scale is readable. | Stable still image; actual tree UVs await placement review. |
| 22 painted metal | Clear paint, scratches and restrained highlight. Shaded portions need IBL; floor application is a fixture only. | Material remains distinct from dielectric surfaces. | Stable small surface. |
| 27 canvas | Woven structure and high roughness; no metal shine. | Weave reduces naturally through mips. | Stable coarse appearance. |
| 28 planks | Grain/seams visible; source is darker than the old exposure-calibrated set. | Plank direction remains readable. | Stable small surface. |

The six `*-fallback.png` images for stucco/rock retain the source palette and
normal orientation. They are softer because the fallback is 512 px; this is the
documented compression fallback, not a missing-material replacement.

Additional lighting-angle sweeps, dynamic motion checks, curved-surface triplanar
review and the remaining unused material sets still belong to the full slice /
subsequent per-map surface migration. No full art approval is inferred here.
