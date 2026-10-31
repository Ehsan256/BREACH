# BREACH to Unity 6 LTS + URP: audit and migration plan

Status: Phase 1 deliverable (audit + plan). No gameplay code changed.
Branch: `feature/unity-urp-migration`. `main` untouched.
Date: 2026-10-31.

---

## 0. TL;DR

- BREACH is a 57k-line C++17 simulation with a hand-written OpenGL 3.3 forward renderer,
  Win32/WGL windowing, 22 registered maps and a UDP LAN stack at protocol 11.
- Everything visual is generated in code: level geometry, props, weapons, soldiers,
  animation poses, sky, textures and post. There are no scene files, no imported level
  meshes, no skeletal soldier rigs, no terrain and no vegetation system. The world uses
  7 materials (`src/game.h:33`), which is why large areas read as flat and artificial.
- Recommended migration: **keep the C++ simulation as the authoritative game core and
  replace the renderer + environment pipeline with Unity 6 LTS + URP**. A full C# rewrite
  of 57k lines, 37 headless test suites, 14 weapons, 22 maps and the netcode is a
  multi-quarter project that would put gameplay at risk for no visual gain.
- Target: **Unity 6.3 LTS (6000.3.x) with URP 17**, Forward renderer on Low/Medium,
  no HDRP, no real-time GI, baked lighting + lightmaps.
- The dev/target machine is an **i5-12400 + Intel UHD Graphics 730** at 1366x768
  (runs the current renderer at 1080p, ~9-13 ms). It is exactly the hardware class the
  new pipeline must be validated on.
- Unity is **not installed** on this machine (no Unity Hub, no editor, no licence).
  Phases 2+ need it installed before anything can be created, opened or profiled.

---

## 1. Audit of the existing game

### 1.1 Engine and process layout

| Item | Reality |
|---|---|
| Language | C++17 |
| Windowing | Raw Win32 + WGL, one HWND |
| Graphics API | OpenGL 3.3 core (loaded via `gl_loader.*`) |
| Process split | `Breach.exe` (`src/host.cpp`) loads `mw4_engine.dll` and calls `MW4_Run`; all logic and rendering live in the DLL |
| Build | `build.ps1`, g++ from w64devkit, 133 translation units, `-O2 -static` |
| Platform | Windows x64 only |
| Third party | stb_image, WGL extensions. No middleware, no C# runtime |

Source size: 57,451 lines of `.cpp` across 133 files + 13,643 lines of headers
(`src/game.h` alone is 1,153 lines: one `Game` class owns everything).

### 1.2 Rendering pipeline (`render.cpp`, `game_render.cpp`, `game_shaders.h`)

- One forward pass, one directional shadow map, up to N point lights used as a simple
  loop (no clustered/deferred lighting). Materials come from `MatMaps`
  (`render.h`: albedo + normal + roughness/AO) with 7 `MAT_*` ids.
- 4 compiled scene-shader variants (`F_NORMAL`, `F_OPSURF`, `F_LIGHTS`, ...) selected
  per draw by `Game::sceneSelect`; cheaper variants drop skin/normal/light code.
- Shadow map is camera-fit, texel-snapped, 2R square, R = 36/40/48/58 m per tier,
  1024-4096 px, soft PCF (1/4/8 taps by tier).
- Post: HDR scene FBO -> dual-filter bloom (3 or 5 levels) -> composite with tonemap,
  vignette, FXAA, sharpening, optional bilinear upscale. Dynamic resolution governor
  (0.05 steps, 2 s cool-down) scales the render rect, not the targets.
- `level_bake.cpp` bakes analytic vertex AO into level meshes and splits long triangles;
  the shadow pass uses the unmodified meshes.
- Weather: screen-space additive rain/snow/dust layers keyed by map, plus wet specular.
- Sky: procedural shader (sun halo, clouds). Night maps use lamp point lights + additive
  glow meshes.
