# SKYLINE SPAN (key `highrise`)

Layout reference: COD Reference 5 "Highrise" (structure only: two roof masses, an exposed central crossing, flank routes, service cores, a risky edge). Source brief: `BREACH_PvP_Maps.md` E5.
Original geometry, materials and name. **All dimensions are BREACH estimates; nothing here is claimed to match any original map.**

Code: `src/level_highrise.cpp` (manifest + build + MapDef/PvpRules), `src/level_highrise_test.cpp` (self-test, `MW4_HRTEST=1` with `--maptest`).
Registered by one block in `src/mapdef.cpp`. Modes: survival / deathmatch / practice / zombie (co-op), TDM, FFA, Domination.

## Layout (x east, z south, y up; bounds x -47..47, z -34..34, 94 x 68 m)

The play plane is the roof, y = 8.0, over a street 8 m below (visual ground, never reachable: a safety floor kills anything below y 3.8).

| Zone | Footprint | Notes |
|---|---|---|
| West / east roof mass | x -45..-9 / 9..45, z -32..32 | solid mass top y 8.0, ROT180 pair (same footprint, east differs only in 3 cover skins) |
| Spawn court | 9.6 x 18 m on the outer rim | walls 3.2 m, tarp roof 3.4 m, 4 doorways (2 per side) + baffles behind them, 6 spawn points per team |
| Service hall | x -30..-9 (west), z -6..6, floor y 4.4 | ceiling = roof slab; 3 columns, generator, crates, window in the gap wall; lit by registered lamps |
| Stair A (centre) | foot x -29.74, 12 risers x 0.30, tread 0.42, landing 1.2 m flush with roof | inside a 3-sided stair house; ladder to its 3.4 m lookout roof (y 11.4) with a slit panel facing the bridge |
| Stairs B (north / south) | foot x -10.76, rising west | stair houses open to the west; 2 per mass |
| Centre bridge | 18 x 6 m box girder, deck y 8.0 | two offset 2.4 m plywood screens, rails both sides, tool chest |
| Service tunnel | inside the girder, 4.8 m wide, floor y 4.4 | joins the two halls, 2 staggered baffles, 2 window openings (sill 1.0) per side, crate |
| North bridge | z -22.5, 2.6 m steel beam walk | two jersey barriers (offset), rails |
| South bridge | z +22.5, 3.4 m plank bridge | rebar bundle + pallet stack (different cover than the north one) |
| Bridge-head vestibules | partition x = +-14 | 2 doorways each; blockers right behind the doorways, so no lane sees across the gap |
| Edge ledge | 2.45 m strip behind a 2.6 m hoarding on each long rim, 3 doorways | rail with one deliberate open 3 m section (fall volume below), pallet / spool / end shed so there is no nook |
| North / south lanes | z +-9..29 | rebar, HVAC, crates, plywood stack, water tank / lumber stack, sandbags, an unfinished core shell (2 doors, 2 windows sill 1.0), a shear wall (window + doorway), columns, jersey barriers |

Landmarks: tower crane (west, 44 m, visual), bare lift core (east, visual), skyline blocks outside the bounds (visual, no colliders).

## Routes (all verified connected by nav, see tests)

1. Centre deck (screens break every line).
2. North bridge (via the vestibules).
3. South bridge.
4. Lower route: stair B / A -> hall -> tunnel -> opposite hall -> stairs.
5. North / south edge ledge -> vestibule door -> bridge (high risk, fast).

## Manifest and counts

318 manifest items: 102 wall, 41 floor/slab, 24 door frame, 8 window, 6 stairs, 98 cover, 30 prop, 9 volume. 7 kill/safety volumes (6 manifest kill boxes + 1 safety floor), 2 ladders, 6 stair flights.
Build stats: 596 colliders, 33,402 triangles, 89,028 vertices, 6 draw calls (material meshes), 3 registered lamps (hall west, hall east, tunnel).

## Materials (stand-ins for the doc's catalogue)

Mapped onto the existing `MAT_*` plus vertex colour variation, flat-colour planes (membrane patches, dust, hazard stripes, painted lines) and original posters/signs (colour plates, no text).

| Doc material | Used as |
|---|---|
| hi_raw_concrete / formwork | `MAT_CONCRETE` (masses, cores, columns, shear wall, partitions) in 3 greys |
| hi_rebar_steel | `MAT_METAL` rust box (waist-high bundles, vaultable) |
| hi_beam_painted_steel / hvac_metal | `MAT_METAL` steel / light grey |
| hi_roof_membrane / dust / rust_stain | flat `MAT_ASPHALT` / `MAT_SAND` planes on the roofs |
| hi_safety_orange / warning_stripe | `MAT_WHITE` flat planes, rails in orange |
| hi_plywood / tarp | `MAT_WOOD`, blue / orange tarp roofs (`MAT_METAL` flat colour). **Stand-in: tarp is solid; there is no soft see-through tarp** |
| hi_glass_skyline | flat blue-grey bands on the facades and skyline blocks (no windows) |
| hi_cable_black | not built |
| Window panes | wall openings with frames only (no glass collider) |

## Lighting / ambience

Clear daylight, low sun (-0.45, 0.74, 0.42), fog density 0.0034 (distant haze only, geometry is never hidden). Ambience id `amb_highrise_wind_height`, thumbnail key `thumb_highrise` (ids only; **no audio/thumbnail asset was authored**).

## Sightline notes

Roof-plane scan at eye height (`hrtest`): longest axis run 57.2 m (north-south, a ledge/lane line), 0 runs over 60 m; the shared `--maptest` east-west check reports 27.2 m. The centre deck is covered by two offset screens, the north / south bridges by the vestibule partitions (a line along a bridge is at most 27.7 m).

## Known estimates / approximations (not verified visually)

* No window was ever rendered; everything above is checked by colliders, nav, rays and the log only.
* Fall behaviour is "walk off an edge, feet drop below y 7.2 inside a kill box, instant 'FELL'". Real fall animation and the HUD message were not observed.
* The tarp / glass are solid stand-ins; facades are flat colour bands.
* Cover heights (0.8 vaultable / 1.0 jersey / 2.2-2.6 blockers) are estimates; mantle behaviour on the 0.8-1.0 m props was not play-tested.
* Perf proxy compares colliders and builder triangle counts only (no GPU run).
