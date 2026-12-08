# Shape Shifter authoring

`reference.json` records the exact built-in image-generation prompt. The original
PNG is in `assets/extraction/creatures/textures/shape_shifter_body.png`.

Run Blender 4.5 LTS in the repository root:

```text
blender --background --factory-startup --python tools/infected_shifter/build_shifter.py
```

The script reuses the repository's CC0 connected anatomy and weighted skeleton,
sculpts proportions, builds hair/coat/veins, projects the reference onto actual
geometry and bakes seven fixed-length skeletal clips. It writes the editable
`shape_shifter.blend`, runtime `.bwm` and geometry/bounds/hash report. This is an
authored mesh pipeline, not automated reconstruction from a picture.

The CC0 source, pinned upstream hashes and license are documented by
`../infected_bodies/source/provenance.json` and
`../../assets/operators/MAKEHUMAN_CC0.txt`. No additional downloads are used.