- Measured (`docs/PERF.md`, UHD 730, 1080p): HIGH 12.6-13.5 ms with 389-576 draw calls
  and 412K-708K triangles; MEDIUM 0.85 scale 10.2-11.2 ms; LOW 0.75 ~8 ms.
  Post is the largest single pass (~4 ms), then world (~4 ms), sky (~1.8 ms).

### 1.3 Game loop and timing

`Game::run` (`game_setup.cpp`) -> `initApp` (window, GL, textures, `buildLevel`) ->
loop { pump messages, `update(dt)` (input, locomotion, weapons, AI, networking),
`render()` }. Variable dt from QPC, clamped. `--demo`, `--shot`, `--bench` pin dt to
1/60 s for determinism. Headless test flags return before any window/GL context.

### 1.4 Map and scene loading

- `Game::buildLevel()` (`game_level.cpp:25`) picks a builder by `mapIndex`, clears
  colliders/ramps/lamps, then calls `buildLevelStreet/Dock/Desert/Night/Tower` or a
  registered `MapDef::build` function, then `buildCollisionGrid()` and `buildNavGrid()`.
- No scene files exist. A map *is* a C++ function.

### 1.5 Map data model (the migration lever)

Two generations coexist:

1. **Legacy hand-written builders** for the 5 shipped maps (street, dock, desert, night,
   tower) in `level_street/dock/desert/night/indoor.cpp`, using `LevelKit` primitives.
2. **Data-driven manifests** for 17 maps (foundry, highrise, maze, nuketown, oldquarter,
   raid, relay, rust, shipment, shoothouse, skyworks, standoff, summit, terminal,
   firingrange, tutorial, greybox). Each builds a `std::vector<GeoItem>` and calls
   `buildManifest(LevelKit&, items)` (`mapdef.cpp:211`).

`GeoItem` (`mapdef.h`) is already an engine-neutral level format: stable string id,
category (`GC_WALL/FLOOR/DOOR/WINDOW/STAIRS/COVER/PROP/VOLUME`), kind (30 primitives:
wall, slab, crate, container, car, jersey, sandbag wall, fence, chainlink, house,
fuselage, scaffold, barrel, ladder, volumes...), transform, dims, material id, colour,
collision flags, wall openings, parameters and notes. `mirrorItem` and
`validateManifest` already exist. **This is the automatic migration path to Unity.**

Map scale is small: `NavGrid` is a 74 x 74 m grid at 0.5 m (`nav.h`), `MapBounds`
defaults to -35..35. No streaming is needed for existing maps; future large maps may
need additive scenes.

### 1.6 Entities and the component model

There is no ECS. A single `Game` object owns: `PlayerState player`, `std::vector<Enemy>`,
`std::vector<EnemyProj>`, grenade list, pickups, casings, dropped mags, `boss`, FX
particles, decals, feeds, lights. Behaviour lives in `game_update.cpp` (player/weapons),
`game_ai.cpp` + `enemy_types.cpp` (soldiers, bosses), `zombie.cpp` / `zombie_ext.cpp`
(zombies), `extraction_*.cpp` (campaign), `pvp.cpp`, `modes.cpp`.

Soldiers are procedurally generated meshes animated by damped pose parameters
(`animPhase`, `animAim`, `animKick`, `animHit`, `walkPhase` in `game.h:228-283`);
there is no skeleton to export. The nine Blackwater creatures use binary `.bwm` meshes
with a real skeleton and `combat_sockets.json` (`extraction_assets.cpp`).

### 1.7 Physics and collision

Hand-rolled, no rigid bodies: a flat `std::vector<AABB> colliders`
(`game.h:1117`), `std::vector<Ramp>` wedge ramps, a 2D uniform grid for ray/grid
acceleration (`collision.cpp`), circle-vs-AABB sweep with `STEP_HEIGHT = 0.5 m`
(`collision.h:49`), `groundHeightAt`, `rayWorldGrid`, `lineOfSight`. Characters are
vertical circles; enemies additionally use the nav grid. Nothing depends on a physics
engine, so nothing needs to move into Unity physics for gameplay.

