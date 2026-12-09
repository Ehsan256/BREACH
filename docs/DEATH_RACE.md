# Death Race

Host a LAN lobby, choose **Death Race**, select Blue or Red, and start on **Christmas Circuit**. Use the same build on every computer. Each car has a driver and an exposed rear gunner; three players give one team a solo driver who can also shoot. Two solo drivers can race, and the lobby admits at most four people.

| Default control | Action |
| --- | --- |
| W / S | Accelerate / brake into reverse |
| A / D | Steer independently of weapon aim |
| Shift | Spend Nitro for extra acceleration and speed |
| Space + steering at speed | Drift |
| Space without steering | Brake |
| Mouse / right click / R | Existing aiming, sights and reload |
| F | Exchange driver and rear gunner seats |
| Backspace during a rollover | Recover twice as quickly |
| Hold Backspace while nearly stopped | Return to the last checkpoint |

The rear gunner uses the existing arsenal, selected with X, including weapon builds, sights and reload animations. A paired driver operates the car while the gunner aims freely, including behind the vehicle. On-foot gadgets remain disabled in this mode.

Two laps decide the winner. Checkpoints must be crossed in order and in the forward direction. At eight minutes, the greatest validated race progress wins; equal progress uses earlier checkpoint arrival and then a deterministic alternating tie-break. A team without any connected crew forfeits after fifteen seconds.

A killed player returns after two seconds in the same seat. Killing the driver stops the car until that driver respawns. The gunner cannot bypass this by swapping seats. A destroyed car kills its crew and recovers at the last checkpoint after six seconds, with repaired components and brief protection. A disconnected driver's remaining partner can drive.

## Driving and resources

Nitro starts at 60% of its 100-point capacity. Holding Shift spends 26 points per second, increases acceleration by 1.9x and raises the default speed limit from 30 to 40.5 metres per second. Depletion eases back toward normal speed. Starting a boost needs at least 15 points, and a short cooldown prevents rapid toggling. All tuning is bounded; even customized boosts remain capped at 48 metres per second.

Forward driving earns charge slowly. Controlled drifts earn more, increasing with sustained drift duration. Stationary spinning, reversing and uncontrolled rotations do not earn drift charge. Successful traveling jumps, close passes beside barriers, damaging rams, tire damage and enemy vehicle destruction also earn bounded charge. Jump rewards cannot be farmed repeatedly at the same checkpoint; near misses and collisions have cooldowns. Damaging an already punctured tire earns no further tire reward.

Nine shared pickups sit along the circuit, with three of each type:

| Pickup | Default effect |
| --- | --- |
| Cyan boost bottles | Add 45 Nitro, capped at capacity |
| Green repair cross | Restore 280 hull health, repair the worst tire and partially repair body zones |
| Gold shield | Reduce vehicle damage by 65% for five seconds; crew remain vulnerable |

An item that cannot help the car is left for another crew. The host consumes each pickup once and applies a shared 22-second cooldown. Available pickups appear on the course minimap. Cooldowns, repairs and shields reset for a new round.

The existing ramps, narrow passages and bends remain. Pale blue road sections with warning signs have reduced traction. Visible snowbanks slow cars that stray onto the shoulder. Drivers retain limited air steering, and landing produces a suspension response, snow and audio. Severe landings cause vehicle damage. The gunner stays attached through jumps, turns and rolls.

## Vehicle combat and presentation

Each tire has 120 health and receives 75% of the weapon's damage. Bullets test the actual wheel position and steering orientation separately from the hull. A puncture deflates the tire, reduces speed and grip, and pulls toward the damaged side. Four independent body zones record front, rear, left and right damage. Worn front armor becomes more vulnerable, while rear damage reduces engine acceleration. Overall hull health remains the destruction condition.

Collision damage depends on impact severity. Gentle contact is harmless; hard impacts produce sparks, sound, damage and a recoverable arcade rollover. Repeated contact cannot apply crash damage every frame. Automatic and accelerated rollover recovery preserve health, component damage and race progress. Wreck recovery restores the vehicle; ordinary checkpoint recovery does not grant repairs.

The two original Warden and Ravager models now include independently bending panels, paint scuffs, flattened tires, wheel rotation and suspension movement. A lower driver's headrest and framed transparent rear glass open the rear view while retaining the raised swivel gunner seat. Headlights illuminate the road, rear lights brighten under braking, and boosting produces exhaust flames and sparks. Critical hull and rear damage emit smoke.

Camera FOV, wind, drift lean, acceleration movement and impact response are bounded and respect Reduce Motion. ADS attenuates the camera movement. The HUD adds an animated Nitro meter, component diagram, shield timer and short prioritized combat notices. Remote shooters receive host-confirmed vehicle hit markers. Seated operators do not play running footstep sounds.

Five original synthesized cues cover engine, Nitro, wind, skid and tire impacts. Engine pitch follows speed and gear bands. Existing impacts, landings, explosions and pickup sounds provide the remaining feedback. No new external asset downloads are needed. See [vehicle asset provenance](../assets/death_race/README.md).

## Implementation and networking

