# Death Race

Host a LAN lobby, choose **Death Race**, select Blue or Red, and start on **Christmas Circuit**. Use the same build on every computer. Each car has a driver and an exposed rear gunner, and both can shoot. Two solo drivers can race, and the lobby admits at most four people.

| Default control | Action |
| --- | --- |
| W / S | Accelerate / brake into reverse |
| A / D | Steer independently of weapon aim |
| Shift | Spend Nitro for extra acceleration and speed |
| Space + steering at speed | Drift |
| Space without steering | Brake |
| Mouse / left click / right click / R | Look / fire / aim / reload in either seat |
| F | Exchange driver and rear gunner seats |
| G | Send a pulse to the other car within 45 metres |
| Y | Guard the car, break an incoming hook or counter a pulse |
| H | Grapple the rival ahead as the rear gunner or a solo driver |
| O | Drop oil from either seat while driving forward |
| Backspace during a crash | Recover twice as quickly |
| Hold Backspace while nearly stopped | Return to the last checkpoint |

Both seats use the existing arsenal, selected with X, including weapon builds, sights and reload animations. Drivers steer with WASD while aiming independently with the mouse, and can shoot and reload with a rear passenger aboard. Driving does not turn their weapon aim. The visible driver holds and animates the weapon, and its hitbox follows the same seated pose. On-foot gadgets remain disabled in this mode. Countdown, death, seat exchange and crash recovery still block firing.

The cockpit has two physical hinged pedals, a stitched steering rim with metal spokes, an instrument hood, vents and switches. The accelerator depresses under forward or reverse throttle; S first presses the brake when moving forward, and Space also presses the brake. Both pedals release when input ends or the driver loses control. The steering wheel turns with the front-wheel steering input. Pedal travel is host-owned, replicated, and interpolated on remote computers.

Speedometer and tachometer needles, a digital speed readout, forward/neutral/reverse gear display, Nitro and armor bars, and brake/boost lamps follow the car's state. RPM falls on simulated gear changes and responds to throttle and Nitro. Ignition and gauge lighting turn off when the driver is dead or the vehicle is disabled. The instruments and pedals can be inspected by looking down in the driver's seat; the shooting view remains available above the dashboard.

Two laps decide the winner. Checkpoints must be crossed in order and in the forward direction. At eight minutes, the greatest validated race progress wins; equal progress uses earlier checkpoint arrival and then a deterministic alternating tie-break. A team without any connected crew forfeits after fifteen seconds.

A killed player returns after two seconds in the same seat. Killing the driver stops the car until that driver respawns. The gunner cannot bypass this by swapping seats. A destroyed car kills its crew and recovers at the last checkpoint after six seconds, with repaired components and brief protection. A disconnected driver's remaining partner can drive.

## Driving and resources

**Pursuit** helps the car behind. Each car's last valid checkpoint, lap and distance along the next section determine the gap. Drive forward to gain up to 22% extra top speed and up to five extra Nitro points per second while charging. The bonus tapers near the other car and ends on taking the lead. The leader keeps normal engine power. The HUD shows the gap in metres and the current bonus.

### Overtaking and defending

**Hot Potato.** A timed charge appears on the leading car after a randomized delay. Touch the other car to pass it. Both crews see the same 12-second countdown, with faster beeps in the last three seconds. A transfer keeps the remaining time and starts a one-second lock. Separate and make fresh contact to pass it again. Expiry empties the holder's Nitro and deals 36% of maximum hull health before shielding. A wreck cancels a carried charge.

**Grappling Hook.** When the rival is ahead on the same route within 90 metres, the hook meter shows LOCK. H pulls your car toward them for up to four seconds. Steer while being towed. The other crew can use Guard or take a sharp turn at speed to break the cable. Shields, protection, a closed crossing and splitting onto different roads prevent towing. The recharge takes 25 seconds.

