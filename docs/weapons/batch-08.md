# Batch 08: Bulwark, Viper, Cobalt, Hammerfall and Specter

Specs 36-40 have original named assemblies, sockets and three LODs. They are
registered in source as candidate IDs 62-66. The build passes 498 weapon, 441 hand, 180 Armory, 92 profile and 84 graphics
checks. All 25 first-person views are reviewed. All 15 world and 20 Gunsmith views are reviewed. The quiet full run passes
all 51 suites / 5,175 checks, 80 networking checks and 201 standalone zombie checks.
All fifty authored designs passed the preceding 83-check geometry suite.
The [batch sheets](../images/graphics/arsenal/batch08/review/) retain the same
metre scale, and [pistol detail views](../images/graphics/arsenal/batch08/pistol-detail/)
use a separate shared 900-pixel/metre projection without stretching each weapon.

Bulwark has a low wide receiver, broad reinforced lower feed box, panelled
front and folded supports. Viper has a squared service slide and flared grip.
Cobalt has the shortest narrow slide and a longer slim grip. Hammerfall has
the tallest heavy slide, top rib and exterior hammer. Specter has a smooth
faceted upper spine and broad rear tang.

Side and three-quarter detail sheets were opened and reviewed. Magazine bases
and rear sight bases were moved into contact after gaps were visible in the
initial silhouettes. Muzzle ends are flush with the slide shells and retain
open crowns; the upper shell is separate for future slide animation.

Geometry validation is not gameplay acceptance. Pistol-specific hand/cup poses, moving sight/optic grouping and reload/slide
behaviour are implemented in source; native validation is complete and GPU acceptance remains deferred.

## Gameplay candidate

| ID | Weapon | Capacity | RPM | Reload base |
|---|---|---:|---:|---:|
| 62 | Bulwark | 150 | 600 | 6.8 s |
| 63 | Viper | 17 | 420 | 1.65 s |
| 64 | Cobalt | 12 | 450 | 1.45 s |
| 65 | Hammerfall | 8 | 210 | 2.15 s |
| 66 | Specter | 15 | 360 | 1.75 s |

Bulwark withdraws its reinforced feed box downwards. Pistols use detachable
magazines, their own slide travel and compact two-hand support. Hammerfall
has the heavy case/reload profile. Viper accepts muzzle attachments; Specter's
sealed magazine remains fixed. All four accept iron or compact red-dot sights.
Slide-mounted sights and optics move with the action in first-person, world
and Gunsmith views. Profile version 11 migrates the 62-weapon roster, including
new live weapon IDs across the third ownership word boundary.

## Focused validation

The first run retained five fixture failures: the generic empty reload supplied
120 rounds for Bulwark's 150-round box, and single-frame pistol checks sampled
after peak slide travel. The corrected fixtures supply sufficient reserve and
measure peak travel plus return to battery across the full firing cycle. All
498 weapon checks then pass, along with 441 hand, 180 Armory, 92 profile and
84 graphics checks. Both runs are retained in [validation](../images/graphics/arsenal/batch08/validation/).
The [first-person sheet](../images/graphics/arsenal/batch08/medium/pose-sheet.png)
was opened and reviewed: iron sight axes remain clear, both arms remain visible,
and magazine handoff retains contact. The [world](../images/graphics/arsenal/batch08/world/pose-sheet.png) and
[Gunsmith](../images/graphics/arsenal/batch08/preview/pose-sheet.png) sheets were
also opened and reviewed. All 60 native views pass their capture checks.
The quiet full run passes 5,175 checks across all 51 suites, 80 networking checks
and 201 standalone zombie checks; GPU measurements remain deferred.
