# Death Race

Host a LAN lobby, choose **Death Race**, select Blue or Red, and start on **Christmas Circuit** or **Sunscorch Canyon** (the host picks the map). Use the same build on every computer. Each car has a driver and an exposed rear gunner, and both can shoot. Two solo drivers can race, and the lobby admits at most four people. Bots fill empty seats when the bot count allows it: they drive a pure-pursuit line, brake for bends, back out when wedged and fire bursts from the rear seat.

| Default control | Action |
| --- | --- |
| W / S | Accelerate / brake into reverse |
| A / D | Steer independently of weapon aim |
| Shift | Spend Nitro for extra acceleration and speed |
| Space + steering at speed | Drift |
| Space without steering | Brake |
| Mouse / left click / right click / R | Look / fire / aim / reload in either seat |
| F (VEHICLE: SWAP SEAT, rebindable) | Exchange driver and rear gunner seats |
| G | Send a pulse to the other car within 45 metres |
| Y | Guard the car, break an incoming hook or counter a pulse |
| H (FOREGRIP / VEHICLE HOOK binding) | Grapple the rival ahead as the rear gunner or a solo driver |
| O (VEHICLE: DROP OIL, rebindable) | Drop oil from either seat while driving forward |
| V (MELEE / VEHICLE CAMERA binding) | Toggle chase camera (first person is the default) |
| Hold middle mouse (SQUAD PING / VEHICLE LOOK BACK binding) | Look back while held, in either camera; squad ping is suppressed while seated |
| Hold Backspace 0.8 s while slow or rolled (VEHICLE: RESET / RECOVER, rebindable) | Fair reset onto the road (see Recovery) |

Both seats use the existing arsenal, selected with X, including weapon builds, sights and reload animations. Drivers steer with WASD while aiming independently with the mouse, and can shoot and reload with a rear passenger aboard. Driving does not turn their weapon aim. The visible driver holds and animates the weapon, and its hitbox follows the same seated pose. On-foot gadgets remain disabled in this mode. Countdown, death, seat exchange and crash recovery still block firing.

**Fair start.** Weapons stay locked for each car until **eight seconds of racing have passed and that car has passed gate 2**, whichever is later. The HUD counts the lock down, then shows "WEAPONS LIVE AT GATE 2" if the gates are the hold-up. Spawn protection lasts the same eight seconds, and the host damage path enforces the lock as well: a locked car can neither deal nor take weapon damage, so nobody can be wrecked off the line. Driving, Nitro, the launch burst and crew abilities work from green.

**Camera.** First person is the default, from the seated eye (driver 2.00 m, gunner 2.65 m in car space). The driver keeps their own roof and headrest in view; the gunner sees over the roof. **V** (the melee binding) toggles a smoothed chase camera behind and above the car; holding **middle mouse** (the ping binding; squad ping is suppressed while seated) flips the view 180 degrees in either mode. The chase camera collides with world geometry: it pulls in fast in front of walls behind the car (1.2 m minimum) and eases back out slowly, in look-back too. All vehicle keys are rebindable in Settings > Controls and prompts show the bound key. The camera is local and cosmetic: aim and shots always use the seated eye, and the trigger is locked while looking back (no ammo or rocket is spent).

The cockpit has two physical hinged pedals, a stitched steering rim with metal spokes, an instrument hood, vents and switches. The accelerator depresses under forward or reverse throttle; S first presses the brake when moving forward, and Space also presses the brake. Both pedals release when input ends or the driver loses control. The steering wheel turns with the front-wheel steering input. Pedal travel is host-owned, replicated, and interpolated on remote computers.

Speedometer and tachometer needles, a digital speed readout, forward/neutral/reverse gear display, Nitro and armor bars, and brake/boost lamps follow the car's state. RPM falls on simulated gear changes and responds to throttle and Nitro. Ignition and gauge lighting turn off when the driver is dead or the vehicle is disabled. The instruments and pedals can be inspected by looking down in the driver's seat; the shooting view remains available above the dashboard.

Two laps decide the winner. Checkpoints must be crossed in order and in the forward direction, but the credit is forgiving: the gate radius is wide, a branch checkpoint credits its gate from the branch road, and crossing the following gate automatically credits a missed one instead of freezing progress. A light pillar and an arrow over your car always point at the next gate, and the HUD shows its distance, a wrong-way or missed-gate warning, and the reset prompt/cooldown when you are stuck. At eight minutes, the greatest validated race progress wins; equal progress uses earlier checkpoint arrival and then a deterministic alternating tie-break. A team without any connected crew forfeits after fifteen seconds.

A killed player returns after two seconds in the same seat. Killing the driver leaves the car coasting to a stop under drag (it earns no gate credit driverless); the gunner may swap into the driver seat after the driver has been dead for one second. A destroyed car kills its crew and recovers at the last checkpoint after **five seconds**, with repaired components, three seconds of protection and Revenge Mode. A disconnected driver's remaining partner can drive.