### 1.8 Navigation

`NavGrid` (`nav.cpp`): 0.5 m grid, up to 5 walkable layers per cell, step-up edges,
A* with string pulling, `lastPathPartial`, LOS sweep, reachable-spot queries. Baked
from colliders + ramps at `buildLevel` time. Enemies and extraction creatures use it.

### 1.9 Gameplay systems

14 weapons with per-weapon recoil patterns, attachments (optic/suppressor/foregrip),
reload state machine with phases, ammo accounting for the campaign, damage falloff,
hitboxes with headshot multipliers, katana combo, grenades/flashbangs/smoke/M320,
melee, mantling, ladders, water volumes, doors, power-ups, waves, bosses, PvP modes,
domination, campaign sectors, supply caches, rescue/vitals, progression/shop/upgrades.
Five game modes; 22 maps with mode bitmasks.

### 1.10 Networking

UDP 25900, `NET_PROTO = 11` (`net.h:14`), host-authoritative enemies and throwables,
client-authoritative player positions ("P" messages), lag-compensated hits (1 s history),
lobby/password/kick/ban/vote, a headless-ish dedicated server (`--server`) that still
needs a GL context but never draws, NAT punch-through rendezvous tool, and IMA ADPCM
voice chat through the host.

### 1.11 Assets and formats

| Type | Format | Notes |
|---|---|---|
| World/weapons/characters | C++ mesh code | No mesh files at all except the operator heads |
| Creatures (9) | `.bwm` binary (magic `BWMESH01`) | Skinned, 4-9 MB each, 20 MB total |
| Operator heads/limbs | `.obj` + `.png` | 9 OBJ, alpha-cut textures |
| World textures | `.jpg` PBR sets (albedo/normal/rough/AO) | ambientCG, CC0, 6.9 MB |
| Characters/faces | `.png` atlases | 40 MB of PNG, several 3-4 MB |
| Audio | `.wav` + runtime synthesis | 101 WAV, 37.8 MB |

### 1.12 Materials and textures

Seven world materials, each an albedo + normal + roughness set, mostly procedural
generation plus a handful of ambientCG sets. All level geometry UVs are world-space
box projections with per-vertex colour tinting. No texture streaming, no compression
beyond what stb_image + GL produces, several 4K-ish PNGs loaded fully.

### 1.13 Lighting and shadows

One directional sun with a single shadow map, per-map fog/ambient presets
(`MapLighting` in `mapdef.h`), point lights for lamps (capped per tier: 0/6/...), no GI,
no lightmaps, no probes, baked vertex AO as the only indirect cue. Interiors (Tower)
rely on emissive strips + additive glow quads.

### 1.14 Optimisations already present

Shader variants, frustum culling of enemies (including in the shadow pass), camera-fit
shadow box, dynamic resolution, bloom at half/quarter res, baked vertex AO, vertex-level
distance culling of enemy sub-meshes, 1 Hz-ish governor, per-tier texture/aniso choices,
material map reuse. A chunk-culling experiment exists but is off (it measured slower).

### 1.15 Platform and hardware requirements

Windows 10/11 x64, OpenGL 3.3, 4 GB+ RAM, any DX11-class GPU. Reference machine
(i5-12400 / UHD 730) sustains ~75-110 fps at 1080p depending on tier.

### 1.16 Tests and CI

37 headless suites in `src/*_test.cpp` (~13k lines), `--alltests` in one process,
manifest validation, stair/collision/nav/ladder/mantle checks, net protocol tests,
settings persistence, LAN tests. GitHub Actions builds with MSYS2 g++ and runs
`--alltests`. These are the gameplay regression net and must keep passing unchanged.

### 1.17 Why the environments look artificial

Not a polygon-count problem (412K-708K triangles is already plenty). The causes are
structural: 7 flat-ish materials with no variation sets, box-projected UVs, no
lightmaps or GI, no parallax/trim/decal layer, no vegetation or terrain system, one
shadowed light, no reflection probes, and props that are single-colour primitives.
Unity/URP alone will not fix this; the fix is **material variety + baked lighting +
modular kit detail + vegetation**, which URP makes practical.

