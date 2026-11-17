# LAN movement and throwables

All peers must use the current protocol **45**. The original synchronization work below introduced protocol 15; subsequent changes are recorded in [the architecture history](ARCHITECTURE.md#network-protocol-versions). Older builds are rejected during the existing handshake. The UDP lobby, discovery, password, reliable event channel, voice relay, and co-op architecture remain in use. See [PvP combat polish](pvp-combat-polish.md) for the current human-match lifecycle and health authority.

## What changed

Remote operators now draw the selected weapon from the same fourteen weapon meshes
used by the local viewmodel, instead of a generic rifle for the standard weapons.
First- and third-person guns share the generated metal, polymer and wood maps;
weapon camo and supported optics, suppressors and foregrips are carried to peers.
Magazines, slides/actions and the Bastion cover are separate moving pieces.

Protocol 14 appends cosmetic handling state to the sequenced `P` snapshot: flags,
camo, reload phase, progress within that phase, shell count, action progress and
shot counter. The same reload keyframe tracks drive the visible magazine and
support-hand targets, including empty reloads and shell loading. Aim/pitch,
crouch, sprint, equip, inspect, throw and melee poses accompany firing flashes,
weapon cycles and nearby weapon/reload sounds. These are third-person poses on
the operator skeleton; the first-person camera/arms are not copied into the world.

The host preserves ownership checks and forwards validated presentation state to
other peers. Reordered movement cannot restore an old weapon/animation. Presentation
never grants ammo, health, damage or movement. Disconnect/session cleanup removes
old presentation state. Both PCs must use the rebuilt protocol-15 game.

`--pvp-nettest --mute` includes all fourteen weapon states through a real
owner-to-host-to-third-player UDP relay. `--experience-test --mute` covers invalid
states, spoofed senders, stale snapshots and finite weapon/reload transforms.
Physical two-PC and adverse-network visual playtesting remains required.

Human players previously advanced their rendered positions only when a packet arrived. Applying a fixed interpolation factor at 20 Hz still produced visible steps, and there was no movement sequence number to reject old packets. The clock also stored absolute performance-counter seconds in a float, losing precision on PCs with long uptimes.

Player snapshots now carry the owner's sequence number and source time. Relays preserve those fields. Each remote player has a bounded buffer rendered every frame, with shortest-arc yaw interpolation, a jitter-dependent 60–150 ms presentation delay, and at most 100 ms of velocity extrapolation capped at 15 m/s. Teleports, life-state changes, and long gaps reset the buffer. Local movement remains immediate; the buffer does not move the local camera or alter authoritative gameplay poses. The send clock preserves its 20 Hz remainder and measures time relative to process startup. Rendered operator animation state belongs to the current game/session and is pruned when players leave.

Player grenades and launcher rounds previously existed only in the thrower's Game instance. Other players could neither see them nor receive their flash exposure. Soldier grenades used projectile-list disappearance as a detonation signal, which could confuse loss or stale snapshots with an explosion.

The host now owns throwable identities, physics, bounces, fuses, launcher arming, detonations, AI damage, and player damage routing. Clients send reliable throw requests and show a predicted projectile while waiting for the host entity. Requests are bound to the sending peer and checked for life state, epoch, sequence, distance, finite values, launch speed, weapon type, and rate. Rejected validly parsed requests remove the pending visual and refund the consumed throwable. This extends the existing trust model; it is not an inventory anti-cheat system.

Spawns and detonations use reliable events. Motion refreshes run at 15 Hz and are disposable. Clients never infer a blast from a missing snapshot or run its damage locally. Tombstones suppress duplicate effects and resurrection by late packets. The host resolves blast falloff and solid-cover visibility once, then sends damage through the existing armor and spawn-protection path. Self damage remains enabled; co-op and TDM teammates are protected, while FFA permits damage regardless of team. Flashbangs affect nearby teammates even with friendly damage disabled, using host-evaluated distance, facing, and cover. Enemy grenades use the same lifecycle. An in-flight grenade retains its team policy when its owner disconnects.

LAN physics uses bounded substeps and swept world collision; solo retains its existing trajectory and simulation cadence. Launcher rounds retain the 3 m arming distance, and also collide with eligible remote player capsules. Bounce audio is an expendable sequenced cosmetic event; blast/flash/smoke effects are deduplicated. Smoke is included in late-join state with elapsed lifetime. Match epochs clear previous projectiles and exposure. Throwable simulation and incoming damage continue while a LAN player is paused or dead.

Extraction's repeated interaction leases are unreliable updates rather than reliable queue entries. Campaign snapshots remain frequent; joins, chapter changes, newly claimed loot, result changes, and periodic checkpoints use reliable delivery. This reduces head-of-line blocking without creating another transport.

## Diagnostics and checks

**F4** toggles the optional LAN overlay. It shows measured RTT, RTT jitter, probe loss, packet/byte rates, reliable queue depth/retries/drops, remote source cadence, buffer depth/delay, arrival jitter, extrapolation duration, stale samples, resets, and connection status. Probe loss is specifically unanswered ping probes, not a claim to measure all dropped UDP traffic. The host has no single RTT/loss value for its entire lobby; those fields are marked unavailable. Target send rates are labeled separately from measurements.

Run these beside a freshly built engine:

```text
Breach.exe --lan-overhaul-test --mute
Breach.exe --nettest --mute
Breach.exe --alltests --mute
Breach.exe --extraction-nettest --mute
```

The new suite uses real loopback UDP sockets with one host and two clients, including loss/duplication injection. Jitter/reordering and frame-rate comparisons use deterministic snapshot-delivery tests. These are separate from testing on two physical LAN PCs. The ordinary regression runner and network extras cover existing modes, collision, AI, weapons, lobby/password handling, revival, lag compensation, voice, disconnects, and rendezvous.

Remaining architecture limits: players still own their movement and report their health, while armor is applied by the damage recipient. This change does not provide a fully server-simulated player controller, host migration, encrypted transport, or inventory anti-cheat. The reliable queue remains bounded; extreme sustained outages can exhaust it, and its drop count is exposed in the overlay. Separate-PC firewall/Wi-Fi behavior and subjective multiplayer feel require a physical LAN playtest.

## Executed validation (updated 2026-10-29)

| Check | Result |
| --- | --- |
| Fresh MinGW C++17 build, followed by incremental builds after fixes | Passed |
| LAN overhaul suite | 57 passed, 0 failed |
| Existing complete regression runner | 1,326 checks passed, all 16 suites passed |
| Existing transport and network extras | 34 + 37 passed, 0 failed |
| Extraction UDP integration | 48 passed, 0 failed; full campaign, shared result, revival, late join, restart, host loss |
| Native OpenGL host capture | Passed; F4 overlay inspected at 1600×900 |
| Separate graphical host/client processes on localhost | Joined successfully and continued running; physical LAN not tested |

Native host/client captures were performed during the preceding LAN update; the latest combat update reran the automated suites listed above.

The LAN suite covers 30/60/144 FPS presentation, yaw wrapping, stale/invalid samples, bounded extrapolation, jitter/reordering, two connected clients, stop convergence, both throw directions in four modes, flash facing/cover, paused recipients, 25% packet loss and duplication, smoke late join, soldier grenades, M320 duds/armed impacts, TDM/FFA damage, AI/player blast damage together, invalid-request refunds, foreign-endpoint injection, disconnect during a throw, and match reset.

The first expanded test run found a bystander inside the armed-launcher test's muzzle area; the fixture now leaves that area clear, while the separate dud test remains. The first full regression run exposed changes to solo simulation/RNG cadence and a 25.35 ms soak scheduling spike. Restoring the original offline grenade path made all 16 suites pass with their original assertions and timing limits. An earlier network test also caught FFA's explicit override of lobby team protection; that rule is preserved. Initial failing logs are retained with the local build alongside the passing logs.

Protocol 11 retains finite Extraction ammo accounts, cumulative pickup grants, reserve correction and support-cache replication. It adds reserved emergency crates, bounded poison-projectile snapshots, deduplicated attack effects and recovery-duration snapshots. See [combat balance](combat-balance.md) and [Blackwater attack validation](blackwater-combat-polish.md).
