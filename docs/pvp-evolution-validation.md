# PvP update validation

Windows build and runtime checks completed on 2026-11-01.

## Changes

- A new match clears match counters and the network's cached counters. Previously the match reset while the Tab scoreboard could still read retained LAN totals. The scoreboard now takes kills, deaths and score from the active match. Network statistics carry the match epoch and player life; stale packets cannot restore previous totals. Career statistics remain separate.
- Evolution advances through all 14 actual weapons and ends only on a katana kill. Stage, victory and respawn state come from the host. The assigned weapon persists through death; new matches return to the M4. Ordinary loadout switching, perks, upgrades and throwable explosives cannot bypass progression. Three four-second drones remain available per life.
- SIROCCO adds long A, pit, mid doors, raised short, B tunnels and courtyard, team spawns, individual spawns and objective placements using original textured native geometry.
- Host setup and the join browser offer BLUE/RED selection. The browser also accepts T to switch preference. Explicit choices survive reconnects; teams lock during active matches. FFA and Evolution use individual scoring regardless of color.

Every LAN participant needs protocol 16 from the same build.

## Checks actually performed

| Check | Result |
| --- | --- |
| Standard build.ps1 build and incremental links | Passed |
| --alltests --mute | 18/18 suites; 1,570 top-level checks passed |
| Evolution core and gameplay, included in PvP suite | 22 core/lifecycle plus 18 nested gameplay checks passed |
| --evolution-nettest --mute | 49 checks passed; complete real weapon ladder and rematch over UDP |
| --pvp-nettest --mute | 40 checks passed |
| --pvp-drone-nettest --mute | 36 checks passed |
| --lan-overhaul-test --mute | 59 checks passed |
| --nettest --mute | 34 network and 37 network-extra checks passed |
| --lobbytest --mute | 25 lobby and 21 team-selection checks passed |
| --sirocco-test --mute | 27 checks passed |
| --maptest --mute | 286 checks passed across the map registry |
| Native rendering | Host/join/Evolution menus, Sirocco routes and skyline, and actual UDP Evolution kill/promotion inspected at 1280x720 |

The Evolution network fixture uses normal firearm attacks, three simulated M320 impacts and two katana swings against a healthy opponent. It verifies that same-colored players can fight in this individual mode, both peers agree on the final winner, and the next match resets kills and stage. Team tests use three real UDP sockets with simulated loss and duplication, including password-protected joins and stale/foreign statistics rejection.

Validation caught and corrected the short-to-A railing, a spawn overlap, excessive cross-map sightlines, an overlapping promotion banner, missing remote scoreboard accuracy, and flash/AI-grenade regressions. The initial full suite also exceeded the existing Zombie soak's 25 ms maximum-tick threshold once (36.474 ms). The final rerun passed with a 14.189 ms worst tick; the threshold and Zombie simulation were not changed.

These network tests ran on local sockets on one Windows machine. Separate physical LAN computers and competitive balance sessions with human groups were not available. Map validation establishes traversability and spawn clearance, not human match balance.
