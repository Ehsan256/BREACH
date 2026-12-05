# Infected head source assets

`infected_heads.blend` contains the editable Knightmare, Harpy and Teleporter
heads. They use the existing MakeHuman-derived CC0 operator anatomy, sculpted
into distinct faces in Blender. Original face references are packed into the
Blender file and also stored under `assets/extraction/creatures/textures`.
Generation prompts and provenance are in `infected-head-references.json` in
that creature asset directory; Teleporter retains `teleporter-face-source.json`.

Rebuild with Blender 4.5:

```powershell
blender --background --factory-startup --python tools/infected_heads/build_heads.py
python tools/make-infected-variants.py
python tools/make-knightmare-model.py
python tools/infected_heads/check_heads.py
```

Blender exports the three `*.head.json` files consumed by the BWM animation
bakers. Normal game builds use the committed BWM files and do not require
Blender or Python. The source mesh uses metres, Y up, facing -Z. The three
objects are offset only for inspection in Blender; export coordinates are
local to the original body. The curved, flared neck blends between chest,
neck and head motion while the skull remains rigid.

Each original head is removed from the rendered topology. Generated images
are textures/reference art, not automatic 3D reconstructions. The replacement
surfaces contain actual anatomical sockets, nose, lips, jaw, skull and ears;
Knightmare and Harpy also have individually modeled teeth. Knightmare has
separate modeled red irises and a curled emissive lip edge. His hood is fitted
to the smaller skull and the existing 50-metre emission cutoff remains.

Base anatomy license: `assets/operators/MAKEHUMAN_CC0.txt`. Body and animation
credits: `assets/extraction/creatures/LICENSES.txt`. The Blender executable is
an external authoring tool, not a game runtime dependency.
