# Multiplayer validation

Run the automated regression bundle against a completed build, with the game
closed:

```powershell
powershell -NoProfile -File tools/validate-multiplayer.ps1
```

The bundle covers actual local UDP squad delivery, paid team support, adaptive
difficulty snapshots, host-approved unstuck recovery, reconnects, repeated
death/respawn, team changes, and Extraction. Reconnect fixtures exercise packet
loss, duplication, and different update rates. Reliable-channel tests cover
delayed/reordered acknowledgements. These checks do not establish real physical
network latency or human difficulty preferences.

Each run saves per-suite logs and a JSON manifest with engine hash, machine,
protocol, elapsed time and exit codes. `-Suites nettest,pvp-nettest` selects a
smaller bundle. Do not compile/link or run another game against the same build
folder during validation.

## Physical two-PC checklist

Both PCs need the same protocol-37 build. Use a copy of the build on the second
PC; compare the engine SHA-256 hashes before testing. Automated loopback checks
are separate from the following physical checks.

| Scenario | Expected result |
| --- | --- |
| Host at 60 FPS, client at 30 FPS, then 144 FPS | Movement, shooting, revival and markers remain usable; no simulation-speed advantage. |
| Disconnect client networking for 10–15 seconds | Client stops local gameplay, displays reconnect status; its host-owned body remains vulnerable. |
| Host damages disconnected body, then restore network | Same player ID, life and equipment return with the reduced health; no redeploy/refill. |
| Body dies during interruption | Returning client remains dead; normal mode-specific revive/Space rules apply. |
| More than 30 seconds disconnected | Host releases the reserved body; old credential cannot reclaim it. Extraction ends on terminal connection failure. |
| Explicit Leave followed by Join | Old resume credential is revoked; reconnect is not a free-life action. Extraction's elimination rule remains. |
| One-way and two-way interruption | Recovery requires acknowledgement of authoritative state; merely resending HELLO cannot unfreeze a body. |
| Zombie support bought simultaneously by two clients | Shared points are spent only on accepted purchases; ammo is delivered once; later joins do not receive historical purchases. |
| New wave after heavy squad losses | Subsequent wave pressure eases within bounds; existing enemies never gain health during a fight. |
| Dust II wall/ramp movement and death/revive repetitions | Players retain control; safe unstuck cannot move a healthy clear player or cross a wall. |

Physical two-PC playtesting requires the second machine and is not represented
by the local automated results.
