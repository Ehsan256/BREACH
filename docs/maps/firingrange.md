# DUSTLINE RANGE (key `firingrange`)

Training-compound map for TDM / FFA / Domination and survival / zombie / practice. Source: `src/level_firingrange.cpp` (geometry, MapDef data, PvP rules),
`src/level_firingrange_test.cpp` (self-test). Registry entry: one block in `src/mapdef.cpp`.
Layout reference (comment only): COD-inspired "Firing Range" structure (central watchtower with ladder, broad road, shoot house, container lane, dirt flank).
Geometry, names, signage and materials are original. **All dimensions are estimates, not copies of any game's dimensions.**

## Size and symmetry
* Playable bounds x [-42, 42], z [-32, 32] = 84 x 64 m (perimeter wall inner face at x +-41, z +-31).
* North half (z <= 0) is authored once and rotated 180 degrees about the origin (`mirrorRange(..., ROT180)`), so both teams get identical routes and
  travel times. Only the watchtower sits on the axis (point-symmetric apart from the ladder).
* Team ALPHA spawns NW (-37.5, -28.5), team BRAVO SE (37.5, 28.5); 94 m apart, no line of sight.

## Zones
| Zone | Location | Notes |
|---|---|---|
| Spawn compounds | NW x -41..-29, z -31..-17 (and rot180 SE) | 2.8 m walls, two 3 m exits each (east + south), plywood screens 2-3 m behind each exit, safe volume |
| Watchtower | centre | ground room 6.3 m square (inner 6.0), two 2 m doors W/E, slit windows N/S (sill 1.2), two equipment racks (blocks door-to-door line); deck at y 3.3 with 1.0 m parapet; 3.6 m glazed cabin (door south, 3 windows, sills 1.0); ladder on the south face (y 0..3.3); radio mast landmark; domination B |
| Main road | x -7..7 (asphalt look) | APC wreck, jersey pair, long plywood screens, sandbag nests, ammo/barrels, firing-line screens with target frames at z +-5, stop line and lane paint |
| Container yard | NW x -27..-8, z -21..-5 (and SE) | 4 loaded containers, 1 hollow ambush container (open end + side door), pallet stack, sandbag L, jersey; domination A (C = rot180) |
| Shoot house | NE x 16..32, z -21..-9 (and SW) | two floors (floor 2 top y 3.0), 4 outside entrances, 10 interior doors/openings, 14 windows (sill 1.0), one 10-riser stair (1.8 m wide, 1.2 m landing) with rails round the upper-floor hole, steel roof |
| Sheds and shower block | north lane boundary, west strip | 3 small roofed shells with 2 doors each, windows, interior waist-high cover |
| Dirt flank | ring of 7 m lanes along all four edges | serpentine plywood screens every ~11 m (alternating sides, 3.5 m gap), corrugated boundary walls with 3-4 gaps per side, container / jersey / screens in the east + west lanes |
| Dressing | everywhere | tire stacks, barrel stacks, cable spools, dumpster, hydrant, bollards, rocks, shrubs; posters on walls, lamp posts in the compounds |

## Routes (spawn A to spawn B, >= 3 distinct; `--maptest` finds 4)
1. Centre: compound east exit - north lane gap - container yard (A) - road past the APC - watchtower (B) - mirrored.
2. North/east perimeter: east exit - north dirt lane (serpentine) - east lane (container, screens) - compound B north gap.
3. West/south perimeter: south exit - west lane - south dirt lane - compound B west gap.
4. Through the shoot houses: north lane gap or east lane gap into the NE house (4 entrances, stair, upper windows) and mirrored in the SW.
Every lane reconnects to the road/yards through 3-4 m gaps, so no route is a dead end.

## Cover rhythm and sightlines
* Cover pieces every 8-12 m along the road (APC z -10, nest z -13, screen z -16.5, jerseys z -17.5/-20.7, truck z -27.5) and in the lanes (screens every 11 m).
* Longest eye-height axis-aligned clear run in the engine's `--maptest` scan: x-axis 33.8 m, any axis 39.4 m (tests require <= 40 m; the limit was 60 m).
* Tower: deck has four sides of parapet, cabin has one window per wall (north/west/east) so it cannot dominate every lane; counters: both road flanks, the racks and
  screens at z +-5, the shoot-house upper windows.

