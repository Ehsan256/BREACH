# SALTWIND VILLA (key `raid`)

Layout reference: BREACH_PvP_Maps.md E4 "Raid - construction plan" + COD Reference 4 (structure only; original geometry, materials, names and signage).
Code: `src/level_raid.cpp` (manifest `raidManifest()`, build, MapDef + PvpRules), tests: `src/level_raid_test.cpp` (`Breach.exe --raidtest --mute`).
Registered in `mapdef.cpp` (one entry), `--raidtest` hook in `game_setup.cpp` (one line). Not hidden from the menu.

## Size and bounds
92 x 70 m, playable x [-46,46], z [-35,35] (doc bounds scaled 1:1, they were already in metres). Two storeys in the mansion (upper floor top y 3.4, roof y 6.8).
Team ALPHA spawns in the south-west yard, team BRAVO in the north-east yard (spawn-to-spawn about 105 m, no line of sight).

## Zones and routes
| Zone | Where | Notes |
|---|---|---|
| Pool courtyard | centre, deck 34 x 26 m | 18 x 12 m wading pool (0.42 m deep, walk speed x0.7, visual water plane), pool island, 4 privacy screens, 6 planters, low walls with gaps |
| West drive + garage | west third | serpentine drive (staggered walls, cars every 8-11 m), 3-opening garage 12 x 14 m, cabana / pool house (2 doors, 3 windows), ALPHA yard with 2 exits and outside baffles |
| North-west garden | NW | garden shed (2 doors, 4 windows), hedge screens, dividers |
| North link | z -35..-25 | shore promenade along the 1.4 m sea wall, 3 dividers with offset passages, hedges, planters, statue plinth, pergola |
| South link | x -18..-9 | garage to courtyard passage, forecourt wall piece, van, planters, crates |
| South lawn | south centre/east | fountain basin, gazebo, hedges, front path to the foyer doors |
| Mansion | east third, x 18..40, z -24.4..16.8 | foyer (south) and gallery (north) are double-height entry halls; middle block = lounge, kitchen, dining, library below and bedroom (balcony), guest room, master, study above; corridor with offset cross walls |
| Stairs | 2 | stair 1 foyer (x 22.5) up into the guest room, stair 2 gallery (x 35) up into the master bedroom; 12 risers x 0.283, tread 0.42, 1.2 m landing flush with the upper floor |
| East strip | x 40..46 | rear route with staggered hedges, planters and a sandbag cluster, rear doors of the gallery and library |
| BRAVO yard | NE | walled service yard, west exit to the garden, south exit to the east strip, outside baffles |

Routes between the halves (all connected, BFS finds 5 disjoint routes): (1) west drive -> courtyard west mouth -> pool, (2) south link -> courtyard south, (3) south lawn -> foyer -> mansion corridor / rooms -> gallery, (4) north garden / shore promenade, (5) east strip -> rear doors -> mansion. Upper floor: two stairs plus the corridor; the bedroom balcony looks into the courtyard but not at either spawn.

Domination: A (-25, 5) west drive junction, B (0, 0) pool, C (5.5, -26.5) north garden. Travel A from ALPHA 8.6 s vs C from BRAVO 7.8 s (centroid values 9.0 % apart), B 12.2 s vs 11.8 s.

## Counts (from `--raidtest`)
310 manifest items: walls 108, floors 25, doors 23, windows 19, stairs 2, cover 99, props 24, volumes 10 (3 domination, 1 water, 2 safe zones, 4 kill). 536 colliders, 32 420 triangles, 86 860 vertices, 7 draw calls (one per material).
Frame-time proxy vs NIGHT DEPOT: 536 colliders vs 416 (+29 %, the limit is +50 %), triangles 32 420 vs 93 340 (about a third), same draw-call count. Not measured in a real window.

## Sightline notes
No eye-height (1.6 m) axis line over 40 m east-west (longest 36.8 m in `--maptest`, 38.8 m in `--raidtest`) and none over 40 m north-south (39.2 m). Breakers are tall hedge screens (2.0-2.3 m), estate wall pieces, privacy screens, the foyer display wall and the gallery panel. The upper floor and balcony see neither spawn yard (12 120 sampled lines, 0 clear); the bedroom window sees about half of the courtyard sample points.

## Material stand-ins (existing MAT_* only)
| Doc material | Stand-in |
|---|---|
| ra_stucco_warm / ra_interior_plaster / ra_stone_trim | MAT_CONCRETE with warm cream / off-white / grey vertex colour |
| ra_concrete_deck, ra_planter_stone, ra_marble_counter | MAT_CONCRETE tinted grey / stone / near white |
| ra_pool_tile | MAT_CONCRETE tinted cyan, floor decal at y 0.03 |
| ra_pool_water | MAT_WHITE tinted blue, visual plane at y 0.42 (no alpha, no reflection); `Traversal::addWater` slows walkers |
| ra_glass_clear | open window frames (MAT_WHITE panes are decoration only, no collider, bullets pass) |
| ra_brushed_metal | MAT_METAL |
| ra_wood_floor | MAT_WOOD |
| ra_leaf_foliage | MAT_GROUND green hedge boxes and ellipsoid tree canopies (canopies sit above eye height, no collider) |
| ra_gravel_path | MAT_SAND decals |
| ra_worn_paint, ra_roof_tile | MAT_CONCRETE tinted (terracotta roof slabs) |
Signage: block-colour `poster()` plates and `sign()` boards (ALPHA blue, BRAVO orange, villa gold), no text.

## Estimates and what is NOT verified
- All coordinates are BREACH estimates; nothing is claimed to match any COD dimension.
- Nothing was looked at in a window (no game window is allowed): colours, lighting (warm late-afternoon preset, ambient 0.31), fog, water look, shadows under the balcony and interior brightness are unseen.
- Interior rooms rely on ambient light only (no point lights, `pointLimit` 0); they may read darker than intended.
- Pool depth is a flat 0.42 m with an invisible-collision-free curb (visual only); no swimming, no real basin.
- Windows are open frames, so bullets and sight pass through them; doorways have frames but no door leaves.
- `LevelKit::validate` logs "playerSpawn BLOCKED / enemy spawn blocked" for this map because its flood fill only covers +-37 m; the nav-based `--maptest` / `--raidtest` checks pass.
- Ambience id `amb_villa_sea_gulls_pool` and thumbnail key `thumb_raid` are ids only; the audio / menu assets do not exist yet.
- LAN replication (two-player) was not run.
