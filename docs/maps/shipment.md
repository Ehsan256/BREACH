# CLAMP YARD (key `shipment`)

Ultra-small walled container yard, 34 x 34 m (bounds -17..17 on x and z, perimeter wall inner face at +-17, 3.3 m high). FFA / short TDM / small domination, also co-op and zombie.
Layout reference: Shipment (COD-inspired structure only: fenced square yard, central cross, container banks, perimeter loop). Geometry, materials and names are original.
Dimensions are estimates scaled to our metre scale (player 1.8 m, 0.3 m stair riser, 6.1 x 2.44 x 2.6 m containers); nothing is claimed to match any original map.

Code: `src/level_shipment.cpp` / `.h` (builder, MapDef + PvpRules). Registered with one block in `src/mapdef.cpp` plus the `MapDefAccess::shipment` glue (Game members are private).
Debug aids: `MW4_SHIPMENT_DUMP=1` logs an ASCII plan (`[shipdump]`) and the 1 m collision grid (`[shipgrid]`) when the map is built.

## Zones (x east, z south)
| Zone | Description |
|---|---|
| Central cross | two 4 m lanes (x-lane z -2..2, z-lane x -2..2) crossing at (0,0). Each lane is zig-zagged by a 2.8 m steel baffle on one side at x=-8 / x=+8 (x-lane) and z=-9.2 / z=+9.2 (z-lane), so no clean view across the yard |
| NE / NW banks | authored; SW / SE are their 180-degree rotations. Closed containers, one roofed module with an open west mouth and a south side door (NE), one walk-through module open at both ends (NW), 1.5 m channels between modules |
| Perimeter loop | 4.5 m lanes inside the wall; baffles at x=-3.5 (wall side) and x=+6 (container side) in the north lane (rotated in the south lane), side-lane baffles at z=+-8.4 (wall side) and z=+-5 (container side); van on the north edge, forklift on the south edge, crate/barrel/tyre/pallet cover every 8-12 m |
| Corner pockets | four chain-link screens (2.8 m) form the corner spawn pockets |
| Loading docks | two 1.2 m concrete decks at the ends of the x-lane (x 15..17 and -17..-15, z -2..2), each with two 4-riser stair flights (1.6 m wide) and a rail on the lane side: 4 flights total |
| Landmarks | gantry crane north of the wall, outside container stacks, a double-stacked container (NE north row + its rotation), bay plates and gate plates |

## Routes (all verified by `--maptest`)
- Team A (west lane) to team B (east lane): 3 distinct routes (x-lane through the centre, north loop + z-lane, south loop + z-lane); shortest 45 cells (1 m cells).
- Every domination point (A -5,0 / B 0,0 / C 5,0) is reachable by at least 2 routes from each team; A and C are mirrored (180-degree rotation), B is equidistant.
- Container mouths: NE hollow module (west mouth, south door), NW walk-through module (west lane to the z-lane channel), channels between modules exit into the east lane or the x-lane.

## Counts (manifest + direct props)
- Manifest items 79: walls 18 (4 perimeter, 6 baffles, 8 hollow-container wall pieces ...), floors 8, stairs 4, cover 35, props 8, volumes 6 (3 domination, 2 spawn-safe, 1 kill floor).
- 12 container modules (4 hollow and walkable) + 2 stacked on top, 4 chain-link screens, 1 van, 1 forklift, 8 manifest barrels + barrel stacks, crates, pallets, tyre stacks, drums, bins.
- 162 colliders, 6 draw calls (one per material), 35.1k triangles. Night depot baseline (same log): 416 colliders, 93.3k triangles, 31 lamps. 4 point lights (container interiors).

## Spawns
- Team A: 6 candidates on the west lane and corner pockets; team B is the 180-degree rotation. No A/B pair has a line of sight (0 of 36).
- FFA: 12 perimeter candidates (4 corner pockets, side lanes, north/south lane mouths); PvpRules danger radius 7.5 m, LOS range 45 m. `pvpValidateRules` passes.
- Domination radius 2.0 m (spawn safe-zone rule requires radius + 8 m from any spawn, which a 34 m yard only allows with a small point).
- Co-op / zombie: player spawn at (0,0,0), 12 enemy spawns on the perimeter, LAN spawns from the team lists.

## Stand-ins and approximations
- Materials map onto existing MAT_*: containers = MAT_METAL with vertex colours + modelled corrugation, ground = MAT_ASPHALT + painted MAT_WHITE planes (lane lines, hazard stripes, oil stains), walls = MAT_CONCRETE, crates/pallets = MAT_WOOD. No dedicated sh_* textures.
- Signage is block-colour plates via `poster()` and `sign()`, no text.
- Ambience id `amb_shipment_port_gulls_cranes` and thumbnail key `thumb_shipment` are ids only (audio/menu assets not authored).
- No ladders, no container-roof traversal (doc: only when reliable). Kill volumes: a safety floor under the yard (nothing dangerous at ground level).
- All dimensions, lighting values and prop positions are estimates; the map was NOT looked at in a game window (headless tests only). Visuals (corrugation look, colours, signage placement, light balance) are unverified.
