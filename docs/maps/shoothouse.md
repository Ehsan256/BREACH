# THREE LANES YARD (key `shoothouse`)

76 x 56 m training yard for TDM / FFA / Domination, also usable for zombie / co-op. Playable bounds x [-38, 38], z [-28, 28].
Layout reference: COD-inspired three-lane shoot-house (doc E8 + COD Reference 8). Structure only: geometry, materials, names and signage are original.
All dimensions are estimates scaled to the engine metre scale (player 1.8 m, 0.3 m stair riser); no claim of matching any original map.

Files: `src/level_shoothouse.cpp` (builder, MapDef data, PvpRules), `src/level_shoothouse_test.cpp` (`--shoothousetest`), one entry in `src/mapdef.cpp`, one flag line in `src/game_setup.cpp`.

## Zones (x east, z south; mirrored about x = 0, ALPHA west / BRAVO east)

| Zone | Extent | Content |
|---|---|---|
| Gate pens | x +-[30, 38], z +-9.3 | protected entry, 3 exits: north lane, centre lane (jersey baffle), south lane (offset exit); spawn-safe volume |
| North lane CONTAINERS + OFFICE | z [-28, -9.7] | orange paint. Container pockets (pocket 4.2 m wide, dead end with a ladder), stacked container landmark, 16 x 7 m two-floor office (x +-8, z -26.5..-19.5), back alley, two catwalks |
| Centre lane | z [-9.3, 9.3] | blue-grey. 12 m wreck hull on x = 0 (solid, tight boxes), jersey / plywood chicanes, target frames, sandbags, centre wall |
| South lane JUNKYARD | z [9.7, 28] | olive / rust. Shanty hut (2 doors, 2 windows, roof), truck + car wrecks, tires, pallets, crates, corrugated screens, crusher block, chainlink gate, sump alcove |
| Dividers | z = -9.5 and +9.5 | 2.8 m training walls, cross-link gaps at x +-33 (pen exits), +-24 / +-21 (north / south offset), +-11 and the open centre |

Office: ground floor 3.4 m (doors on all four sides, sill windows at 0.9 m), 2.0 m wide flights of 12 risers at each end (0.283 m), upper floor
(y 3.4) with a divider wall and doorway, sill windows at 1.0 m, stairwell guard rails, roof. Catwalk A / B: 1.8 m wide deck at y 3.4 from the
office end door to a 4 x 4 x 3.4 m observation block (view panels break the line into the centre lane); ladder down into the container pocket
(`Traversal::addLadder`, lip 0.4 m).

## Routes

1. North lane: pen north exit -> container pocket / yard -> office front -> link gates.
2. Centre lane: pen centre exit -> around the baffle -> chicane (plywood walls at x +-9) -> wreck ends.
3. South lane: pen south exit -> fence gap -> junkyard screens -> crusher / hut.
4. Interior: office ground floor (end doors, south door, alley doors) and upper floor (via stairs, catwalks).
5. Cross-links: two gates per side lane on each half, plus the open centre at |x| < 2, so every side lane joins the centre in at least two places.

Domination: A (-19, -14.7) north-west pocket, B (0, 8.2) south of the wreck (equidistant, 6.4 s from both pens), C (19, -14.7). A / C are exact mirrors.

## Counts

- Manifest items (data-driven `GeoItem`): about 78 (14 central + 32 per half x 2), validated by `validateManifest` in `--maptest`.
- Direct LevelKit props: about 60 per half (sandbags, barrels, crates, tires, pallets, cars, posters, rails, awnings, signs, lamp posts, landmarks outside the bounds).
- Colliders 408, triangles about 67.5k, 7 material meshes (<= 7 level draw calls). Night depot baseline: 416 colliders, 93.3k triangles, so the frame-time proxy is below it.
- Kill volumes: one out-of-bounds safety floor (y < -0.6) and two sump volumes (45 dps) in the south-corner alcoves behind a partial jersey barrier.
- Spawns: 6 candidates per team, 12 FFA / enemy candidates (lane ends and mid-lane pockets), 9 LAN spawns, 3 domination points. Ambience id `amb_yard_wind_distant_drill`, thumbnail key `thumb_shoothouse`.

## Material stand-ins (existing `MAT_*` + vertex colour)

training concrete / paint -> `MAT_CONCRETE` (orange / grey / olive tints); plywood and pallets -> `MAT_WOOD`; container metal, corrugated sheets, catwalk steel -> `MAT_METAL`;
barrier concrete -> jersey; asphalt / scuffed asphalt -> `MAT_ASPHALT` (centre lane and sump); chainlink -> `LevelKit::chainlink`; tires, barrels -> kit props;
safety yellow, target paper, team banners and lane colour blocks -> flat `MAT_WHITE` posters (no text). Rust / dust decals are only vertex-colour variation.

## Sightline notes

- Spawn-to-spawn: the wreck (x = 0, z +-6) closes every line between the pens; 0 of 36 team pairs see each other, 0 FFA candidates see the far pen.
- Longest clear eye-height run: 35.6 m along x, 37.0 m along z (headless measurement, 2 x 1 m grid); no 60 m corridor. The south pen exit and the cross-link gates are offset so no straight column crosses all three lanes.
- Catwalk views: the office upper walls, the view panels and the observation block panel limit the catwalk to the north lane and slivers of the centre lane.

## Known estimates / unverified

- Not verified visually: no game window was opened (headless tests only). Colours, signage plates, sump look, catwalk panel sizes and the crusher / hut dressing are untested by eye.
- Lighting is a daylight preset with light haze (fog density 0.005); contrast against the enemy models is not tested on screen.
- `LevelKit::validate` assumes a 70 m map, so its own flood fill logs `playerSpawn BLOCKED` for this map (as for the other large maps); `--maptest` nav checks are the real ones.
- `nav.findPath` can return a partial path on very long routes to the catwalk, so the test compares nav components instead; AI uses the stairs, not the ladders.
- Sump kill volumes are not avoided by the nav grid; they sit in dead-end alcoves.
- All geometry numbers are estimates; the doc bounds and anchors were scaled, not measured.

## Tests

`Breach.exe --maptest --mute` (88 pass in the private tree), `--alltests --mute` (7 of 7 suites), `--shoothousetest --mute` (14 checks: nav connectivity between all spawns and objectives,
spawn LOS, both stair flights and the ladder + catwalk walked with player physics, nav components, kill volumes, sightlines, PvpRules validated with real path times, collider count).
