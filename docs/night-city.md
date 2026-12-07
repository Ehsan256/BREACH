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

The host owns floor calls, queues, phases and trajectories. Requests carry the round, player life and sequence, and require a living player beside the relevant panel or inside the car. Owners ride replicated trajectories and send their normal movement poses; the host does not compete with the owner by writing a second movement stream. Periodic complete snapshots repair missed updates and provide the current state to joining players. Rematches reset both cars and request history.

## Light rooms

Bright fixtures and turquoise floor thresholds identify three interference zones: Violet level 1, Azure level 2 and the central skybridge gallery. Entering immediately jams human firearms, tilts the held weapon and displays a warning. Leaving immediately permits firing while the cosmetic recovery finishes. Reloading remains available. The host rejects firearm damage from inside the zone, including remote hit reports. Infected claws and abilities still work.

## Screamer balance

During an active round, **infected > living humans** locks Screamer selection and screams. Connected infected waiting to respawn count toward the horde; disconnected players do not.

Existing Screamers become Runners without a new life, death credit, score change or heal. Active scream reveals end. A saved Screamer preference remains saved, but respawning while locked grants Runner. At equal numbers or a human majority, selection unlocks again; selecting Screamer redeploys normally, or the next life restores the saved preference. The chooser shows a locked card and a feed message explains balance changes.

## Compatibility and verification

All participants need protocol **86**. Existing modes retain their map rules, damage behavior and collision paths. The new map's point lights use the existing nearest-light budget; lift geometry updates a fixed set of 30 colliders without rebuilding the map or navigation grid every frame.

Run the native coverage with `tools/run-headless-tests.ps1 -Build build_melee_review -Suites night-city-test,infection-test,infection-screamer-test`. The Night City suite exercises actual player movement and independent game instances communicating over localhost UDP. This is not a physical multi-computer LAN playtest. `tools/capture-infection.ps1` supports `city-overview`, `city-street`, `city-room` and `city-lift` for rendered inspection.
