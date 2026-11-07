# Wooden Palace and Castel

Wooden Palace is a 208 by 156 metre arena with two opposing timber-and-stone castles, four playable floors per castle, two independent stair routes, sheltered spawn rooms, open sniper windows and a cover-lined courtyard. It is available for ordinary PvP, Evolution, World War 2, Survival, Zombie and Practice. Blackwater keeps its authored campaign map.

Choose **Castel** on the main menu for an offline setup, or select Wooden Palace and Castel in the multiplayer host setup. Choose Blue or Red before deployment. The existing LAN browser advertises Castel matches.

## Covered courtyard routes

Two stone service tunnels connect the opposing ground-floor castle doors beside the north and south stair routes. Their vaulted ceilings shelter players from overhead sniper fire and air support. Staggered stone partitions break the end-to-end sightline while leaving wide passing spaces for advancing players and flag carriers.

A covered central passage joins both tunnels through a cistern chamber. Four roofed sallyports lead back into the outer gardens, and the chamber has two side doors into the courtyard. Players can switch crossings or flank a defended entrance without committing to one long corridor. Blue and Red have matching geometry and travel distances; Castel bots use the covered crossings too.

The tunnel masonry is permanent structural cover, like the existing stairs and floor decks. Castle timber remains destructible, and the open gardens remain vulnerable to aircraft. Tunnel mouths and side exits still require attention to enemy fire. Both peers must use this updated map build for LAN play.

## Flag rules

- Take the enemy flag from its fourth-floor stand, then carry it back to your own fourth-floor stand. The first successful return wins the match for your team.
- Dying, disconnecting or changing team returns the stolen flag to its original castle. The next runner must collect it again.
- Taking the flag alone does not win. Delivery does not require your own flag to be home.
- All initial and subsequent Castel spawns stay inside the player's own castle. Unsafe spawn selection never falls back to the courtyard or enemy castle. The existing two-second respawn delay remains.
- Flags, capture checks, deaths and results are host controlled. Height and physical cover are checked at both stands. Late joiners receive current carrier state.
- There is no score or time victory in Castel; kills help the assault but only a flag return wins.

## Courtyard cover

The castles and arena bounds remain unchanged. Six timber-roofed stone shelters, eight standing-height stone barricade corners, and fourteen groups of tall supply-crate stacks add hiding cover outside the service tunnels. Four shelters sit in the outer gardens and two beside the central castle approaches; the tall midfield stacks stay outside the cistern walls. Cover is mirrored between teams, with clear tunnel crossings, side exits and exposed gaps between the garden pockets.

Shelter roofs stop overhead fire and air exposure; side entrances and interior baffles provide accessible hiding pockets. Stone corners and tall stacks protect standing players who stay close behind them. Open gaps and flank routes remain, so cover is not invulnerability. Castle doors, stairways, spawn rooms, flag stands and optional hazard anchors stay clear.

Stone cover and the courtyard shelter roofs are permanent. The wooden stacks use the existing synchronized destruction system and reset each round. Each vertical stack breaks as one piece rather than leaving a floating upper crate.

## Palace hazards and aerial cover

The arena contains 18 powder kegs and 10 pressure charges. Shoot a keg to light its fuse, or trigger a charge by stepping on its plate. Pressure charges give a 1.25 second warning. Lit hazards flash and show a nearby countdown; moving away or getting behind solid cover can prevent damage. Each prop detonates once per match, with distance falloff and floor/wall protection. Nearby explosions can start delayed chain reactions. Props reset on a new match.

Purple smoke support and C130 designations can target either castle. Intact roofs and floor decks shelter occupants. A strike hits the real uppermost surface, breaks exposed timber, and leaves holes that later waves can enter. Bombs already in flight continue downward if their planned impact surface disappears. Lower floors remain sheltered by intact decks.

Both castles have destructible doors, wooden cover, facade panels and roof tiles: 420 pieces across the arena, including the courtyard supply stacks. Close shotgun volleys breach doors; sustained rifle fire tears away cover; grenades, launchers, powder kegs and air support breach larger sections. A blast checks existing shelter before removing it, so a single explosion cannot tunnel through several intact rooms. Cracked boards, splinters, dust and rubble show the damage. Breaches open actual movement, sight and firing routes. Stairways, floor decks, flag platforms and rear spawn sanctuaries remain supported. Everything resets on a new round.

The host validates structural hits and shares destruction with connected players and late joiners. Repeated requests cannot apply the same shot twice. All players must use the same build.

## Combat presentation

