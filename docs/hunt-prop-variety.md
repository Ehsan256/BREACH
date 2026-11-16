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

While disguised, hold RMB and move the mouse horizontally to rotate the object
smoothly through 360 degrees. Release RMB to lock the chosen angle; ordinary
mouse look remains independent. The HUD displays the object's angle in degrees.
Rotation keeps the existing form, ammunition, health and transformation cooldown.

Hunter E now has six charges per match. Each scan still shows approximate
24-metre areas for six seconds. Overlapping requests do not consume another
charge; reconnecting and phase changes do not refill the allowance. A rematch
restores six. Menu descriptions, introduction text, HUD and control hints use
the updated allowance.

Protocol 41 is required on every participating PC. The expanded prop enum,
32-fixture world state and object-rotation requests require updated Hunt builds.

## Validation — 16 November 2026

The first results below record the original disguise-variety update, before
continuous object rotation was added. Rotation validation follows that record.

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

## Object rotation validation — 16 November 2026

Rebuilt the same review folder with protocol 41. Hold RMB and move the mouse
horizontally to turn; release to lock the angle. The camera can look around
independently. Local presentation responds immediately, and remote meshes and
shadows interpolate toward the host's accepted angle. Spectator and LAN pause
views continue updating. Authoritative hit bounds use the accepted angle.

Rotation requests are capped at ten updates per second while turning, with a
final update on release. Each request carries the current disguise timestamp,
match epoch and player life. Rotation ordering is separate from X actions, so
an angle packet arriving first cannot discard a pending return-to-human request.
Stale packets cannot rotate a later disguise. Rotation does not restart the
transformation animation, spend resources or trigger reliable ability events.

| Check | Result |
| --- | --- |
| Hunt gameplay, input, interpolation and lifecycle | 224 passed, 0 failed |
| Hunt world and audio | 136 passed, 0 failed |
| Hunt localhost UDP | 81 passed, 0 failed |
| General networking | 79 passed, 0 failed |
| PvP regressions | 463 passed, 0 failed |
| Menu regressions | 47 passed, 0 failed |
| Native render captures | Three rotated chair views and the local disguise HUD inspected |

The UDP test confirmed full turns in both directions and arbitrary final angles
on the host and both connected clients, then checked hitscan and blast damage
against the rotated disguise. The first run's two rotation assertions mistakenly
included a fourth participant that had intentionally disconnected earlier in
the test. Correcting those assertions to the connected roster produced the
passing rerun; angle tolerances and waits were unchanged.

Captures `prop_rotate_left`, `prop_rotate_right` and `prop_rotate_wrap` used real
host rotation requests and finished at -2.18, 1.10 and 2.72 radians. The chair
remained grounded in each orientation. `prop_local` showed the angle readout,
rotation controls and stowed weapon. Separate-PC LAN play was not performed;
network validation used the existing UDP transport on localhost.

Evidence: `headless-hunt-rotation.json`,
`headless-hunt-rotation-verified.json`, `hunt-clear-prop-captures.json` and
`hunt-prop-captures.json` in `build_hunt_variety_review`.