### Recovery

Hold **Backspace for 0.8 seconds** while travelling under 8 m/s (or while rolled) for a fair reset: the car is placed back on the road in its own lane at no more than its current validated progress and at least 15 metres before the next gate, already rolling at 12 m/s with 2.5 seconds of protection. A reset can therefore never gain progress, skip a gate, or grant repairs, oil or rockets, and it has a **ten-second cooldown** shown on the HUD. Straying off the paved edge onto the 2.5-metre packed-snow shoulder slows the car with drag before the snowbank stops it, so most excursions recover by steering back rather than resetting.

## Sunscorch Canyon

The second circuit is an S-bending desert loop with the same lap rules, gates, pickups, boost pads and crew abilities. Its five side roads are Salt Flat (left, low grip), Old Trestle (left, wooden barriers), Mesa Ledge (right, elevated), Gorge Jump (left) and Mine Shaft (left). One ore train crosses the main road.

**Living sandstorm.** A 320 metre wall of sand travels the lap at 14 m/s. Inside it the air turns thick and Nitro charges 7 points per second faster. Its position comes from the race clock, so every PC sees the same storm; the minimap and a "STORM FRONT" badge show it coming.

**Shootable traps.** Three red targets stand beside the main road: a rockslide, a water tower and a dynamite charge. After weapons are live, either seat can set one off with bullets or a rocket. One second of warning, then six seconds of hazard: rocks (14% hull, heavy slowdown), flooded road (a skid), or a blast (10% hull, two seconds of Nitro jam). A trap hits each car once per activation, including the crew that fired it, and re-arms when the leader starts a new lap. Cars on a side road are safe.

## Race stats

The finish screen compares top speed, best lap, damage dealt, hits landed and overtakes for both crews. The host counts them.

## Driving and resources

**Pursuit** helps the car behind. Each car's last valid checkpoint, lap and distance along the next section determine the gap. Drive forward to gain up to 22% extra top speed and up to five extra Nitro points per second while charging. The bonus tapers near the other car and ends on taking the lead. The leader keeps normal engine power. The HUD shows the gap in metres and the current bonus.

### Overtaking and defending

**Hot Potato.** A timed charge appears on the leading car after a randomized delay. Touch the other car to pass it. Both crews see the same 12-second countdown, with faster beeps in the last three seconds. A transfer keeps the remaining time and starts a one-second lock. Separate and make fresh contact to pass it again. Expiry empties the holder's Nitro and deals **18% of maximum hull health** (252 of the default 1,400) before shielding. A wreck cancels a carried charge.

**Grappling Hook.** When the rival is ahead on the same route within 90 metres, the hook meter shows LOCK. H pulls your car toward them for up to four seconds. Steer while being towed. The other crew can use Guard or take a sharp turn at speed to break the cable. Shields, protection, a closed crossing and splitting onto different roads prevent towing. The recharge takes 25 seconds.

**Oil Slick.** Each car starts each lap with two shared charges. Drive forward at 6 metres per second or faster and press O to leave a patch for up to 14 seconds. Allow 2.5 seconds between deployments. The first unprotected opposing car to touch the patch consumes it and slides for 1.45 seconds. Follow the steering hint to counter the slide. Wrecks and fair resets do not refill oil.

**Revenge Mode.** After a wreck the car returns with red exhaust flames, three seconds of protection and eight seconds of free Nitro. Accelerate and hold Shift to use it. A fair reset or losing an individual crew member gives no bonus.

**Final Lap Madness.** When the first car starts its last lap, both teams get 30% more Nitro from driving and drifting. Remaining cooldowns for Nitro, hook, oil, pulse and Guard tick twice as fast. Quiet stretches between track events shrink from 16 to eight seconds. Active events keep their remaining duration. Hot Potato returns more frequently, the banner animates and the music switches to the boss score. A one-lap race starts with these rules.

### Shortcuts and moving trains

Watch for a direction and distance on the HUD; floating arrows mark the branch lane from 180 metres out. Follow the gold arrows onto the widened shoulder before the entrance. Entry is forgiving: committing to the branch side anywhere in the first 30 metres past the mouth counts, rejoining the branch corridor later counts too, and a missed gate never locks a branch. Keep accelerating and follow the cyan arrows to merge back onto the main road; driving back on the main road for over a second ends the branch cleanly. The host checks the same sequence of 20 gates per lap on both paths.

A shortcut is a small edge, not a requirement: branch driving raises the top speed by **12%** (33.6 m/s at default tuning) with no extra acceleration, and a clean scripted shortcut saves roughly 0.6–2.1 seconds depending on the route (see Verification). The main road pays too: four teal **boost pads** opposite the branch side grant a 1.25-second burst when crossed in their lane.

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

