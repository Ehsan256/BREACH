# HALVERN GATES (key `terminal`)

100 x 72 m fictional airport (bounds x -50..50, z -36..36). Layout reference: Terminal (COD-inspired structure only: terminal interior joined to an apron with a grounded airliner, a contested bridge, a side service lane). Original geometry, names, materials and signage. All dimensions are BREACH estimates scaled to the 1.8 m player / 0.3 m riser; no exact COD dimensions are claimed.

Code: `src/level_terminal.cpp` (manifest + dressing + MapDef data + PvpRules), checks: `src/level_terminal_test.cpp` (`Breach.exe --termtest --mute`). Registered in `mapdef.cpp` (one entry), ambience `amb_terminal_concourse_jets`, thumb key `thumb_terminal`. Modes: co-op/survival/zombie/practice, TDM, FFA, DOM.

## Zones (collision is mirror-symmetric about z = 0; ALPHA north, BRAVO south)
| Zone | Extent | Content |
|---|---|---|
| Concourse | x -38..-10, z -12..12 | check-in islands (1.05 m counters), tall info stands, seat banks, 5 columns, bay screens, 4 roof strips with 2 m skylight gaps, DOM B |
| Gate lounges (2) | x -38..-10, z 12..30 (and mirror) | seat banks, duty-free island, vending, mezzanine (y 3.2) with 11-riser stair + landing, rails |
| Baggage hall | x -50..-38, z -30..30 | conveyors, partitions with staggered gaps, 2 security/storage rooms (houseShell with roofs) |
| Facade | x = -10 | 4 doors per half-side, 2 lounge glass bands (bullet-proof), 2 concourse glazing bands (shoot-through), opaque pier + signage breaks |
| Jet bridges (2) | deck y 3.2, x -10..2, z -26.5 (and mirror) | enclosed, slit windows, roof, 11-riser apron stair; ground alternative = facade doors |
| Apron | x -10..50 | airliner (36 m), fuel truck, deicer, ULD stacks, belt loader, air stairs, tug, GPU, carts, hoardings, DOM A / C |
| Service lanes (2) | z +-(30.4..35.6) | behind a 2.8 m hoarding wall with 4 gaps; staggered container baffles; links baggage hall and far apron |

Counts (manifest, 183+ items): walls 34, floors/slabs 26, stairs 4, cover/props 132, houses 2, cars 2, fuselage 1, volumes 6 (3 DOM, 1 kill floor, 2 safe). Runtime: 441 colliders, 18.8k triangles, 7 draw calls, 6 lamps.

## Routes between the halves (>= 3, test finds 5-6)
1. Baggage hall (west indoor corridor, partitions force an S-bend).
2. Concourse via the security-lane opening and divestment bay screen.
3. Apron around the airliner nose (x < 8) and tail (x > 44), plus walk-under wings (2.1 m clearance).
4. Service lanes to the far apron, then the tail gap.
Jet bridges are a contested 3 m choke from the mezzanine to the apron.

## Domination
A = north apron (22, -19), B = concourse (-24, 0), C = south apron (22, 19). Path lengths from team anchors: A->A 61.9 / B->C 61.8, centre 33.7 / 33.5, cross 77.5 / 77.9 m (mirrored).

## Aircraft and glass
- Fuselage: `LevelKit::fuselage` (5 tapered boxes) from the ground up; belly clearance and any gear bay are approximated as solid. NOT enterable. Wings (y 2.1..2.6), engine nacelle (box) and two main-gear wheels per side are separate colliders; the player can walk under the wings.
- Glass: renderer has no alpha, so panes are drawn as thin tinted slabs. Colliders carry the flags: concourse glazing `CFP_GLASS_SHOOT` (stops walkers, bullets and AI sight pass), lounge band `CFP_GLASS_SOLID` (stops walkers and bullets, sight passes). Visually both look opaque; the see-through behaviour is gameplay-only. Mullions break each run.

## Material stand-ins (existing MAT_* + vertex colour + posters)
terrazzo / polished concrete -> MAT_CONCRETE (cream/grey tints); glass -> MAT_WHITE tinted slab; counter laminate -> MAT_WOOD; seat fabric -> MAT_WHITE (blue/red); aircraft paint/metal -> MAT_METAL (white/grey); rubber tire/conveyor -> MAT_METAL (dark); apron asphalt -> MAT_ASPHALT; runway markings -> MAT_WHITE planes; flight signs/dust -> `poster()` boxes and planes (colour blocks, no text).

## Lighting
Bright hazy daylight: fog (0.74, 0.80, 0.88) density 0.005, high white sun, ambient 0.36-0.40 so the roofed terminal stays readable, 6 interior lamps (4 real point lights) plus emissive ceiling strips.

## Known approximations / unverified
- Never viewed in-engine (headless only): exposure transition, glass look, readability, sign colours, aircraft silhouette are unchecked visually.
- No ladders (none specified); kill volumes are the global safety floor (y < -0.6) only, no authored pit.
- Jet bridge does not attach to the aircraft; the aircraft door is a poster.
- Geometry dimensions (hall sizes, bridge height 3.2 m, wing 2.1 m) are estimates.
- Sightline limit: eye-height runs <= 40 m (x 39.9 / z 39.8 in `--termtest`), tight margin.
