# AC-130 airstrike refactor

The aircraft, ordnance, warning, damage and presentation now share one authoritative bombing plan. Two sorties per life, two designations per sortie, friendly/self damage, thermal observation, anti-air counterplay and the broken-aircraft lockout remain in place. Hunt and Evolution still exclude the gunship. Purple smoke support retains its separate four-second warning and existing damage rules.

See the [recorded tests and limitations](ac130-validation.md) for execution results, including the unresolved Zombie timing regression guard.

## Investigation and implementation

Previously, seven cosmetic bombs appeared above offsets around the target, independently of the aircraft. Their artificial vertical motion and explosions did not drive damage: damage was checked throughout a fixed barrage interval around the original marker. The warning was a flat ring, and clustered generic explosions and rotor audio did not communicate the release, fall and impact sequence.

Each designation now plans three guided bombs, released 0.30 seconds apart after a 0.85-second rack delay. Release positions use the same aircraft transform and belly rails as rendering. Bombs inherit the aircraft's roughly 14 m/s orbital velocity and accelerate downward under 9.81 m/s² gravity. A constant lateral guidance correction reaches the target while preserving the initial release velocity. This is a gameplay trajectory, not a full aircraft/munition simulation.

The curved path is swept against real map geometry at intervals no greater than 0.035 seconds. The first collision, including a roof or side wall, owns the warning, explosion and damage position. A planned collision earlier than 3.25 seconds is rejected. A typical designation from an 80 m orbit impacts at about 4.6, 4.9 and 5.2 seconds. The aircraft completes pending releases if the operator exits or expends the last designation. Shooting it down cancels unreleased bombs; airborne bombs finish their flight.

## Warning and gameplay

Depth-tested, terrain-following outlines show the union of the pending bombs' actual blast disks. A dark backing improves contrast, amber acquisition turns into red incoming pulses, and the final 0.8 seconds use an urgent pulse. Impact brackets, sparse line-of-sight labels and a shared countdown avoid stacked center readouts. Boundaries disappear as their bombs impact or are canceled. The HUD also identifies friendly/self danger.

Each bomb has an 8 m radius, with target offsets up to 2 m: a nominal 10 m designation footprint. Unobstructed impacts deal 475 base player damage in the inner 75% of that radius, falling to 118.75 at its edge. This preserves the requested lethal C130 damage. One player life can receive damage only once per designation. Spawn protection and mode-specific health/downed/death handling still apply. Substantial roofs and solid blast-line obstructions protect players; smoke does not count as solid cover. Wooden Palace permits castle targeting: intact timber roofs absorb the first impact, but subsequent bombs can enter the resulting holes. Bombs whose planned surface disappears continue to their next physical collision, with revised trajectories shared by the host.

## Models, effects, audio and camera

The original in-engine bomb meshes have closed bodies, shaped noses, metallic surfaces, fin assemblies, mounting lugs and paint markings. They orient along their flight velocity with a small stable roll. Aircraft rails and shadow passes use the same transforms as release and collision planning. A short trail improves distant readability without becoming a missile exhaust plume.

Impact presentation layers a brief pressure flash, irregular flame lobes, an expanding ground dust front, material-colored dust, sparks, existing colliding debris, delayed rising smoke and small residual hot spots. A scorch decal follows the actual collision plane and fades after 28 seconds. Residual fire is visual; it does not cause hidden damage. Dynamic light and camera shake now also expire on match-result screens.

Six original synthesized sound families provide engine, release, incoming, impact, rumble and falling-debris cues. They use the existing mixer with positional panning, distance attenuation, cover muffling and modest engine Doppler variation. Blast audio has speed-of-sound propagation delay; the incoming cue follows the shared warning timeline. Sensor view listens from the sensor camera with a quieter engine feed. Physical camera impulses use the existing distance/cover-aware combat response; the sensor does not inherit ground-camera blast shake. No external asset downloads or new dependencies are required.

## Multiplayer and resource limits

All participants need network protocol **27**. The existing authenticated throwable transport carries the authoritative strike header (`TX`) and three immutable trajectory records (`TP`). Only the host applies damage. Clients wait for host impact/cancellation bits and deduplicate release, warning and blast presentation. Late observers reconstruct current warnings or lingering aftermath without replaying historical damage or loud impacts.

Plans are sent reliably on designation and explicit join-state replication; the regular 4 Hz update sends compact headers. Validation bounds packet fields, clocks, geometry and counts. Future-round or header-before-plan dependencies use a deduplicated buffer capped at 128 records, leaving half the receive queue available. Stale rounds, malformed records, canceled releases and peer attempts to impersonate host state are rejected.

The new impact effects stop adding particles when the shared pool reaches 150/220/280 particles by quality; other effects retain their existing budgets. Smoke is prioritized over decorative detail. Distance LOD reduces effects after 48 and 105 m and skips particles beyond 240 m. Physical debris uses the existing pool of at most 96 objects; airstrikes add no lights once 16 are active; queued sounds stop at 24. Only the two nearest eligible aircraft emit engine audio. Warning geometry is cached, with at most four fresh projections per frame. Temporary claims expire and round resets clear their state.

## Important source files

| Area | Files |
| --- | --- |
| Bomb plans, collision, damage, transport | `src/air_support.h`, `src/air_support.cpp`, `src/net_throwable.cpp`, `src/net.cpp`, `src/net.h` |
| Aircraft and bomb meshes | `src/gunship.cpp`, `src/gunship.h`, `src/gunship_model.cpp` |
| Warning, ordnance and shadows | `src/air_support_render.cpp`, `src/gunship_render.cpp`, `src/game_render.cpp` |
| Effects and sound | New `src/air_effects.h`, `src/air_effects.cpp`, plus `src/audio.h`, `src/audio.cpp`, `src/game_update.cpp` |
| Regression checks | `src/gunship_test.cpp`, new `src/air_effects_test.cpp`, `src/net_test.cpp`, `src/pvp_test.cpp`, `src/castel_net_test.cpp`, `src/alltests.cpp` |
| Native capture | New `src/airstrike_probe.cpp`, `tools/capture-airstrike.ps1` |

## Reproduction

Build with `build.ps1 -Out build_ac130_review`. In that folder run `Breach.exe` with `--gunship-test`, `--air-fx-test`, `--gunship-nettest`, `--anti-air-nettest`, or `--alltests` (add `--mute` for unattended checks).

`tools/capture-airstrike.ps1 -Build build_ac130_review -Phase After` runs explicit native fixtures on an inactive private Windows desktop. It uses actual gunship commands, simulation time, collision and health; it does not inject impacts or damage. The fixture is gated by demo mode and `MW4_AIRSTRIKE_PROBE` and is inactive during ordinary gameplay. `-Only` can select individual phases.

## Practical limits

Smoke and fire use depth-tested textured billboards, not volumetric simulation or smoke shadows. Bomb/aircraft sun shadows appear only on maps whose existing renderer enables that pass. Terrain is not deformed and structural damage remains limited to existing destructible systems. The AC-130's guided belly-rack ordnance is a deliberate game mechanic, not a reproduction of real AC-130 armament. Network tests on loopback cannot establish behavior across separate PCs, Wi-Fi interference or sustained human matches. Muted captures and offline PCM checks do not establish how the mix sounds through the user's speakers.
