# Material-foundation scene review

Reviewed all 18 images as tier contact sheets, with representative material
fixtures opened at full resolution. Both tiers preserve the reference cameras.
The PBR roles are clearer; the complete art-quality gate remains open.

| Pose | MEDIUM | ULTRA |
|---|---|---|
| d2-spawnview | Sand and packed road are distinct; painted metal separates from planks/canvas. Water tower is very dark blue, requiring the IBL/dressing pass. | Similar material separation; dust overlay remains excessive. |
| d2-oasis | Bark and rock have their own scans. Native fronds/bush blobs remain; pond is a temporary flat cyan surface. Coarse shadow edges remain. | Same unresolved geometry/water; weather flecks obscure detail. |
| d2-rocks | Sandstone no longer uses wall concrete; color and relief read as stone. Rounded primitive silhouette and projection seams need the rock pass. | Same geometry limitations; finer shadows do not solve the shape. |
| d2-market | Blue painted barrels, canvas awnings, wood and plaster are distinct. Wall surfaces remain clean and sparse. | Useful roughness response; dressing and weather tuning remain. |
| d2-tents | Woven canvas is correctly separated from actual sand. Bags/tents still need model and wear detail. | Same limitations; no geometry-upgrade claim. |
| d2-fort | Stucco reads as a fine painted surface rather than mottled concrete; windows/trim and ground contact still need detail. | Smooth walls need authored weathering, not arbitrary texture noise. |
| d2-overview | Material palette is more coherent. Distant dunes/cliffs are still obvious primitives, vegetation sparse, haze uniform. | Same far silhouette limitations, plus distracting weather flecks. |
| d2-enemy | World material changes preserve operators and viewmodel. Their geometry/shaders have not been upgraded yet. | Same actor/viewmodel limitation. |
| d2-explosion | Fixture remains visible and unchanged in behavior. Explosion layering is still the Phase 6 task. | No FX upgrade claimed; bright dust overlay remains. |

Known cross-image issues: dominant-axis projection can seam on curved rock;
triplanar mapping is required before accepting those assets. The single-map PCF
filter still produces patterned edges; cascades/contact/AO work is pending.
No new HDR clipping, missing material, reversed normal convention or malformed
mesh was observed in these captures. This review does not claim temporal/wind
validation, since the instanced vegetation is not active in this checkpoint.
