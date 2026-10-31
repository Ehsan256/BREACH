# BREACH - Unity project (URP)

This folder is the Unity 6.3 LTS + URP front-end for the graphics migration.
The C++ simulation in `../src` stays authoritative; Unity owns rendering, environments,
HUD and audio presentation (see `../docs/unity-urp-migration.md`).

## Open

1. Unity Hub > Add project from disk > this `unity/` folder.
2. Editor version: **6000.3.27f2** (Unity 6.3 LTS). See `ProjectSettings/ProjectVersion.txt`.
3. Packages are resolved on first open; `com.unity.render-pipelines.universal`,
   `com.unity.inputsystem` and `com.unity.addressables` are added by
   `Assets/Breach/Editor/BreachProjectSetup.cs` if missing.

## Layout

```
Assets/
  Breach/
    Art/            materials, textures, prefab palette
    Editor/         import + project setup tools
    Prefabs/        modular kit prefabs
    Rendering/      URP assets, volume profiles, quality settings
    Runtime/        bridge, actors, HUD, audio
    Scenes/
    Settings/       ScriptableObjects (MapDefinition, quality profiles)
  StreamingAssets/
    maps/           map_<key>.json + index.json, written by the native exporter
```

## Map data

The native engine exports engine-neutral map data headlessly:

    Breach.exe --exportgeo "<repo>/unity/Assets/StreamingAssets/maps"

Then in Unity: **BREACH > Import Map Data (JSON)** rebuilds every map scene from
the JSON. Manifests come straight from the `GeoItem` tables (`src/mapdef.h`); the five
legacy maps currently export colliders/spawns/lighting only and are rebuilt as
procedural captures in a later phase.

## Rules

- Never put gameplay logic here. Movement, weapons, AI, collision and netcode live in
  the native core; Unity reads a snapshot and sends input events.
- Visual meshes and gameplay collision are separate: exported AABBs go on the
  `GameplayCollision` layer and are only used for camera/clipping, never for gameplay.
- Keep the quality profiles (Low/Medium/High) in step with the budget table in
  `docs/unity-urp-migration.md`.