---

## 2. Migration triage

### 2.1 Keep unchanged (native, authoritative)

- Entire simulation: player, weapons, damage, AI, nav, modes, campaign, progression.
- Collision/physics math and the nav grid (Unity must not own gameplay collision).
- LAN stack, protocol 11, dedicated server, lobby, voice, rendezvous.
- Settings persistence (`breach.cfg`) and all 37 test suites.
- The `.bwm`/OBJ/PNG/WAV assets (converted on import, originals kept).

### 2.2 Adapters (thin native <-> Unity layer)

- C ABI bridge: init/shutdown, input injection, fixed-step, render snapshot, events,
  HUD data, audio triggers.
- Map exporter: `GeoItem` manifests + legacy level meshes + colliders + spawns +
  lighting presets -> JSON/glTF for Unity import.
- Audio: native mixer stays; Unity plays positional sources driven by the bridge, or
  the native mixer keeps owning SFX and Unity adds nothing (decide in Phase 3).
- Input: Unity Input System -> bridge struct (already rebindable in `settings.h`).

### 2.3 Replace with Unity systems

- Renderer, shadowing, post, sky, weather overlay, decals, particles.
- The 2D HUD and menus (currently immediate-mode GL quads) -> Unity UI Toolkit/uGUI.
- First-person viewmodel rendering (keep native pose math, render meshes in Unity).
- Reflection/light probes, lightmapping, occlusion culling.

### 2.4 Automatic migration

| Source | Destination | Method |
|---|---|---|
| GeoItem manifests (17 maps) | Unity scene + prefab palette | exporter -> JSON -> importer Editor script |
| Legacy 5 map builders | Unity scenes | capture `LevelKit` mesh batches + colliders at build time, export glTF + JSON |
| Colliders (AABBs + ramps) | `BoxCollider`/custom mesh colliders on a "Collision" layer | exporter (visual meshes stay separate) |
| Spawns, bounds, lighting presets | ScriptableObjects (`MapDefinition`) | exporter |
| PBR JPG sets | URP Lit materials | Editor import rules + texture importer presets |
| `.bwm` creatures | SkinnedMeshRenderer prefabs | new importer (format is documented in `extraction_assets.cpp`) |
| `.obj` heads/limbs | Mesh + URP Lit + alpha clip | standard importer |
| WAV audio | AudioClips | straightforward |

### 2.5 Rebuild (no automatic path)

- Soldier/enemy visuals + animation (procedural mesh/pose -> rigged prefab + Animator
  driven by bridge parameters, or a hybrid baked-atlas approach).
- Weapon viewmodels (procedural -> authored mesh kit with the same mount points).
- HUD/menus, scoreboard, kill feed, damage numbers, minimap.
- Sky, weather visuals, muzzle FX, tracers, decals, blood, explosions, water.
- Vegetation, terrain, foliage tooling (does not exist today).

---

## 3. Target architecture

```
+--------------------------- Unity 6.3 LTS (URP) ---------------------------+
|  Presentation client:                                                     |
|   - Map scene (baked lightmaps, prefab palette, LODs, occlusion)           |
|   - Camera rig (recoil, ADS, death cam) driven by bridge each frame        |
|   - Dynamic actors: enemies, viewmodel, grenades, FX, decals (pooled)      |
|   - UI Toolkit HUD + menus, driven by the same data the native HUD uses    |
|   - Quality profiles: Low / Medium / High (URP assets + volume overrides)  |
+------------------------------^---------------------------------------------+
                               | C ABI (breach_sim.dll), no GL, in-process
+------------------------------|---------------------------------------------+
|  Native simulation core (today's DLL, minus all rendering):                |
|   - fixed step 120 Hz, deterministic, headless                            |
|   - input events, weapons, AI, nav, modes, campaign                        |
|   - LAN host/client, dedicated server path unchanged                       |
|   - writes a render snapshot (SoA) + event queue each frame                |
+----------------------------------------------------------------------------+
```

