# Rocket Riot

Choose **ROCKET RIOT** from the main menu. The mode selects its dedicated
**BLAST FOUNDRY** arena. Play with offline bots, or host/join the existing LAN
lobby. Selecting the mode offline starts with at least three bots unless you
change that setting afterward. At least two spawned, connected participants
are needed for the match and event clocks to run; bots count.

## Winning the round

This is a free-for-all elimination match. The player with the **most kills
after five minutes (300 seconds)** wins. Each enemy elimination adds one kill
and one displayed point. There is no zone-control score or early score target.
Suicides and environmental deaths do not award kills or remove earned kills.

A tie for first starts overtime. Play continues until there is one connected
kill leader; deaths and accuracy never break a tie. If fewer than two spawned,
connected participants remain, the match and event clocks pause, while deaths
still finish their respawn delay. Active event effects pause too. A rematch
resets kills, projectiles and cover and starts a fresh event shuffle.

## Weapons, movement and controls

Every player uses the existing **RPG-7 rocket launcher**, including its mesh,
animations, powered rocket flight, smoke trail and backblast. Its single round
must be reloaded after each shot, but reserve ammunition replenishes continuously.
Rocket Riot reloads **three times as fast** as the stock 3.4-second RPG reload:
about **1.13 seconds**, with the normal reload animation accelerated to match.
Other weapons, attachments, melee attacks, gadgets, perks and killstreaks are
disabled in this mode. Their saved selections remain available in other modes.

Use the normal, rebindable controls:

| Default control | Action |
| --- | --- |
| W A S D / mouse | Move / look |
| Space | Jump |
| Left mouse button | Fire the launcher |
| Right mouse button | Aim down sights |
| R | Reload |
| Shift | Sprint |
| Ctrl / C | Crouch |
| Tab | Scoreboard |

Aim at the ground near your feet and fire to **rocket jump**. Adjust your
movement in the air to reach a roof or escape an incoming rocket. Direct impacts
detonate immediately; there is no minimum arming distance in Rocket Riot.
Blast displacement respects walls and the normal player capsule, including
ceilings. Horizontal and upward speeds are bounded. Landing damage is disabled
in this mode, and every rooftop also has a walkable ramp route.

Normal explosions reach **9 metres**, 2.5 times smaller than the previous
22.5-metre Riot radius, with linear distance falloff. Maximum damage remains
**260 against opponents** and **12 against the shooter**, before normal armor
handling. Against an unarmored opponent at 100 health, an unobstructed blast is
lethal within about **5.54 metres** of the torso. Solid cover shields both
damage and knockback.
Ordinary health regeneration remains available after avoiding damage; repeated
self-blasts can still kill. Respawn is automatic after **two seconds**, with
**1.25 seconds** of spawn protection. Firing ends that protection.

These reload, blast and ammunition changes apply only to Rocket Riot. The RPG
and other launchers retain their existing behavior in other modes.

## Arena events

The first event warning starts after **12 seconds** of active match time.
Every event has a **three-second warning**, **18 active seconds**, and a
**six-second recovery gap** before the next warning. Each shuffled bag contains
all ten events once. All players receive the same event and countdown, including
players joining mid-round. Events continue during overtime.

| Event | Effect |
| --- | --- |
| Blackout | The arena and sky go dark; nearby explosions briefly light the surroundings. Lighting fades into and out of darkness. |
| Low Gravity | Higher jumps and slower falls, with normal wall and ceiling collisions. |
| Speed Demon | Movement speed doubles. |
| Earthquake | Grounded players experience camera shake and bounded sideways instability. |
| Reverse Controls | Forward/backward and left/right movement swap; mouse aim stays normal. |
| Bouncy World | Landing triggers another hop when there is enough headroom. |
| Double Explosions | New RPG shots have an **18-metre** blast radius; damage values stay unchanged. |
| Rocket Rain | Warning circles precede falling environmental rockets. These can kill players and break cover, but grant nobody a kill. |
| Slow Motion | Movement speed is halved. |
| Instant Reload | Rockets chamber immediately, with a **0.18-second minimum firing interval** instead of an unlimited firing rate. |

Rocket Rain avoids freshly protected spawns and uses a bounded number of marked
targets. Its damage is resolved by the host, like player-fired rockets. Ordinary
reload and movement rules return when an event ends. Event effects are restricted
to Rocket Riot and end when the match finishes.

## Blast Foundry

The original 56-by-56-metre industrial arena has two opposing 3.5-metre roofs,
four wide ramps, sixteen spawn candidates and sixteen destructible wooden
crates/barricades. Ground routes and rooftop sightlines encourage movement
between heights. Rocket jumps provide shortcuts; ramps keep rooftops reachable without
advanced movement.

Wooden cover visibly breaks before disappearing, opening lines of fire and
movement routes. An explosion tests player exposure against intact cover before
applying its destruction, so a shielding barricade protects against the hit
that destroys it. The structural roofs, ramps and perimeter remain solid.
Debris is visual only and cannot trap players. Cover is rebuilt for a rematch.
The map can also be explored in Practice; other competitive modes keep their
own compatible maps. No downloaded assets are required for Blast Foundry.

## Networking and implementation