The existing ramps, narrow passages and bends remain. Pale blue road sections with warning signs have reduced traction. White edge lines and the packed-snow shoulder make the road boundary readable at speed, painted red chevrons warn before both bends and the narrow section, and seven edge chicanes (jersey barriers with crates, alternating sides) punish using the full road width on the straights while leaving the normal driving lanes clear. Drivers retain limited air steering, and landing produces a suspension response, snow and audio. Severe landings cause vehicle damage. The gunner stays attached through jumps, turns and rolls.

## Vehicle combat and presentation

Weapon damage against the car is scaled so shooting supports the race instead of replacing it. **Bullets deal 55% of their damage to hull and body zones.** Each tire has 120 health and receives **50% of the weapon's damage** in total; bullets test the actual wheel position and steering orientation separately from the hull. **One blast can deal at most 320 hull damage and 45 tire damage**, blast tire hits add no extra hull spill, and seated crew take **half blast damage**. When the cars are more than 80 metres apart, bullet and blast damage from the trailing car is raised 15% and from the leader shooting back is cut 15%. Crash and Hot Potato damage are not gap-scaled. A puncture deflates the tire, reduces speed and grip, and pulls toward the damaged side. Four independent body zones record front, rear, left and right damage. Worn front armor becomes more vulnerable, while rear damage reduces engine acceleration. Overall hull health remains the destruction condition.

**Launchers are limited to two rockets per car per lap**, shared by both seats and refilled when that car crosses into a new lap. The host enforces the budget, so a third rocket in the same lap is rejected even from a remote client.

Collision damage depends on impact severity. Gentle contact is harmless. Hard impacts rock the suspension, play impact effects and briefly disable the vehicle. Both occupants swivel around the chassis up axis and ignore on-foot blast tumbles. Repeated contact cannot apply crash damage every frame. Automatic crash recovery and the fair reset preserve health, component damage and race progress; neither grants repairs. Wreck recovery restores the vehicle.

The two original Warden and Ravager models now include independently bending panels, paint scuffs, flattened tires, wheel rotation and suspension movement. A lower driver's headrest and framed transparent rear glass open the rear view while retaining the raised swivel gunner seat. Headlights illuminate the road, rear lights brighten under braking, and boosting produces exhaust flames and sparks. Critical hull and rear damage emit smoke.

Camera FOV, wind, drift lean, acceleration movement and impact response are bounded and respect Reduce Motion. ADS attenuates the camera movement. The HUD adds an animated Nitro meter, component diagram, shield timer and short prioritized combat notices. Remote shooters receive host-confirmed vehicle hit markers. Seated operators do not play running footstep sounds.

Ten synthesized cues cover the engine, Nitro, wind, skids, tire impacts, fuse beeps, train horn, rail clatter, cable tension and splintering wood. Engine pitch follows speed and gear bands. Existing impacts, landings, explosions and pickup sounds provide the remaining feedback. No new external asset downloads are needed. See [vehicle asset provenance](../assets/death_race/README.md).

## Implementation and networking

- `src/death_race.cpp` / `.h`: driving, Nitro, components, collisions, recovery, gates and stats.
- `src/death_race_circuit.cpp` / `.h`: everything that differs between the two maps. The active circuit is chosen from the map id.
- `src/death_race_hazards.cpp` / `.h`: sandstorm and traps.
- `src/death_race_track.cpp` defines the pickup layout, per-crew collection and winter surface rules.
- `src/death_race_arcade.cpp` calculates pursuit, slipstream, drift rewards, crew abilities, event timing, split gates and ring crossings.
- `src/death_race_rush.cpp` manages Hot Potato, towing, oil, revenge, the final lap, next-gate guidance, the fair reset and main-road boost pads.
- `src/death_race_routes.cpp` and `src/death_race_layout.cpp` share route geometry, rail timing and surface heights between the driving simulation and map; route driving also owns the soft shoulder and forgiving branch entry/exit.
- `src/death_race_rush_render.cpp` and `src/death_race_rush_fx.cpp` draw the trains, gates, boards, hook, slicks and charge and handle the HUD, particles and sound.
- `src/death_race_game.cpp`: input leases, authoritative weapon/component hits, crew lifecycle and local prediction.
- `src/death_race_models.cpp` (car meshes), `death_race_render.cpp`, `death_race_hud.cpp`, `death_race_glass.cpp`, `death_race_effects.cpp`: drawing, HUD, particles, camera and sound.
- `src/level_death_race.cpp` also builds the shared road; `src/level_death_race_canyon.cpp` adds the desert scenery.
- `src/death_race_cockpit.cpp` / `.h`: physical wheel and pedal transforms, instrument values, cached dashboard geometry, animated gauges, the shared seated eye heights and the local first-person/chase/look-back camera state.
- `src/level_death_race.cpp`: visible ice, warning signs, snowbanks, edge lines and soft shoulders, edge chicanes, painted chevrons and boost pads on the existing Christmas circuit.
- `src/audio.cpp`, `game_update.cpp`, `game_net.cpp`: appended audio cues, bounded headlight pools and seated presentation.
- `assets/tuning/death_race.json`: editable, validated gameplay values; restart the match after changing them.