**Oil Slick.** Each car starts each lap with two shared charges. Drive forward at 6 metres per second or faster and press O to leave a patch for up to 14 seconds. Allow 2.5 seconds between deployments. The first unprotected opposing car to touch the patch consumes it and slides for 1.45 seconds. Follow the steering hint to counter the slide. Wrecks and checkpoint recovery do not refill oil.

**Revenge Mode.** After a wreck the car returns with red exhaust flames, three seconds of protection and eight seconds of free Nitro. Accelerate and hold Shift to use it. Recovering manually or losing an individual crew member gives no bonus.

**Final Lap Madness.** When the first car starts its last lap, both teams get 30% more Nitro from driving and drifting. Remaining cooldowns for Nitro, hook, oil, pulse and Guard tick twice as fast. Quiet stretches between track events shrink from 16 to eight seconds. Active events keep their remaining duration. Hot Potato returns more frequently, the banner animates and the music switches to the boss score. A one-lap race starts with these rules.

### Shortcuts and moving trains

Watch for a direction and distance on the HUD. Follow the gold arrows onto the widened shoulder before the entrance. Keep accelerating and follow the cyan arrows to merge back onto the main road. The host checks the same sequence of 20 gates per lap on both paths.

| Route in lap order | Side | What to expect |
| --- | --- | --- |
| Frozen Lake | Left | Low traction across the ice |
| Timber Run | Left | Three breakable barriers and a covered passage under the first railway |
| Ridge Pass | Right | A narrow elevated lane between snowbanks |
| Rooftops | Left | A jump with a lower deck for slow approaches |
| Underworks | Left | A lit service tunnel beneath the second railway |

Two moving freight trains cross the main road. Lights, a horn and a countdown warn of approaching trains. A closed barrier holds cars without crash damage and releases them when the train clears. The two underpasses stay open.

### Other driving moves

| Move | How it works |
| --- | --- |
| Launch | Press forward during the last 0.55 seconds of the countdown and hold through green for a 1.45-second burst. Holding forward from the start misses the timing. |
| Slipstream | Follow the other car in its lane, 5–36 metres behind, for 0.9 seconds. Use the 1.9-second burst to pull alongside. The meter locks for five seconds after paying out. |
| Drift exit | Hold a controlled slide for at least 0.38 seconds. Release the brake with the throttle down to earn up to two seconds of extra speed. |
| Split gates | At gates 2, 7, 12 and 17 each lap, take the cyan left lane for a 1.85-second burst or the green right lane for 140 hull points and a repair to the worst tire. |
| Air rings | Fly through the centre of either gold ring above the ramps for 15 Nitro and a 1.6-second burst. Each ring pays once per lap. |
| Pulse | Either seat can press G within 45 metres. The other crew has 1.3 seconds to defend or get more than 55 metres away. Otherwise Nitro and bursts stop for 2.5 seconds. Steering, shooting and pursuit still work. Both seats share an 18-second cooldown. |
| Guard | Either seat can press Y for 2.4 seconds of vehicle shielding. Blocking a pulse with a shield earns a counter burst. The crew shares a 14-second cooldown. |
| Track events | After each 16-second quiet stretch, a 10-second event grants free Nitro, widens pickup collection to ten metres or launches moving cars over checkpoints. The HUD previews the next event four seconds in advance. |

Nitro starts at 60% of its 100-point capacity. Holding Shift spends 26 points per second, increases acceleration by 1.9x and raises the default speed limit from 30 to 40.5 metres per second. Depletion eases back toward normal speed. Starting a boost needs at least 15 points, and a short cooldown prevents rapid toggling. All tuning is bounded; even customized boosts remain capped at 48 metres per second.

Forward driving earns charge slowly. Controlled drifts earn more, increasing with sustained drift duration. Stationary spinning, reversing and uncontrolled rotations do not earn drift charge. Successful traveling jumps, close passes beside barriers, damaging rams, tire damage and enemy vehicle destruction also earn bounded charge. Jump rewards cannot be farmed repeatedly at the same checkpoint; near misses and collisions have cooldowns. Damaging an already punctured tire earns no further tire reward.

