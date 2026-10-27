# HALDEN ROW (key `oldquarter`)

Original map #4 from Part I of the PvP map pack ("Old Quarter"): 96 x 72 m fictional old-town district around a tram junction.
Layout reference: COD-inspired structure only (three-lane urban map). All geometry, names, colours and signage are original;
every dimension is a BREACH estimate scaled to our metre scale (player 1.8 m, stair riser 0.3 m). Nothing here is, or claims to be,
an exact COD dimension.

Files: `src/level_oldquarter.cpp` (manifest, build, MapDef data, PvP rules), `src/level_oldquarter_test.cpp` (`Breach.exe --oqtest --mute`).
Registration: one block in `src/mapdef.cpp` plus one flag line in `src/game_setup.cpp`.

## Layout (x east, z south, y up; playable x -48..48, z -36..36)

| Zone | Footprint | Notes |
|---|---|---|
| West spawn: bus-stop plaza | x -48..-35.5, z -11..11 | shop walls north/south, 1.1 m masonry wall with a 5 m opening to the hall door, exits north + south, bus shelter, sandbags |
| East spawn: market loading yard | mirror of the plaza | same collision, canopy + market colours |
| Tram hall (west) / market arcade (east) | x +-30..-18, z -12..12 | 4.2 m high, 5 doors each side, 1.0 m sill windows, ticket office / stall block in the middle (blocks the spawn-to-spawn line), benches, pillars |
| Tram junction | x -18..18, z -12..12 | irregular open square: shelter with solid back panel, kiosk, planters, ticket machines, substation cabinet, wreck, jersey barriers, tram rails (visual) |
| North street | z -23.5..-12 | staggered 2.8 m hoardings every 12 m, forecourt screen, vans, pickups, sandbags |
| Civic building | x -13.5..13.5, z -35.5..-23.5 | 2 floors (floor top y 3.6, roof y 7.5): lobby, two side rooms, 2 front doors + 2 side exits, 2 stairs (12 risers, 1.2 m landing) to a U-shaped upper floor, clock tower (visual) |
| Rooftop link | civic gallery west door -> 4.2 m bridge -> west shop-block roof (y 3.6) | ladder to each shop-block roof from the 3.5 m side passages; the east roof has the ladder only (not every roof is connected) |
| Shop rows | north + south, 3 storefronts per side + corner shops beside the plazas | 16 shop interiors with counters / racks, doors + windows |
| South alley | z 19..23.5 | behind two walled courtyards (x +-31..+-17.5, z 12..19), loading-dock screens, pickups, skips; centre newsagent (x -6..6) and south depot (x -13.5..13.5) |
| Domination | A tram hall (-24, -8.2), B junction (0, 6.2), C market arcade (24, -8.2) | radius 4 m; deviation from the doc: A is the tram hall (not the street bend) so that A and C stay exact mirrors |

Collision is exactly mirror-symmetric about x = 0 (checked by `--oqtest`), so travel times are equal for both teams
(A->A 26.0 m = B->C 26.0 m, centre 49.0 / 48.9 m, spawn to spawn 96.7 m with the centre at 51 %). Dressing differs west/east
(colours, awnings, signs). Only the roof bridge and its door are west-only.

## Routes (>= 3, with cross-links)

1. **North street**: plaza north exit -> passage -> chicane (hoardings at x +-26 and +-14, screen at x 0) -> junction / civic forecourt.
2. **Centre**: plaza opening -> hall (doors west / north / south / east) -> junction -> hall -> plaza.
3. **South alley**: plaza south exit -> south-west passage -> walled courtyard (gates west, south, east) or alley chicane -> newsagent -> junction.
Cross-links: hall north / south doors, courtyard east gates, newsagent doors, civic side exits, passage between shop blocks and civic.
Upper floor: two stair approaches (west and east side rooms), bridge exit west, ladder access to the shop roofs.

## Manifest (232 items, `oldQuarterManifest()`)

walls 67 (incl. 20 house shells with 35 opening lists), floors 15, stairs 2, cover 128, props 14, volumes 6 (3 domination, 1 kill floor, 2 spawn-safe).
Counts after the build: 65 doors / 54 window openings (sills 1.0-1.2 m), 7 vehicles (2 vans, 4 pickups, 1 sedan wreck), 2 ladders,
colliders 672, 9 interior point lights (pointLimit 4), lighting: warm late-afternoon sun, hazy warm fog, sky not night.
Ambience id `amb_oldquarter_street_tram_bells`, thumbnail key `thumb_oldquarter` (ids only, as for the other maps).

## Stand-ins / approximations (no art pipeline beyond the existing seven MAT_* materials)

* Brick, plaster, stone and slate are MAT_CONCRETE with per-building vertex colours plus poster() patches; wood is MAT_WOOD; metal MAT_METAL.
* Signs are coloured poster() panels (no text); the clock faces are cream squares with dark hands.
* Windows are open holes with 1.0-1.2 m sills (no glass), bullets and sight pass through them. Tram rails are visual planes. The tram car itself is not modelled.
* Roofs of shops are flat solid slabs; the civic roof is not accessible.
* All numeric dimensions are estimates; nothing was compared against any reference map.

## Validation (headless, build dir `build_m10`)

`--oqtest`: 23/23 pass (manifest validity, mirror symmetry, vehicle colliders, frame proxy, nav connectivity of all 29 spawn / objective points,
travel-time symmetry, `pvpValidateRules` with real path lengths, spawn LOS, spawn selection, doors/windows, stairs, ladders, roof link, sightlines, perimeter, co-op spawns).
`--maptest`: all `m14` (this map) lines pass, including >= 3 routes, >= 2 routes to each objective per team, stairs on the nav graph and
the 40 m east-west sightline limit (longest run 34.8 m). `--alltests`: all 7 suites pass.
Frame-time proxy vs NIGHT DEPOT (headless has no GL): triangles 42,546 vs 93,340, colliders 672 vs 416, draw calls 7 vs 7 (7 material meshes).
Not measured: real frame time at 1600x900.

## Not verified

No visual check (no window was launched): texture look, lighting, sign readability, awning / clock tower appearance, ladder animation feel,
real-movement playtest, two-player LAN test and thumbnail capture are all still open. Gameplay balance (cover density, bridge power position) is by numbers only.
