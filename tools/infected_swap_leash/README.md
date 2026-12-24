# Swapper and Leash authoring

`bake.py` turns two CC0 downloads into `assets/extraction/creatures/{swapper,leash}.bwm`,
their `.json` reports and `textures/*_body.png`. It needs Python with numpy and
Pillow (no Blender). Only meshes, skin weights and textures are read; every clip
is authored in the script.

```text
python -I bake.py swapper <city folder> [preview]
python -I bake.py leash <Darsh.glb> [preview]
```

- `<city folder>`: the extracted "Male City Zombie.7z" by Rikindle3D
  (`InfectedCityMan.fbx` and its PNG maps). Its own animations are not used.
- `<Darsh.glb>`: from `darsh.zip`, "Darsh - Undead Creature" by Eldritch Grim.
- `[preview]`: optional folder for a pose contact sheet per creature.

Sources, hashes and licences: `assets/extraction/creatures/LICENSES.txt` and
`sources.json`. After a new bake update the hashes there.
