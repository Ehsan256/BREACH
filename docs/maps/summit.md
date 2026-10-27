# HOARFROST STATION (key `summit`)

Original BREACH PvP map: snowy mountaintop research facility, 88 x 66 m (bounds x -44..44, z -33..33). Layout reference (comment only): COD-inspired "Summit"
structure (central control room, wings, catwalks, exterior ledges with fall volumes). Original geometry, names and signage; every dimension is a BREACH blockout
estimate (player 1.8 m, riser 0.30 m), not a measurement of anything else.
Code: `src/level_summit.cpp` (manifest, builder, MapDef data, PvpRules), `src/level_summit_test.cpp` (`Breach.exe --sumtest --mute`). Registry: one block in `mapdef.cpp`.
Ambience id `amb_summit_wind_snow_machinery`, thumbnail key `thumb_summit` (data only, no art/audio asset).

## Zones (x east, z south, y up; west half authored, east = X mirror; north/south exteriors not mirrored)
| zone | where | notes |
|---|---|---|
| Spawn compound A / B | x +-(34..44), z -9..9 | roofed 4.2 m barracks, baffle wall, lockers, benches; exits: east door (to wing), north door, south door (x +-40.5) |
| Equipment wing W / E | x +-(12..34), z -14..14 | north band: boiler room + pump house; middle band: compressor hall (point A / C); south band: generator room + workshop; 4 interior doors per band, exterior doors, 6 sill-high windows (sill 1.1, head 2.3) per wing, roof y 4.5 with 0.9 m parapet, ladders at x +-20.8 (N) and +-21.4 (S) |
| Control hall | x -12..12, z -10..10, 6.6 m | turbine mass, generator housings, consoles, 2 stair flights (10 risers, 1.55 m landing) to a grated catwalk y 3.0 along the north wall; 4 doors to the wings, 2 north, 2 south; frosted panes high in the N/S walls; point B |
| North ledge | z -30.5..-14.25 | A/B serpentine: wind-break walls (x -39.5, -23.5, +-7.5) alternate with container / trailer; radome house in the centre; 1.4 m guard fence, crevasse kill strip, 4 lookout gaps |
| South passage | z 14.25..30.5 | rock outcrop, shed, container, tank, ice wall, gondola terminal (11 x 8, bays + doors + windows); fence + kill strip, 3 lookout gaps |

## Routes (A to B): north ledge; south passage; indoor (compound east door -> compressor hall -> pump house/workshop -> control hall). `--maptest` finds 3 routes.
## Counts
Manifest 219 items (47 wall pieces, 34 door frames, 4 glass panes, 2 stairs, 100 cover, 19 props, 6 volumes). 537 colliders, 49.2k triangles (incl. 1.4k glow), 6 draw meshes, 25 lamps.
Spawns: 8 per team (compound), 12 FFA/enemy, 9 LAN, 3 domination points (A -22,0 / B 0,6.8 / C 22,0), 2 crevasse kill volumes + out-of-map safety floor, 4 ladders.
## Tests
`--sumtest`: 0 failures (manifest, E-W sightline max 36.8 m, N-S max informational, spawns free/in bounds/outside kill volumes, nav connectivity of 465 pairs, mirrored travel time
(A0->A 36.6 = B0->C), no spawn-to-spawn LOS (128 lines), pvpValidateRules, door clearance, window sills, stair walk with the real ground query, ladders, fence/kill volumes).
`--maptest`: all m20 checks pass (3 routes). `--alltests`: 7/7 suites pass. Other maps' maptest failures (m15 m17 m18 m19) belong to other agents' maps.
## Perf proxy
537 colliders vs night depot 416 (1.29x); 49.2k triangles vs 93.3k (0.53x); 6 draw meshes. No GPU timing.
## Materials (stand-ins for the `su_*` catalog)
su_snow_compact/drift -> MAT_WHITE flat patches (tinted, 0.66 max so snow does not clip); su_ice_patch -> blue-tinted MAT_WHITE planes (matt); su_concrete_cold -> MAT_CONCRETE;
su_steel_painted/pipe/rust -> MAT_METAL tints; su_steel_grate -> dark MAT_METAL (catwalk, stairs); su_floor_epoxy -> MAT_CONCRETE plane; su_glass_frosted -> opaque MAT_WHITE solid panes;
su_warning_yellow / panels -> poster() plates (no text glyphs; blue = north, red = south, yellow = interior); su_frost_edge / su_snow_splash_decal -> white edge planes. No new textures.
## Lighting
Cold daylight: fog 0.62/0.70/0.78 density 0.0072, sun 1.08/1.08/1.12 from the south-west, ambient 0.30/0.32/0.36, point limit 6, 25 neutral/warm lamps + fluorescent strips.
## Unverified / approximated
- Nothing was viewed in a window: proportions, snow brightness, colours, readability and texture tiling are unverified visually.
- Crevasse is a ground-level kill strip behind a 1.4 m fence (not a real drop); invisible CF_NO_PLAYER bot barriers across the lookout gaps keep bots out.
- Frosted panes are opaque solid boxes. Rock and cylinder colliders are boxes / two-box crosses (approximate). Bots do not use ladders (roofs are player-only).
- Frame time only proxied; LAN replication and playtest balance not run.