- **Solo / LAN client**: Unity hosts the native sim in-process. One `breach_step()`
  per Unity `Update`, snapshot consumed in `LateUpdate`.
- **Dedicated server**: unchanged native `--server`; Unity clients connect over UDP
  exactly as the native clients do today.
- **Snapshot contract** (SoA, pre-allocated, zero per-frame allocations):
  camera, viewmodel pose + weapon state, up to 256 dynamic actors (kind, pos, yaw,
  anim params, hp, flags), up to 64 projectiles, up to 256 transient FX events,
  HUD scalar block, feed lines (ring buffer), audio events (ring buffer).
- **Determinism**: the sim never reads Unity state except input events; dt is fixed at
  1/120 with an accumulator, so replays and tests stay identical.
- **No double rendering**: the native GL context and `render()` are compiled out
  (`BREACH_SIM_ONLY`) for the Unity build; `Breach.exe` stays available as the
  reference client and for `--alltests`.

Why not a pure Unity port: 57k lines + 13k lines of tests + netcode + 22 maps is
several quarters, and it would change feel (movement, recoil, AI timing) that the
current tests pin down. The visual goal does not require it.

---

## 4. URP configuration and quality profiles

Base: **Unity 6.3 LTS**, **URP 17.x**, Render Graph on, Linear colour, Forward renderer
(Forward+ only for High if profiling justifies it), HDR off on Low, MSAA off on Low
(use FXAA 2x + 0.85 render scale), post downscaled, GPU Resident Drawer disabled on
Low (it costs CPU/VRAM on weak iGPUs), SRP Batcher always on.

| Setting | Low (iGPU) | Medium (iGPU / entry dGPU) | High (dGPU) |
|---|---|---|---|
| Render scale | 0.75 (dynamic 0.6-0.9) | 0.85-1.0 | 1.0 |
| Shadow maps | 1 x 1024, 25 m, 1 cascade | 1 x 2048, 45 m, 3 cascades | 2048-4096, 70 m, 4 cascades |
| Shadow-casting realtime lights | 1 (sun) + flashlight (no shadows) | 2 | 3 |
| Lightmaps | 15-20 texels/m, 512 MB cap | 30-40 texels/m | 50-60 texels/m |
| Reflection probes | 1 baked/map | 2-3 | 4 + box projection |
| SSAO | off | Render Graph SSAO low | medium |
| Bloom | off | low (threshold 1.2, 3 mips) | on |
| MSAA / AA | FXAA + scale | FXAA | MSAA 2x + FXAA |
| Vegetation distance | 30 m | 60 m | 100 m |
| Grass | off | 20 m, 150/m2 | 40 m, 300/m2 |
| LOD bias | 2.0 | 1.2 | 0.8 |
| Texture size | 512 world, 1K chars | 1K world, 2K chars | 2K world, 4K chars |
| Streaming | on, 128 MB budget | 256 MB | 512 MB |
| Distance culling | 90 m props | 150 m | 250 m |
| Volumetrics / SSR / DOF / motion blur | off | off | off (opt-in only) |

Budget at 1080p on UHD 730 (frame 16.6 ms): opaque 5.5, shadows 1.5, transparent 1.0,
post 2.5, UI 0.5, sim+bridge CPU 2.5, headroom 3.0. Low must hold >= 60 fps at
1600x900 and >= 45 fps at 1080p; the governor is the fallback.

---

## 5. Environment pipeline

1. **Prefab palette from GeoItem kinds.** One prefab per `GeoKind` (wall, slab, crate,
   container, car, jersey, sandbag, fence, chainlink, house shell, fuselage, scaffold,
   barrel, ladder), with mat variants. Walls/floors support tiling so a 40 m wall is one
   mesh, not 40 boxes.
2. **Visual vs collision split.** Exported colliders go to a gameplay layer used by the
   *native* sim; Unity gets simplified `MeshCollider`/`BoxCollider` only for camera
   collision and occlusion work, never for sim queries.
