# Operator asset sources

Operator head and sleeve/trouser anatomy is derived from MakeHuman graphical assets, released under **CC0 1.0**. No MakeHuman application source code is included.

- [MakeHuman asset licence](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.ASSETS.md)
- [Licence scope](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.md)
- Source: https://github.com/makehumancommunity/makehuman
- Source revision: `a8bc2d54ff0ac92e78ff71431b1023eda42bf482`
- Base mesh: `makehuman/data/3dobjs/base.obj`
- Targets: `makehuman/data/targets/macrodetails/caucasian-male-young.target`, `caucasian-male-old.target`, `caucasian-female-young.target`, and `makehuman/data/targets/head/head-square.target`

`models/*_head.obj` contain complete sculpted heads, ears, eyelids, lips, nostrils and eye geometry, fitted to the head bone. `models/uniform_*.obj` contain retopologized anatomical limb surfaces with a clothing allowance and closed joint boundaries. Export with `tools/operator_assets/export_heads.py` (Python standard library only). Download the listed graphical assets into a source directory, then run:

```powershell
python tools/operator_assets/export_heads.py --source <source-directory> --out assets/operators/models
```

The four `textures/*_head.png` files were authored using the supplied `operators.png` reference. Their cylindrical UVs wrap the modeled head surface. Geometry remains animated by the existing skeleton. Surface authoring specifications are recorded in `MATERIAL_PROMPTS.txt`.

The original `operators.png` selection artwork is the user's supplied image. No character model or texture extracted from another game is included. Character names and likenesses remain third-party material.


Humanoid NPCs also reuse the anatomical Soap head mesh as a neutral geometry base and the retopologized uniform segments for their articulated limbs.
The supplied `assets/faces.png` expression cards are cropped/registered at runtime
and projected over its facial surface, with a small depth offset. The existing
head surface supplies ears/back-of-head detail. No new third-party geometry or
replacement likeness artwork was added for this adaptation.