- `src/death_race.cpp` / `.h`: driving, Nitro, components, collisions, recovery, gates and bounded state codec.
- `src/death_race_track.cpp`: shared pickup layout, atomic collection and winter surface rules.
- `src/death_race_game.cpp`: input leases, authoritative weapon/component hits, crew lifecycle and local prediction.
- `src/death_race_render.cpp`, `death_race_glass.cpp`, `death_race_effects.cpp`: cached meshes, glass, HUD, local particles, camera and sound.
- `src/level_death_race.cpp`: visible ice, warning signs and snowbanks on the existing Christmas circuit.
- `src/audio.cpp`, `game_update.cpp`, `game_net.cpp`: appended audio cues, bounded headlight pools and seated presentation.
- `assets/tuning/death_race.json`: editable, validated gameplay values; restart the match after changing them.

The host owns health, components, pickups, shields, roles, checkpoints and results. Inputs expire after a short lease and travel at 30 Hz. Vehicle snapshots run at 20 Hz, with reliable round/role/objective transitions. Clients predict driving and interpolate remote cars; prediction never grants damage, repairs or progress. Epoch, life, sequence and seat revision checks reject stale actions. Protocol 93 requires matching builds.

All added state, including pickup timers, fits one datagram. The native stress test encodes maximum tuning values and large counters in **971 bytes**, below the 1,400-byte payload limit. Cosmetics are derived locally rather than transmitted as particle messages. Vehicle and pickup meshes are cached, effects are distance culled and rate limited, and headlights use the existing graphics-quality light budget.

## Verification

```powershell
.\build.ps1 -Out build_melee_review -MaxJobs 8 -SkipOptionalMaps
.\tools\run-headless-tests.ps1 -Build build_melee_review -Label race2 -Suites death-race-test,death-race-nettest
.\tools\capture-death-race.ps1 -Build build_melee_review
.\tools\benchmark-pvp.ps1 -Build build_melee_review -Label race2-boost -Maps 35 -Mode 2 -Environment @{MW4_DEATH_RACE_PROBE='boost'}
.\run-tests.ps1 -Out build_melee_review -Suites death-race,death-race-net -Jobs 2
```

The Windows build completed successfully. Native verification on 2026-12-09:

| Suite | Passed / failed | Coverage |
| --- | --- | --- |
| Death Race rules and game integration | 70 / 0 | Nitro, drift anti-farming, wheel targeting, handling degradation, damage zones, low/high-speed crashes, recovery, shared pickups, shields, jumps, codec bounds, real seated head geometry, weapons, cover and race lifecycle |
| Death Race network | 33 / 0 | Three-player driving and Nitro; fourth-player join; real rifle, tire and launcher hits; confirmed hit markers without repeated feedback; seat swaps; authoritative deaths and repairs; rollover, pickup replication, duplicates, 15% packet loss, 25% duplicated packets, result and rematch |

The continuous driving fixture completes every checkpoint against actual map collision in **85.78 simulated seconds**, including both ramps, 76 airborne frames and a maximum 0.588-metre simulation step. It uses throttle and steering rather than teleporting across checkpoints. Separate rules tests verify all forty gates of the default two-lap race.

Fifteen native render captures cover both vehicles, rear seats, driver and gunner views, rear-window visibility, Nitro, drift, braking, punctures, rollover, jumps, pickups, ice and the circuit overview. They use the actual renderer on an inactive desktop. Screenshots use a fixed simulation step and are not frame-rate measurements.

The actual boost-scene benchmark used Intel UHD Graphics 630, 1280x720 output, an `-O1` build, 90 warmup frames and 360 measured frames, with automatic resolution scaling disabled:

| Graphics | Render scale | Average FPS | Average frame | 95th-percentile frame |
| --- | --- | --- | --- | --- |
| Medium | 100% | 36 | 27.79 ms | 36.93 ms |
| Low | 100% | 40 | 24.75 ms | 32.25 ms |
| Low | 70% | 48 | 20.67 ms | 28.00 ms |

At medium quality, gameplay update averaged 0.42 ms and GPU rendering 21.64 ms; world geometry and postprocessing dominated, with particles at 0.05 ms. Cached meshes, bounded particles and existing light budgets contain the added work, but this scene does not sustain 60 FPS on the tested integrated GPU. These are local scene measurements, not multi-PC match performance or a comparison against the previous version.

Twelve additional regression suites passed **1,408 checks**: PvP rules and UDP networking, menus, loadouts, player health, air support, gunship, anti-air, Train, Christmas, Rocket Riot and Infection Shape Shifter.

Two broader suites retain failures that also reproduce on unchanged `main` at `308a1ca`. The baseline executable was copied into an isolated test directory after verifying its build receipt against all 689 source fingerprints from that commit and checking the engine link receipt. Both builds produced the same results:

| Existing suite | Phase 2 / main result | Remaining failures |
| --- | --- | --- |
| Zombie | 198 passed, 3 failed on each | Three wave-25 soak scenarios exceed the 25 ms worst-update threshold; corpse limits and movement checks pass |
| Weapons / reload | 587 passed, 2 failed on each | M320 projectile fixture and revolver speedloader/glove contact |

These unrelated failures have not been hidden or weakened. The broad suite is therefore not entirely green, even though the Death Race and twelve other regression suites pass.

The network tests use three and then four actual localhost UDP participants. **Physical multi-computer LAN testing remains outstanding.** Human playtesting is still needed to assess the handling and latency of different PCs and networks; these automated runs are not a guarantee of bug-free play.
