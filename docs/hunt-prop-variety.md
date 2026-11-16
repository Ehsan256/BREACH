# Hunt disguise variety

Every Hunt map now offers 24 random disguises. The original ammunition case,
medical case, generator and pressure cylinder are joined by a wooden crate,
steel drum, bin, jerrycan, extinguisher, tool chest, toolbox, cartons, pallets,
cable reel, tires, sandbags, chair, stool, cupboard, filing cabinet, radiator,
ventilation unit, cement sacks and paint tins.

The 20 additions have matching scenery in Foundry Crossing, Breach Tower,
Saint-Martin and Blackwater. Player disguises and scenery share their actual
meshes, orientation and mesh-derived hit bounds. The new scenery does not grant
supplies, introduce explosive fuel behavior or block existing navigation.
The host still selects disguises, rejects invalid clearance and prevents a
consecutive repeat when an escaper switches back from human.

Hunter E now has six charges per match. Each scan still shows approximate
24-metre areas for six seconds. Overlapping requests do not consume another
charge; reconnecting and phase changes do not refill the allowance. A rematch
restores six. Menu descriptions, introduction text, HUD and control hints use
the updated allowance.

Protocol 40 is required on every participating PC. The expanded prop enum and
32-fixture world state would be rejected by older Hunt builds.

## Validation — 16 November 2026

Built with `build.ps1 -Out build_hunt_variety_review -MaxJobs 4` on Windows.
Review executable: `build_hunt_variety_review/Breach.exe`.

| Check | Result |
| --- | --- |
| Hunt gameplay, configuration and thermal regressions | 200 passed, 0 failed |
| Hunt world and audio regressions | 136 passed, 0 failed |
| Hunt localhost UDP regressions | 76 passed, 0 failed |
| General networking | 79 passed, 0 failed |
| Broader PvP regressions, isolated rerun | 463 passed, 0 failed |
| Menu regressions after the final HUD text rebuild | 47 passed, 0 failed |
| Actual prop rendering | All 24 forms captured and visually inspected in Foundry |
| Final HUD and first-person rendering | Human, local disguise, active scan and expired scan captured and inspected |

The gameplay checks exercised 512 real X transformation cycles on each of the
four maps, reaching all 24 forms without consecutive repeats. Native world
checks verified ground support, architectural clearance, spawn/extraction
separation and shared rotated hit bounds. Two scenery placements found during
the first run were corrected before the passing world run.

UDP checks exercised a new filing-cabinet disguise, movement and damage,
six accepted scans, rejection of a seventh, preserved charges after Hunter
reconnection, rematch reset and all seven contacts in a full eight-player
roster. Maximum-size legal Hunt state remained within the transport limit:
953 bytes for the Hunter, 879 for an escaper, and 723 for world/trap packets.

The first broader PvP run reported one reconnect assertion failure and its
parent suite failure under simulated loss/duplication: the client had restored
its identity and health while the host was still awaiting the acknowledgement
at the fixed test deadline. Both the isolated rerun and an unchanged main-build
comparison passed all 463 checks. Reconnect logic and thresholds were not
changed for this update.

Visual review caught an old three-scan help label. The final rebuild corrected
the help, introduction and menu text, reran the gameplay and menu suites, and
recaptured the four HUD views. They show six fresh charges, five after use,
coarse highlighted areas during the scan, and no contacts after expiry. The
local disguised view correctly stows the hands and weapon.

Captures used the actual game renderer and host disguise action on an inactive
private desktop. Their fixtures exercise gameplay state but are not a manual
multiplayer session or a frame-rate benchmark. Networking tests used localhost
UDP; separate-PC LAN play was not available in this environment.

Reproduce with `tools/run-headless-tests.ps1` and
`tools/capture-hunt-props.ps1 -Build build_hunt_variety_review -HideViewmodel`.
The build folder contains the native logs, JSON manifests and BMP captures.
