# FOUNDRY CROSSING (key `foundry`)

Original BREACH PvP map #1 (pack Part I). Layout reference: none (original design from the brief, no COD title). All dimensions are
BREACH blockout estimates at engine scale (player 1.8 m, stair riser 0.30 m); nothing here is a measurement of any other game.
Code: `src/level_foundry.cpp` (map, MapDef data, PvpRules), `src/foundry_test.cpp` (map-specific checks, run at the end of `--maptest`).
Registration: one block in `src/mapdef.cpp` + `MapDefAccess::foundry`. Display name FOUNDRY CROSSING, ambience id `amb_foundry_furnace_hum_machinery`,
thumbnail key `thumb_foundry` (thumbnail art not produced here; data only).

## Size and coordinates
Playable bounds x -42..42, z -32..32 (84 x 64 m), perimeter inner faces at x +-42.5, z +-32.5, walls 4.6 m. x east, z south, y up.
West half authored, east half = X mirror (`mirrorRange`); the yard north/south walls are Z mirrors. Two levels: ground and the service bridge (deck top y 3.6).

## Zones
| zone | where | notes |
|---|---|---|
| Spawn yard A / B | x -42..-27 / 27..42, z -11..11 | walled, 3.8 m walls; exits: two north doors (x -40..-37, -33.5..-30.5), two south doors (mirror), one east opening z -2.5..2.5 behind a 17 m baffle wall at x 22.5; cover: container, generator housing, switchgear cabinet (2.1 m, breaks the N-S line through the doors). Safe volume = whole yard. |
| NW / NE apron | x +-(27..42), z -32..-12 | quench tank (7 m), container, pallets, slag trough hazard in the corner (rail on one side, open end = kill volume) |
| North lane (catwalk route) | z -32..-12 between the yards | Furnace A (7 x 7.3 x 5.6 m, flush to the north wall), stair mass, stamping press / container / forging press = S-curve of 3 tall cover pockets, hopper |
| Service bridge | x -14.3..14.3, z -25.5..-22.5, deck y 3.6 | central third only; 12-riser stairs (2.4 m wide, 1.2 m landing) at both ends ascending toward the centre; rails, 4 columns pairs, end cover crates; ground counter-angles from the container and press below each end. No roof access, bridge cannot see into either yard (checked). |
| Middle lane | channel x +-(12..27) behind the yard, court x -12..12, z -11..11 | central furnace housing (4.8 x 4.2 x 6.4 m), 2 offset machine housings per side, parts racks at the court mouth, pallet stacks; contestable from both side lanes through 3 m gaps in the channel walls (x +-(17..20)) |
| South lane (workshop route) | z 11.5..32.5 | 3 m strip behind the channel wall, west/east workshops (16 x 18 m, 5 m high, roofed, 2 bays with a 3 m divider opening, north door, west door, east exit, one window with 1.0 m sill), south court with a container block, hoppers, jersey |
| Domination | A (-33, 22.5), B (0, 5.2), C (33, 22.5) | A in the west workshop apron, B in the loading court, C mirrored; radius 4.5, A/C travel distance mirrored, every point has >= 2 approaches per team |

## Routes (team A to team B)
1. North: yard north door -> NW apron -> north lane S-curve -> court / bridge stairs -> east mirror.
2. Middle: yard east opening -> baffle turn -> channel -> loading court (central furnace splits it) -> east mirror.
3. South: yard south door -> SW apron / strip -> workshop W (west door -> bay 1 -> divider opening -> bay 2 -> east exit) -> south court -> workshop E.
Plus vertical: stairs -> bridge, and cross links (channel gaps, strips, workshop north doors). `--maptest` finds 5 distinct routes.

## Counts (from the last build log)
Manifest: 135 items (16 wall pieces, 2 house shells, 14 door frames, 2 stair flights, 89 cover/prop pieces, 8 volumes). Direct props (tanks,
barrels, spools, sandbags, forklifts, lamps, posters, decals) are placed with LevelKit calls. 391 colliders, 28 registered lamps (the nearest 4 light a frame),
62.1k + 15.5k glow triangles, 8 draw meshes (7 material meshes + glow). Spawns: 8 per team (yard), 12 FFA/enemy, 9 LAN, 3 dominance points, 3 kill volumes (2 slag troughs + out-of-map safety floor).

## Sightlines
Longest east-west clear run at eye height: 33.0 m (limit in the shared test 40 m, mine 38 m); longest north-south run 43 m. Spawn-to-spawn LOS: 0 of 64 pairs
(eye and jump height). Bridge to spawn LOS: 0 of 1392 sampled lines. Cover rhythm is 6-11 m along every lane.

## Materials (stand-ins for the pack's `fc_*` catalog)
fc_worn_concrete -> MAT_CONCRETE grey; fc_brick -> MAT_CONCRETE brick tint (furnaces, perimeter); fc_painted_steel / fc_rust -> MAT_METAL steel / rust tints;
fc_grated_floor -> MAT_METAL dark (bridge deck, stairs); fc_factory_tile -> MAT_CONCRETE plane in the workshops; fc_safety_yellow -> MAT_WHITE emissive-flat stripes
and lane plates (poster()); fc_oil_stain -> dark MAT_WHITE decal planes; fc_warehouse_plaster -> MAT_CONCRETE tan (workshops); fc_cable_rubber -> cable spools;
fc_pallet_wood -> MAT_WOOD; fc_cargo_canvas -> not used (green MAT_METAL awnings instead). No new textures. Signage = coloured plates only (no text glyphs):
blue = north lane, yellow = middle, red = south, yellow/black plate on the furnaces.

## Lighting
Low warm sun (sun dir -0.55/0.38/0.50, colour 1.30/1.00/0.70), warm fog 0.52/0.44/0.36 density 0.0085, ambient 0.27/0.25/0.25, skyNight 0.18, point limit 4,
28 warm work lamps (depotLamp pools/cones, flood mast, workshop fluorescent strips), glowing furnace mouth and slag.

## Known estimates / not verified
- Everything is judged from headless tests only: no window was opened, so proportions, colours, texture tiling, light balance and readability are unverified visually.
- Window openings are empty cut-outs (sill 1.0, head 2.3); whether the engine lets a player vault a 1.0 m sill was not tested (treated as not climbable).
- `thumb_foundry` has no art; ambience id has no audio asset yet (ids only, like the other maps).
- Frame time was only proxied (colliders / triangles / draw meshes vs the night depot, 93.3k triangles, 416 colliders); no GPU timing.
- LAN replication of the map was not run (headless only); map state is pure level geometry, spawns come from MapDef/PvpRules.
- Balance (does one team lock the court?) needs a human playtest; the court has 3 entry mouths on each side and a bridge overlook.
