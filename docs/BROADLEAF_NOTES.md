# Broadleaf art candidate

Two original metric trees use connected tapered scaffolds, flared roots and
curved leaf cards. Their crowns vary in height, width and branch direction;
the initial conical candidate was reshaped during native review. Tree scale
now follows height, preserving the breadth of spreading crowns.

| Model | Near triangles | Middle triangles | Far triangles |
|---|---:|---:|---:|
| Broadleaf tree 1 | 7,793 | 4,789 | 2,844 |
| Broadleaf tree 2 | 9,776 | 6,004 | 3,558 |

Rico Cilliers' CC0 Tree Small 02 supplies the leaf maps. Only two-dimensional
source UV coverage is reused to remove unused atlas padding; no source 3D
positions or normals enter the runtime meshes. The isolated right sprig retains
61,730 opaque source pixels. Its stem anchor controls the authored card's
attachment point. The 256x512 atlas includes BC3 colour/alpha, BC5 normal and
BC1 ORM mip chains, plus image fallbacks. Bark reuses its existing attribution.

`tools/gen-broadleaf-trees.py` pins four maps and the UV glTF/buffer by MD5 and
SHA-256. A clean checkout restores those exact inputs from the committed
receipt. Full regeneration reproduces all fifteen runtime/provenance files
exactly. LOD1 retains every foliage cluster with simpler curved cards. LOD2
retains every primary leaf position and the outer crossed cards while reducing
fine wood and card curvature; seeded branch positions remain consistent.

`VEG_BROADLEAF` appends a local visual kind. Existing pine and dead-tree
selection and map construction RNG remain independent. `MW4_TREECHECK=broadleaf`
selects the metric stage; `MW4_TREELOD=0..2` / `MW4_NOTREES=1` retain their tree
controls. Ordinary maps have not acquired these trees yet.

The build passes 94 focused graphics checks, all 51 suites / 5,360 checks,
80 standalone networking checks and 201 standalone zombie checks. All 328
attributed payloads validate, and the model manifest contains 71 entries.
All 53 native records are reviewed (45 current/control, eight diagnostic),
including four presets, LOD motion, texture fallback and existing tree controls.
Uniform draws are pixel-identical to their instanced reference.
[Evidence](images/graphics/broadleaf/README.md). Map placement, trunk collision,
far impostors and deferred GPU acceptance remain open.