Each crew has its own supply at nine pickup locations, with three of each type.

| Pickup | Default effect |
| --- | --- |
| Cyan boost bottles | Add 45 Nitro, capped at capacity |
| Green repair cross | Restore 280 hull health, repair the worst tire and partially repair body zones |
| Gold shield | Reduce vehicle damage by 65% for five seconds; crew remain vulnerable |

The host starts a separate 22-second timer for each car at each location. The leader can collect a bottle and the second car can collect its own bottle immediately afterward. An item that cannot help a car remains available. Each crew sees its own remaining items on the road and minimap. A new round resets both sets of timers.

The existing ramps, narrow passages and bends remain. Pale blue road sections with warning signs have reduced traction. Visible snowbanks slow cars that stray onto the shoulder. Drivers retain limited air steering, and landing produces a suspension response, snow and audio. Severe landings cause vehicle damage. The gunner stays attached through jumps, turns and rolls.

## Vehicle combat and presentation

Each tire has 120 health and receives 75% of the weapon's damage. Bullets test the actual wheel position and steering orientation separately from the hull. A puncture deflates the tire, reduces speed and grip, and pulls toward the damaged side. Four independent body zones record front, rear, left and right damage. Worn front armor becomes more vulnerable, while rear damage reduces engine acceleration. Overall hull health remains the destruction condition.

Collision damage depends on impact severity. Gentle contact is harmless. Hard impacts rock the suspension, play impact effects and briefly disable the vehicle. Both occupants swivel around the chassis up axis and ignore on-foot blast tumbles. Repeated contact cannot apply crash damage every frame. Automatic and accelerated crash recovery preserve health, component damage and race progress. Wreck recovery restores the vehicle. Ordinary checkpoint recovery does not grant repairs.

The two original Warden and Ravager models now include independently bending panels, paint scuffs, flattened tires, wheel rotation and suspension movement. A lower driver's headrest and framed transparent rear glass open the rear view while retaining the raised swivel gunner seat. Headlights illuminate the road, rear lights brighten under braking, and boosting produces exhaust flames and sparks. Critical hull and rear damage emit smoke.

Camera FOV, wind, drift lean, acceleration movement and impact response are bounded and respect Reduce Motion. ADS attenuates the camera movement. The HUD adds an animated Nitro meter, component diagram, shield timer and short prioritized combat notices. Remote shooters receive host-confirmed vehicle hit markers. Seated operators do not play running footstep sounds.

Ten synthesized cues cover the engine, Nitro, wind, skids, tire impacts, fuse beeps, train horn, rail clatter, cable tension and splintering wood. Engine pitch follows speed and gear bands. Existing impacts, landings, explosions and pickup sounds provide the remaining feedback. No new external asset downloads are needed. See [vehicle asset provenance](../assets/death_race/README.md).

## Implementation and networking

- `src/death_race.cpp` / `.h`: driving, Nitro, components, collisions, recovery, gates and bounded state codec.
- `src/death_race_track.cpp` defines the pickup layout, per-crew collection and winter surface rules.
- `src/death_race_arcade.cpp` calculates pursuit, slipstream, drift rewards, crew abilities, event timing, split gates and ring crossings.
- `src/death_race_rush.cpp` manages Hot Potato, towing, oil, revenge and the final lap.
- `src/death_race_routes.cpp` and `src/death_race_layout.cpp` share route geometry, rail timing and surface heights between the driving simulation and map.
- `src/death_race_rush_render.cpp` and `src/death_race_rush_fx.cpp` draw the trains, gates, boards, hook, slicks and charge and handle the HUD, particles and sound.
- `src/death_race_game.cpp`: input leases, authoritative weapon/component hits, crew lifecycle and local prediction.
- `src/death_race_render.cpp`, `death_race_glass.cpp`, `death_race_effects.cpp`: cached meshes, glass, HUD, local particles, camera and sound.
- `src/death_race_cockpit.cpp` / `.h`: physical wheel and pedal transforms, instrument values, cached dashboard geometry and animated gauges.
- `src/level_death_race.cpp`: visible ice, warning signs and snowbanks on the existing Christmas circuit.
- `src/audio.cpp`, `game_update.cpp`, `game_net.cpp`: appended audio cues, bounded headlight pools and seated presentation.
- `assets/tuning/death_race.json`: editable, validated gameplay values; restart the match after changing them.

