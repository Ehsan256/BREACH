# Swapper authoring

`bake.py` turns a CC0 download into `assets/extraction/creatures/swapper.bwm`,
its `.json` report and `textures/swapper_body.png`. It needs Python with numpy and
Pillow (no Blender). Only meshes, skin weights and textures are read; every clip
is authored in the script.

```text
python -I bake.py swapper <city folder> [preview]
```

- `<city folder>`: the extracted "Male City Zombie.7z" by Rikindle3D
  (`InfectedCityMan.fbx` and its PNG maps). Its own animations are not used.
- `[preview]`: optional folder for a pose contact sheet.

Sources, hashes and licences: `assets/extraction/creatures/LICENSES.txt` and
`sources.json`. After a new bake update the hashes there.
