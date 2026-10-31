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

## Play the practice presentation preview

Fetch the upgraded CC0 world sources once (Python 3, no extra packages):

    python tools/fetch_unity_materials.py

Then, from the repository root (close Unity before replacing its loaded DLL):

    powershell -ExecutionPolicy Bypass -File build-unity-preview.ps1 -UnityEditor "D:\Unity\Editor\Editor\Unity.exe"

This builds the C++ engine, exports all maps, copies `mw4_engine.dll` into
`Assets/Plugins/x86_64`, imports the scenes and runs the scene/quality checks.
Use `-SkipBuild` to reuse an already rebuilt native DLL; omit `-UnityEditor` to
export/copy only and import from the editor menu.

Open `Assets/Breach/Scenes/Maps/street.unity` (or any imported map), then press Play.
WASD moves, mouse looks, LMB fires, RMB aims, R reloads, 1-0 selects the original
ten weapons, and Q cycles all 14 including signature weapons. Shift sprints, Ctrl/C
crouches, Space jumps. Esc releases
the cursor and freezes the preview; click to resume. The C++ player movement and
collision code runs at 120 Hz; Unity receives the camera snapshot and renders it.
Unity physics does not move the player.

This is a **practice presentation prototype**: native movement, weapon fire/ammo,
ADS, reload and gun/magazine/bolt poses are connected. Articulated first-person
hands, enemy presentation/AI, impact/tracer/muzzle FX, scope overlays, full HUD,
audio and LAN lifecycle are not connected yet. The DLL still links the reference renderer,
but the preview creates no native window or OpenGL context. The next bridge stage
must isolate the full headless simulation and export actors/events.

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

The native engine exports engine-neutral map data headlessly, plus the exact visual
level geometry it renders (all 23 maps):

    Breach.exe --exportgeo "<repo>/unity/Assets/StreamingAssets/maps"

Per map this writes `map_<key>.json` (identity, spawns, lighting, GeoItem manifest,
gameplay AABBs, ramps, lamps, traversal) and `meshes/<key>.bmesh` (binary visual mesh
per world material; format in `src/geo_export.cpp`). The `.bmesh` files are gitignored
- regenerate them with the command above after cloning.

Then in Unity: **BREACH > Import Map Data (JSON)** rebuilds every map scene. When a
`.bmesh` is present the scene gets the captured geometry (`VisualMesh`, one object per
material, mesh assets under `Assets/Breach/Art/Meshes/<key>/`); JSON-only maps use primitive blocks from their manifests. A missing declared
`.bmesh` fails the import rather than generating an incomplete scene. The imported mesh `.asset` payloads are
gitignored too - only their `.meta` files (stable GUIDs) are committed, so scene
references survive a clean clone + re-import.

Headless (no editor window):

    Unity.exe -batchmode -quit -projectPath <repo>/unity \
      -executeMethod Breach.EditorTools.GeoMapImporter.ImportAll -logFile import.log

Project wiring (three URP assets, layers, quality tiers, linear colour) is
**BREACH > Project Setup** (`-executeMethod Breach.EditorTools.BreachProjectSetup.Setup`).
Render a verification screenshot from the player spawn headlessly with
`BREACH_SHOT_MAP=<key>` + `-executeMethod Breach.EditorTools.BatchShot.RenderMap`
(PNG lands in `unity/Shots/`).

## Rules

- Never put gameplay logic here. Movement, weapons, AI, collision and netcode live in
  the native core; Unity reads a snapshot and sends input events.
- Visual meshes and gameplay collision are separate: exported AABBs go on the
  `GameplayCollision` layer and are only used for camera/clipping, never for gameplay.
- Keep the quality profiles (Low/Medium/High) in step with the budget table in
  `docs/unity-urp-migration.md`.

## Verification

Run with `Unity.exe -batchmode -quit -projectPath <repo>/unity -executeMethod <method> -logFile <log>`:

- `Breach.EditorTools.MigrationChecks.ImportAndValidate`: setup, import all 23 maps,
  verify saved spawn markers, mesh counts, runtime script references and URP tiers.
- `Breach.EditorTools.MigrationChecks.ValidateNative`: exercise the actual C# P/Invoke
  bridge, lifecycle, input validation, 120 Hz ticks and movement/camera conversion.
- `Breach.EditorTools.BatchShot.RenderMap`: render Street, or select a map with
  `BREACH_SHOT_MAP`.

Map JSON remains in native coordinates. Presentation reflects Z for positions,
directions and normals and reverses mesh winding; camera snapshots use the same
conversion. This preserves screen-right movement and outward-facing surfaces.

Low/Medium/High own distinct URP assets with render scales 0.75/0.85/1.0 and
MSAA 1/1/2. These are initial settings, not measured performance guarantees.