3. **Static batching + SRP Batcher** per 32 m cell; GPU instancing for repeated props.
   Occlusion culling baked per map (Tower especially). Frustum culling on by default.
4. **Terrain** (only for maps that need it, e.g. desert/outpost/summit): heightmap
   257-513, 2 layers Low / 4 High, height+normal blending, detail texture 1 m repeat,
   mesh resolution 1-2 m, no tessellation.
5. **Vegetation**: 3-4 tree species x 3 LODs + impostor, GPU-instanced, seeded scatter
   with density/slope/mask rules, wind in the shader, no per-instance material clones.
   Grass: chunked instanced meshes inside a radius, density and distance by profile.
6. **Lighting**: GPU lightmapper for static geometry (lightmaps + light probes), mixed
   sun, APV for dynamic actors on Medium/High, emissive strips for interiors, baked
   reflection probes per sector. The native `MapLighting` presets seed fog/sun/ambient
   so the look matches today's maps.
7. **Post**: one global volume per quality profile; tonemap (ACES/Neutral), colour
   grading LUT, subtle vignette, optional bloom. No heavy SSAO/SSR on Low.
8. **Decals**: decal projector atlas for bullet holes/blood, pooled, capped (e.g. 128).
9. **Actors**: skinned prefabs with Animator controllers whose parameters are the
   bridge's `animPhase/animAim/animKick/animHit/death` values, so the sim keeps owning
   timing and hit events.

---

## 6. Phases, deliverables, exit criteria

**Phase 1 - Analysis (this document).** Exit: owner approves architecture + Unity
version, and Unity is installed with a licence.

**Phase 2 - Unity foundation.** New repo folder `unity/` (separate from `src/`),
URP project on Unity 6.3 LTS, folder layout (Art/Scenes/Prefabs/Rendering/Scripts/
Editor/Tests), 3 URP quality assets, volume profiles, Input System, layers, physics
matrix, Editor import rules for JPG/PNG/OBJ/BWM/WAV, `.gitignore` + LFS policy.
Exit: empty scene renders at the profile targets; project opens cleanly on a second
machine.

**Phase 3 - Core integration.** `breach_sim.dll` C ABI (init/step/snapshot/input/
events), Unity rig consuming the snapshot, one greybox map (`--map 5` manifest) with
player, enemies, viewmodel placeholder, HUD placeholder, audio triggers.
Exit: 10 minutes of survival mode with zero gameplay divergence (positions, hits,
timings) against the native client on the same seed; Android-less build runs from
`Builds/`.

**Phase 4 - Environment prototype.** One representative section (suggestion: a
60 x 60 m slice of Blackout Street: street, two buildings with interiors, a car row,
stairs, one lamp row) built with the prefab palette, terrain patch, trees, grass,
baked lighting, occlusion, one VFX pass.
Exit: side-by-side screenshots vs native; Low >= 60 fps at 1600x900 on UHD 730,
Medium >= 60 at 1080p; draw calls <= 600; triangles <= 1.2 M.

**Phase 5 - Profiling.** Unity Profiler + Frame Debugger + Rendering Debugger on the
prototype, per pass CPU/GPU, draw calls/batches, triangles, texture and total memory,
at all three profiles on three machines (iGPU, mid dGPU, high dGPU). Fix bottlenecks
before any further map work. Exit: a written budget report and a frozen budget.

**Phase 6 - Full map migration.** All 22 maps through the exporter (17 manifests
automatic, 5 legacy by capture), then art pass per map using the validated kit. One
map at a time, each with a playthrough checklist against native.
Exit: every map boots, nav works (native), all spawns/volumes present, visual review
approved.

**Phase 7 - Quality + optimisation.** LOD pop, lightmap seams, shadow acne, texture
streaming spikes, memory ceiling, load times; all three profiles on all maps; final
gallery + perf table. Plus the required documentation (section 8 below).

---

