# Bare tree model checkpoint

Two original metric meshes add a bare pine snag and a spreading dead tree.
Both have flared roots, connected tapered limbs, capped ends and three authored
LODs. They use Rob Tuytel's attributed CC0 Bark Brown 02 maps. No source tree
geometry is imported, and no new bitmap material is introduced.

| Model | Near triangles | Middle triangles | Far triangles |
|---|---:|---:|---:|
| Dead pine snag | 2,476 | 1,708 | 850 |
| Dead spreading tree | 2,516 | 1,697 | 990 |

The [four-preset coverage](sheets-coverage/) contains close bark, spreading
crown, mid and far views (16 native records). Close bark remains readable with
no obvious stretch; limbs meet their parent scaffolds, root bases are buried,
and sun/shadow shading remains coherent. Middle LODs retain the major limbs.
Far LODs visibly remove small twigs while retaining the primary silhouette;
thin tips can alias at distance. Far impostors remain open.

The [controls](controls.png) cover forced LOD0/1/2, wind-off, uniform draws,
image textures and the tree kill switch. Uniform draws are pixel-identical to
their wind-off instanced reference. The PNG/JPEG fallback is functional, with
mean channel difference 1.042/255; exact parity is not claimed. The kill switch
leaves the metric stage and one-metre reference cube. Eight-frame
[MEDIUM](sheets-motion-medium/) and [ULTRA](sheets-motion-ultra/) sequences show
the major branches persisting across their LOD transition. Fine twigs recede
with distance. These are functional captures, not GPU benchmarks.

There are 47 native records: 39 current/control and eight initial diagnostic
views. The first native asset test rejected a far tube vertex outside bounds
computed from LOD0 alone. The converter now declares the union of every
authored LOD while preserving the near anchor and wind scale. Review also
corrected a generator RNG difference that moved later main limbs when a small
far twig was skipped. The diagnostic images, failed test and corrected gates
are retained in [validation](validation/).

All 320 attributed payloads validate, and the manifest contains 69 static
models. Complete regeneration verifies ten associated runtime/provenance files;
both existing live pine meshes and their records remain byte-identical. The
build passes 92 focused graphics checks, all 51 suites / 5,358 checks and
80 standalone networking checks and 201 standalone zombie checks.

`MW4_TREECHECK=dead` selects this isolated Desert review stage.
`MW4_TREELOD=0..2` and `MW4_NOTREES=1` apply to both live and dead trees.
Ordinary map placement, trunk collision, further species, far impostors and
GPU acceptance remain open. GPU benchmarks are still deferred at the user's
request. The primary playable runtime and separate main folder are untouched.
