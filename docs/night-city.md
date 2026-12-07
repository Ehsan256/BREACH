# Night City

Choose **Infected → NIGHT CITY** in the host's map selector. This is a 76 × 68 metre urban arena with Violet, Azure and Amber towers, four playable levels, roof cover, exterior galleries, three skybridge routes and a street loop. Every tower has switchback stairs. Eight named supply areas have two authored approaches each.

## Lifts

Violet and Azure each have a visible exterior lift serving ground, levels 1 and 2, and the roof.

- Press **E** near a landing to call its lift.
- Inside, **1 / 2 / 3 / 4** select ground / level 1 / level 2 / roof. **E** selects the next floor.
- Calls queue; a moving car finishes its current journey before servicing another stop.
- Doors take 0.7 seconds to slide, with a two-second boarding dwell. Occupied thresholds hold or reopen the doors. Unserved landings stay closed.
- A full-height journey takes four seconds of travel, with eased departure and arrival. A single-floor journey takes about 1.3 seconds of travel.
- Cab floors, ceilings and doors participate in collision and bullet tracing at their current positions. Mechanical movement, door and arrival cues use original audio in `assets/sfx/night_lift_*`.
- Each car has an open rear window, with a matching gap through the exterior shaft. Its sill and jambs remain solid. Infected reaching the window can move forward and jump to climb inside, including during travel. The 0.44-second climb follows the moving car and sweeps the full body against collision; passengers can still shoot the attacker. Death or a new life cancels the climb.

The host owns floor calls, queues, phases and trajectories. Requests carry the round, player life and sequence, and require a living player beside the relevant panel or inside the car. Owners ride replicated trajectories and send their normal movement poses; the host does not compete with the owner by writing a second movement stream. Complete snapshots at 5 Hz repair missed updates and provide the current state to joining players. They bypass the ordered reliable queue so old states cannot delay the latest state; floor-button requests remain reliable. Rematches reset both cars and request history.

## Light rooms

Bright fixtures and turquoise floor thresholds identify three light rooms: Violet level 1, Azure level 2 and the central skybridge gallery. **Firearms work normally**, whether a room is lit or dark.

Each room starts lit. The first living human entering during the active round starts its own repeating **5 seconds on / 40 seconds off** cycle. Leaving, re-entering or dying does not restart it. Infected and dead players cannot trigger it. A room HUD counts down to the next change. Fixtures, threshold strips and actual illumination switch together, with an audible local electrical cue. A new round resets all rooms.

The host detects entry using accepted player positions. Lift snapshots also carry the three room activation times, so clients predict the same cycle between updates and reconnecting clients receive the current phase. Older, malformed and wrong-round snapshots are rejected.

## Darkness and flare lighting

Human views have near-black ambient light and black fog throughout the map. Entering a light room never increases the whole scene's brightness: local fixtures illuminate that room only. Distant streets remain dark. High-rise neon provides orientation; small blue and purple flare cores illuminate short stretches of stairs and roof equipment using the existing flare renderer and finite-radius point-light mechanism. Handheld flares, muzzle flashes, poison effects and human flashlights still provide local illumination. Infected retain their existing visibility advantage and humans retain their brief night vision.

There are no permanently lit white corridor strips or baked floor-light pools left inside the timed rooms. Lights respect the existing quality budget and camera-to-source occlusion checks; the renderer does not provide per-pixel shadows for point lights.

## Screamer balance

During an active round, **infected > living humans** locks Screamer selection and screams. Connected infected waiting to respawn count toward the horde; disconnected players do not.

Existing Screamers become Runners without a new life, death credit, score change or heal. Active scream reveals end. A saved Screamer preference remains saved, but respawning while locked grants Runner. At equal numbers or a human majority, selection unlocks again; selecting Screamer redeploys normally, or the next life restores the saved preference. The chooser shows a locked card and a feed message explains balance changes.

## Compatibility and verification

All participants need protocol **87**. Existing modes retain their map rules, damage behavior and collision paths. The new map's point lights use the existing nearest-light budget; lift geometry updates a fixed set of 36 colliders without rebuilding the map or navigation grid every frame.

Run the native coverage with `tools/run-headless-tests.ps1 -Build build_melee_review -Suites night-city-test,infection-test,infection-screamer-test`. The Night City suite exercises actual player movement and independent game instances communicating over localhost UDP. This is not a physical multi-computer LAN playtest. `tools/capture-infection.ps1` supports `city-overview`, `city-street`, `city-room`, `city-room-off`, `city-window` and `city-lift` for rendered inspection. Use 120 frames for the initially lit room and 600 frames for its dark phase.

The gameplay implementation passed **908 checks across ten suites**: 98 Night City checks, 176 Infected checks and 634 regression checks covering Screamer, expansion maps, Stalker, loadouts, PvP networking, movement, melee and ballistic cover. [Recorded results](night-city-tests.json) retain executable fingerprints and distinguish final-build reruns from earlier regression runs. The only change after the full run repaired the opt-in render fixture, keeping a human alive while the camera player tested infected lift entry.

Rendered street, lit-room, dark-room and lift-window views were inspected in OpenGL. The lit-room capture shows a three-second countdown; the dark-room capture shows 35 seconds remaining. The input-driven window capture boarded an ascending car at 3.817 metres with its floor at 3.797 metres, then followed it to the roof. Native three-peer tests separately verified a descending-window entry and a successful melee hit on its passenger.

The final 1280×720 quality-1 render benchmark on Intel UHD 630 averaged 26.19 ms (38 FPS), with a 35.16 ms 95th percentile and 158 average draw calls. This is a local render measurement, not a guarantee for other computers or full LAN matches. Detailed logs and captures remain in the review build rather than the repository.
