# Infection

Host a LAN lobby and select **Infection**. Everyone needs the same build (network protocol 67). The existing supported arenas, lobby, rematch, and map-voting paths are unchanged.

## Round rules

Two connected players start a ten-second preparation period. Patient Zero rotates between rounds. The infected win when every human has been converted. Humans win only when the timer expires with at least one survivor. Killing all currently living zombies does not end the round: infected respawns are unlimited, with the normal delay. Late arrivals join the infected team. Rescue and reinforcement-pool victories are disabled, including old saved host settings.

| Starting players | Duration | Runner Patient Zero HP | Patient Zero respawn |
| --- | ---: | ---: | ---: |
| 2 | 3 min | 150 | 3 s |
| 3 | 4 min | 175 | 2.5 s |
| 4 | 4 min | 200 | 2 s |
| 5–6 | 4 min | 225 | 2 s |
| 7–8 | 5 min | 250 | 1.5 s |

Other infected respawn after two seconds. Patient Zero's opening health multiplier also applies to the selected form. Last Survivor receives 125 health, a small speed bonus, and the existing periodic approximate location warning. Disconnecting zombies does not bypass the survival timer.

## Choose your infected

Open **Settings → Gameplay → Choose your infected**, or the same button in Infection multiplayer setup. The four cards contain images rendered from the actual textured Extraction meshes, class descriptions, and statistics. Use arrows, 1–4, or click a card, then confirm. The preference is saved and applied to the next infected spawn; it cannot heal or swap a living character. **C no longer changes forms.**

| Form | Standard HP | Role |
| --- | ---: | --- |
| Runner | 150 | Fast melee flanker; 30% more sprint endurance. |
| Bileweaver | 125 | G throws glowing poison after a 0.22-second wind-up; four-second recharge. |
| Ironhide | 585 | Slow, durable melee threat; health increased 30%, claw damage remains 180. |
| Screamer | 140 | G uses one scream per life, revealing humans to all infected for three seconds. |

Tap fire to claw or hold for a lunge. Existing cover, range, cooldown, and poison collision checks still apply. Runner and Ironhide retain their rally howl on G. Bileweaver and Screamer use G for their class abilities instead. Right click listens for all forms; it never launches poison. The covered-entrance choice remains on 1/2 during respawn.

Screamer has long volumetric hair and a torn gown on the existing licensed Siren rig, including a full scream pose. Her scream plays globally on the voice bus, respecting audio settings. Humans receive an exposure warning; living infected receive live human markers through cover and a temporary north-up radar. Markers disappear on conversion, death or expiry. The host validates class, life, spawn protection and remaining charge. Reliable snapshots carry a monotonic audio cue; duplicate packets cannot repeat it. Charges return on respawn, while the cue history prevents delayed packets from replaying an old scream.

Poison retains its swept host collision, damage and four-second cooldown. Its glowing core, moving trail, bubbling pool and at most two nearby visible lights provide readable feedback without adding network particles.

## Human equipment

Humans have their compatible primary and sidearm, with **unlimited reserve ammunition**. Magazine capacities, reload animations, and firing rates remain unchanged. The reserve HUD displays INF.

**Y** selects between exactly two mode-specific gadgets. **G** (or the rebound grenade-use key) deploys the selected gadget:

- **Flare ×3 per round:** a visible, collision-checked throw. Each flare independently illuminates nearby surfaces for eleven seconds after landing. Ignition audio is positional. At most three nearby flare lights are submitted per view.
- **Last Light ×1 per round:** three seconds of green, grainy, flickering emergency night vision with a short countdown. Limited visibility, no thermal silhouettes, and no sight through walls. Expiry, death, conversion, or round completion disables it.

Charges belong to the round, not the spawn/loadout. The host validates the epoch, life, team, remaining uses, and request sequence; retries and duplicate packets cannot create additional uses. All charges reset at the next round. Normal drones, aircraft, grenades, distraction bottles, and unlimited thermal are unavailable in this mode.

**F** toggles the existing close-range flashlight. **E** operates sector breakers and shutters. **V** sends the existing sector radio cue. Health caches, alarm cans, blood trails, surface footsteps, arena events, and infected listening remain available. Ammo transfers and caches cannot exceed the normal reserve capacity; unlimited reserves make scavenging optional. Random events finish before the final 25 seconds.

## Validation entry points

- `--infection-screamer-test`: class/input routing, per-life charges, reveal privacy/expiry, snapshot validation, animated mesh and offline recorded-sound playback.
- `--infection-loadout-test`: settings, controls, stamina tuning, consumption limits, collision, vision expiry, reloads, and per-round resets.
- `--infection-test`: two-to-eight-player respawn loops, both outcomes, disconnections, routes, and snapshot validation.
- `--infection-expansion-test`: classes, poison damage, added maps, and packet fragmentation.
- `--infection-expansion-nettest`: four real loopback UDP peers, packet loss/duplication, class selection, three flares, one vision use, Screamer selection/respawns/G activation/audio cue deduplication/team reveal, damage, and maximum-size fragmented snapshots.
- `--pvp-nettest`: existing multiplayer lifecycle, Infection conversion, tactics, map rematch, unlimited respawns, and timer victory.
- `tools/capture-infection.ps1`: actual-renderer views `picker`, `nightvision`, `flares`, `survivor`, `infected`, `attack`, `scream`, and `poison`. These scripted visual fixtures are not multiplayer tests.

[Creature credits](extraction-mode.md#imported-creature-characters) and [soundtrack credits](../assets/infection/audio/CREDITS.md).

## Screamer validation — 2026-12-01

Built with `build.ps1 -Out build_infection_loadout_review -MaxJobs 4 -SkipOptionalMaps -UsePch -StripDebug`.

| Native suite | Passing checks |
| --- | ---: |
| infection-screamer-test | 29 |
| infection-loadout-test | 29 |
| infection-test | 166 |
| infection-expansion-test | 37 |
| infection-expansion-nettest | 27 |
| pvp-nettest | 183 |
| pvptest | 496 |
| pvp-health-test | 41 |
| settingstest | 80 |
| extraction-test (including asset/combat sub-suites) | 499 |

The four-peer UDP run exercised class selection, conversion and respawn, remote
G activation, one-time scream cues on both teams, exact reveal expiry, old-life
request rejection and charge replenishment, plus authoritative poison damage.
It includes 12% packet loss and 15% duplication, and a saturated eight-player
fragmented snapshot under 15% loss and 20% duplication. Existing Infected maps,
rematches, human equipment and PvP lifecycle checks also passed.

The tactical snapshot fixture now uses a valid transport epoch and verifies
out-of-order fragment reassembly. Its previous zero-epoch setup only worked
while that fixture fit in a single packet; the larger class state exposed it.

The actual OpenGL renderer was captured with the four-card picker, Screamer's
scream pose and temporary human reveal, and glowing airborne poison/pools.
These are scripted visual fixtures, separate from the UDP tests. The native
Screamer test also evaluates the mesh through scream and death motion and
renders the packaged recording through the offline mixer, checking audible
output without clipping.

LAN testing used four real UDP peers on this PC, not four separate physical PCs.
The normal `build` folder was not modified. All LAN participants must use
protocol 67 builds; mixed older versions are rejected during the handshake.
