# Bare tree art candidate

The original pine snag and spreading dead tree add distinct bare silhouettes.
They use the existing attributed CC0 Bark Brown 02 maps, without imported tree
geometry or new leaf textures. Trunks have flared roots; tapered limbs remain
connected to their scaffolds, and branch ends are capped.

| Model | Near triangles | Middle triangles | Far triangles |
|---|---:|---:|---:|
| Dead pine snag | 2,476 | 1,708 | 850 |
| Dead spreading tree | 2,516 | 1,697 | 990 |

`tools/gen-temperate-trees.py --dead-only` regenerates the two models and their
manifest/provenance records. Major branches retain their seeded positions
across all LODs; far geometry reduces tube facets, curve segments and small
twigs. The converter preserves the near mesh's anchor and wind scale while
declaring the union of every authored LOD's bounds. Native validation caught
the earlier near-only bounds rejecting a far tube vertex. Regeneration verifies
all ten associated tree/model records; existing live pine payloads remain exact.

`VEG_DEAD_TREE` appends a local visual kind, preserving live pine selection and
map construction RNG. It shares tree distance/fade, wind, instancing, shadows
and material loading. `MW4_TREECHECK=dead` selects the isolated metric review
stage, with a one-metre reference cube. `MW4_TREELOD=0..2` and `MW4_NOTREES=1`
work for both live and dead variants.

The build passes 92 focused graphics checks, all 51 suites / 5,358 checks,
80 networking and 201 standalone zombie checks. All 320 attributed runtime
payloads validate. All 47 native records are reviewed (39 current/control,
eight diagnostic), with four presets, motion, authored LODs and a pixel-identical
uniform-draw fallback. [Evidence](images/graphics/dead-trees/README.md).
Ordinary map placement, trunk collision, far impostors and GPU acceptance remain
open; no frame-time acceptance or whole graphics completion is claimed.