The whole game is at network protocol 107; every PC needs the same build. Trap state and race stats ride the circuit suffix, encoded in `src/death_race_wire.cpp` with the rest of the snapshot.

The host owns health, components, pickups, shields, roles, checkpoints, crew actions, the launcher budget and results. Inputs expire after a short lease and travel at 30 Hz. Vehicle snapshots run at 20 Hz, with reliable round, role and objective transitions. Clients predict driving and interpolate remote cars. Prediction never grants damage, repairs or progress. Epoch, life, sequence and seat revision checks reject stale actions. Protocol 96 adds a fixed-width suffix in `src/death_race_wire.cpp` for the new race state and four oil patches. The fair-start lock needs no new wire fields (race time, gates and protection already replicate). Since protocol 98 the suffix also carries each car's launcher ammo and fair-reset cooldown (97 chars, was 91), so clients show the real ROCKETS n/2 badge (red at zero) and reset countdown instead of guessing; the host still rejects extra remote rockets. Every PC in the lobby needs the same build.

The native stress test encodes maximum tuning values, large counters, crew timers and pickup clocks below the 1,400-byte payload limit (the circuit suffix grew by six chars in protocol 98). Clients derive track events and train positions from the host's race clock. The renderer caches meshes and limits distant effects.

## Verification

### Fair-start and recovery overhaul

The test suites were updated for the overhaul rather than weakened: fixtures that shoot a car now start past the fair-start lock explicitly, the dead-driver checks assert coasting instead of a frozen car, wreck timing uses the five-second respawn, tire checks use the 0.5 bullet-to-tire scale, and the branch drives assert the smaller +12% shortcut saving. New checks cover weapons locked at green and live only after eight seconds **and** gate 2, bullet hull scaling (×0.55), blast caps (320 hull / 45 tire, half crew blast), gap-scaled weapon damage, Hot Potato at 18%, the two-rocket launcher budget and its lap refill, gate auto-credit and branch checkpoint credit, late/corridor branch entry, fair-reset placement/cooldown/no-progress-gain, wrong-way and missed-gate guidance, boost pads, the +12% shortcut cap, seat eye heights, the V chase camera and held look-back, and swapping after one second with a dead driver. The network suite additionally checks the lock and protection replicating at green, blast-capped remote launcher hits, the host launcher budget after two remote rockets, coasting replication, and the lock returning on rematch.

Headless verification for this change compiled the simulation files (`death_race.cpp`, arcade, rush, routes, track, wire, plus the cockpit eye/view section) with the real `death_race_rush_test.cpp`, `testBranches`, and the arcade/overhaul/main-flow portions of `death_race_test.cpp` extracted verbatim: **59 rush checks, 11 branch checks and 182 of 183 main-flow checks passed**; the one failure is the tuning-JSON parser, which the headless harness stubs out, and the audio checks ran against a stub bank. The full Windows game/network suites and physical multi-PC LAN play still need a run on the game build; the counts below are from the previous circuit update.

Each branch test starts 45 metres before the entrance in the center of the main road at 30 m/s. The driver steers onto the branch under full throttle and continues three metres beyond the exit. All five completed without an impact or missed gate in the headless run. Savings below compare each drive with covering the corresponding main-road distance at 30 m/s, and now reflect the +12% branch top-speed edge. Nitro, traffic and player steering will change those times.

| Route | Test drive | Time saved |
| --- | ---: | ---: |
| Frozen Lake | 8.80 s | 0.62 s |
| Timber Run | 9.80 s | 0.86 s |
| Ridge Pass | 9.84 s | 2.06 s |
| Rooftops | 11.20 s | 0.85 s |
| Underworks | 12.10 s | 1.11 s |

### Previous circuit update

The circuit update passed **180 gameplay and integration checks** and **62 localhost UDP checks**. Three and four players exercised the host and client paths. The tests cover action ownership, simultaneous oil requests, skid replication, hook and Guard, Hot Potato transfers and expiry, train stops, branch entry, revenge, the final lap and rematch cleanup. Physical multi-PC LAN play remains unverified.

Two scripted cars completed a race against actual map collision in 167.92 seconds. They reached gates 38 and 40, with five Hot Potato detonations. The final lap began at 84.62 seconds. The test encoded and decoded race state every 200 milliseconds.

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
