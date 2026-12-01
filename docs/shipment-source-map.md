# SHIPMENT - SOURCE - Radiant map source import

**SHIPMENT - SOURCE** is map 29 (`mp_shipment`, with `shipment_source`,
`mp-shipment` and `mp_shipment_source` aliases). It is built from the original
Call of Duty `mp_shipment` **Radiant map source** (`mp_shipment_map_source.rar`)
- the shipped brush work and its prefab containers - not from hand-authored
geometry and not from a compiled BSP.

The existing **CLAMP YARD** arena keeps its own key, `shipment`, and is
unchanged. Only the aliases above point at the imported map.

## What the archive contains

`mp_shipment.map` plus 49 prefab `.map` files under `prefabs/`. There is no BSP,
no texture payload and no model payload in the archive: the containers, trims,
walls, doors and floor are all planar brushes and `mesh`/`curve` patches with
material names. `tools/import_shipment.js` therefore converts the brush work
into BREACH-native data instead of loading an original renderer dataset:

- source inches become metres (`0.0254`); the yard floor (`z = 192` in source) is
  the engine ground plane at `y = 0`, so the implicit ground is the yard itself;
- every brush face becomes triangles with engine normals and procedurally
  generated UVs, split per `MAT_*` group so the existing PBR sets are drawn;
- every prefab instance applies its source `origin` and yaw, so the container
  layout matches the map the size of the shipped level;
- every collideable brush becomes tight AABB collision. BREACH collides
  world-axis-aligned boxes, so an axis-aligned or quarter-turn brush stays one
  exact box, while a yawed brush is cut into thin slabs (0.4 m) along its long
  axis so its collision follows the oriented wall instead of overfilling the
  inside of rotated containers. Decorations that exist only as an unrenderable
  `script_model`/`misc_model` (barrels, bins, pallets, bomb markers) contribute no
  collision: the archive has no model payload, so a solid clip would be an
  invisible obstacle. This is what used to pinch the three single-entry container
  doorways down to a sliver;
- the eight ALPHA starts, eight BRAVO starts, eight free-for-all starts and the
  player start are read from the source entities, grounded on the yard floor;
- the two 1980s saloons in the corners are shipped only as untextured box
  proxies (`mantle_on` climb volumes around a `script_model`). Those proxies are
  dropped with the other model-only decoration, and `shipmentSourceBuild` places
  modelled `LevelKit::car` wrecks on the same authored footprints: a dark green
  sedan at the +x/+z corner and a muted yellow hatchback at the -x corner, both
  grounded on the yard instead of the authored origin heights.

Conversion statistics for this archive: 3,138 brushes, 8,768 patches, 65,475
triangles, 196,425 vertices and 520 AABB colliders (`world.bin` is about
9.0 MiB). The converted payload and `meta.json` are written to
`assets/maps/mp_shipment/`.

No HUD, entity scripts, scripting hooks, killstreaks or spawn logic from the
original game are executed. Weapons, gadgets and rules are BREACH's own.

## Modes

Practice, Deathmatch, Team Deathmatch and Free For All are offered. PvP rules
register Team Deathmatch, Free For All, Kill Confirmed and Knives. Modes that
need authored objectives (Domination, Search & Destroy, Hardpoint, Castel,
Train, Hunt, WWII) are not offered, because this layout has no objective
volumes.

## Local installation

The map source is third-party data, so the archive and everything converted
from it stay out of Git (`/assets/maps/mp_shipment/`). The map is hidden from
the selector while it is missing and appears as soon as it is installed.

1. Put `mp_shipment_map_source.rar` in your `Downloads` folder, or note its path.
2. Run **`install-shipment-map.bat`** (or `install-shipment-map.ps1 -Archive
   <file.rar>`). It extracts the archive with the Windows `tar` tool, runs
   `node tools/import_shipment.js`, validates `world.bin` and `meta.json`, and
   copies the result into `build/assets/maps/mp_shipment`.
3. Restart BREACH and pick **SHIPMENT - SOURCE** in the map list.

`build.ps1` / `build.bat` run the installer automatically before compiling and
reuse an existing valid installation. A missing archive only hides the map, so
a fresh checkout still builds; `build.ps1 -SkipOptionalMaps` skips optional map
setup entirely.

Conversion is deterministic: rerunning the installer produces byte-identical
data. `node tools/import_shipment.js --stats` prints the source statistics
without writing anything, and `--source <dir> --out <dir>` converts an already
extracted `map_source` folder.

## Validation

`Breach.exe --maptest --mute` runs the shared spawn checks for this map and then
its own map-specific suite (`src/level_shipment_source_test.cpp`, also available
as `Breach.exe --shipment-source-test --mute`), because the generic PvP layout
checks project every route onto a single floor and expect LevelKit stair and
domination metadata that an imported brush layout cannot provide. The suite
verifies:

- the registry id, the aliases and that the original `shipment` CLAMP YARD map
  still resolves to its own entry;
- 520 finite AABB colliders in the imported payload (530 at runtime once the two
  cars add theirs) with the container shells providing full-height cover, and
  playable bounds that follow the authored arena;
- both corner vehicles are solid, and their highest collider is the 1.41 m car
  roof rather than the 1.52 m / 1.73 m box proxies they replaced;
- every open container is enterable with the real 0.36 m player capsule driven
  through `moveCircle` (enter the doorway, walk the interior, return through the
  same doorway); the three single-entry containers stop at their authored cap,
  the two through containers stay open at both ends, side walls still stop the
  player, and closed container bodies stay solid;
- eight starts per team and for free-for-all, the player start, and that no
  free-for-all start begins within 8 m of it;
- PvP rules validate and offer exactly the supported modes;
- every start is clear of the collision hull, sits on the yard floor and is
  reachable from the player start on the navigation graph;
- no ALPHA start sees a BRAVO start, both halves connect through at least two
  independent container lanes, and no lane is a forced detour around the yard;
- the perimeter walls enclose the yard on all four sides, the rendered wall and
  its collision hull line up, and a standing player physically walks from ALPHA
  to BRAVO without teleporting;
- rebuilding is deterministic and switching to a native map clears the import.
