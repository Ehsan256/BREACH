# Batch 06: Glacier, Monarch, Nightjar, Peregrine and Colossus

Specs 26-30 have original source models, three LODs and documented sockets.
They are not registered in gameplay. The [five-view geometry sheets](../images/graphics/arsenal/batch06/geometry/)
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
