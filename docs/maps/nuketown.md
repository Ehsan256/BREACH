# ELM COURT (map key `nuketown`)

Mirrored suburban test street, 54 x 42 m (playable x -27..27, z -21..21; z+ = "north" of the pack's Y axis). Layout reference: Nuketown
(COD-inspired structure only: two opposing house lots, central street with vehicle covers, backyards, porches). Geometry, names, colours and
signage are original; every dimension is a BREACH estimate scaled to our metre scale (player 1.8 m, stair riser 0.29 m). Nothing here claims to
match any original measurement.

Code: `src/level_nuketown.cpp` (manifest + decor + MapDef/PvpRules data), `src/nuketown_test.cpp` (`Breach.exe --nuketowntest --mute`).
Registry: one block + one `MapDefAccess::nuketown` line in `src/mapdef.cpp`, one `--nuketowntest` line in `src/game_setup.cpp`.
Ambience id `amb_suburb_birds_wind`, thumbnail key `thumb_elmcourt` (ids only, no assets shipped). Modes: survival / deathmatch / practice / zombie, TDM, FFA, DOM.

## Zones
| zone | location | notes |
|---|---|---|
| West / east house | footprint x +-(9..21), z -6.5..6.5, 2 storeys (ground 3.0, floor slab 3.2, roof 6.2) | mirrored, siding colour differs (cream vs sage), roof visual gable red vs slate |
| Spawn yards | x +-(21..27), z -9..9 | 1.9 m privacy fences at z +-9, 1.6 m gate each, yard shed / bench / grill cover |
| Side alleys | z +-(6.65..9) beside each house | chainlink fence with 2 gaps, locker + trellis zig-zag (no straight sightline) |
| Front yards / porches | x +-(5..9) | awning, 2 posts, planters, tall privacy hedges (north), low hedges (south), mailbox, utility box, trees, sidewalk lamps |
| Central street | x -5..5 | sedan (z -6.5), pickup (z 6.6), van (kerb, z 12.8), jeep (kerb, z -12.5), jersey (z 1.7), road-works hoarding, bus shelter panel, median planters (z +-16.5) |
| North band | z 9..21 | garden shed (2 doors, window), picnic table, brick garden wall, hedges |
| South band | z -9..-21 | two offset privacy fence lines with staggered gaps, grill, wood pile, crate |
| Boundary | 3 m block wall on the bounds, safety kill floor under and around the map | skyline houses, trees, water tower and radio mast beyond the wall (visual only) |

House (per side): ground floor with front door (street), back door (yard), north + south side doors, interior wall x=+-14.5 with 2 doorways,
back-room partition with a doorway (so 4 exterior doors + 3 interior openings), 2 front windows (sills 1.0 / 0.9), side windows (sill 1.1 / 0.9),
2 rear windows (1.35 m sills, enlarged for the tucked grapple pose) on the rear wall. Upper floor: 2 street windows (sill 0.9 above floor), 2 side windows, blank rear wall
(nothing overlooks the own spawn). Stairs: 11 risers (0.291), tread 0.42, 2.0 m wide, 1.2 m landing, ascending +z from the back-door hall,
doorway to the front upper room. No ladders (not specified for this layout). Windows are shoot-through glass (`CFP_GLASS_SHOOT`: stops walkers, bullets and AI sight pass).

## Manifest counts (west half mirrored with `mirrorRange(MIR_X)`)
125 `GeoItem`s (unique ids `nt_*`, `_e` suffix = east copy): 36 walls, 2 stairs, 77 cover/prop items, 6 volumes (3 domination, safe zone x2, kill floor),
wall openings: 14 ground door openings and 20 window openings across both houses (frames + glass colliders generated from the same table).
Colliders 357, triangles 30,066, 7 material meshes (night depot baseline: 416 colliders, 93,340 triangles, 7 meshes), logged on every build.

## Routes (west spawn yard to east spawn yard)
1. Centre: back door, hall, doorway, front door, porch, street (cars / hoarding / shelter), east front door, east hall, back door.
2. North band: yard gate (x -25..-24, z 9), garden band (shed, hedges, brick wall), front yard, street, mirrored.
3. South band: south gate, fence lines with staggered gaps, front yard, street, mirrored.
4. Side alleys (rotate around a house without the street): yard to alley, zig-zag past the locker and trellis, front yard.
5. Through the house sideways: side doors into the front room / S bedroom.
`--maptest` finds 5 independent routes team A to team B (>= 3 required). Domination: A (-6.3, 0) porch lawn, B (0, 0) street, C (6.3, 0);
nav travel from team A: A 20.8 / B 27.1 / C 33.4 m, from team B: 33.4 / 27.1 / 20.8 (exactly mirrored).

## Sightlines
Longest axis sightline at eye height: 38.8 m east-west (the pvp check allows 40 m), 40.0 m along z in the south-west corner,
25.7 m along the street. Cars are below eye height (cover only); the hoarding and the shelter panel break the eye-height street lane.
Cover roughly every 8-12 m along every lane. Upper windows face the street and the bands only: the opposing house (6.2 m) blocks every
line from an upper window to the far spawn yard.

## Material stand-ins (existing MAT_* only)
| doc material | stand-in |
|---|---|
| nt_asphalt_worn | MAT_ASPHALT + patch plane + puddle |
| nt_concrete_curb / driveway | MAT_CONCRETE sidewalk planes + kerb boxes |
| nt_house_siding_west/east | MAT_WOOD with cream / sage vertex colour (interior side shows the same siding) |
| nt_brick_foundation | MAT_CONCRETE brick-red (planters, garden wall); no continuous foundation band |
| nt_roof_shingle | MAT_ASPHALT prism, red / slate |
| nt_painted_wood_fence | MAT_WOOD tan walls |
| nt_window_glass | thin tinted MAT_WHITE pane + trim; collider is shoot-through |
| nt_interior_plaster / wood_floor | MAT_CONCRETE partitions, MAT_WOOD floor planes |
| nt_grass_dry / dirt | MAT_GROUND, MAT_SAND patches |
| nt_painted_road_marking | MAT_WHITE paint boxes (original stripes, crosswalk) |
| nt_vehicle_paint / tire | kit cars (sedan, pickup, van, jeep) |
| signage | `LevelKit::sign` plates and `poster()` panels (colour only, no lettering) |

## Known estimates / not verified
- Not looked at in the game window (headless only): proportions, colours, roof prism winding, glass tint and signage readability are unreviewed.
- Interior has no point lights (daylight map, `pointLimit` 0); lighting preset is bright neutral daylight, light fog 0.0032.
- Dimensions (house 12 x 13, street 10 wide, spawn yards 6 x 18) follow the pack's estimates; travel time is nav path length, not played movement.
- LAN replication, controller play, and a human fairness / fun review are not done.
- `LevelKit::validate` assumes a +-37 m map, so it is not called; connectivity is checked on the real nav graph instead.

Blue house windows have at least 1.5 m of opening height. Knightmare can grapple through the selected shoot-through pane in Infection; ordinary player collision and bullet policy stay unchanged. The former rear transoms are taller, with one opening per house moved into the clear back-room wall away from the stair rail. Centre mullions are removed from blue panes; the two houses remain mirrored.
