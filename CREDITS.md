# Credits and asset licences (audit)

Audit of everything shipped under `assets/` plus bundled source. Per-file provenance: `assets/sfx/LICENSES.txt`, `assets/pbr/LICENSES.txt`, `assets/extraction/creatures/LICENSES.txt`.

| Path | Content | Source | Licence | Attribution required |
|---|---|---|---|---|
| `assets/sfx/*.wav` (98 files) | recorded gun, reload, explosion, footstep and impact sounds | OpenGameArt, 15 sources: Free Firearm Sound Library, zer0_sol, Joaken, StarNinjas, BMacZero, number99, looneybits, Cokabear, ripple182, qubodup/Fantozzi, Thimras, HaelDB/bart/Clint Bellanger, Hazmat Harry, frances | CC0 | no (credited anyway) |
| `assets/pbr/*` | ground, asphalt, concrete, metal, wood, fabric textures | ambientCG: Ground079S, Asphalt026C, Concrete036, MetalPlates001, Planks023A, Fabric066 | CC0 1.0 | no |
| `assets/extraction/materials/*.jpg` | Blackwater concrete and corroded metal materials | Poly Haven: eye-candy.xyz, Amal Kumar; see `assets/extraction/LICENSES.txt` and `materials/sources.json` | CC0 1.0 | no |
| `assets/extraction/audio/*.wav` | Blackwater exploration, threat, boss and evacuation music | yd (Factory ambiance, Insistent), congusbongus (Ancient caverns), OpenGameArt; sources and file hashes in `assets/extraction/audio/sources.json`, terms in `LICENSES.txt` | CC0 1.0 | no |
| `assets/extraction/creatures/horror.bwm`, `textures/horror_*.png` | Blackwater ghoul mesh, animation and skin materials | HorrorGameMaker.com / City Building Game Art; [3D Horror Game Monster](https://opengameart.org/content/3d-horror-game-monster) | CC0 1.0 | no (credited anyway) |
| `assets/extraction/creatures/{thin,crawler}.bwm`, `textures/thin_albedo.png` | Blackwater thin zombie and adapted crawling variant | Rosswet Mobile; [Thin Zombie / Awake Zombie Asset](https://opengameart.org/node/14826) | CC BY 3.0 | yes: Rosswet Mobile |
| `assets/extraction/creatures/swapper.bwm`, `textures/swapper_body.png` | Infection Swapper mesh and skin | Rikindle3D; [Male City Zombie](https://opengameart.org/content/male-city-zombie-ready-for-use-in-game-engines) | CC0 1.0 | no (credited anyway) |
| `assets/extraction/creatures/leash.bwm`, `textures/leash_body.png` | Infection Leash mesh and skin | Eldritch Grim; [Darsh - Undead Creature](https://opengameart.org/content/darsh-undead-creature) | CC0 1.0 | no (credited anyway) |
| `src/stb_image.h` | image loader | Sean Barrett (nothings/stb) | public domain / MIT | no |
| `assets/brand/*` | Breach logo and icon | project original | project | n/a |
| `assets/operators/models/*.obj` | operator head and uniform anatomy | MakeHuman graphical assets, adapted for the game; see `assets/operators/ASSET_SOURCES.md` | CC0 1.0 | no |
| `assets/operators/hands/*` | five original articulated hand meshes, reference sheets and generated material atlases | project artwork and authored anatomy; prompts and source hashes included beside the assets | project artwork | n/a |
| `assets/operators/textures/*_head.png` | operator surface textures | authored from the supplied operator reference; see `assets/operators/MATERIAL_PROMPTS.txt` | project artwork; third-party character likenesses | see source notes |
| `assets/faces.png`, `assets/operators/operators.png` | enemy face sheet, operator portraits | faces.png: emotion reference sheet (RAYAN NPC, per package README); operators.png: no provenance recorded | UNKNOWN | open item: confirm before a public release |
| other sounds | UI, hits, pickups, voices, music, remaining footsteps | synthesized at startup in `src/audio.cpp` | project | n/a |

## Blackwater creature attribution

**HorrorGameMaker.com** — [3D Horror Game Monster](https://opengameart.org/content/3d-horror-game-monster), released under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The mesh and native animations were converted to the runtime format, with combat/death motion adapted on the source rig. The supplied skin materials were resized, bright red wound colors were restrained, and normal/roughness channels were converted for the renderer.

**Rosswet Mobile** — [Thin Zombie [ Awake Zombie Asset ]](https://opengameart.org/node/14826), released under [Creative Commons Attribution 3.0 Unported](https://creativecommons.org/licenses/by/3.0/). The original mesh and animation clips were converted to the runtime format; the crawling variant adapts the source rig's postures. The original diffuse atlas is preserved. No endorsement by the artist is implied. Keep this attribution and license reference with distributed builds.

**Rikindle3D** — [Male City Zombie](https://opengameart.org/content/male-city-zombie-ready-for-use-in-game-engines) (Infection Swapper) and **Eldritch Grim** — [Darsh - Undead Creature](https://opengameart.org/content/darsh-undead-creature) (Infection Leash), both released under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). Only their meshes, skin weights and textures are used; the animations are authored for this game.

Original archive checksums, converted-file checksums, source URLs, complete license texts and detailed modification notices are included under `assets/extraction/creatures/`.

## Audit result

- Every file in `assets/sfx` is covered by `assets/sfx/LICENSES.txt` (listed by sound group); it states all sources were checked as CC0 on the OpenGameArt page on 2026-10-25. That is a page check, not legal review, and sample content was verified by waveform statistics only.
- Open items: licence of `faces.png` (reference sheet owner) and provenance of `operators.png`. Names such as "Captain Price", "Soap", "Ghost", "Farah" and real firearm names (M4A1, AK47, Deagle, MP7, SPAS) are third-party marks; fine for a hobby build, review before any commercial release.
- The in-game Credits screen (plan I12) is not part of this change; this file is its source text.

## Locally imported maps (not shipped)

Two optional arenas are built from third-party map data that the player supplies
and that is never redistributed with BREACH or committed to Git:

- **Pool Day - Classic** (`assets/maps/pool_day/`) is converted from Squall's
  original `fy_pool_day.bsp` by `tools/import_pool.py`. The original map's
  licence and attribution remain with the source archive.

The folder is git-ignored. A build without it simply hides the map.

## Graphics overhaul material sources

Powered by [Poly Haven](https://polyhaven.com/our-api). Twenty additional scanned
material sets (sand, soil, gravel, mud, grass/soil, plaster/stucco, brick, sandstone,
rocks, moss, three barks, painted/rusted/corrugated metal, roof tile and rubber)
are supplied under [CC0 1.0](https://polyhaven.com/license). Artist names, original
asset URLs, physical dimensions, checksums and conversion notes are recorded in
`assets/pbr/sources.json` and each material folder's `sources.json` / `LICENSES.txt`.
The source downloads remain outside distribution in ignored `assets_src/`; the
runtime set includes BC1/BC5 DDS mip chains and JPG/PNG fallbacks prepared with
`tools/prepare-pbr.py`. No third-party game assets are used.

The existing ambientCG [Fabric066](https://ambientcg.com/a/Fabric066) and
[Planks023A](https://ambientcg.com/a/Planks023A) scans also have dedicated physical
canvas/plank exports, with ORM and compressed mips prepared by
`tools/prepare-legacy-pbr.py`. Their original CC0 attribution remains in
`assets/pbr/LICENSES.txt`; each derived folder records input/output checksums.

Six [Poly Haven](https://polyhaven.com/license) CC0 foliage atlas sets are prepared
for the graphics overhaul: `shrub_01`, `shrub_03`, `wild_rooibos_bush`,
`grass_medium_01`, `grass_bermuda_01`, and `fern_02`. Individual artists, source
URLs and conversion details appear in `assets/foliage/*/sources.json` and
`LICENSES.txt`. The pipeline packs alpha-cutout color into BC3 with
coverage-preserving mips, plus BC5 normals and BC1 ORM. Original glTF models and
downloads stay in ignored `assets_src/` until conversion into runtime meshes.

Palm frond meshes and their alpha/normal atlas are by **Yughues / Nobiax**, from
[Free palm treeZ v3](https://opengameart.org/content/free-palm-treez-v3), released
under CC0 1.0. The original author page and bundled licence were checked before
import. The new palms combine those fronds with original tapered bark trunks and
the separately credited Poly Haven palm-bark scan. Source/archive checksums,
UV/normal conversion, conservative legacy-specular-to-roughness conversion, LODs
and original licence text are in `assets/foliage/palm_v3/` and
`assets/models/manifest.json`; the converter is `tools/gen_tree.py`.

Eight fractured/eroded boulders and one flat-topped eroded plateau are original
BREACH project geometry, generated by `tools/gen-rocks.py` with baked normals
and three geometry LODs. The plateau preserves a horizontal walkable cap.
They contain no imported mesh data. Their surface scans are credited separately
in `assets/pbr/rock/` and `assets/pbr/sandstone/`; geometry metadata is in
`assets/models/rocks/` and the shared model manifest.

Cactus 001 is an authored seamless PBR material by **Katsukagi / 3DTextures.me**,
released under CC0: [asset](https://3dtextures.me/2024/06/26/cactus-001/),
[provider licence](https://3dtextures.me/about/). It is not described as a scan.
Pinned source hashes and the normal/UV conversion appear in
`assets/foliage/cactus_001/sources.json`. Three ribbed column cactus variants,
curved arms and near-range spine geometry are original BREACH work generated by
`tools/prepare-cacti.py`, with three LODs. Geometry attribution is recorded in
`assets/models/plants/CACTUS-LICENSES.txt` and the shared model manifest.

The arsenal geometry in the class builders `src/models_arsenal_*.cpp` and ten shared
weapon surface finishes in `assets/weapons/materials/` are original BREACH
work by the BREACH contributors, released under CC0 1.0. The finishes contain
no external source images. `tools/bake-arsenal-materials.py` generates their
colour multipliers, +Y normal maps, packed ORM and compressed mip chains.
Per-finish licences and checksums appear in that folder's `LICENSES.txt`
files and `sources.json`. Runtime integration and visual acceptance are tracked
in the graphics plan separately from asset preparation.

Authoring handoff models in `assets/weapons/models/` preserve the original
geometry, vertex colours, UVs, normals and named assemblies. Their CC0 licence,
LOD hashes and reversible axis/pivot conversion are recorded beside the files.

The specialty launcher and energy reports are original BREACH synthesis in
`src/audio.cpp` (`synthArsenalReport`); they are generated at startup under the
project licence. The fictional energy pulse and indicator geometry are original
project effects; no additional recorded samples are introduced.

Temperate pine needle maps come from Poly Haven's CC0
[Pine Tree 01](https://polyhaven.com/a/pine_tree_01), photographed by Rob Tuytel
and modelled by Rico Cilliers. `assets/foliage/pine_needles/sources.json` records
the exact map hashes, isolated needle alpha island and compressed conversion.
The two metric tree variants are original BREACH geometry generated by
`tools/gen-temperate-trees.py`: tapered/root-flared trunks, three branch levels,
curved needle cards and three authored LODs. No source tree geometry is imported.
They use the separately attributed scanned `pbr/bark` material already listed
above. Placement and graphics acceptance are tracked in the graphics plan.

The bare pine snag and spreading dead tree are also original BREACH geometry
from `tools/gen-temperate-trees.py --dead-only`. They have connected tapered
limbs, capped broken ends, root flares and three authored LODs. No scanned tree
geometry or leaf imagery is used. Their bark maps are Rob Tuytel's CC0
[Bark Brown 02](https://polyhaven.com/a/bark_brown_02), already attributed in
`assets/pbr/bark/sources.json`.

Broadleaf leaf maps and their two-dimensional source UV coverage come from
Rico Cilliers' CC0 [Tree Small 02](https://polyhaven.com/a/tree_small_02) on
Poly Haven. `assets/foliage/broadleaf_leaves/sources.json` pins the source maps,
glTF/buffer hashes, isolated sprig and compressed/image conversion. The UV
coverage removes unused atlas padding; source 3D positions and normals are not
imported. All runtime trunks, roots, branches and curved leaf cards are original
BREACH geometry generated by `tools/gen-broadleaf-trees.py`, with three authored
LODs and the separately attributed existing bark material.