## Object counts
Manifest: 208 items = 77 walls, 19 floors/slabs, 103 cover, 1 prop, 2 stair flights, 7 volumes (3 domination, 2 safe, 1 kill floor, 1 ladder volume);
43 door openings and 51 window openings. Plus direct LevelKit dressing (railings, rails, posters, props) in both halves. Colliders: 641.

## Materials (stand-ins on existing MAT_*)
| Doc material | Stand-in |
|---|---|
| fr_dirt_compacted / fr_dirt_loose | MAT_GROUND (earth tint), MAT_SAND lane patches |
| fr_plywood_weathered | MAT_WOOD, plywood tint |
| fr_corrugated_steel | MAT_METAL (boundary walls, `corrugated` visual not used; flat colour) |
| fr_concrete_worn | MAT_CONCRETE with tint variation per building |
| fr_container_paint | `LevelKit::container`, 6 colours |
| fr_sandbag_canvas | `sandbagCluster` presets |
| fr_target_paper / frame | MAT_WHITE boards on MAT_METAL posts (original plain target art, no text) |
| fr_fence_chainlink | not used (solid screens keep sightlines short) |
| fr_tower_steel | MAT_METAL, MAT_CONCRETE, MAT_WOOD cabin |
| fr_safety_paint | yellow planes / posters (original colour plates, no lettering) |
Signage is colour-plate `poster()` panels only; no copied logos or text.

## Lighting / audio / meta
Neutral daylight: fog (0.68, 0.73, 0.78) density 0.0062, sun (-0.46, 0.64, 0.42) colour (1.20, 1.14, 1.04), ambient (0.30, 0.31, 0.33), no point lights.
Ambience id `amb_range_wind_distant_fire`, thumbnail key `thumb_firingrange` (ids only, no asset is shipped).

## PvP data
Modes TDM, FFA, DOM (+ survival / deathmatch / practice / zombie). 6 spawns per team, 12 FFA candidates in the MapDef (used for enemy / zombie spawns) and 18 in the PvP FFA list,
4 fallback spawns. Domination A (-17, -13.5), B (0, 0) tower, C (17, 13.5), radius 4.5: A / C are rot180 pairs; B is equidistant. LAN spawns: 9 from the team lists.
Kill volume: safety floor at y -0.8 over x +-48, z +-38 (the perimeter is walled, there are no pits); the manifest also records a kill-floor volume for `--maptest`.

## Verification (headless, in a private build)
* `--maptest`: 88 passed, 0 failed (m6 = this map): spawns in bounds / free / reachable, no team LOS, >= 3 routes (4 found), objectives from >= 2 routes per team,
  point B equal travel (+-2 cells), stairs on the nav graph, no x sightline over 40 m.
* `--alltests`: all 7 suites pass; `--pvptest` 69/69, `--traveltest` 42/42, `--stairtest` 130/130 (stairtest does not include this map).
* Own checks (`MW4_FRTEST=1 Breach.exe --maptest --mute`, `MW4_FRDUMP=1` adds an ASCII plan): nav path between all 351 pairs of spawns / candidates / dom points,
  physical stair climb in both houses, physical ladder mount + climb + deck landing + walk-off + descent, `pvpValidateRules` with nav travel time, `pvpPickSpawn`
  with enemies standing on A, B and C (72 picks, all safe), z and x eye-height sightline scan.
* Performance proxy (headless cannot draw): level geometry 69,320 triangles, 192,784 vertices, 7 level draw calls (one per material), 641 colliders, 0 lamps
  (night depot: 416 colliders, 31 lamps; its triangle count cannot be measured without a GL context). Collision grid + nav build time is in the `--maptest` log.

## Not verified / approximated
* Nothing was looked at in a game window: proportions, colours, texture scale, z-fighting of posters / lane paint and the look of the tower silhouette are unseen.
* Dimensions follow the doc's anchors only loosely (tower at the centre, shoot house NE, containers in the NW/SE interiors for symmetry instead of SW).
* The APC / truck `LevelKit::car` kinds are used as generic hull masses; their exact collider footprints come from the kit.
* AI does not climb the ladder (nav is stairs only), so zombies can not reach the tower deck except by players being there.
* No audio assets were created for the ambience id.
