# Hunt prop refactor

The original refactor paired movable map-prop disguises with three coarse area scans. The current version expands this to **24 disguises on every Hunt map and six Hunter scans per match**; see [Hunt mode](hunt-mode.md) for current controls and rules. The historical validation below records the original refactor. The existing ten-minute phases, class kits, revive rules, extraction, role rotation and late-arrival admission remain in use.

## Gameplay and authority

- Escaper X toggles human and a host-selected prop present in the current map. After returning to human, the next successful disguise differs from the previous one. The visible model reuses the shared fixture geometry, with a mesh-derived bounding hit volume; orientation stays fixed while looking around.
- The host requires supported feet and a 0.53-metre standing footprint with 1.8-metre headroom. Local ladder/mantle transitions are rejected. Moving props use the matching wider movement clearance and reduced speed.
- Transformation has a 0.8-second cooldown. It cancels unfinished reloads, cooked/queued throws and melee without restoring health, ammunition or charges. Human weapon handling has a brief raise delay. Host combat validation refuses disguised attacks and forged disguised class, heal or revive requests.
- Hunter E spends one of exactly three match charges. It captures all living escapers into fixed 24-metre X/Z cells, removes exact altitude, and displays the snapshot for six seconds. Stationary props, distance and technician jamming cannot remove a living escaper from a scan. Existing noise events add no extra contacts. Expiry and escalation never refund a charge.
- Hunter thermal, EMP, shock and overdrive requests are rejected. Removed EMP state no longer changes map lighting. E belongs exclusively to scanning; Hunter weapons can break the authored doors and glass.
- Disguise state clears on downing, elimination, disconnect, revive and rematch. Scan contacts disappear when their subject dies or disconnects and at their fixed expiry. Starting a new match grants three fresh scans.

## Movement defect

Hunt's reliable `HT` teleport applies the player position and PvP life without using normal respawn, preserving finite inventory. It previously failed to update the local network player's advertised `pvpLife` and `ownerLife`. As a result, a client could keep sending an old life ID and have every subsequent position rejected by the host.

The teleport now updates both owner life IDs, visible/interpolated position, yaw and movement history together. Host corrections carry an event sequence shared with teleport ordering, preventing a delayed correction from rewinding a newer teleport. Corrections cannot supersede a new-life grant before that life is actually applied. Network changes also reject stale owner input before it can mutate the Hunt movement authority state.

A second lifecycle defect reset the host health-update sequence on a new life, although the shared PvP receiver retains that sequence across lives. Damage after a revive could therefore be discarded as stale. Hunt now preserves monotonic health ordering, matching ordinary PvP. A shot queued alongside X is also acknowledged against the authoritative ammunition ledger when the new form blocks it; this removes the rejected prediction without restoring any genuinely spent rounds.

## Wire state

Protocol 38 carries each connected player's prop type, fixed yaw, change time and cooldown, with the owner's scan budget and expiry. Only the Hunter receives scan areas, bounded to seven living escapers. No exact hidden position is carried by an area contact. Snapshot parsing validates map prop eligibility, role/life state, finite bounded times, charge totals, area grid alignment, contact type, expiry, IDs and duplicate contacts. Hunter contacts transmit only a roster-row index and the two grid-center coordinates; kind, zero altitude, area size and common expiry are reconstructed from the validated owner scan state. This preserves all seven contacts without repeating long identities or timestamps. Stale snapshots and repeated action requests are rejected. Removed hunter ability timers and unused tuning are absent from the new snapshot.

## Validation - 16 November 2026

The Windows build completed successfully. The playable executable is `build_hunt_review/Breach.exe`. All connected players need the updated protocol-38 build.

| Check | Actual result |
| --- | --- |
| Original build, Hunt UDP baseline | 44 passed, 2 failed: late-player movement and teleport correction |
| Hunt gameplay, configuration and thermal | 196 passed, 0 failed |
| Hunt world and audio | 118 passed, 0 failed |
| Final Hunt loopback UDP | 75 passed, 0 failed |
| General networking | 79 passed, 0 failed |
| Standard PvP networking | 76 passed, 0 failed |
| Evolution networking | 139 passed, 0 failed |
| WWII networking | 21 passed, 0 failed |
| Extraction combat networking | 22 passed, 0 failed |
| Full regression runner | 45 of 46 suites passed; 4,313 PASS lines |
| Final production native render fixtures | 8 of 8 captured and visually inspected |