Directional hits produce bounded torso and head reactions. Fatal hits use attacker/blast direction to choose forward, backward or sideways falls, with real-floor fitting. Human PvP reactions follow sequenced, authoritative health events. Dropped corpse weapons retain the correct upper-floor height.

Explosions generate delayed, cover-attenuated camera shock and lit wood or stone fragments from nearby physical surfaces. Fragments collide, settle and expire, with fixed effect budgets. These effects do not alter aim input, movement or damage. Firearm samples receive a short transient and low-frequency body pass; both recorded assets and synthesized fallback sounds use the same bounded processing.

## Compatibility and checks

This build uses network protocol 28. Older peers are refused with the existing compatibility message. The existing UDP transport carries flag state in PV snapshots, accepted impact data in PH, authenticated WR/WS/WX environmental prop messages, DR/DS structure messages, and TP/TQ aircraft trajectories.

Focused checks are available as `--palace-test`, `--castel-test`, `--palace-hazard-test`, `--combat-reaction-test`, `--structure-test`, `--structure-nettest`, `--castel-nettest` and `--palace-nettest`, all with `--mute`. Offline checks also run in `--alltests`. Network suites create actual loopback UDP sessions; they are not a substitute for testing separate PCs over a physical LAN.

## Validation record — 2026-11-03

The Windows build completed successfully in `build_ww2`. Focused map checks passed 13/13, including six complete connected journeys with 118 navigation legs, physical hull sweeps, all 12 stair flights, all 42 sniper apertures, roof protection and all hazard anchors. The navigation search budget remains bounded; bots stage long flag routes through the real doors and stair galleries.

The final `--alltests --mute` run exited successfully: **all 28 suites passed**, with 2,977 logged passing checks including nested suites and zero failures. Castel passed 45 checks, hazards 27, combat reactions 36 and menus 32. This includes a complete bot theft-and-return run without teleportation, Blue/Red bot balancing, stale co-op setup recovery, and existing Zombie, Extraction, PvP, Evolution, WWII, C130 and anti-air regressions. Results are in `build_ww2/palace-release-alltests.log`.

Actual UDP sessions passed these regression checks:

| Suite | Passed | Coverage |
| --- | ---: | --- |
| Castel | 20 | Theft, delivery, death, two-second respawn, late join, restart, disconnect and spoof rejection |
| Palace hazards | 21 | Remote rifle shots, shared health and explosions, pressure plates, replay rejection and late joins |
| PvP | 46 | Authoritative damage, health and match lifecycle |
| Evolution | 51 | Weapon progression and infinite launcher ammunition |
| C130 | 38 | Strike lifecycle, seated operator hitboxes and headshots |
| Anti-air | 39 | Aircraft damage, destruction and operator state |
| Drones | 36 | Scan state and synchronized exposure |
| Extraction combat | 22 | Enemy damage and health synchronization |
| Air support | 25 | Strike damage and synchronized barrage state |
| Base network / extras | 71 / 37 | Transport, compatibility, discovery and rendezvous |

Native OpenGL captures were inspected for the courtyard, interior stairs, opposing sniper windows, stolen flag, flag stand, live pressure warning, explosion debris and directional corpse pose. Captures used the actual game renderer and gameplay damage paths on a private desktop. The final exterior was inspected again after the doorway navigation fix.

These checks are scripted gameplay and render checks, not a human playtest on multiple PCs. Separate-PC LAN latency and subjective audio balance remain to be assessed in ordinary play.

## Destruction validation — 2026-11-04

The review executable is `build_ac130_review/Breach.exe`. New coverage passed 27 offline structural checks and 19 checks in an actual three-peer UDP session, including a late joiner. These exercise real shotgun/rifle inputs, grenade damage, collision removal, shared breaches, corrected in-flight bombs, seven authoritative purple-support impacts, replay rejection and round restoration. The breaching volley protects an actor behind the door; the following volley damages that actor through the opening.

The full `--alltests` run passed all 33 suites (`palace-delivery-alltests.log`). Final shotgun-volley and menu adjustments were then checked with the focused structural, structure-network, palace, menu and reload suites. Additional passing runs covered Castel (45 offline / 21 UDP), palace hazards (27 / 21), air support (48 / 25), C130 (96 / 58), ballistic cover (141), base transport (71), PvP UDP (46), Evolution UDP (51), Extraction combat UDP (22), and LAN overhaul (59). Logs remain in the review folder under `palace-final-*`, `palace-release-*`, `palace-delivery-*` and `palace-shipping-*`.

