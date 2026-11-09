# PvP combat polish

Human matches now use a two-second death countdown before the host grants a new life. The client also waits two seconds after displaying its death, so network delay cannot shorten that countdown. Search & Destroy retains its one-life-per-round rule. Respawning clears aiming, reload phases, buffered attacks, grenade cooking and killcam playback.

Hostile overhead names and health rectangles are hidden in PvP. Physical body/head hit detection remains active. The north-up minimap shows exact friendly positions in blue and preserves mode objectives. Normal enemy information is approximate: opponents farther than 18 horizontal metres occupy broad 24-metre regions, with multiple enemies in the same region combined into one indicator. Their movement within a region does not move its marker, and normal enemy indicators omit heading and floor details. Nearby opponents disappear from those region markers and trigger one red warning circle around your own marker, without showing their direction, count or exact distance. UAV does not bypass this uncertainty. Friendly markers and non-PvP displays remain available.

A confirmed enemy kill displays a red animated elimination card with the victim name, headshot/multikill variation and the existing hit-confirm sounds. Rejected, friendly, self and duplicate events do not produce an elimination reward. The scorecard shows the match's points, kills and deaths.

Legacy LAN maps without objective manifests also use the managed TDM/FFA lifecycle, using their existing nine spawn positions. This does not register new global rules or change those maps' solo/co-op behavior.

## Frag damage and recon drone

Player frag damage in human PvP is multiplied by **2.5** at the host's blast-resolution step: center damage is 145 before armor and protection, compared with 58 previously. Radius, distance falloff, cover checks and team rules still apply. Launcher rounds, enemy grenades, flash, smoke and other modes keep their existing damage rules.

Every PvP life receives **three DRONES**, including the initial deployment and each respawn. With the default controls, press **Y** to cycle past frag, flash and smoke to DRONE, then hold **G** to ready it and release **G** to launch. Each accepted launch spends one charge. Wait until its scan expires before launching the next; attempting to deploy during an active scan does not spend a charge. The left hand presents an original quadrotor model, opens as it takes off, and lowers the rifle during deployment. Spinning rotors, navigation lights and a rising flight path accompany the scan.

For **four seconds** from host acceptance, only the operator who launched it sees corner boxes around living enemies, including enemies behind cover, and exact highlighted minimap contacts at both close and far ranges. When the scan expires, normal regions and proximity warnings return immediately. Affected enemies see **YOU HAVE BEEN EXPOSED BY [player name]**. Teams exclude friendlies; FFA includes all other living players. A target's death or new life ends its reveal, and the owner's death or disconnect ends the scan. A scan cannot be carried into a new round or match. The drone is a life grant rather than a saved class grenade choice, so other modes keep their three grenade options.

**Kill resupply.** An enemy kill by a living player whose drone stock is **zero** earns exactly one new drone (**RECON DRONE RESUPPLIED**). A kill with any drone left in stock earns nothing, so stock never exceeds one through this rule, and a multi-kill from an empty stock still earns one. Team kills, suicides, world deaths and kills credited after the killer has already died do not count. The grant applies in every PvP mode that has the drone gadget (all but Hunt and World War 2) and is mode-independent: a new life still resets the stock to three. `PvpMatch::kill` makes the grant on the host (or offline) as part of the authoritative kill, and the host tells a remote killer with a reliable `PR <epoch> <player> <life> <stock> <grant>` line. `grant` is a per-life counter, so a replayed or reordered line can never refund a drone that was already launched, and a launch the host has not processed yet is still deducted from the displayed stock.

The authenticated client request carries match, life and request numbers; the host spends the charge and sends a reliable `PG` event and `PA` acknowledgement. Events carry fixed host-clock deadlines, target life numbers and accepted inventory revisions. Charge reconciliation rejects older revisions, so reordering cannot refill a spent drone. An accepted acknowledgement also carries the scan deadline: if its scan event is lost, the remaining charges become usable after that deadline, without granting any unconfirmed reveal. Repeated requests, delayed events and old lives cannot extend a scan or grant another drone. LAN peers must all update to protocol 15.

## Combat and network authority

- The host resolves armor before health, kill credit and scoring. Authoritative health, armor, healing, pickups and regen perks are replicated to peers. Client movement reports cannot restore health or resurrect a dead player.
- `PV` snapshots carry a match epoch, increasing sequence, player life and respawn deadline. `PS` grants are consumed once per life; future-match grants are retained until their snapshot arrives.
- `HP` reports carry the match and both participants' lives. Dead shooters and old-life reports are rejected. Already-launched grenades and deployed sentries can still credit an owner who dies before impact.
- `PH` vitals and `PF` hit confirmations use increasing per-player revisions. `PK` elimination events use a bounded replay window. Late packets cannot affect a new life or repeatedly award ammo/XP.
- The PvP receiver only accepts host-state packets from the connected host. Leaving a session clears queued state and mode callbacks.
- Free-for-all firearm and melee targeting respect FFA hostility even when players share an underlying lobby team number.

All players must use protocol **15**, preferably the same packaged build. Older builds are refused by the existing version check. Version 14 also replicates held weapons and handling animations; see [LAN synchronization](lan-synchronization.md).

## Validation

Native regression entry points:

```text
Breach.exe --pvptest --mute
Breach.exe --pvp-nettest --mute
Breach.exe --pvp-drone-test --mute
Breach.exe --pvp-drone-nettest --mute
Breach.exe --alltests --mute
Breach.exe --lan-overhaul-test --mute
Breach.exe --nettest --mute
Breach.exe --extraction-nettest --mute
```

