# Vegetation image review

Reviewed the MEDIUM/ULTRA scene and plant contact sheets, LOW/HIGH plant sheets,
wind controls and all fallback cases. Opened representative plant/leaf and
fallback captures at full resolution. Close/mid/far are approximately 1.5/10/60 m
subject views; the palm close view is at crown height. These are fixed-sun views,
not a completed multi-light or continuous camera-motion audit.

| Scene pose | MEDIUM verdict | ULTRA verdict |
|---|---|---|
| spawnview | Material separation retained; new vegetation is mostly outside this view. Viewmodel and distant silhouettes still need their own passes. | Same; oversized additive weather flecks remain distracting. |
| oasis | Alpha fronds, bark, grass and leaf clumps replace primitive plants. Crowns remain dark, water flat cyan, rocks rounded. | Leaf shadows are more legible; same lighting/water/rock gaps and excessive weather. |
| rocks | No placed-rock upgrade claimed. Sandstone scan still has projection seams on native shapes; dry scrub is now mesh foliage. | Same limitations; weather obscures the surface. |
| market | Wood/canvas/metal remain distinct; dressing sparse and walls clean. No opaque foliage cards observed. | Same; weather remains excessive. |
| tents | New camera clears the existing canopy post. Tent scale/materials retained; no displaced plant instance. | Same, with distracting weather. Fresh main references use this corrected camera. |
| fort | Original structures preserved; still sparse, flat walls and weak ground contact. | Same limitations; no building-model upgrade claimed. |
| overview | Palms retain recognizable distant crowns and trunks. Terrain/cliff primitives and uniform haze dominate. | Same; no billboard or atmosphere completion claimed. |
| enemy | Actor/viewmodel appearance preserved; their material/geometry upgrades remain pending. | Same, plus weather overlay. |
| explosion | Existing fixture remains visible; surrounding materials/foliage render correctly. No FX upgrade claimed. | Same; bright overlay still competes with the explosion. |

| Plant pose | MEDIUM / ULTRA | LOW / HIGH |
|---|---|---|
| plants-close | Scanned sprigs now form five-stem clumps; the rejected single tall stem is gone. Leaves/cutout edges and tuft bases are visible. Plants remain herbaceous; some sunlit leaves are bright yellow-green. | LOW correctly removes grass and uses softer mips; HIGH restores grass/shadows. No missing cards or inverted atlas observed. |
| palms-close | Textured frond fingers, two-sided surfaces and bark replace flat strips. The legacy CC0 atlas contains baked shading; dark crowns and angular frond bends need the lighting/art polish. | LOW has softer leaf detail and coarse shadows; HIGH retains frond shape and atlas orientation. |
| plants-mid | Varied tufts/clumps surround the oasis; roots remain at the ground. MEDIUM omits grass shadows, ULTRA includes them. Flat cyan pond and stone seams remain obvious. | LOW has no decorative grass; HIGH has fuller cover and plant shadows. No floating tree or opaque leaf rectangle observed. |
| plants-far | Crowns remain readable through haze. Small grass fades; silhouettes are retained by the geometry LODs. No claim of a continuous LOD-transition review. | Both preserve distant tree outlines; LOW is intentionally sparse. Native dunes/cliffs remain the main visual weakness. |

The two wind frame counts show bounded leaf/branch movement and corresponding
shadows, compared with `MW4_NOWIND=1` at identical frame counts. The pixel receipt
is `wind-comparison.json`; it does not prove absence of temporal shimmer.
Continuous wind/camera QA and the shared weather-wind integration remain open.

The forced image fallback preserves color/alpha orientation and is softer at
512 px. The non-instanced path keeps palms/shrubs while suppressing grass.
The intentional fragment compile failure logs native fallback and restores
the original trunks, frond strips and bush blobs instead of leaving holes.
The valid source file was restored byte-for-byte afterwards.

No malformed mesh, exploding wind displacement or new collider/navigation
failure was observed. This accepts the import/render foundation; it does not
accept the full Desert art/performance gate. Sky/IBL, natural terrain/rocks,
water, weather, contact shadows, species coverage and further optimization remain.
