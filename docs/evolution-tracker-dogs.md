# Evolution tracker dogs

Hosts can choose **RECON GADGET: DRONES / DOGS** in the Evolution lobby, or **Evolution Recon** in Match Rules before deploying. The selection is shared with clients and stays fixed for the match. Drones remain the default and keep their existing three charges, immediate all-enemy scan and four-second duration. The separate decoy and final-Katana warning remain available.

With Dogs selected, every respawn grants three trackers. Select the tracker slot and press/release the grenade key (G by default). A deployment selects the nearest living opponent. It cannot reveal anyone until the dog physically reaches that player on the same floor with an unobstructed contact ray. Contact gives its owner a precise minimap marker and body outline for three seconds; the target sees the owner's name. Killing a tracker stops its pursuit or active reveal. Weapon promotion and kills do not refill dogs.

Trackers have 100 health without armor. Hitscan damage comes from the registered gun's damage, distance falloff and Evolution multiplier, with per-shot/pellet deduplication and fire-rate validation. Launcher and RPG blasts use their normal human blast budget and existing arming rules. Walls protect dogs from shots and explosions. Dog kills never award a player kill, weapon stage, XP or rivalry event.

Pursuit runs only on the host, using the existing navigation grid, collision sweeps, stairs and floor queries. Dogs have a 30-second pursuit limit, no teleporting, and cancel when the owner or target dies, disconnects or changes life. The host replicates stock, health, contact time and position; ordered revisions prevent stale snapshots from restoring health, stock or expired reveals. Clients interpolate world positions. New protocol 59 requires matching builds.

The Christmas working-dog model is reused and improved with knee joints, lower legs, paws, muzzle detail, a tracking harness, directional running and a collapse animation. A brief support-hand signal releases the tracker. Nearby dogs have a visible health bar; footsteps and an incoming-tracker warning provide counterplay. Audio reuses existing game sounds.

## Validation

Native Windows build succeeded (420 translation units). The focused validation totals **687 passing checks, zero failures**:

| Native suite | Passed |
| --- | ---: |
| `--evolutiondogtest` | 36 |
| `--evolutiondognettest` | 16 |
| `--pvp-drone-test` | 64 |
| `--pvp-drone-nettest` | 42 |
| `--evolution-test` | 139 |
| `--evolutiondecoytest` | 26 |
| `--matchsettingstest` | 40 |
| `--christmas-test` | 222 |
| `--christmas-presentation-test` | 21 |
| `--christmas-nettest` | 81 |

The dog fixtures exercise actual G input, nearest-target selection, physical pursuit, wall collision, three-second contact reveals, expiry, every registered hitscan gun's damage, shot deduplication, promotion timing, blast cover, death, respawn and unchanged drone behavior. The network fixture uses three actual UDP peers and checks host configuration, 10% packet loss/duplication, stock, contact warnings, replicated live M4 damage and dog death, rematch, disconnect and late join. A remote M4 removes 29.5 health per accepted shot in its test lane; the dog dies on the fourth hit without granting a player kill or promotion.

Seven failures in older drone/decoy fixtures were reproduced against the pre-change engine. Those fixtures expected automatic respawns and a fixed M4 starting weapon. They now send the real respawn key and select a reproducible M4 basket where the test explicitly fires M4 rays. Their assertions pass without changing normal drone, respawn or decoy rules.

Native game captures were generated and visually inspected with:

`tools/capture-evolution.ps1 -Build build_evolution_dogs_visual -Only dogs,dogs-deploy`

They cover the dog silhouettes and articulated legs, ground alignment, health bars, incoming-tracker warning, exposure timer, minimap marker, gadget labels and support-hand release signal. The capture fixture verifies that the release has no grenade, pin or quadcopter attached. Captures are presentation fixtures; the separate gameplay/network tests establish the actual launch and damage behavior.

Local receipts: `build_evolution_expansion_review/headless-dogs-delivery.json`, `headless-dogs-release.json`, and `build_evolution_dogs_visual/evolution-after-captures.json`. The final dog and Evolution tests were rerun after the promotion-window fix; the wider passing suites and renderer checks preceded that isolated combat change. Build artifacts and captures are not committed.

The network tests run on one PC, not a physical multi-PC LAN. Map areas that cannot be reached through the current navigation/collision data cause a tracker to time out without revealing its target. These checks do not establish performance in a full 16-player human session or replace extended playtesting.