`--pvptest` includes the match rules, rendered HUD/visibility, elimination animation, health authority, packet ordering, source authentication and legacy-map regressions. It also runs the drone's input, model, damage and HUD regressions. `--pvp-nettest` runs three actual Game instances over UDP on the loopback interface, with normal update/weapon paths, packet loss/duplication and repeated host/client deaths. It also replays old spawn, health and kill messages. `--pvp-drone-nettest` exercises real three-peer drone release, charge ownership, named warnings, team/FFA filtering, fixed expiry, event/request replay, respawn, disconnect and impaired delivery.

The optional native rendering fixture uses a real UDP opponent and normal firearm hits:

```powershell
$env:MW4_RES='1280x720'
$env:MW4_SHOTDT='0.0166667'
$env:MW4_PVP_PROBE='radar-near' # radar-far, drone, drone-far, drone-expired, drone-far-expired, drone-launch, exposed, kill, dead or respawn
.\Breach.exe --map 11 --demo --static --mute --quality 1 --noscale --frames 480 --shot pvp-kill.png
```

The fixture is inactive during ordinary play. Capture mode keeps profile data read-only. Loopback tests do not establish connectivity, firewall behavior or performance between separate physical PCs.

Verified for the radar update on Windows on 1 November 2026:

- Full runner: **18 suites, 1,563 top-level checks**, zero failures on the final run.
- Drone gameplay: **39 passed**, including three launches, denial of a fourth, four-second deadlines, inventory reordering, rejected overlap requests, missing scan-event recovery and per-life reset. Its nested rendered-HUD suite passed **14 checks**.
- Radar visibility: **46 passed**, including anonymous region and proximity geometry, no movement/floor/heading leakage within a region, team/FFA filtering, authorized exact markers and clipping at map edges.
- Real three-player drone/frag UDP: **36 passed**, including successive launches under 10% packet loss and 15% duplication. Accepted host and client intervals matched at four seconds; replayed scan/acknowledgement messages did not refill inventory. Existing PvP UDP: **40 passed**.
- Transport/protocol: **34 passed**, plus **37 network-extension checks**. Protocol 15 is accepted and protocol 14 or earlier is refused.
- Existing LAN movement, PvP/co-op explosives and campaign health ownership: **59 passed**.
- Eight native OpenGL captures were inspected: close and distant radar, close and distant exact scans, both expiry states, named exposure and hand launch. The stripped package also passed the drone suite and rendered a real distant UDP scan from its own directory.

The first broad run exceeded the existing Zombie soak test's 25 ms worst-tick limit once (32.6 ms). The unchanged full rerun passed, with a maximum of 14.7 ms across that soak's maps; the threshold was not relaxed. Drone tests also caught and corrected millisecond rounding at an exact deadline. The UDP timing check compares the accepted scan interval and matching peer deadlines, allowing the existing tenth-second match-clock quantization at receipt.

Earlier verification on Windows on 31 October 2026:

- Full runner: 16 suites passed, 1,415 top-level checks, zero failures. Nested PvP checks include 26 feedback, 27 visibility, 26 lifecycle and 33 health assertions, plus 25 drone checks with 13 HUD assertions. The transport source test covers all nine PvP packet families, including drone events and acknowledgements.
- Three-player PvP UDP: 26 passed. Clients and the host waited at least two simulated seconds before respawning, including repeated fights under packet loss and death received inside the playing frame.
- Drone/frag three-player UDP: 26 passed, including 10% packet loss and 15% duplication. A real client frag dealt 20.680 damage at its measured six-metre falloff, matching the 2.5x multiplier; every peer agreed on health, the teammate stayed unharmed and replaying the detonation caused no extra damage or blast.
- Existing LAN movement/explosives: 59 passed. Transport/protocol: 34 passed; lobby/network extensions: 37 passed.
- Full Extraction UDP: 70 passed, with 11 emergency-supply and 22 combat checks also passing on the drone implementation. The subsequent DLL changes only strengthened the PvP/LAN test fixtures.
- The stripped standalone package passed its drone suite and a native UDP drone capture from its own directory. The preceding PvP package also passed its full PvP suite and death/respawn capture.
- Native captures show a live opponent with a minimap contact and no overhead rectangle, the red confirmed elimination card, the death countdown, and a healthy protected respawn. First-person killcam rendering hides the camera owner's body.
- Four additional native captures show the quadrotor on the player's palm, the hovering drone with enemy boxes and highlighted radar, the remote player's named exposure warning, and complete scan expiry. These use real UDP launches rather than injected HUD flags.

The initial native respawn capture exposed a real frame-ordering error: a host grant could become ready one frame before the local death timer, and the fallback world-death check killed that pending life. The check now excludes pending grants, and the UDP regression receives the lethal hit during a normal playing frame. Other regressions cover restarting before the first snapshot, old kill events beyond the replay window, and leaving a session with pending messages.

Two existing co-op fixtures were corrected without relaxing their health or loot expectations: campaign hooks must be installed after network startup, and an isolated ammo race must suppress the director for its entire duration. The full-runner performance check was rerun without concurrent native rendering after one contended run exceeded its timing threshold.

The added drone exposed a persistent-loadout regression during review: expanding the gadget enum also exposed DRONE in classes used by ordinary modes. Class selection and validation now retain the three grenade choices, with a regression check. A separate LAN test initially retained Extraction's health handler while opening its next PvP lobby; it now resets the games before that transition, asserts clean health ownership and retains the original enemy/self/team damage checks.
