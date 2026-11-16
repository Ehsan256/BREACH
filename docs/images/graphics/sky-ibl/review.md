# Image review

All 34 source PNGs were opened through four contact sheets, with full-resolution
checks of the metal mid view, both weather controls, night ULTRA and the first
Desert lighting trial. The scene table applies to each named MEDIUM and ULTRA
image separately. These are checkpoint verdicts, not approval of the full slice.

| Scene files (`gfx-d2-*-medium.png`, `*-ultra.png`) | Verdict for both images |
|---|---|
| spawnview | Smooth blue sky/horizon; physical ground remains readable. Old scope, soldier sleeves, building silhouettes and flag remain visibly primitive. |
| oasis | No large overlay flecks. Sky colours reach shaded physical surfaces; sun remains warm. Palm crowns are still too dark from their legacy atlas; cyan water and round seamed rocks need replacement. |
| rocks | Cliff and cactus silhouettes remain placeholders. Rock projection seams and repeated ground detail remain visible; this pass does not fix them. |
| market | Fabric is matte, warm ground and shaded plaster separate cleanly. Market geometry remains sparse and box-like; no new sky/shading corruption. |
| tents | Camera clears the old canopy post. Large matte fabric panels remain simple and need seams/folds; clouds have smooth filtered edges. |
| fort | Shaded plaster picks up restrained cool ambient. No emissive-looking walls or clipped sky. Building modules need trim and damage/prop detail. |
| overview | No cloud repeat boundary is obvious at this pose. Primitive dune capsules/rectangular cliffs and thin distant dressing remain the largest weaknesses. |
| enemy | Existing soldiers and viewmodel retain their previous art. World sky/light change does not repair character silhouettes or generated materials. |
| explosion | Existing explosion remains visible and warm. The old sprite/flash art needs its dedicated FX pass; no new sky artefact is visible. |

| Other files | Individual-image verdict |
|---|---|
| metal-noibl/material-21-close-medium.png | Old ambient reference: textured rough metal, neutral upper reflection, projection seam on the sphere. |
| metal-noibl/material-21-close-ultra.png | Same old ambient reference at native scale; no false bright rim. |
| metal-noibl/material-21-mid-medium.png | Neutral ambient and roughness detail remain visible at distance. |
| metal-noibl/material-21-mid-ultra.png | Neutral reference confirmed full-size; physical metal is less responsive to sky hue. |
| metal-ibl/material-21-close-medium.png | Blue sky response appears on upper-facing metal; broad rough highlight, no mirror-like dirt. Sphere projection seam remains. |
| metal-ibl/material-21-close-ultra.png | Rough reflected sky agrees with MEDIUM; no visible cube-face seam or block boundary. |
| metal-ibl/material-21-mid-medium.png | Sky colour and roughness remain readable after scaling; direct sun remains warm. |
| metal-ibl/material-21-mid-ultra.png | Full-size check confirms cool sky reflection over the sheet and sphere; lower sphere remains darker, with no glowing underside. |
| gfx-d2-plants-mid-low.png | Grass absent as intended; SH-only lighting works. Leaf cutout shadows remain hard at LOW. |
| gfx-d2-plants-mid-high.png | Grass and cutout shadows remain visible; sky and ground lighting are coherent. Dark atlas crowns and water remain unresolved. |
| weather-legacy/gfx-d2-oasis-ultra.png | Deliberate old-path control: large additive flecks cover foreground, objects and sky without depth occlusion. |
| weather-enabled/gfx-d2-oasis-ultra.png | Full-size check: those flecks are removed. Subtle motes do not dominate the scene; no halo sheet lies over walls or palms. |
| night/gfx-m3-spawnview-medium.png | Night palette/clouds remain blue and lamps remain readable. Existing snow overlay still lies over everything; weather rollout is pending. |
| night/gfx-m3-spawnview-ultra.png | Same night sky at native scale; denser old snow makes sky review harder. Lamp glow remains intact. |
| night-clear/gfx-m3-spawnview-ultra.png | With snow disabled, stars and soft cloud layers are visible; no polygonal cloud discontinuity or bright daytime horizon. |
| sky-fallback/gfx-d2-plants-mid-medium.png | Intentional compile failure recovers the legacy sky and old ambient. Plants remain visible; the old cloud pattern is expected. |

Continuous camera/wind shimmer, terrain/rock seams, shadow quality, water,
additional species/impostors, buildings, characters, weapons and combat FX are
still open. Two fixed-frame images do not establish temporal stability.
