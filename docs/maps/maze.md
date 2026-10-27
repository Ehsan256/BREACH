# CARGO KNOT (key `maze`, "Container Maze" original map #2)

Source: `src/level_maze.cpp` (one `buildLevelMaze` + `mazeFillMapDef`, registered by one block in `mapdef.cpp`; PvpRules registered with `pvpRegisterRules`).
Layout reference (code comment only): COD-inspired tiny container-yard arena. Geometry, materials and names are original.

## Size and bounds
42 x 42 m, one level plus one 1.5 m dock. `MapDef.bounds = {-21,-21,21,21}` (perimeter wall inner face at +-21, wall 3.4 m high).
Coordinates: x east, z south, y up. The doc gives 42 x 42 m for this map (section Map 2) and 34 x 34 for the Shipment-style entry in part E2; the 42 m figure was used. All inner dimensions are estimates.

## Zones
| zone | where | content |
|---|---|---|
| outer ring | 3 m lanes inside the wall | north / south lanes cut by steel chicane panels (x = +-8.5) and centre hoardings (x = 0); west / east lanes cut by 2 m tall crate stacks, chain-link screen, barrel stack |
| north pocket | x -3.4..3.4, z -14..-8 | two closed containers, 2.0 m passage centred on x = 0, jersey / crate stagger |
| south pocket | x -4.5..4.5, z 8..15 | maintenance shed 9 x 7 m, doors north (x -3.5..-1.5) and south (x 1.5..3.5), 4 windows with 1.0 m sills, 4 waist-high cover pieces, roof |
| west pocket | x -17..-7, z -4..4 | 38 degree barrier (chunked colliders), 4 low stacks = zigzag; domination A |
| east pocket | x 8..16, z -4..4 | roofed loading bay: 2.2 m door north, 6.4 m exit west, window south, pallets and rack inside; domination C |
| centre | 10 x 10 m | 4 low pieces on offset corners (jersey + crates, mirrored in x); domination B |
| dock | x -18..-12, z 12..17.8 | the one platform, top 1.5 m, 2 stair flights (5 risers, north and east), yard-facing edges walled, ring-facing edges railed |
| south-east block | x 12..18, z 12..17.8 | two stacked container layers, same footprint as the dock (even travel times) |
| outside | beyond the wall | crane + two light masts as landmarks (colliders outside the playable bounds) |

## Routes (A0 NW corner to B0 NE corner, --maptest route graph: 4 routes, shortest 44 cells)
1. north lane: chicane gap (2.0 m) -> gap beside the hoarding (z -16..-14) -> chicane gap
2. centre cross through the loading square (lane z -2..0 between the offset cover)
3. south-of-centre lane z 5..8 (between centre cover and the shed roof line)
4. through the shed (north door -> south door) and out along the south lane
Plus the north pocket passage, the open container interiors and the east / west ring.

## Counts
Manifest ~125 items (mirrored half built once): 20 container modules (12 closed ground, 4 hollow, 4 upper layer), 1 shed shell, 1 bay shell, 4 perimeter walls, 8 chicane / hoarding / dock walls, 2 stair flights, 3 dom volumes + kill volume.
Level: 221 colliders, ~27 k triangles, 0 lamps, 7 material meshes max (draw calls <= 7 + props).
Frame proxy vs night depot (416 colliders, 93 k tris, 31 lamps): about 0.53x colliders, 0.29x triangles, no point lights.

## Sightlines
Longest axis clear run at eye height: 35.0 m (west ring, `--maptest`); longest east-west run 35.8 m. No 60 m sightline is possible in a 42 m yard. No spawn candidate of team A sees one of team B (0 of 36 pairs).

## Spawns / modes
* Team A (west) 6 candidates in the NW corner and west lane; team B = x mirror. Domination points keep >= 11.5 m from every candidate.
* 12 FFA candidates on the ring (also the zombie / co-op enemy list; 0 near the co-op start at (0, 2.6)).
* LAN: slot 0 = team A0, slot 1 = team B0, slots 2..8 = centre square (co-op).
* Domination A (-10.5, 0.8), B (0, 0), C (10.5, 0.8), radius 3.5. A / C path length 28 cells each, B 39 / 38.
* Rules: TDM 40 kills / 420 s, FFA 20 kills / 420 s, DOM 120 pts / 480 s, danger radius 8 m.
* Modes: survival / deathmatch / practice / zombie + TDM + FFA + DOM. Ambience id `amb_maze_yard_wind_cranes`, thumbnail key `thumb_maze`.

## Lighting
Neutral daylight: fog (0.62, 0.66, 0.70) density 0.004, sun (-0.50, 0.62, 0.45) warm white, ambient 0.30, no point lights.

## Material stand-ins (existing MAT_* + vertex colour)
`sh_corrugated_*` -> MAT_METAL with per-container colour and `corrugated()` panels; `sh_container_rust` -> MAT_METAL rust colour; `sh_container_floor_steel` -> dark MAT_METAL plane (visual only); `sh_asphalt` -> MAT_ASPHALT plane; `sh_yellow_safety_paint` / painted lines -> MAT_WHITE planes at y 0.03; `sh_oil_stain_decal` -> dark MAT_WHITE planes; `sh_fence_metal` -> chainlink(); `sh_pallet_wood` / crates -> MAT_WOOD; barrels, forklift, tires, hydrant from LevelKit props; signage = plain colour plates via `poster()` and `sign()` (no text, no real marks).

## Estimates and unverified
* Never viewed in game (headless only): proportions, plate placement and poster facing are unchecked visually.
* Thin walls (hollow containers 0.12 m) are not seen by the 1 m maptest grid; the game nav grid (0.5 m) is finer.
* Platform view (eye 3.1 m) is limited by 2.3 m shield walls, the shed roof and the stacks, not measured numerically.
* Chain-link screens are see-through for AI sight; no spawn line relies on them.
* All dimensions are scaled estimates, not exact COD dimensions.
