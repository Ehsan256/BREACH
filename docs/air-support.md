# Air support

This page describes purple-smoke support. The separate C130 gadget uses the [guided-bomb implementation](ac130-airstrike.md).

Use **Y** to select **AIR SUPPORT**, then hold/release **G** to throw its purple smoke canister. Remapped keys use the existing gadget actions. There is **one marker per spawn**. Supplies, ammunition pickups, weapon changes and Blackwater revives do not refill it.

Air support is available in all PvP variants except **Evolution / Gun Game**, and in Survival, Zombie, Practice and Blackwater Extraction. WWII keeps its faction weapon restrictions and receives air support alongside frag and smoke.

The marker bounces and arms on the ground. Purple smoke, a marked circle on the minimap, an area outline and an incoming-strike countdown warn players for **four seconds**. The barrage then covers a **10-metre radius** for **2.4 seconds**. Modern matches use a jet with bombs and missiles; WWII uses a twin-engine propeller bomber and bombs. Seven staggered impacts have explosion particles, lights, sound and distance-limited camera shake.

An exposed PvP player takes **95 health damage once per strike**, including through armor. A full-health player survives with 5 health; an injured player can die with normal kill credit. Entering the area during the barrage also counts. Additional visual impacts cannot multiply damage. Team protection and spawn protection remain in force; the caller can hurt themselves. Solid overhead cover protects players. The affected vertical band is eight metres above/below the marker surface.

In cooperative modes teammates remain protected. AI receives 95% of its configured maximum health as base damage, subject to the existing armor and boss rules. Self-damage follows the mode's normal armor and death/downed rules. Practice targets do not grant progression.

The marker, aircraft and ordnance are original in-engine meshes, with the existing throwing hand animation, rotating bomber propellers and falling ordnance. Audio uses the game's existing sound bank; no new external assets are required.

## Networking

Network protocol **27** is required for every participant. The existing throwable channel carries marker requests, trajectories and reliable detonation events. The host validates the current life and spends its per-player charge before accepting a request. Replays, second requests in one life, old-round events and raw player-hit packets masquerading as air strikes are rejected. Rejections reconcile the predicted inventory.

Damage is evaluated only by the host. PvP health and kill credit use the existing authoritative vitals/score paths. Observers receive periodic strike snapshots, so joining during an active barrage reconstructs its current phase without replaying previous damage. Round changes clear the support state. Accepted strikes continue after their caller dies or leaves, while retaining their original team protection.

## Validation commands

From the build folder:

```powershell
.\Breach.exe --air-support-test --mute
.\Breach.exe --air-support-nettest --mute
.\Breach.exe --alltests --mute
.\Breach.exe --pvp-nettest --mute
.\Breach.exe --pvp-drone-nettest --mute
.\Breach.exe --ww2-nettest --mute
.\Breach.exe --evolution-nettest --mute
```

Native capture runs the actual renderer and a real local UDP opponent. Set `MW4_PVP_PROBE=air` or `air-ww2` and optionally `MW4_AIR_CAPTURE_AGE` to the desired phase after smoke activation:

```powershell
$env:MW4_PVP_PROBE='air-ww2'
$env:MW4_AIR_CAPTURE_AGE='4.2'
.\Breach.exe --demo --static --mode 1 --map 24 --shot air-support.png --mute
```

Loopback tests do not replace testing on separate physical LAN devices.

## Recorded validation (2026-11-02)

- Windows w64devkit build completed successfully in `build_ww2`.
- Air-support gameplay/geometry: **47 passed**, including every mode, real marker physics, 95-health damage, armor, cover, friendly/spawn protection, death credit, one-hit limits and Blackwater revive restrictions.
- Real three-participant loopback UDP: **25 passed**, including client and host launches, host/client health agreement, inventory rejection/refill, late join, stale packets, attribution recovery, co-op AI deaths and duplicate-credit prevention.
- Complete regression runner: **all 20 suites passed**.
- Existing network regressions: PvP **46**, drones **36**, WWII **20**, Evolution **49**, core networking **34 + 37**, grenade/LAN overhaul **59**, Extraction co-op **70** passed, with zero failures.
- Native OpenGL captures inspected the purple marker area, warning HUD, minimap, falling ordnance and bombardment in both modern PvP and WWII. Actual UDP opponents ended at **5 health** in both captures.

Logs and captures are retained in the ignored `build_ww2` folder. Tests ran on one PC; separate-device LAN and a long human balance match remain unverified. Captures were muted, so sound-device playback was not auditioned.
