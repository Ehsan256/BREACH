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
movement in the air to reach a roof or escape a contested zone. Direct impacts
detonate immediately; there is no minimum arming distance in Rocket Riot.
Blast displacement respects walls and the normal player capsule, including
ceilings. Horizontal and upward speeds are bounded. Landing damage is disabled
in this mode, and every rooftop also has a walkable ramp route.

Explosions reach **22.5 metres**, three times the stock RPG's 7.5-metre radius,
with linear distance falloff. Their maximum damage is **260 against opponents**
and **12 against the shooter**, before normal armor handling. Against an
unarmored opponent at 100 health, an unobstructed blast is lethal within about
**13.8 metres** of the torso. Solid cover shields both damage and knockback.
Ordinary health regeneration remains available after avoiding damage; repeated
self-blasts can still kill. Respawn is automatic after **two seconds**, with
**1.25 seconds** of spawn protection. Firing ends that protection.

These reload, blast and ammunition changes apply only to Rocket Riot. The RPG
and other launchers retain their existing behavior in other modes.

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

The RPG update built successfully on Windows on 17 November 2026. Native
checks passed for mode rules/codecs (63), actual gameplay (35), arena/cover
(30), authenticated localhost UDP (43), and menu transitions (66).

Gameplay checks exercise the actual RPG trigger and rocket flight, one-third
reload duration, reload cancellation and duplicate-shot prevention, full-health
splash deaths, armored close-range deaths, hits at 22 metres, immunity beyond
22.5 metres, wall protection, real bot rockets and unlimited reserve. Custom
local RPG reload/ammo settings cannot override the fixed Riot rules.

The actual floor-shot check caught the RPG collision system's surface clearance
reducing jump height. The corrected shooter impulse now clears the 3.4-metre
balcony and lands without extra damage. The complete four-bot match ran for
300.03 simulated seconds, produced 508 blasts and 307 eliminations, visited
roof objectives, and finished with a legitimate eight-point winner. The longest
detected movement stall was 0.02 seconds. This is accelerated simulation, not a
real-time frame-rate benchmark or a human playtest.

The UDP checks cover both firing directions, consecutive shots after native
accelerated reloads, authoritative enlarged projectile snapshots, forged tuning
and premature-shot rejection, full-health splash deaths, cover destruction,
late joining, two-second respawns, duplicate/stale impulses, results and rematches.
Testing used real localhost sockets; separate-computer LAN testing was not
performed.

Regression checks also passed for the ordinary RPG (27), reloads (296),
Evolution rules (118), Evolution UDP (139), and general PvP UDP (76). These
regressions preceded the final Riot-only floor-jump adjustment. The affected
Riot gameplay and UDP checks passed afterward; the last test-only change
extended the arena fixture from its first minute through match completion.

Four actual OpenGL scenes were captured and visually inspected: arena, RPG
reload, a live fired rocket with trail/backblast, and destroyed wooden cover.
The native capture runner uses an inactive desktop. Local review-build logs and
manifests (`headless-riot-rpg*.json` and `riot-captures.json`) retain each run's
engine hash, including the initial failures and subsequent passing checks.
The final build's SHA-256 is
`45F5B29748B3282FD2DCA120F086EAC98B5B05DC2A8C807C259391008FF44C40`.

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
