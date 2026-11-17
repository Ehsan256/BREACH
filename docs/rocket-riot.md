# Rocket Riot

Choose **ROCKET RIOT** from the main menu. The mode selects its dedicated
**BLAST FOUNDRY** arena. Play with offline bots, or host/join the existing LAN
lobby. Selecting the mode offline starts with at least three bots unless you
change that setting afterward. At least two spawned, connected participants
are needed for the match clock and scoring to run; bots count.

## Winning the round

This is a free-for-all control match. Kills clear the objective, but never award
match points. Stand inside the active **blast zone** to earn one point per
complete, uncontested second. Two or more eligible players contest the zone,
stopping points for everyone. Leaving, being displaced, dying, a change of
occupant, or a zone rotation resets the partial second.

The zone rotates every **25 seconds** through five locations: the Crucible,
West Roof, North Loading, East Roof and South Loading. The HUD shows the active
zone, its remaining time, control/contest state and personal score. Capture
checks include height and line of sight: standing beneath a roof or behind a
solid wall does not capture the zone above or beyond it. Spawn-protected players
neither score nor contest until their protection expires or they fire.

The first player to **75 points** wins. Otherwise, the highest score after
**five minutes** wins. A tie for first starts overtime; the first unique leader
wins. Kill counts never break ties. If fewer than two participants remain, the
match clock, rotation and scoring pause, while deaths still finish their
respawn delay. A rematch resets points, kills, zones, projectiles and cover.

## Weapons, movement and controls

Every player uses the stock **M320 grenade launcher**. Its single chamber must
be reloaded after each shot, but reserve ammunition replenishes continuously.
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
movement in the air to reach a roof or escape a contested zone. Direct impacts
detonate immediately; there is no minimum arming distance in Rocket Riot.
Blast displacement respects walls and the normal player capsule, including
ceilings. Horizontal and upward speeds are bounded. Landing damage is disabled
in this mode, and every rooftop also has a walkable ramp route.

Explosions reach **6.8 metres** with distance falloff. Their maximum damage is
**140 against opponents** and **12 against the shooter**, before normal armor
handling. Solid cover shields both damage and knockback. Ordinary health
regeneration remains available after avoiding damage; repeated self-blasts can
still kill. Respawn is automatic after **two seconds**, with **1.25 seconds**
of spawn protection. Firing ends that protection.

## Blast Foundry

The original 56-by-56-metre industrial arena has two opposing 3.5-metre roofs,
four wide ramps, sixteen spawn candidates and sixteen destructible wooden
crates/barricades. Ground and rooftop zones encourage movement between heights.
Rocket jumps provide shortcuts; ramps keep every objective reachable without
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
modes or maps. All LAN participants need **protocol 43**. The mode reuses the
existing lobby, player snapshots, reliable UDP transport, host-simulated
throwables, damage/health messages, respawns, scoreboard and rematch flow.

The host owns scoring, zone rotation, results, projectile impacts, health,
knockback and cover damage. Raw peer hit reports cannot issue Rocket Riot
damage; a valid launcher projectile must be simulated by the host. Reload and
shot cadence, projectile deduplication and spawn protection remain enforced.
The bounded `PV ... RR 1` snapshot extension carries zone state, remaining phase
time, occupant, contest, waiting and overtime state. Existing `PH` messages
carry authoritative health.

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

## Validation

The Windows build completed on 16 November 2026. The dedicated native checks
passed **223/223**: rules and codecs 63, combat and bot gameplay 27, arena and
cover 30, actual localhost UDP 37, and menu transitions 66. The engine SHA-256
for these runs is
`C8E62A480C702802EB5853A8238CC0A2C2DCB18997E8B2292DCAA78D527653F0`.

The gameplay suite deploys the real arena and four bots, then advances 60 seconds
of normal simulation. That run produced 59 launcher blasts, 30 eliminations,
eight points for the highest scorer, a visited roof objective, and a longest
detected movement stall of 0.02 seconds. This is accelerated simulation, not a
measurement of real-time frame rate or a human playtest.

The UDP suite runs authenticated host and client sockets. It verifies real
launcher damage and knockback, host authority, cover destruction, late joining,
scoring, respawns, duplicate/stale rejection, reordered impulse dependencies,
disconnects, results and rematches. A regression found during this run was fixed:
a newly applied spawn accepts its valid impulse even while the scoreboard row
still contains the previous corpse's health, pending its health snapshot.

The broad regression run passed **54 of 55 suites**, with 4,737 passing checks.
The Zombie suite still reported one frozen-navigation audit on Desert Outpost
and two wall-time soak failures (55.8 ms on Desert Outpost and 170.6 ms on
Night Depot). Navigation and timing failures were also documented before this
feature in [Juggernaut validation](juggernaut-relay.md); this run is not reported
as clean. PvP, Evolution, Hunt, Castel, Train, Extraction, co-op, gunship,
anti-air, reload, hand-animation and collision suites passed.

That broad run used engine
`FD33881595DA875E9AEFCC413DC301C0E1C3BAD4B12777B3E1EF5500B2BCD072`,
before the final presentation cleanup: hiding the unavailable knife HUD,
separating coplanar rooftop surfaces and aligning seeded capture statistics.
The affected Rocket Riot suites passed again on the final build. Regression
logs retain their original engine hash.

The same regression build also passed **79/79** general networking checks and
**28/28** Juggernaut UDP checks. Seven deterministic rendered scenes completed
and were visually inspected on the final engine: arena, scoring, contested
state, rooftop, cover breach, reload and scoreboard. They use actual OpenGL
rendering; they are not human playtests or frame-rate benchmarks. Final
manifests, logs and screenshots are retained in the local review build's
`validation` folder.

Run these from the build directory after compilation:

```powershell
.\Breach.exe --rocket-riot-test --mute
.\Breach.exe --rocket-riot-game-test --mute
.\Breach.exe --rocket-riot-arena-test --mute
.\Breach.exe --rocket-riot-nettest --mute
.\Breach.exe --menu-test --mute
.\Breach.exe --juggernaut-test --mute
.\Breach.exe --alltests --mute
```

From PowerShell, use `Start-Process -WindowStyle Hidden -Wait -PassThru` when
collecting the GUI executable's exit code. Read the corresponding `[riot-test]`,
`[riotgame]`, `[riotarena]`, `[riotnet]` and `[alltests]` records in `mw4.log`.
The socket suite uses actual localhost UDP peers; it is separate from the broad
headless suite. Test definitions cover scoring, contest geometry, overtime,
clock pauses, automatic respawns, codec bounds, real launcher damage, blast
movement, an offline bot match, reachable rooftops, cover destruction, packet
reordering, late joins, disconnects and rematches.

Native visual fixtures can be captured with
`tools/capture-rocket-riot.ps1 -Build <review-build>` on a private inactive
desktop. They use the actual arena renderer and gameplay objects. A localhost
socket test does not replace testing on separate physical PCs or with real LAN
delay and packet loss. Human balance and frame-rate observations should be
reported separately from automated rule and collision checks.