The host owns health, components, pickups, shields, roles, checkpoints, crew actions and results. Inputs expire after a short lease and travel at 30 Hz. Vehicle snapshots run at 20 Hz, with reliable round, role and objective transitions. Clients predict driving and interpolate remote cars. Prediction never grants damage, repairs or progress. Epoch, life, sequence and seat revision checks reject stale actions. Protocol 96 adds a fixed-width suffix in `src/death_race_wire.cpp` for the new race state and four oil patches. Every PC in the lobby needs the same build.

The native stress test encodes maximum tuning values, large counters, crew timers and pickup clocks in **1,250 bytes**, below the 1,400-byte payload limit. Clients derive track events and train positions from the host's race clock. The renderer caches meshes and limits distant effects.

## Verification

The circuit update passed **180 gameplay and integration checks** and **62 localhost UDP checks**. Three and four players exercised the host and client paths. The tests cover action ownership, simultaneous oil requests, skid replication, hook and Guard, Hot Potato transfers and expiry, train stops, branch entry, revenge, the final lap and rematch cleanup. Physical multi-PC LAN play remains unverified.

Two scripted cars completed a race against actual map collision in 167.92 seconds. They reached gates 38 and 40, with five Hot Potato detonations. The final lap began at 84.62 seconds. The test encoded and decoded race state every 200 milliseconds.

Each branch test starts 45 metres before the entrance in the center of the main road at 30 m/s. The driver steers onto the branch under full throttle and continues three metres beyond the exit. All five completed without an impact or missed gate. Savings below compare each drive with covering the corresponding main-road distance at 30 m/s. Nitro, traffic and player steering will change those times.

| Route | Test drive | Time saved |
| --- | ---: | ---: |
| Frozen Lake | 6.94 s | 2.48 s |
| Timber Run | 7.62 s | 3.04 s |
| Ridge Pass | 8.50 s | 3.40 s |
| Rooftops | 8.90 s | 3.15 s |
| Underworks | 9.52 s | 3.69 s |

Both covered routes cleared moving trains while the main crossings were closed. Separate checks drove into each barrier at speed and resumed under throttle after it opened.

The other seven suites passed 1,161 checks across PvP rules, PvP networking, Infection Shape Shifter, menus, the Christmas world and campaign, and RPG behavior.

The freight crossing benchmark averaged 17.85 ms per frame with a 19.85 ms 95th percentile at 1280×720, quality 1, on Intel UHD Graphics 730. This local scene used 90 warmup frames and 360 measured frames. It does not measure LAN latency.

```powershell
.\build.ps1 -Out build_madness_review -MaxJobs 8 -SkipOptionalMaps
.\tools\run-headless-tests.ps1 -Build build_madness_review -Label release -Suites death-race-test,death-race-nettest
.\tools\run-headless-tests.ps1 -Build build_madness_review -Label regression -Suites pvptest,pvp-nettest,infection-shifter-test,menu-test,christmas-world-test,christmas-test,rpg-test
.\tools\capture-death-race.ps1 -Build build_madness_review -Only freight,grapple,oil,potato,revenge,timber,ice-lake,ridge,rooftop,subway,madness
.\tools\benchmark-pvp.ps1 -Build build_madness_review -Label madness -Maps 35 -Quality 1 -Scale 1 -Mode 2 -Environment @{MW4_DEATH_RACE_PROBE='freight'}
```

### Previous comeback update