## 7. Risks and mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| Soldier/enemy visuals have no rig | High (biggest rebuild) | Re-author 3 soldier archetypes + 5 zombie kinds as rigged prefabs in Phase 4; bridge exports the pose scalar contract. Fallback: keep procedural mesh generation and upload to Unity `Mesh` once, animate bones procedurally in C#. |
| HUD/menus duplicated | Medium | Port once in Phase 3 with a data contract; keep native HUD as visual reference. |
| Bridge frame cost | Medium | SoA snapshot, no allocations, one memcpy per frame; target < 0.5 ms for 256 actors. |
| Double simulation drift | High | Fixed 1/120 step, sim never reads Unity transforms; golden replay test comparing native and Unity client state hashes. |
| Unity on UHD 730 | High | The profile table above is deliberately conservative; validate in Phase 4-5 with the Frame Debugger before scaling content. |
| Build size / memory | Medium | Addressables for map scenes and creature assets, texture streaming pools, no 4K albedo on Low. |
| Licence/toolchain | Blocker | Needs Unity Personal/Pro seat; decide version pinning and CI (Unity Build Automation or self-hosted runner). |
| LAN parity | Medium | Unity client uses the existing UDP stack via the bridge; protocol unchanged, so mixed native/Unity sessions can be tested. |
| Determinism of Unity-side randomness (FX) | Low | All gameplay RNG stays native; Unity RNG only for visuals. |

---

## 8. Documentation to produce (Phase 7)

Architecture overview, render pipeline settings, map structure and the
GeoItem/MapDefinition contract, asset import rules (texture sizes, compression, LOD),
lighting/hardening rules, quality profile reference, performance budgets and measured
numbers, known limitations, and a "how to add a map" guide that mirrors today's
`docs/ARCHITECTURE.md`.

---

## 9. Decisions required before Phase 2

1. **Unity version**: 6.3 LTS (recommended; supported to 2027) vs 6.0 LTS (support
   already ending Oct 2026). Need a hub account + licence on this machine.
2. **Architecture**: approve the native-sim + Unity-renderer hybrid. (Alternative:
   full C# port - not recommended.)
3. **First prototype section**: Blackout Street slice (recommended) or Dockyard.
4. **Character strategy**: rigged re-authoring in Phase 4, or keep procedural meshes
   uploaded to Unity for the first milestone.
5. **Repo layout**: `unity/` inside this repo (recommended, with LFS) or a separate
   repository.
6. **Audio**: keep the native mixer (recommended for parity) or move SFX to Unity.

Resolved so far: #1 Unity 6.3 LTS (6000.3.27f2), #5 unity/ inside this repo.
#2 pending: the user asked for a full move to Unity (all systems, audio too), which
is a different programme from the hybrid; see section 10.

---

## 10. Progress log

### Phase 2 - engine data export (done)

- src/geo_export.cpp: headless --exportgeo <dir> writes one JSON per map plus
  index.json. Emitted per map: identity, modes, bounds, player/LAN/enemy spawns,
  lighting (fog, sun, ambient, lamp budget), GeoItem manifest, gameplay AABBs,
  ramps, lamps, ladders, kill volumes, water.
- Hook: g_geoCapture in mapdef.cpp captures the last LevelKit manifest built by
  uildManifest, so no map builder needed changes.
- Exporter runs without a window: Game::run dispatches it before initApp.
- All 23 maps export; 17 data-driven maps carry full item lists (575 items / 893
  colliders on Standoff), the 5 legacy builders export colliders + spawns + lighting
  only (street: 489 colliders, 12 lamps) until Phase 6 captures their meshes.
- Unity side scaffolded: unity/ProjectSettings/ProjectVersion.txt (6000.3.27f2),
  unity/Packages/manifest.json (URP 17.3.0, Input System 1.20.1, Addressables
  2.10.3), BREACH > Import Map Data (JSON) scene builder, BREACH > Project Setup
  (layers, linear colour, quality tiers, URP asset).
- Editor installed at D:\Unity\Editor\Editor; licence activation still required.