Rocket Riot appends mode ID **13** and map ID **28** without renumbering existing
modes or maps. All LAN participants need **protocol 44** and the same updated
build; earlier builds do not understand these event rules. The mode reuses the
existing lobby, player snapshots, reliable UDP transport, host-simulated
throwables, damage/health messages, respawns, scoreboard and rematch flow.

The host owns kill scoring, event scheduling, results, projectile impacts, health,
knockback and cover damage. Raw peer hit reports cannot issue Rocket Riot
damage; a valid launcher projectile must be simulated by the host. Reload and
shot cadence, projectile deduplication and spawn protection remain enforced.
The bounded `PV ... RR 1` snapshot extension retains waiting and overtime state;
its old zone fields remain neutral for wire-layout compatibility. Existing `PH`
messages carry authoritative health. Authenticated `REVT` messages carry the
match epoch, seed, event serial, timing and bounded Rocket Rain targets. Clients
reject malformed data, stale epochs and clock regressions. Client-originated
event schedules cannot override the host. Periodic heartbeats recover event state
for late joins; clients stop applying event effects if that synchronization expires.

Targeted reliable `RI` messages identify the match, throwable epoch, projectile,
victim and life before applying a bounded impulse. Per-life projectile IDs
prevent duplicate launches. `RCV 1` cover messages carry monotonically increasing
piece sequences and nonincreasing health; stale messages cannot repair or
re-destroy cover. Periodic host baselines recover cover state for late joins.
Neither damage nor loot is inferred from visual explosion effects.

Cover meshes are cached and rebuilt when a visual damage stage changes.
Destroyed pieces keep stable collider indices and disable their collision
flags; they are not removed from the collider vector mid-frame. Navigation
rebuilds follow destruction, with a 1.5-second throttle when bots are present.
Particles and impulse histories are bounded. These are implementation measures,
not a claim about measured frame rates on every machine.

## Validation commands

Run these from the build directory after compilation. Commands and test coverage
listed here describe the available checks; successful build and run results must
be recorded separately for the tested executable.

```powershell
.\Breach.exe --rocket-riot-test --mute
.\Breach.exe --rocket-riot-game-test --mute
.\Breach.exe --rocket-riot-arena-test --mute
.\Breach.exe --rocket-riot-nettest --mute
.\Breach.exe --rocket-riot-event-test --mute
.\Breach.exe --rocket-riot-event-nettest --mute
.\Breach.exe --rocket-riot-movement-test --mute
.\Breach.exe --menu-test --mute
.\Breach.exe --juggernaut-test --mute
.\Breach.exe --alltests --mute
```

From PowerShell, use `Start-Process -WindowStyle Hidden -Wait -PassThru` when
collecting the GUI executable's exit code. Read the corresponding `[riot-test]`,
`[riotgame]`, `[riotarena]`, `[riotnet]`, `[riotevents]`, `[rioteventnet]`,
`[riotmovement]` and `[alltests]` records in `mw4.log`. The socket suites use
actual localhost UDP peers and are separate from the broad headless suite.
Test definitions cover kill scoring, overtime, clock pauses, automatic respawns,
codec bounds, real launcher damage, blast movement, an offline bot match,
reachable rooftops, cover destruction, packet reordering, late joins,
disconnects and rematches. Event checks cover shuffle coverage, warning/active/gap
timing, every event over UDP, stale and spoofed schedules, and state cleanup.
Movement checks exercise event effects through the actual player and bot physics.

Native visual fixtures can be captured with
`tools/capture-rocket-riot.ps1 -Build <review-build>` on a private inactive
desktop. They use the actual arena renderer and gameplay objects. A localhost
socket test does not replace testing on separate physical PCs or with real LAN
delay and packet loss. Human balance and frame-rate observations should be
reported separately from automated rule and collision checks.


## Verified revision - 17 November 2026

A clean Windows release build compiled all 338 engine translation units and the
launcher. The seven Rocket Riot suites passed **297 checks**: rules 56, event
schedule/codec 46, movement 24, arena 30, actual gameplay 45, event UDP 43 and combat
UDP 53. The full simulated five-minute match completed with all ten event types,
684 real blasts, 287 kills, a highest-kill winner, and bounded player/bot bodies.
The match simulation is not a human balance assessment or a rendering benchmark.

Related checks passed: RPG 27, PvP 466, PvP multiplayer 76, Evolution chaos 26,
reload 296, network 79, post-match/teamwork 43 menu 66 and HUD 142. The broader PvP reconnect
stress fixture intermittently failed two checks on both this build and the
unchanged main baseline; the repeated current run passed all 466. That existing
handshake-test timing issue was not changed as part of Rocket Riot.

Actual native renderer captures covered every event panel, the warning banner,
Rocket Rain's marked target/falling projectile and the scoreboard. Blackout was
inspected on graphics qualities 0 and 1, including ordinary lighting, darkness,
a real RPG explosion and restoration. Explosions lit shutters, crates, overhead
beams and the ground; sampled lit surfaces rose about 5-10 times above their dark
brightness. The dark-facing cover stayed dark, and sampled restored surfaces
matched their original daylight brightness. Lowest quality retained real blast
point lights. These captures used the production renderer on an inactive desktop.

No separate-computer LAN session, human playtest or frame-rate benchmark was
performed. All multiplayer evidence here uses actual localhost UDP peers.
