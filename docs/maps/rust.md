# SALT FLAT DERRICK (key `rust`)

Desert oil yard around a three-band steel tower. Small vertical arena for 4-8 players (PvP) and co-op / zombie.
Layout reference: a compact oil-yard-around-a-central-tower structure (COD "Rust", structure only). All names, geometry and materials are original.
Code: `src/level_rust.cpp` (map, registry data, PvP rules), `src/rust_test.cpp` (`Breach.exe --rusttest --mute`). Registry hook: one block in `src/mapdef.cpp`.

## Size and bands (estimates)
- Playable bounds x [-29, 29], z [-26, 26] (58 x 52 m). Perimeter sheet-metal wall 3.4 m high sits 1 m outside the bounds.
- Point-symmetric (ROT180) about the origin: ALPHA yard in the west, BRAVO yard in the east, identical travel times.
- Band 0 ground y 0.0, band 1 mid deck y 3.3 (11 risers of 0.30), band 2 top deck y 6.6 (22 risers of height, reached by two flights/ladders).
- Tower footprint 10 x 10 m on the origin (the doc suggests ~10 x 10; scaled as written, not measured from any game).

## Zones
| Zone | Where | Notes |
|---|---|---|
| Tower ground pump room | x,z +-4.3 | 4 doors (1.8 m), 4 windows (sill 1.0), two vertical vessels cover the whole W-E door range, domination B |
| Mid deck | 10 x 10 at 3.3 | N/S stairs, bridge W + E, mid->top stair, ladder to top; compressor / locker / manifold cover |
| Top deck | x -5..-0.3, z +-5 at 6.6 | winch, bench, derrick feet and a 10 m derrick mast (visual landmark); ladder from the ground, ladder from the mid deck, stair from the mid deck |
| West / east gantry | x +-11..16, z +-0.8..4.9 at 3.3 | bridge from the mid deck, own ground stair, valve skid + crate cover |
| ALPHA / BRAVO yard | x +-20..29, z -4..10 | pump house (roofed, 2 doors, 2 windows), containers, crates, jersey exits, sandbags |
| North / south strips | z +-12..26 | containers, tanks, sheds with doors and windows, chain-link and fence lines with gaps, cabinets, flare pit |
| Inner ring | radius 8..12 around the tower | jersey chicanes, low pipe runs with 5 m gaps, raised pipe bridges (2.4 m clearance), wellhead, sandbags |
| Outer perimeter | z +-23..26, x +-27..29 | exposed rotation lane, pinched by containers and a crate bundle |

## Routes (ALPHA to BRAVO, nav path lengths, direct 55 m)
1. Tower room (doors W-E through the pump room): 58 m
2. North lane (z -20): 76 m
3. South lane (z +20): 75 m
4. Outer north perimeter: 81 m, outer south perimeter: 80 m
5. Vertical: mid deck via N/S stairs, gantry bridges, top deck via stair or either ladder (not on the AI nav graph for ladders)

## Objects (from the build, approximate)
- Manifest (data driven): 71 items = 11 walls/houses, 5 stairs flights, 46 cover items, 2 ladders, 5 volumes (3 domination, 2 kill).
- Hand placed through LevelKit: tower legs/decks/rails/equipment, 2 gantries, tanks (5), pipe runs (4 low + 2 raised per side), wellheads, flare pits, signs, posters, dunes, rocks.
- Colliders 434 (night depot 416), draw calls 7 (same), index count 188.7k vs 280.0k, vertices 178.6k vs 256.4k.
- Kill volumes: 2 flare pits (instant, low rim blocks walking in), safety floor y < -2 for the whole yard. Ladders: 2 (`Traversal::addLadder`).

## Spawns and objectives
- ALPHA candidates (8): west edge x -27..-24 plus two north/south pockets; BRAVO = ROT180 mirror. `playerSpawn` = ALPHA[0] (-25.5, 2).
- FFA / co-op enemy candidates: 12, all >= 8 m from the player spawn; team candidates are also appended to the FFA list in the PvP rules.
- Domination: A (-12.5, 0), B (0, 0) in the pump room (radius 3.2), C (12.5, 0). Travel A 13.6 s-equivalent, mirrored to C; B 29.1 vs 29.2.
- LAN: lanSpawns[0]/[1] = ALPHA/BRAVO, rest alternate team candidates.
- PvpRules: TDM limit 50, FFA 25, DOM 200, danger radius 9 m, registered via `pvpRegisterRules`.

## Lighting / audio / thumbnail
Hard desert sun (sun colour 1.45/1.30/1.05, ambient lifted to 0.30 so the room and the under-deck stay readable), light haze (fog 0.0042). Ambience id `amb_rust_wind_creak_pumps`, thumbnail key `thumb_rust` (data only, no image asset was created).

## Material stand-ins (doc names -> engine)
| Doc material | Stand-in |
|---|---|
| ru_sand_dry / ru_sand_compacted | MAT_SAND plane + MAT_GROUND patches with colour variation |
| ru_steel_weathered / ru_steel_rust | MAT_METAL with grey / red-oxide / teal / blue colours |
| ru_grate_floor | MAT_METAL dark deck with lighter edge beams (not an open grate, solid collider) |
| ru_ladder_metal | `ladderVisual` rails/rungs (yellow-tan) |
| ru_pipe_painted / ru_pipe_rust | `pipeRun` / `tube` MAT_METAL, colours per segment |
| ru_concrete_block | MAT_CONCRETE jersey, boxes, pump house |
| ru_safety_yellow | MAT_WHITE flat yellow strips and posters |
| ru_oil_dirt_decal | MAT_ASPHALT dark planes |
| ru_cable_rubber, ru_platform_shadow | not built |
Signage is colour panels via `poster()` / `sign()` (no text rendering, so no real or invented logos).

## Sightline and cover notes
- No axis sightline over 40 m at eye height (longest 38.8 m), mean clear run 8.4 m; no unobstructed west-east line across the yard.
- Every ALPHA candidate vs every BRAVO candidate: no line of sight (64 pairs).
- High positions have ground counter-angles from the N/S strips, the ring and the ground door of the pump room; upper decks are not sealed (3 ways onto the top deck, 4+ onto the mid deck).
- Cover rhythm is by layout (containers, sheds, tanks, cabinets, jersey/sandbag clusters about every 8-12 m); it is only verified by the ray metrics above.

## Known estimates / limits
- All dimensions are scaled estimates, no claim of matching any commercial map.
- Not verified visually (no window was ever opened): material look, z-fighting of thin strips, derrick mast silhouette, sign readability, shadow quality on the tower.
- Open ladder gaps in the deck rails are unguarded drops (3.3 m from the mid-deck gap, 6.6 m from the west one).
- Ladders are not on the nav graph: zombies use the stairs (N/S stairs, gantry stairs, mid->top stair) only.
- `hidden=false`: the map appears in the menu cycle; the menu / network code still clamps some map indices to `MAP_COUNT`.
