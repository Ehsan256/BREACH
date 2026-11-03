# Evolution

Choose **Deathmatch**, then **PvP Mode: Evolution**. It supports offline practice bots and human LAN matches. Everyone competes individually, regardless of their preferred blue or red team.

One kill with the assigned weapon advances to the next stage. The ladder uses all fourteen weapons already in the game:

1. M4A1 Carbine
2. MP7 SMG
3. AK-47
4. SPAS-12
5. Spectre .300
6. Bastion 7.62
7. Thunder-12
8. M134 Minigun
9. M320 Launcher
10. M24 Sniper
11. Sandstorm .50
12. Deagle .50
13. G22 Sidearm
14. Katana

The **final katana kill wins**. Death keeps the current stage, with the usual two-second respawn delay. A new match resets everyone to the M4A1. There is no timer-based substitute for the final kill.

The HUD shows the current weapon, stage, and next weapon. Promotions equip a fresh weapon with a short draw animation. The M320 launcher has unlimited reserve ammunition in Evolution, shown as **INF** on the HUD. Its single-round chamber and normal reload time still apply. Other weapons retain finite ammunition; promotion and respawn replenish the assigned weapon. Number keys, the weapon wheel, classes, upgrades, and weapon pickups cannot replace the assigned weapon. Operator signature stages are available to every character in this mode. Perks, streak rewards, and frag/flash/smoke equipment are disabled. The three four-second drones remain available on each life.

The host owns progression and victory. A stale firearm hit or launcher projectile cannot advance a player after they have already moved to the next weapon. Repeated death reports cannot award multiple stages. Launcher damage is resolved by the host projectile simulation; a hitscan report claiming to be a launcher does not count. Katana hits retain the existing range, cover, timing, and life checks.

## Match counters

Starting a new match resets the match roster, local counters, network scoreboard counters, and the network's cached local statistics. Clients perform the same reset when adopting a new host match epoch. Career progression remains separate. Scoreboard packets include the current epoch and life so delayed packets from a previous match cannot restore old statistics.

## Compatibility and checks

Use matching current builds on every LAN participant (see the protocol version in the README).

- `Breach.exe --evolution-test --mute`: ladder, stage snapshots, duplicate credit, respawn, counter reset, and gameplay input/loadout checks.
- `Breach.exe --evolution-nettest --mute`: two local game instances complete the real firearm, launcher, and katana ladder through UDP, then restart the match.
- `Breach.exe --pvptest --mute`: existing PvP regressions, including Evolution checks.

The UDP fixture uses port 25975 and a real authored arena. It exercises two game instances with real sockets in one local process; it is not a substitute for playtesting on separate physical computers.

## Validation performed

On 2026-11-01, the integrated Windows build passed `--evolution-test` (22 core/lifecycle checks), with the final `--alltests` run also passing its 18 nested gameplay checks. `--evolution-nettest` passed 49 checks with exit code 0. The network fixture completed all fourteen stages using actual firearm attacks, three armed launcher impacts, and two final katana swings against a healthy opponent. Both peers agreed on the winner and returned to zero kills and the starting weapon on rematch. Separate physical LAN computers were not used.


### Unlimited launcher reserve — 2026-11-03

The review build passes 46 Evolution gameplay/lifecycle checks, 51 real loopback UDP checks and 295 weapon/reload checks. Both launcher fixtures fire and reload six times, exceeding the old four-round budget. The network fixture confirms host acceptance of all six projectiles before completing the remaining ladder. Chamber consumption, cooldown, timed reloads, arming distance and finite ammunition in other stages/modes remain covered. Separate physical LAN computers were not used.
