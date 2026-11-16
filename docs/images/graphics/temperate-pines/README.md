# Temperate pine model checkpoint

Two original metric pine variants now have root flares, tapered trunks, curved
primary branches, secondary twigs and bent needle cards. Their photographic
needle maps are cropped from Poly Haven's attributed CC0 Pine Tree 01 atlas;
no source tree geometry is imported. The separate scanned bark material remains
opaque. The runtime manifest contains 67 static models, and all 318 attributed
payloads verify. A complete regeneration reproduces all 15 affected asset and
provenance files byte-for-byte.

| Variant | LOD0 triangles | LOD1 triangles | LOD2 triangles |
|---|---:|---:|---:|
| Temperate pine 1 | 32,643 | 15,329 | 4,670 |
| Temperate pine 2 | 44,189 | 20,734 | 6,280 |

The original [six views](native/) exposed regular shelves and sparse crowns.
The [second six](crown/) improve the branching but expose excessive density loss
at the first LOD. The accepted candidate keeps all first-LOD needle clusters and
reduces card curvature and branch detail instead. All twelve
[four-preset close/mid/far views](coverage/) and the 24 continuous
[MEDIUM](motion-medium/) / [ULTRA](motion-ultra/) frames were opened as contact
sheets, with close and mid frames also inspected at full size. Needle edges,
bark relief, root contact and tree silhouettes remain visible without floating
branches or missing parts. The far model is visibly thinner when forced near;
it is intended for the existing distance transition. Far impostors remain open.

[Controls](controls.png) show all three authored LODs, wind-off, uniform-draw
fallback and image textures. The [tree kill switch](no-trees/) leaves the metric
stage/reference cube. The instancing fallback is pixel-identical to its matched
wind-off reference. The PNG/JPEG fallback is functional, with mean channel
difference 1.19/255 from compressed textures; exact parity is not claimed.
All 55 native records validate independently (43 current/control views and 12
diagnostic views). Generated contact sheets are derived reviews, not native
capture records.

The build passes 86 focused graphics checks, all 51 suites / 5,351 checks,
80 networking checks and 201 standalone zombie checks. [Validation](validation/)
contains source, runtime/PE, regeneration, capture and test receipts. These are
functional and visual checks; GPU benchmarking remains deferred at the user's
request. Ordinary maps have not acquired these trees yet. `MW4_TREECHECK=1`
selects the isolated Desert review stage; `MW4_TREELOD=0..2` forces its tree LOD,
and `MW4_NOTREES=1` disables the placements. General foliage switches retain
their existing behavior. Map placement, additional species, impostors and final
performance acceptance remain open. The primary runtime and main folder remain
untouched.
