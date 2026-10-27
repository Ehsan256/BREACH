# RELAY TOWER (key `relay`)

Source: `src/level_relay.cpp` (manifest + builder + MapDef/PvpRules), `src/level_relay.h`, tests in `src/level_relay_test.cpp` (`Breach.exe --relaytest --mute`).
Layout reference: `BREACH_PvP_Maps.md` Part I, Map 3 (an original BREACH map, no third-party level data). All dimensions are BREACH estimates scaled to the engine (player 1.8 m, riser 0.30 m); none of them claim to match any other game.
Registered hidden (`--map relay` or the registry index) until the menu agent flips `hidden`; modes: TDM, FFA, Domination, plus survival / deathmatch / practice / zombie (enemy spawn list + nav).

Coordinates: x east, z south, y up. Bounds x -29..29, z -26..26 (58 x 52 m). ALPHA = south (z+), BRAVO = north (z-). Geometry is mirrored about z = 0 (MIR_Z); only the trench cabinets, the two bank ramps and the under-deck cover are 180-degree pairs.

## Zones and routes
| Zone | Extent (m) | Notes |
|---|---|---|
| Spawn halls | x -8..8, z 17..25.2 (S) and mirror (N) | roofed 16 x 8.2 m, walls 3.3 m / 0.4 m, doors 1.8 m: west door + centre door, baffles behind both. Maintenance depot (S) / generator room (N). Nothing on the tower can see in. |
| Central pad | x -13..13, z -8..8, top y 1.0 | concrete pad carrying the tower; mantle height from the yard |
| Cable trench | x -13..13, z -2.2..2.2, floor y 0 | open at both ends, 2 ramps up onto the pad (south bank x -9.2..-6.8, north bank x 6.8..9.2, 4 m run, rise 1.0), 4 cable cabinets (1.9 m) in a serpentine with 1.8 m passages |
| Tower deck | 12 x 12 at y 3.9 | 4 columns; two stairs (south + north): 13 risers x 0.30, tread 0.42, 1.2 m landing flush with the deck; rails 1.2 m; opaque panels, crates, equipment core |
| Upper platform | 4 x 4 at y 6.9 | top of the 4 x 4 x 3 m core; ladder on the west face (base y 3.9, top 6.9); N/S opaque panels, E/W open; lattice mast + dishes + beacon (visual only) |
| West route | sheds x -25..-19, z +-(9..14.5) | two 6 x 5.5 m sheds, offset doorways (2.0 m) in opposite walls, windows sill 1.0; 3.4 m exterior passage with alternating 2.2 m screens; yard with domination A |
| East route | inner broken wall x = 21, outer strip, perimeter | gaps 3 / 2.5 / 3 / 3 m, low ruin 1.1 m, staggered collapsed wall chunks + jerseys, east yard with domination C |
| Forecourt | z +-(8..17) | container, transformer/relay cabinets, jerseys, crates in 8-12 m rhythm |

Routes between the halves (coarse maptest finder): 3 distinct (west lane, west passage / shed, east lane / strip); plus the trench and the tower stairs as a vertical option. Each upper level has two ground counters: the platform is attackable from the east and west yards and from the deck; the deck is attackable from both stair feet, the trench mouths and (covered approach) from under the deck.

Domination: A (-18.6, 4.8) west yard, B (0, 0) trench under the tower, C (20.2, -5.4) east yard. A is ALPHA's, C is BRAVO's; real nav path times ALPHA->A 5.9 s / BRAVO->C 5.5 s, B 9.5 s vs 9.2 s (5 m/s).

## Counts (manifest and build)
184 manifest items: 53 walls, 13 floors/slabs, 8 door frames, 4 windows, 2 stairs, 92 cover, 3 props, 9 volumes (3 dom, 2 safe zones, 4 kill). Built output: 334 colliders (+ 2 ramps), 1 ladder, 4 kill volumes + safety floor y -0.6, 32 362 triangles, 89 072 vertices, 7 draw calls (material meshes). Spawns: 6 candidates per team, 12 FFA / wave candidates (+4 fallback), 9 LAN spawns.

## Frame-time proxy (headless, GL-less)
| | colliders | triangles | draw calls |
|---|---|---|---|
| RELAY TOWER | 334 | 32 362 | 7 |
| NIGHT DEPOT (baseline) | 416 | 93 340 | 7 + glow |
No lights (daylight map, `pointLimit 0`), so no per-light cost. Real GPU frame time on the 1600x900 baseline is NOT measured.

## Lighting / ambience
Hard dry daylight: high warm-white sun (1.55, 1.40, 1.12), sun dir (-0.32, 0.80, 0.50), light dusty haze fog (0.74, 0.70, 0.62) density 0.005, cool-grey ambient. Ambience id `amb_relay_wind_hum`, thumbnail key `thumb_relay` (ids only; no audio / image asset exists yet).

## Materials (stand-ins for the `ru_*` family)
Existing `MAT_*` + vertex colour: ground (hardpan) `MAT_GROUND`, apron `MAT_ASPHALT`, pad / walls / trench `MAT_CONCRETE` (tan / dark variants), deck core, panels, cabinets, containers `MAT_METAL` (steel / teal / rust / green tints), crates / drums / benches `MAT_WOOD`, window glass, posters and floor marks `MAT_WHITE` (colour blocks only: hall plates in ALPHA blue / BRAVO orange, yellow hazard plates, no text). No material IDs from the `ru_*` catalog exist as assets; all of the above are intentionally temporary.

## Known estimates / approximations
- All dimensions are estimates; the 12 x 12 m tower base is represented by the 12 x 12 m deck with a 4 x 4 core, the trench depth (1.0 m) is realised as a raised pad around a ground-level channel because the engine ground plane cannot be dug.
- The coarse maptest grid is 1 m cells: walls are 0.4 m so they never leak; some gaps were sized for it.
- Spawn yaw values are facing hints only.
- The ladder and the mast are visually simple; the mast has no collision (visual landmark only).
- Debris cables in the trench are `CF_DEBRIS` (10 cm): the player may stand 0.1 m high on one.
- Not verified visually (no window was opened): proportions, readability, texture tiling, lighting look, shadow quality on the tower, sign legibility, the deck-edge feel. Not tested: 2-player LAN replication, real weapon fights, GPU frame time.
