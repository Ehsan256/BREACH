# Batch 06: Glacier, Monarch, Nightjar, Peregrine and Colossus

Specs 26-30 have original source models, three LODs and documented sockets.
They are registered as candidate gameplay IDs 52-56. The build, focused checks
and native capture review are complete; quiet full-suite and GPU acceptance
remain pending. The [five-view geometry sheets](../images/graphics/arsenal/batch06/geometry/)
use one shared metre scale, including Colossus's longer outline without automatic
stretching. Native tests use precision-rifle bounds rather than carbine limits.

Glacier has a long flat chassis and two open stock struts. Monarch keeps a
continuous wooden wrist and a smaller classic scope. Nightjar shortens the barrel
and adds a thick shroud, folding-style stock and optic bridge. Peregrine has a
narrow ribbed fore-end, curved magazine and light stock support. Colossus has a
large stepped front, faceted muzzle, carry bridge and lower stock foot.

Side and three-quarter sheets were opened and reviewed. Monarch's separate pistol
grip was replaced by a continuous wooden wrist to distinguish it from Longview.
Glacier and Peregrine retain different stock/magazine profiles. LOD reductions
preserve the defining primary forms. Two initial stock-pad gaps were corrected;
the native two-millimetre connectivity check now passes for all assemblies.

Scopes use open annuli with separate glass. Their sight-axis/rear offsets are
stored in geometry metadata for later handling integration. Native geometry passes;
gameplay, lens/aim behaviour, FP/world/preview captures and performance remain open.

## Gameplay candidate

| ID | Weapon | Action | Capacity | RPM | Stock sight |
|---|---|---|---:|---:|---|
| 52 | Glacier | Manual bolt, detachable box | 8 | 55 | Scope |
| 53 | Monarch | Manual bolt, recessed short box | 5 | 45 | Scope |
| 54 | Nightjar | Semi-automatic, detachable box | 10 | 150 | Scope |
| 55 | Peregrine | Semi-automatic, detachable box | 20 | 240 | Scope |
| 56 | Colossus | Heavy semi-automatic, detachable box | 5 | 42 | Scope |

Glacier and Monarch share the bolt/box event machine with Longview but use their
own grip, magazine, bolt-knob and sight coordinates. Monarch's box is concealed
in its stock at idle; magazine and stock reshaping are disabled. Peregrine is
the only precision rifle that accepts a foregrip. Colossus has limited reserve,
slower loading, greater recoil and the largest handling mass. Source profile
version 9 migrates the prior 52-weapon roster. No acceptance is claimed yet.

## Validation evidence

The [native capture set](../images/graphics/arsenal/batch06/) contains 25
first-person, 15 world and 20 Gunsmith views, with source/binary/asset hashes and
logs. Sheets were opened and reviewed. The five scopes preserve separate clear
lenses; custom optic, barrel, magazine and cosmetic previews use the actual
registered models. Monarch keeps its continuous wooden wrist.

Focused native checks pass: 438 weapon, 381 hand/anatomy, 178 Armory, 90 profile
and 83 graphics checks. A 201-check zombie run passes after isolating the long
soak's seed and ID sequence as well as the shorter horde fixture. Its behavior
can now be compared between full and standalone runs independently of earlier
suites. CPU timing thresholds are unchanged. The quiet full run passes all 51
suites / 5,020 checks, followed by 80 networking checks. The same binary passes
201 standalone zombie checks before captures; a later standalone run retains a
27.065 ms wall-time outlier above its unchanged 25 ms ceiling. All fifteen T44
encounter outcomes and all three T46 gameplay outcomes match between full and
standalone runs; their comparison is archived. Performance acceptance remains
open, and the timing failure is retained rather than discarded.

The primary playable checkpoint and the separate main folder remain untouched.
GPU benchmarks remain deferred at the user's request.