The full runner's only failing suite was Zombie: its T46 wall-clock update limit exceeded 25 ms on maps 0 and 4 (33.990 and 42.039 ms). Running the unchanged original DLL separately reproduced T46 on map 4 at 28.125 ms. Neither Zombie logic nor its timing threshold was changed. This is a remaining baseline performance limitation, not a fully green full-suite result.

The Hunt network test uses four full game instances over real loopback UDP, with five additional transport peers later filling the eight-player lobby. It verifies moving authoritative bodies and render replicas, a miss at an abandoned position followed by a hit at the current position, stale movement rejection, reconnect without replenishment, reordered life grants, prop-only hit volumes, covered and exposed grenade damage, and X/fire ammunition reconciliation. A real torso shot downs the escaper to 30 health on both peers; held F revives to 45 health on both peers with a new life; another valid shot permanently eliminates them. Scan tests exhaust all three uses, expire the areas, reset on rematch and deliver all seven escaper areas in a full roster. The maximum-field serialized snapshot measured 946 bytes for the Hunter and 872 for a Survivor, under the 1,000-byte transport limit.

Native captures inspect the normal human, supply case, medical case, generator, cylinder, local disguise, active area scan and expired scan. They use the actual NetPlayer renderer and host action handlers. Each prop replaces the complete human and weapon, sits on the floor, and has no identifying world marker. The local prop view hides hands and shows only applicable controls. Scan squares stay at their captured areas after a target moves, then disappear without restoring charges. Additional earlier captures with the first-person gun hidden allowed unobstructed inspection of all four prop meshes; normal local-disguise capture did not use that debug flag.

The final UDP/playable DLL SHA256 is `19E7543FF940211901643477517F3617C69BDC91325E48C246ABD6F0614838EE`. Gameplay/world/full-suite checks and the final eight render captures used production-identical DLL `6E85633DF4DC90A0FF2BBF9BACAC44C919017246C2988EB942B7412010F4E1C9`; the subsequent rebuild changed only the UDP fixture to aim its guaranteed-hit shot at the torso and hold the real revive input. The general networking suites used `268EE95CBA23441ECD60790A6BBB52EB53F6796EF24C688CB9CDB34D775338AD`, before the final Hunt-only health-order correction. The unchanged baseline hash is `5BA3B98B950E86E7B06218FA8A66544AA1713D248361A5619D91DD372932050E`.

Local evidence is retained in:

- `build_hunt_review/headless-hunt-verified.json` and its Hunt UDP log.
- `build_hunt_final/headless-hunt-final.json` for core/world checks and the intermediate UDP run; that intermediate UDP result is superseded by the verified run above.
- `build_hunt_final/headless-hunt-all.json` for the full runner.
- `build_hunt_review/headless-hunt-regression.json` for the five general networking suites.
- `build_hunt_baseline/headless-hunt-before.json` and `headless-zombie-baseline.json`.
- `build_hunt_capture_final/hunt-prop-captures.json` and its eight screenshots/logs.

Reproduce with:

```powershell
.\build.ps1 -Out build_hunt_review -MaxJobs 3
.\tools\run-headless-tests.ps1 -Build build_hunt_review -Label hunt -Suites @('hunt-test','hunt-world-test','hunt-nettest')
.\tools\run-headless-tests.ps1 -Build build_hunt_review -Label all -Suites @('alltests')
.\tools\capture-hunt-props.ps1 -Build build_hunt_review
```

Separate physical LAN computers, adverse packet-loss conditions and extended human play sessions were not tested. Native captures are controlled visual fixtures, not performance benchmarks. Prop hits use mesh-derived bounding boxes rather than per-triangle collision, and movement deliberately retains standing headroom so returning to human cannot trap the player inside map geometry.