The comeback update passed 124 native gameplay and integration checks and 48 localhost UDP checks with three and four players. Network coverage includes independent pickup clocks, a pulse sent by a remote gunner, a guard from the other car, a successful jam, role swaps, packet loss and duplicates, rematch reset and a timed launch by a remote driver. Physical multi-PC play remains unverified.

Two reproducible driving checks use full throttle on the straight. From 30 metres behind, the gap fell to 23.82 metres after three seconds. With 2.9 seconds of Nitro input the trailing car passed and finished 6.19 metres ahead. With both tanks empty, a slipstream and lane change turned a 15-metre deficit into a 4.81-metre lead without contact. A separate continuous drive cleared all 20 checkpoints against actual level collision. These are controlled scenarios. Results in human matches depend on steering, damage and timing.

The regression run passed 500 PvP rules checks, 172 PvP network checks, 92 Infection Shape Shifter checks, 88 menu checks and 27 RPG checks.

The split-gate render benchmark averaged 15.40 ms per frame with a 17.35 ms 95th percentile on Intel UHD Graphics 730 at 1280×720, quality 1. This used the local render fixture, 90 warmup frames and 360 measured frames. Network play and other hardware can have different frame times.

```powershell
.\build.ps1 -Out build_race_review -MaxJobs 8 -SkipOptionalMaps
.\tools\run-headless-tests.ps1 -Build build_race_review -Label race -Suites death-race-test,death-race-nettest
.\tools\capture-death-race.ps1 -Build build_race_review -Only launch,pursuit,fork,ring,pulse,rollover,gunner
.\tools\benchmark-pvp.ps1 -Build build_race_review -Label comeback -Maps 35 -Quality 1 -Scale 1 -Mode 2 -Environment @{MW4_DEATH_RACE_PROBE='fork'}
```

### Earlier releases

The driver/cockpit follow-up was rebuilt and tested on 2026-12-09. Death Race rules/game integration passed **81 checks** and the three/four-player localhost UDP suite passed **39 checks**. Added coverage exercises a host driver firing with a rear passenger, a remote driver steering and firing without rotating weapon aim, reloading while accelerating, actual launcher impacts, pedal replication, gauge values and seated weapon/head geometry. All **852** rerun PvP rules, PvP UDP, Infection Shape Shifter and menu checks passed. Health assertions account for the existing three-decimal network encoding after fractional explosion damage.

The new geometry and instrument logic live in `death_race_cockpit.cpp`; no external assets are needed. Pedals and the wheel animate from driving input; character hands use the existing weapon grip and reload poses. The driver's vehicle HUD sits at the right of the screen to keep the lower cockpit instruments visible.

Six native scenes were captured and inspected: driver, rear gunner, both vehicles from outside, accelerating cockpit, braking cockpit and the pedal footwell. The cockpit scenes use the actual seated player camera. Final pedal clearance and HUD fitting changes were rebuilt and recaptured; all 81 rules/integration checks still pass.

The final medium-quality boost benchmark on Intel UHD 630 at 1280x720 measured **31.39 ms average (32 FPS), 38.43 ms p95**, with 0.293 ms gameplay update and 24.07 ms GPU time. This now includes the driver's visible weapon (1.18 ms GPU viewmodel cost); the earlier Phase 2 scene hid it. The integrated-GPU scene remains below 60 FPS. Physical multi-PC LAN testing was unavailable.

```powershell
.\build.ps1 -Out build_melee_review -MaxJobs 8 -SkipOptionalMaps
.\tools\run-headless-tests.ps1 -Build build_melee_review -Label cockpit -Suites death-race-test,death-race-nettest
.\tools\capture-death-race.ps1 -Build build_melee_review
.\tools\benchmark-pvp.ps1 -Build build_melee_review -Label race2-boost -Maps 35 -Mode 2 -Environment @{MW4_DEATH_RACE_PROBE='boost'}
.\run-tests.ps1 -Out build_melee_review -Suites death-race,death-race-net -Jobs 2
```

The Windows build completed successfully. Phase 2 verification before the driver/cockpit follow-up on 2026-12-09:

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
