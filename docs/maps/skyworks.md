# GIRDERLINE (key `skyworks`)

Original map #5 from Part I of the PvP map pack ("Skyworks"): 104 x 80 m fictional high-rise construction site.
Layout reference: COD-inspired structure only (diagonal spawns, two-floor concrete core, scaffold link, crane base, site office, loading corridor).
Geometry, names, colours and signage are original; every dimension is a BREACH estimate scaled to 1.8 m player / 0.3 m riser, not an exact COD dimension.

Files: `src/level_skyworks.cpp` (manifest, build, MapDef data, PvP rules), `src/level_skyworks_test.cpp` (`Breach.exe --swtest --mute`).
Registration: one block in `src/mapdef.cpp`, one flag line in `src/game_setup.cpp`.

## Layout (x east, z south, y up; playable x -52..52, z -40..40)
Collision is exactly point-symmetric (rotation 180 degrees about the origin), so both teams have identical travel times.
Deviations from the doc: the symmetry means there are two scaffold links, two crane/hoist bases, two loading docks (one per half), and the "east lane is the longest" holds for each team's far lane.

| Zone | Footprint | Notes |
|---|---|---|
| SW compound (ALPHA) / NE compound (BRAVO) | x -52..-34, z 18..40 (and 180 deg copy) | 3.2 m hoarding, covered north exit + screen, two offset east gates, site office (2 doors, interior doorway, 1.0 m sills), cabins, pickup |
| West lane / stack yard (NW) | x -52..-30, z -40..16 | open-sided materials shed (roof y 3.4), 0.9 m loading dock with 3-riser stairs, timber / pipe / rebar stacks, containers, crane base (visual tower 34 m; collider base 5x5x1.6 + mast foot) |
| East lane (SE) | 180 degree copy | loading corridor, loading dock, hoist-mast base (different visual) |
| North / south strips | z -40..-28 / 28..40 | container and formwork chicanes |
| Central yard | around the core | 2.6 m partition hoarding at x +-17.8 with 3 m gates every ~10 m and screens behind them, forms, jersey barriers, truck, sandbags |
| Concrete core | x -12..12, z -9..9 | open columned podium (ground floor), 2 exterior stairs (12 risers, 1.2 m landing) to the upper floor y 3.6: partial walls, 1.3 m edge barriers with 4 gaps, 2 lift-shaft holes (3 sides railed, kill volume below) |
| Scaffold link + plinth | core south edge -> plinth roof (x -8..-2... z 16..22) | 6.9 m x 1.6 m deck at y 3.6, rails; ladder on the plinth west face (ground counter); mirrored north |
| Domination | A (-25, 20.5), B (0, 0) core podium, C (25, -20.5) | radius 4 m; B sits on the core ground floor (open on 4 sides) |

## Routes
1. West / north ring: compound north exit -> west lane -> NW yard -> north strip -> NE compound west gate.
2. South / east ring: compound east gates -> south strip -> SE -> east lane -> NE compound south gate.
3. Centre: gate 1 -> yard -> core podium / upper floor -> yard -> NE gates.
Verified: cutting any one of centre / north strip / south strip / west lane / east lane leaves the spawns connected.

## Manifest (`skyworksManifest()`, ~250 items incl. mirrored copies)
walls 32 (house shells with opening lists), floors 21, stairs 4, cover ~186, props 28, volumes 8 (dom A/C, safe zones, 2 shaft kill volumes, floor kill).
Dressing (hoarding banners, hazard bands, crane / hoist visuals, cable spools, barrels, ladders) is added in `dressing()`.

## Material stand-ins (existing MAT_* + vertex colour)
sk_raw_concrete / formwork -> MAT_CONCRETE; plywood hoarding / forms -> MAT_WOOD; rebar, scaffold steel, guardrail paint, hvac, containers -> MAT_METAL;
tarp, safety stripes, posters -> MAT_WHITE (coloured / emissive posters); site asphalt -> MAT_ASPHALT; dust / gravel -> MAT_GROUND / MAT_SAND. No new textures.

## Tests (all headless, no window)
`--swtest`: 27/27. `--maptest`: m19 all PASS (the only failures in a shared tree were other agents' in-progress maps). `--alltests`, `--pvptest`, `--traveltest`, `--stairtest` pass.
Travel: A->A 27.5 m vs B->C 26.9 m, centre 63.9 / 64.1 m, spawn to spawn 124 m (centre at 51 %).
Sightlines: longest axis run E-W 35.7 m (generic rule <= 40), N-S 56.8 m (< 60). No spawn LOS between teams; core upper floor sees ALPHA candidates from 7 cells and BRAVO from 0, never both.
Perf proxy vs night depot: colliders 470 vs 416 (x1.13), triangles 41458 vs 93340 (x0.44), draw calls 7 vs 7.

## Unverified / approximated
No visual check (headless only). Vehicle / forklift / excavator colliders are boxes. Ladders were validated by data (foot free, wall behind, landing free), not by climbing. Lift-shaft kill volume tested by geometry only.
