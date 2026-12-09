# Death Race

Host a LAN lobby, select **Death Race**, choose Blue or Red, and start on **Christmas Circuit**. Use the same build on every computer. The mode is intended for three or four people; two people can also race as solo drivers. Each car has two seats and the lobby admits at most four players.

| Control | Action |
| --- | --- |
| W / S | Accelerate / brake into reverse |
| A / D | Steer independently of weapon aim |
| Space | Handbrake |
| Mouse / right click / R | Existing aim, sights and reload |
| F | Exchange driver and rear gunner seats |
| Hold Backspace while nearly stopped | Return to the last checkpoint |

The rear gunner uses the existing arsenal, selected with X, including weapon builds, sights and normal reloads. A solo driver can drive and shoot together. A paired driver operates the car while their partner shoots. Airborne gadgets and on-foot equipment are unavailable during the race.

Two laps decide the winner. Every checkpoint must be crossed in order and in the forward direction. At the eight-minute deadline, the team with the greatest validated progress wins; equal progress uses earlier checkpoint arrival and then a deterministic alternating tie-break. A team without any connected crew forfeits after fifteen seconds.

A killed player automatically returns after two seconds, in the same seat. Killing the driver stops that car until the driver respawns. A living gunner cannot bypass a driver's death by swapping seats. Destroying a car kills its crew and starts a six-second recovery at the last checkpoint, followed by brief protection. A disconnected driver's remaining partner can become the driver.

`assets/tuning/death_race.json` configures laps, duration, armor, recovery delay and vehicle handling. The host sends the effective handling values to peers. Reload the match after changing tuning.

## Implementation

- The existing Frostlight Valley scenery is adapted into a continuous circuit. The original Christmas and Infection layouts retain their original trees, buildings, freight and lantern positions.
- Warden and Ravager are separate cached 3D meshes with different body panels, cabins, lamps, roll cages, armor and rear platforms. Wheels animate with distance and steering. The rear chair follows the gunner's aim. They are modeled from the two concept references in `assets/death_race/concepts`.
- Existing operator meshes retain gun aiming, firing and reload poses while using a seated lower body. Vehicle seats own player positions, including host damage positions; owner movement packets cannot leave a damageable body elsewhere.
- Vehicle simulation, gates, roles, health and results belong to the host. Continuous driving intent has a short expiry and uses unreliable updates. Seat changes and weapon requests use the existing reliable transport. Epoch, life, sequence and seat revision checks reject stale actions.
- Snapshots run at 20 Hz; clients predict their own driving and interpolate the other car. Visual prediction never awards checkpoints, damage or wins.
- Existing player health, kills, protection, respawns, weapons and post-match flow are reused. Car armor receives validated bullet volleys and authoritative explosions.

## Verification commands

```powershell
.\build.ps1 -Out build_melee_review -MaxJobs 8 -SkipOptionalMaps
.\tools\run-headless-tests.ps1 -Build build_melee_review -Label death-race -Suites death-race-test,death-race-nettest
.\tools\capture-death-race.ps1 -Build build_melee_review
.\run-tests.ps1 -Out build_melee_review -Suites death-race,death-race-net -Jobs 2
```

## Verified on 2026-12-09

The Windows development build completed successfully. Both Death Race suites are registered in `--alltests` and the standard CI runner. The native test runs completed with these results:

| Suite | Passed / failed | Coverage |
| --- | --- | --- |
| Death Race rules and game integration | 40 / 0 | Ordered checkpoints, two-lap victory, physical circuit clearance, continuous driving, jumps, seats, shooting, cover, deaths, respawns, recovery, timeout and cleanup |
| Death Race network | 22 / 0 | Three players, fourth-player join, real rifle and launcher fire, moving seat hitboxes, F swaps, authoritative deaths and recovery, 15% packet loss, 25% duplicates, synchronized result and clean rematch |
| Existing PvP | 500 / 0 | Match rules, Evolution and weapon regressions |
| Existing PvP network | 172 / 0 | Existing weapon presentation, combat and lifecycle over UDP |
| Menu / loadouts | 88 / 0; 73 / 0 | Mode/map availability and equipment policies |
| Player health | 41 / 0 | Existing vitals and respawn behavior |
| Air support / gunship / anti-air | 71 / 0; 107 / 0; 63 / 0 | Existing gadget regressions |
| Train / Christmas / Rocket Riot | 66 / 0; 90 / 0; 45 / 0 | Existing mode regressions |
| Infection Shape Shifter | 92 / 0 | Existing infected multiplayer behavior |

The continuous driving fixture completed all twenty gates against the actual map collision in 85.78 simulated seconds, with 76 airborne frames and a maximum 0.588-metre step. It drives with throttle and steering rather than teleporting between checkpoints. The separate rules fixture verifies all forty gates of the default two-lap race. A stale numeric weapon reference in the existing Evolution test was replaced with `W_M320`, so it tests the intended launcher after earlier weapon-registry changes.

Six native render captures were inspected: both vehicle designs, the rear seats, driver view, gunner view and circuit overview. They show the actual integrated meshes, occupants and race HUD.

The network fixture uses three and then four actual localhost UDP participants. It is not a physical multi-computer LAN test. The build directory retains per-suite logs and manifests with the tested engine hash. Render captures use the actual renderer on a private desktop and do not measure interactive frame rate. Human playtesting on separate PCs remains necessary to assess handling and latency on a real LAN.
