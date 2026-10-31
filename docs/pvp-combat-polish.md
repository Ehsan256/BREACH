# PvP combat polish

Human matches now use a two-second death countdown before the host grants a new life. The client also waits two seconds after displaying its death, so network delay cannot shorten that countdown. Search & Destroy retains its one-life-per-round rule. Respawning clears aiming, reload phases, buffered attacks, grenade cooking and killcam playback.

Hostile overhead names and health rectangles are hidden in PvP. Physical body/head hit detection remains active. The north-up minimap shows living human opponents continuously in red, teammates in blue, floor differences and mode objectives. UAV adds enemy headings. Friendly markers and non-PvP displays remain available.

A confirmed enemy kill displays a red animated elimination card with the victim name, headshot/multikill variation and the existing hit-confirm sounds. Rejected, friendly, self and duplicate events do not produce an elimination reward. The scorecard shows the match's points, kills and deaths.

Legacy LAN maps without objective manifests also use the managed TDM/FFA lifecycle, using their existing nine spawn positions. This does not register new global rules or change those maps' solo/co-op behavior.

## Combat and network authority

- The host resolves armor before health, kill credit and scoring. Authoritative health, armor, healing, pickups and regen perks are replicated to peers. Client movement reports cannot restore health or resurrect a dead player.
- `PV` snapshots carry a match epoch, increasing sequence, player life and respawn deadline. `PS` grants are consumed once per life; future-match grants are retained until their snapshot arrives.
- `HP` reports carry the match and both participants' lives. Dead shooters and old-life reports are rejected. Already-launched grenades and deployed sentries can still credit an owner who dies before impact.
- `PH` vitals and `PF` hit confirmations use increasing per-player revisions. `PK` elimination events use a bounded replay window. Late packets cannot affect a new life or repeatedly award ammo/XP.
- The PvP receiver only accepts host-state packets from the connected host. Leaving a session clears queued state and mode callbacks.
- Free-for-all firearm and melee targeting respect FFA hostility even when players share an underlying lobby team number.

All players must use protocol **12**, preferably the same packaged build. Older builds are refused by the existing version check.

## Validation

Native regression entry points:

```text
Breach.exe --pvptest --mute
Breach.exe --pvp-nettest --mute
Breach.exe --alltests --mute
Breach.exe --lan-overhaul-test --mute
Breach.exe --nettest --mute
Breach.exe --extraction-nettest --mute
```

`--pvptest` includes the match rules, rendered HUD/visibility, elimination animation, health authority, packet ordering, source authentication and legacy-map regressions. `--pvp-nettest` runs three actual Game instances over UDP on the loopback interface, with normal update/weapon paths, packet loss/duplication and repeated host/client deaths. It also replays old spawn, health and kill messages.

The optional native rendering fixture uses a real UDP opponent and normal firearm hits:

```powershell
$env:MW4_RES='1280x720'
$env:MW4_SHOTDT='0.0166667'
$env:MW4_PVP_PROBE='kill' # radar, dead or respawn also supported
.\Breach.exe --map 11 --demo --static --mute --quality 1 --noscale --frames 480 --shot pvp-kill.png
```

The fixture is inactive during ordinary play. Capture mode keeps profile data read-only. Loopback tests do not establish connectivity, firewall behavior or performance between separate physical PCs.

Verified on Windows on 31 October 2026:

- Full runner: 16 suites passed, 1,414 top-level checks, zero failures. Nested PvP checks include 26 feedback, 27 visibility, 26 lifecycle and 33 health assertions.
- Three-player PvP UDP: 26 passed. The first client respawn took 2.020 simulated seconds; the four impaired exchanges and the in-frame host-death regression each took 2.000 seconds in the final run.
- Existing LAN movement/explosives: 58 passed. Transport/protocol: 34 passed; lobby/network extensions: 37 passed.
- Full Extraction UDP: 70 passed, with 11 emergency-supply and 22 combat checks also passing against the same final DLL.
- The stripped standalone package passed its PvP suite and a native UDP death/respawn capture from its own directory.
- Native captures show a live opponent with a minimap contact and no overhead rectangle, the red confirmed elimination card, the death countdown, and a healthy protected respawn. First-person killcam rendering hides the camera owner's body.

The initial native respawn capture exposed a real frame-ordering error: a host grant could become ready one frame before the local death timer, and the fallback world-death check killed that pending life. The check now excludes pending grants, and the UDP regression receives the lethal hit during a normal playing frame. Other regressions cover restarting before the first snapshot, old kill events beyond the replay window, and leaving a session with pending messages.

Two existing co-op fixtures were corrected without relaxing their health or loot expectations: campaign hooks must be installed after network startup, and an isolated ammo race must suppress the director for its entire duration. The full-runner performance check was rerun without concurrent native rendering after one contended run exceeded its timing threshold.
