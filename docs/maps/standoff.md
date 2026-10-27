# ASHFORD JUNCTION (key `standoff`)

Medium rural-town PvP map, 90 x 70 m playable (x -45..45, z -35..35, perimeter wall inner face 1 m outside).
Layout reference: COD-inspired "Standoff" structure only (main road, store/hostel block, house/diner block, graveyard flank,
backyard shortcut, central landmark; doc E7 + COD Reference 7). Original geometry, names, colours and signage.
Source: `src/level_standoff.cpp` (build + `makeStandoffMapDef`), checks in `src/standoff_test.cpp`
(`Breach.exe --standofftest --mute`). Registered with one entry in `src/mapdef.cpp`. Modes: survival / deathmatch / practice / zombie
(co-op enemy spawns + nav), TDM, FFA, Domination (PvpRules via `pvpRegisterRules`). Ambience id `amb_standoff_town_wind_crows`, thumbnail key `thumb_standoff`.

## Structure

Point symmetric (ROT180 about the centre): the west half is authored once, the east half is a rotated copy of the same authoring
function with other colours / props / use, so every spawn-to-objective travel time is equal. Engine coordinates: x east, z south, y up.

| West half (authored) | East half (rotated copy) |
|---|---|
| NW General Store, 2 storeys, brick, front balcony, fire-escape stair on the alley face | SE Diner (cream/teal, same shell) |
| SW Corner House, 2 storeys, sage stucco, porch deck, fire-escape stair on the alley face | NE Hostel (red brick, same shell) |
| NW Post Office, 1 storey | SE copy |
| SW graveyard (rows of headstones, crypt, iron fence) + stone chapel with solid bell tower | NE orchard (tree rows) + barn (red) |
| SW backyard shortcut (walled square, 4 entrances, shed/crates/low wall) | NE backyard |
| NW lumber yard, sawmill roof, feed silo, hay, wreck truck | SE lumber yard |
| West spawn yard (walled, N / S / E exits, screen wall behind the east exit) | East spawn yard |
| Caretaker's shed (1 storey, 2 doors) | copy |

Centre (unmirrored): plaza, water tower on four legs (landmark, dom point B beneath it, tank far above head height), two wrecked buses,
two town boards, lane cross walls at x = 0 (2 m gate each) so the north and south lanes are never one 90 m corridor.
Road: 11 m wide, jogs 3 m at the plaza (west half z -7..4, east half z -4..7).

Floor heights: ground wall 3.2 m, upper floor top at y = 3.2 (0.3 m slab), upper walls 3.0 m, roof top 6.5 m. Stairs 11 risers (0.29 m), tread 0.42,
1.2 m landing flush with the upper floor, stairwell hole cut in the slab, guard rails on the three open sides. Openings: doors 1.4-2.0 m wide, 2.3 m high;
windows 1.0-2.2 m wide with sills 0.9-1.0 m (upper) / 1.0 m (ground); lintels and sills are visual trim, no collision.

## Routes (west spawn to east spawn, all connected)

1. North lane: spawn yard north gate -> lumber yard / rear lane -> gate in the x = 0 cross wall -> east lumber/orchard side.
2. Road: east screen exit -> road with wrecks, jersey barriers, hay wagon, van, buses -> plaza -> east road.
3. South lane: spawn yard south gate -> gate field -> chapel corridor / graveyard -> caretaker's shed -> gate in the south cross wall.
4. Cross links: store/post office alley (x -15..-9), house alley (x -17..-11), backyard shortcut (4 entrances), x = 0 alleys between the post office and the NE backyard.
5. Vertical: each two-storey building has an interior stair and an exterior fire-escape stair on the opposite side (second approach); balconies overlook only part of the road.

`--maptest` reports 5 edge-disjoint-ish routes between the spawn sides, 3 domination points each reachable by >= 2 routes per team,
A and C travel time equal (6.6 s each), B 10.0 s / 9.9 s from the two teams.

## Manifest (data-driven part, `standoffManifest()`): 575 items

| Category | Count |
|---|---|
| walls (wall runs with openings, perimeter, cross walls) | 82 |
| floors / slabs (ground, upper floors with stair holes, roofs, road, sidewalks) | 55 |
| stairs | 8 flights |
| cover (boxes, crates, cars, jersey, fences, hay, stalls, kiosk, hedges, benches) | 182 |
| props / decoration / trim (no collider) | 242 |
| volumes (3 domination, 2 safe zones, kill floor) | 6 |

Extra kit-built dressing (not in the manifest): trees, bushes, 18 headstones + tombs, cross monument, street lamps (unlit, daylight), hydrants, bins,
dumpsters, puddles, posters / sign panels, silo, water tower, distant skyline boxes beyond the wall (no collider).
Doors / windows are real wall openings; no glass panes.

## Materials (stand-ins on existing `MAT_*`)

| Surface | Stand-in | Notes |
|---|---|---|
| brick red / faded / stucco / plaster walls, roofs, stone | `MAT_CONCRETE` + vertex colour | per-building colour variation, white trim boxes |
| asphalt road, plaza | `MAT_ASPHALT` | yellow dashes, white edge lines |
| sidewalks | `MAT_CONCRETE` (light) | visual plane, steppable |
| grass / field / hedges / bushes / tree canopy | `MAT_GROUND` + green tints | |
| wood floors, fences, kiosk, pews, lumber | `MAT_WOOD` | |
| hay | `MAT_SAND` yellow | |
| vehicles, fire escapes, rails, water tower, silo | `MAT_METAL` | |
| paint / sign panels / poster art | `MAT_WHITE` coloured quads (`poster()`) | original shapes, no text |
Catalog names in the pack (`st_brick_red`, ...) are NOT present as separate textures: they are represented by the tints above (temporary stand-ins).

## Lighting

Neutral late-day / overcast: fog (0.64,0.66,0.68) density 0.0055, soft warm sun from the south-west quadrant, high ambient fill (0.36,0.37,0.40)
so alleys and upper rooms stay readable, no point lights.

## Validation (headless)

* `--maptest`: 88 pass / 0 fail on the sandbox registry (street..greybox + this map). Spawns free / in bounds / reachable, no A-B spawn LOS, >= 3 routes, objectives, stairs on nav, no x sightline > 40 m (33.0 m).
* `--alltests`: 7 suites OK. `--standofftest`: 19 checks (manifest, spawns + objectives, pairwise nav, interiors, sightlines, stairs, PvP rules with real path times, spawn selection, co-op enemy spawns, collider budget).
* Sightlines: longest eye-height run 33.0 m along x (maptest grid), 44.3 m along z, road rows <= 28.8 m.
* Frame-time proxy: 893 colliders (NIGHT DEPOT 416), 69.6 k level triangles (NIGHT DEPOT 93.3 k), 7 material draw calls, no point lights.

## Known estimates / not verified

* All dimensions are BREACH estimates scaled to a 1.8 m player; not COD measurements. The pack's building list is interpreted, not copied.
* No visual review: textures, tiling, colour balance, shadows inside buildings, sign readability, balcony and roof silhouettes are unchecked in the renderer.
* Real play (weapons, bots on the new map under load, LAN replication) not exercised; only headless nav / LOS / movement simulations.
* The east half being a rotated copy means the town is point symmetric (accepted for equal travel time); decor differs only by colour and use.
* Roofs are flat slabs (not walkable by any route); stairs rails are visual only (engine behaviour); no ladders (none specified for Standoff).
* `LevelKit::validate` is not called (assumes a +-37 m map); connectivity is checked on the real nav graph instead.
