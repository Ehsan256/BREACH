# Broadleaf tree model checkpoint

Two original metric trees add connected tapered scaffolds, flared roots and
curved leaf cards. Rico Cilliers' CC0 Tree Small 02 supplies leaf maps and
two-dimensional UV coverage used to remove unused atlas padding. Source 3D
positions and normals are not imported. The trees reuse the attributed bark set.

| Model | Near triangles | Middle triangles | Far triangles |
|---|---:|---:|---:|
| Broadleaf tree 1 | 7,793 | 4,789 | 2,844 |
| Broadleaf tree 2 | 9,776 | 6,004 | 3,558 |

The [initial eight views](sheets-native/) exposed overly conical crowns. The
[revised pair](sheets-crown/) spreads the scaffolds unevenly and varies their
end heights. Tree scale now follows height, preserving wide crowns. Four
[existing pine/dead-tree views](sheets-existing-trees/) verify that shared path.

All 53 native records validate and are reviewed (45 current/control, eight
initial diagnostic). [Four-preset coverage](coverage-review.png) contains
close bark, close leaves, mid and far views. Leaf veins, natural colour variation,
branch attachment and root contact remain readable; unused atlas strips are
absent. LOW has simpler, darker foliage shading. Middle/far trees retain a
recognisable crown; fine card edges can alias at distance. Hero leaf and mid
views were also opened at full size.

[Controls](controls.png) cover all three LODs, wind-off, uniform draws, image
textures and tree disable. The uniform-draw pair is pixel-identical. Image
fallback remains functional, with mean channel difference 1.211/255; exact
parity is not claimed. Sixteen [motion frames](motion-review.png) cross the
MEDIUM/ULTRA LOD boundaries with persistent primary branches and outer foliage.
Far geometry removes fine wood and inner crossed cards. Impostors remain open.

The manifest contains 71 static models. All 328 attributed payloads validate;
full regeneration reproduces all fifteen associated runtime/provenance files.
Pinned input maps, UV glTF/buffer, hashes and conversion are recorded in
`assets/foliage/broadleaf_leaves/sources.json`. [Validation](validation/) retains
source, runtime/PE, capture, regeneration and test receipts, including the
initial source/binary separately from the revised crown/scaling build.

The build passes 94 focused graphics checks, all 51 suites / 5,360 checks,
80 standalone networking checks and 201 standalone zombie checks.
`MW4_TREECHECK=broadleaf` selects the isolated metric stage;
`MW4_TREELOD=0..2` and `MW4_NOTREES=1` apply to all tree kinds. Ordinary map
placement, trunk collision and far impostors remain open. GPU benchmarking is
still deferred at the user's request, with no performance or preset acceptance
claimed. The primary runtime and separate main folder are untouched.