Eleven native OpenGL scenes were captured and inspected on a private inactive Windows desktop: intact/breached walls, intact/shotgun doors, intact/rifle cover, intact/breached roofs, sheltered/exposed interiors, and extensive castle damage. The final executable's door and cover scenes were checked again after volley-order changes. The helper records each capture's binary hash, arguments and result in `build_palace_capture/structure-after-captures.json`. Floating fragments between adjoining roof holes were removed; surviving splinters attach to intact timber.

These are authored breakable sections, not arbitrary destruction of every surface: floors, stairways, spawn sanctuaries and flag platforms remain structural. Human-only matches do not rebuild AI navigation. With bots or enemies present, ground-route changes trigger a batched navigation refresh (roughly 110–125 ms in isolated checks), which can briefly hitch; ordinary roof-only damage avoids that work. Earlier full runs also reproduced the existing intermittent Zombie T46 timing failure; its threshold was not changed, and the final full run passed. Captures use fixed simulation steps and do not establish stable frame rates. Separate-PC LAN testing remains outstanding.

## Courtyard cover validation before tunnel integration — 2026-11-07

The cover changes were built separately in `build_courtyard_checks/Breach.exe`. All headless tests launched hidden; native captures ran on a private, inactive Windows desktop. The current `build/` was not replaced or used as a test working directory. Its executable, engine DLL, configuration and profile retain their original SHA-256 hashes.

Focused checks passed: palace **20/20**, structural destruction **29/29**, Castel **45/45**, three-peer destruction UDP **23/23**, and Castel UDP **21/21**. Ballistic-cover checks reported zero failures, and `--alltests` passed **all 35 suites**. Coverage includes standing body/head protection, overhead shelter, physically replayed crossing routes, a complete bot flag theft and return, rifle destruction of an entire tall stack, late-join synchronization and round restoration. Logs are saved as `build_courtyard_checks/cover-*.log`.

The separate `--maptest` audit still reports six pre-existing failures: palace survival-spawn clearance, capped cross-map spawn/stair searches, its legacy 40-metre sightline requirement, and Train's missing domination objectives. The same six failing checks were reproduced using an untouched binary copy in `build_courtyard_baseline`; no new failing checks were introduced and no test thresholds were weakened. The comparison is recorded in `build_courtyard_checks/maptest-baseline-comparison.json`.

Five native OpenGL captures were inspected: the full arena, a courtyard crossing, shelter interior, stone-corner hiding pocket and tall crate group. They confirm grounded, standing-height cover and accessible entrances. Images, launch arguments and the tested engine hash are recorded in `build_courtyard_visual/captures/cover-captures.json`. These checks are not a substitute for a human playtest or separate-PC LAN testing.

## Covered-route validation — 2026-11-04

The review executable is `build_castel_tunnels_review/Breach.exe`. The final Windows build passed all **35 suites**, with **3,574 logged passing checks and zero failures** in `tunnels-release-alltests.log`. Palace coverage now contains 29 checks: both standing-player crossings from both teams, all four sallyports, the cistern cross-link, four real bot crossings, solid roof/wall protection, exposed-yard damage, and six complete flag journeys spanning 138 navigation legs. All 12 stair flights, 42 sniper apertures, hazard anchors and team spawns remain valid. Ordinary support and lethal C130 damage spare covered targets while still harming exposed targets.

Castel UDP coverage has 24 checks, including a late peer sharing the new collision map and a single C130 blast killing the exposed host while sparing the remote tunnel occupant. Focused destruction, hazards, ordinary PvP, air support and C130 network suites also passed. These are actual loopback UDP sessions on one PC; a human match across separate PCs remains untested.

The initial combined run exposed an unseeded random-shotgun fixture: its follow-up pellets could all miss the narrow target after earlier tests consumed random values. The structural test now uses the same seeded stream standalone and in the full suite, retaining real spread, ammo consumption and damage. Earlier Zombie T44/T46 freeze/timing failures were reproduced with the unchanged pre-tunnel build (`d373257`); the final full run passed without changing those tests or their thresholds.

`tools/capture-tunnels.ps1` captures the actual renderer on a private inactive desktop and records standing clearance, floor support, overhead collision, binary hash and screenshot results. The first junction view exposed sky seams above the cistern shoulders; extending the end walls into the roof closed those seams, with a new raised-ray regression check. Capture timings use fixed simulation steps and are not frame-rate measurements.

All five final views (overview, entry, interior, junction and exit) were captured and inspected with the delivered binary. The sealed junction and all standing/support/roof checks passed. Results and SHA256 provenance are recorded in `build_castel_tunnels_capture/tunnels-after-captures.json`.