For an actual Play Mode startup/teardown check, run
`Breach.EditorTools.RuntimeSmokeCheck.Run` in batch mode **without `-quit`**;
it enters Play Mode, checks the native camera/session, leaves Play Mode, verifies
native cleanup and exits with the result code.

## Upgraded visual assets

All 23 maps use six 2K ambientCG PBR sets, including normal maps, true source height
maps, AO where available and correctly converted roughness-to-smoothness masks.
Sources, hashes and CC0 provenance are in each `Art/Textures/World/<key>/source.json`.
Native vertex tint and baked AO are retained by `Breach/World Surface`; imported
meshes now have the tangent basis required for normal/height mapping.

Selective modeled coping, plinths, pilasters and ground aggregate are generated from
native map data. They are shallow, decorative meshes with no Unity colliders.
The current pass adds 121,708 triangles across all 23 maps (under 20,000 per map).
This is a first environment pass; it does not replace all buildings or terrain with
new authored models.

`BREACH > Import Weapon Models` creates 14 native weapon prefabs under
`Assets/Breach/Prefabs/Weapons`, with separate action/magazine parts and original
rest transforms. Eight generated 1K PBR finish families cover nitride, brushed steel,
polymer, checkering, anodized metal, blued steel, wood and blade steel. The prototype
renders those parts from native viewmodel matrices; it does not rewrite weapon rules.

Additional batch methods:

- `Breach.EditorTools.WorldVisualChecks.Run`: verify all six PBR sets, map tangents,
  decorative geometry budgets/collision separation, and render three Street close-ups.
- `Breach.EditorTools.WeaponVisualChecks.Run`: verify and render all 14 weapon prefabs.
- `Breach.EditorTools.NativeWeaponChecks.Run`: native firing/ammo, reload accounting,
  ADS, selection and matrix ABI checks through actual C# P/Invoke.
- `Breach.EditorTools.NativeWeaponChecks.RunAndPlay`: run weapon checks then the
  actual Play Mode smoke check; omit `-quit`. Writes `Shots/street-first-person.png`.

Shader modifications derive from Unity URP 17.3 Lit under the Unity Companion
License; attribution is beside the shader. Weapon microtextures and decorative
meshes are generated by repository code. Native/OpenGL assets remain available as
reference. The native gameplay client described below now supplies characters, hands,
effects, HUD, audio and LAN presentation. The full migration remains unfinished.
Unity GPU performance has not been profiled yet.


## Native gameplay client

Open `Assets/Breach/Scenes/Maps/street.unity` and press Play. Use the session menu
to deploy in Practice, Survival, Deathmatch or Zombie mode, or select Blackwater
for Extraction. Escape opens the session/settings menu. Tab displays scores.
The native upgrade shop remains authoritative; use its buttons or arrow keys,
Enter to purchase, E to close and O to toggle automatic upgrades.

The client renders native animated hands/sleeves, enemy and remote-player poses,
existing creature assets, grenades/casings/pickups, particles/tracers/decals, and
plays the native stereo mixer through Unity. LAN host/join/leave and the scoreboard
are available in the session menu. C++ continues to run gameplay and collision.

Sedans now use an authored CC-BY 4.0 glTF car. Credits and derivative provenance
are under `Art/Vehicles/CarConcept`; vans, pickups and jeeps still need matching
models. Background buildings receive modeled window, sill, floor-band and roof
details. This does not replace every source prop or building with finished art.

`build-unity-preview.ps1` defaults to the isolated `build_unity` output directory.
Rebuild/export first, then run `Breach.EditorTools.MigrationChecks.ImportAndValidate`
to regenerate all 23 scenes and copy native runtime assets. Run the following checks:

- `python tools/test_unity_client.py`: native geometry, AI, PCM audio, FX and two-process LAN.
- `Breach.EditorTools.RuntimeSmokeCheck.Run`: actual Play Mode, hands, survival actors and teardown.
- `Breach.EditorTools.ClientBuild.Windows`: local development player in `build_unity_player`.
- Run that player with `--capture-client -screen-width 1600 -screen-height 900` to save menu/game screenshots and exit.

The detailed remaining work and latest validation record are in
`../docs/unity-urp-migration.md`. Major remaining items include authored art for
other vehicles/props, complete legacy menus/profiles, voice PTT, scopes and special
weapon parts, mission setpieces, environment FX, gamepad support and profiling.


The Windows development build was validated on 2026-10-31. It ships attribution
in `ThirdPartyNotices.txt` and `Licenses/`. The player capture check renders the
complete URP stack offscreen (including an explicit UI geometry update) and rejects
empty images. HUD layout has a separate orthographic projection, so native FOV/ADS
does not move its center or clip ammo text. Final native regression: 16/16 suites.


The player requires the **Input System Package (New)** input backend. Project setup
and Windows builds enforce it. `--capture-client` now also checks actual pointer and
keyboard events through the menu (dropdown, native Survival deployment, Escape,
slider drag); rendering a menu image alone is not considered an interaction check.
