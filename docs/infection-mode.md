# Infection

Host a LAN lobby and select **Infection**. Bot fill pads small lobbies: selecting the mode defaults to three bots (host-adjustable with **BOTS**, 0-7, capped at eight participants), so solo and 2-4 friends get a full round. Survivor bots follow a human survivor and shoot infected on sight; infected bots hunt the nearest survivor and claw (Runner/Knightmare/Harpy forms, no abilities). With at least two humans, Patient Zero rotates among the humans only; a solo human can start on either side. Nobody can be clawed or shot during the first three seconds of the hunt. In the final minute, a coarse location pulse cycles through every survivor every 15 seconds, so camping out the clock stops working. Everyone needs the same build (network protocol 83 / snapshot IF19). The existing supported arenas, lobby, rematch, and map-voting paths are unchanged.

## Round rules

Two connected players start a ten-second preparation period. Patient Zero rotates between rounds. The infected win when every human has been converted. Humans win when the timer expires with at least one survivor, or when the horde has exhausted all its lives. Each zombie has a limited number of respawns per round: twenty by default, and the host chooses 0 to 20 with **ZOMBIE RESPAWNS** on the setup screen or in the match settings (a change applies from the next round). Zombies see how many they have left. Humans also win early once no zombie is alive or waiting to respawn. Late arrivals join the infected team. The rescue ending is disabled, including old saved host settings.

| Starting players | Duration | Patient Zero opening HP (base 150) | Patient Zero respawn |
| --- | ---: | ---: | ---: |
| 2 | 3 min | 150 | 3 s |
| 3 | 4 min | 175 | 2.5 s |
| 4 | 4 min | 200 | 2 s |
| 5–6 | 4 min | 225 | 2 s |
| 7–8 | 5 min | 250 | 1.5 s |

Other infected respawn after two seconds. Patient Zero's opening health multiplier also applies to the selected form, so a Runner Patient Zero has two thirds of the figure above. Last Survivor receives 125 health, a small speed bonus, and the existing periodic approximate location warning. If every zombie disconnects, the humans win.

## Choose your infected

Open **Settings → Gameplay → Choose your infected**, or the same button in Infection multiplayer setup. The eight cards contain images rendered from the actual textured in-game meshes, class descriptions, and statistics. Use arrows, 1–8, or click a card, then confirm. The preference is saved. During an active round, confirming a different form retires the current infected body and automatically redeploys it after two seconds. This does not award a kill, add a death or consume a respawn ticket. Dead players keep their existing respawn schedule; an exhausted player cannot regain a life by changing forms. Humans select the form they will use if infected. **C no longer changes forms.**

| Form | Standard HP | Role |
| --- | ---: | --- |
| Runner | 100 | Fastest form (speed 1.82; reduced by 30% from 2.6); unlimited sprint stamina; claw damage 70. |
| Bileweaver | 125 | G throws glowing poison after a 0.22-second wind-up; four-second recharge. |
| Ironhide | 450 | Slow, durable melee threat; claw damage 700. |
| Screamer | 140 | G uses three screams per life, revealing humans to all infected for three seconds. |
| Harpy | 125 | High steerable leap, endless running, no fall damage; left-click claws deal 40 damage (three hits against 100 HP). |
| Teleporter | 135 | G flanks the nearest human within 8.125 m, twice per life; 1.9 m landing. |
| Knightmare | 160 | G hooks objects or human bodies within 96 m; 2.78-second cooldown, 15% human-damage resistance, additional moving swing armor, wall cling and a 60-damage ambush claw. Base claws deal 55. |
| Ceiling Stalker | 120 | G enters a frame from outside and climbs onto the ceiling, or grips any reachable solid surface within 32 m and runs across adjoining walls, floors, roofs and ceilings. LMB pounces for 65; ground claws deal 40. |

Tap fire to claw or hold for a lunge. Existing cover, range, cooldown, and poison collision checks still apply. Runner and Ironhide retain their rally howl on G. Bileweaver, Screamer, Teleporter, Knightmare and Ceiling Stalker use G for their class abilities instead. Right click listens for all forms; it never launches poison. The covered-entrance choice remains on 1/2 during respawn.

Ceiling Stalker can reach a building's interior ceiling with one G from outside a reachable doorway or window. The route sweeps its entire compact collision body, clears the frame header and climbs to the actual ceiling. Upper-window routes can bend upward around porch cover. Solid walls, closed openings and undersized passages still block entry. A lock marker identifies usable frames and surfaces. G grips any reachable solid surface, including floors, slopes, glass, walls and ceilings. WASD runs along it at 7.8 m/s, carrying your direction through inside corners and around outside roof edges. Forward starts by climbing when you attach to a wall; strafe moves across it. Mouse yaw steers movement along the surface. Non-solid scenery, water and empty sky cannot be used as supports. The camera remains upright and mouse look stays live. Space drops safely or cancels a pending entry.

Click LMB while attached to deliberately pounce along the selected aim. A short inhale warns nearby humans before release. Contact deals 65 damage once, with a seven-second recharge and a longer vulnerable recovery on a miss. A successful downward hit slides clear of the human's body during recovery. Surface movement and drops alone never deal damage. Humans can shoot the same hanging body they see, and the Stalker has no armor bonus. Its pale, continuous body uses nine authored animation clips, with quiet positional scratching while attached.

Humans who stay within a small area for five seconds generate an intermittent heartbeat direction within 15 m. The Stalker receives broad directional arcs, not exact positions or silhouettes. Leaving the area clears that tracking. The existing class settings, respawn limits, conversion rules and round outcomes also apply to this form. See the [Ceiling Stalker validation](ceiling-stalker-validation.md) for its original introduction and [surface-running results](infected-surface-tests.json) for the current follow-up.

Screamer has long volumetric hair and a torn gown on the existing licensed Siren rig, including a full scream pose. Her scream plays globally on the voice bus, respecting audio settings. It interrupts the positional zombie vocal channel and holds other growls until the reveal ends. Humans receive an exposure warning; living infected receive live human markers through cover and a temporary north-up radar. Markers disappear on conversion, death or expiry. The host validates class, life, spawn protection and remaining charge. Reliable snapshots carry a monotonic audio cue; duplicate packets cannot repeat it. A fresh scream can start when the previous three-second reveal has ended. All three charges return on respawn, while the cue history prevents delayed packets from replaying an old scream.

Poison starts a local hand wind-up immediately on G. During the 0.22-second wind-up, running, strafing and aim remain live; the host samples the current body and aim at release. One G press during the last 200 ms of the four-second recharge or claw recovery is buffered. Pausing, death, class redeployment and a new round discard buffered input. The green recharge ring fills continuously, pulses READY, and reports RECHARGING, THROW BLOCKED, SPAWN PROTECTED or a busy/connection state when appropriate. A wall appearing during wind-up cancels release and refunds recharge.

The 14 cm poison blob sweeps against human capsules and visible static world triangles, including grazing contact. Human collision follows current jumping and crouching bodies. LAN projectile presentation smooths corrections and continues between snapshots, with cover checks on the displayed motion. Infection snapshots carry a millisecond match clock so the 200 ms input buffer and 220 ms release stay aligned. Only the host applies damage and sends the green hit confirmation; duplicate requests and receipts cannot repeat a projectile or hit cue. Wet impacts reuse the existing toxic-splash sound.

Direct hits deal 30 damage. Ground pools last three seconds and deal **10 damage per second** while a human stands in them. Overlapping pools share that rate. Damage is accumulated from exposure time and normally sent in five-damage batches every half second; leaving or expiry flushes only earned fractional damage. Cover and ground-height checks protect humans behind walls or above the pool. Pools lose glow, light and bubbles during the final 0.85 seconds while retaining their readable danger footprint. At most two nearby visible poison lights are submitted per view.

Harpy has an independent model with swept cranial quills and ribbed arm membranes instead of Screamer hair and clothing. Its replacement anatomical head has a narrow hooked nose, pointed ears and individual fangs, with an original pale facial texture. Harpy and Knightmare take no fall damage, including falls unrelated to an ability. Landing on a human never deals damage. Harpy's clicked melee deals 40 damage; Knightmare's deals 55, or 60 for the first successful ambush hit. Ordinary range, collision and cooldown checks apply.

Teleporter uses the pale anatomical body and birdlike gait described below, with hooked shoulders and a fitted sculpted face. G chooses the nearest living human within **8.125 metres**, preferring a landing behind their current facing and trying either side when the rear is blocked. Every candidate lands **1.9 metres** away, half the previous preferred distance. Walls, low ceilings, occupied positions, deep water and kill volumes reject unsafe destinations without spending the charge. Valid rear/side destinations are ranked for body clearance, ground level and four short approach steps; a blocked first step disqualifies a destination. A small purple bracket marks the nearest human only when in view and unobstructed. Failed requests show OUT OF RANGE, LANDING BLOCKED, NO CHARGES, RECHARGING or SPAWN PROTECTED; a delayed connection times out explicitly. Reliable request identities prevent repeated packets from spending another charge.

Teleporting preserves held movement, redirects horizontal running/strafe momentum into the new facing, and keeps vertical aim. A 150 ms purple pulse stays at the screen edges; mouse input remains live. A click during the request or first 150 ms after arrival starts one normal claw on arrival if the click is still at most 150 ms old. Teleporting causes no automatic damage. Teleporter claws use **1.5 metres of surface reach** on both client and host, leaving roughly 5–6 cm of approach on flat ground. Step closer and click: the ordinary 0.36-second contact animation and 0.95-second attack cadence still apply. The former 1.2-second combat lockout is removed; only repeated G activations retain a 1.2-second debounce. Purple smoke, positional horror audio and **CHECK YOUR SIDES AND BACK** warn the human. The host chooses the destination and waits for the owner's acknowledgement before accepting new movement, preventing old packets from restoring the previous body. Two charges return each life; a new round clears the cue history.

Knightmare wears a fitted black hood and split mantle on its anatomical seventeen-bone body, with twelve authored animation clips, including a folded window vault. Its original head is replaced by a sculpted charcoal face with hollow cheeks, a curled wide grin and individual teeth. Crimson irises and the smile edge are attached 3D geometry, with a red emissive pass visible through 50 metres and completely disabled beyond that distance. Distant rendering submits only the glowing surfaces, and a visibility ray prevents walls outside the normal fog draw distance from exposing them. A facing check hides the distant face from behind its hood, and small surface expansion keeps its thin glow from flickering between pixels at range. At most two nearby faces cast a subtle red light with an 85 cm radius, much smaller and weaker than a flare; this makes the head easier to notice at close range without lighting a large area.

All three replacement heads are authored in Blender from the existing CC0
MakeHuman anatomy, with skull widths of approximately 17–19 cm. Teleporter's
old oversized head is replaced with an 18 cm wide skull. Curved necks blend
chest, neck and head movement; matte skin avoids the broad flashlight sheen.
Images supply original texture references, not a flat face card or automatic
3D reconstruction. Editable source, exported topology, rebuild scripts and
asset regression checks are in [tools/infected_heads](../tools/infected_heads/README.md).

Aim at a human or a solid map object within **96 metres** and press **G**. Walls, roofs, ceilings, low cover and the ground all accept hooks; empty sky does not. The host ray tests human capsules against intervening cover so a wall wins over a human behind it. Firing rate is **80% higher**, changing the recharge from 5 seconds to **5 / 1.8 = 2.78 seconds**. There is no ammunition or life-use limit. **WASD** steers. After recharge, **G** retargets another object or human without dropping the current swing; **Space** releases. An invalid retarget keeps the existing rope.

World hooks retain collision-checked climbing and roof-edge assistance, including tree trunks and branches. Grapple cruise speed is 3.5 times higher (49 m/s toward objects, 70 m/s toward humans, 35 m/s during a window route), with damped steering and braking near the endpoint. A persistent roof-crossing stage prevents looping back around the lip. Maximum travel time is 16.8 seconds; arriving, releasing, dying or meeting blocking geometry still ends the rope. Wall cling remains eight seconds. Aiming through a real open window adds an outside approach, a tucked entry and an inside landing. Sills, headers, bars and interior obstacles are checked. The selected thin shoot-through glass pane can be crossed during a valid window route; other panes and solid geometry keep their normal collision. All 20 Elm Court house panes have enough height for the folded pose. Centre trim was cleared and the rear openings moved away from stair rails. Low furniture landings keep the normal crouched hull until standing headroom is available. Humans can shoot Knightmare throughout a swing or vault, and a lethal hit cancels the rope. A body hook follows the targeted human as they move and rapidly reels Knightmare toward them, stopping short of overlapping their capsule. The target receives a tether warning. Breaking line of sight, death, conversion, disconnection or a new target life releases the hook. Grappling never deals damage itself: left-click claws deal 55 damage (60 for the existing first ambush strike). Walls, ceilings and floors constrain the moving capsule throughout the pull. Host-approved target identity, life, body height and deadlines travel through the existing LAN snapshot and movement systems.

## Human equipment

Humans have their compatible primary and sidearm, with **unlimited reserve ammunition**. Magazine capacities, reload animations, and firing rates remain unchanged. The reserve HUD displays INF.

**Y** selects between exactly two mode-specific gadgets. **G** (or the rebound grenade-use key) deploys the selected gadget, and **L** (or the rebound throwing-knife key) throws a flare whichever gadget is selected. A counter at the bottom right shows the flares left. Throwing knives are unavailable in this mode.

- **Flare ×3 per round:** a visible, collision-checked throw. Each flare independently illuminates nearby surfaces for fifteen seconds after landing. Ignition audio is positional. At most three nearby flare lights are submitted per view.
- **Last Light, rechargeable:** three seconds of green, grainy, flickering emergency night vision. It recharges 30 seconds after activation (three seconds active, then 27 seconds charging). The gadget HUD shows READY, ACTIVE or CHARGING, the remaining seconds and a segmented filling charge bar. Limited visibility, no thermal silhouettes, and no sight through walls. Expiry, death, conversion, or round completion disables the active view.

Flare counts and the night-vision recharge deadline belong to the round, not the spawn/loadout. The host validates the epoch, life, team, charge or cooldown, and request sequence; retries and duplicate packets cannot create extra uses or extend the active view. Both reset at the next round. Normal drones, aircraft, grenades, distraction bottles, and unlimited thermal are unavailable in this mode.

**F** toggles the existing close-range flashlight. **E** operates sector breakers and shutters. **V** sends the existing sector radio cue. Health caches, alarm cans, blood trails, surface footsteps, arena events, and infected listening remain available. Ammo transfers and caches cannot exceed the normal reserve capacity; unlimited reserves make scavenging optional. Random events finish before the final 25 seconds.

## Validation entry points

- `--infection-poison-test`: real three-peer UDP throws, live release aim, 200 ms buffering, sphere contacts, variable-rate pool damage, non-stacking exposure, hit feedback, snapshots, packet impairment and resets.

- `--infection-teleport-flow-test`: three real UDP peers exercise running/strafe momentum, vertical aim, buffered claw contact, landing ranking, visible-only targeting, authoritative rejection feedback, packet loss/duplication and reset behavior.

- `--infection-knightmare-test`: real three-peer world/body grapples, moving human targets, tower climbs, melee, steering, obstruction and cooldown checks; model geometry and glow limits.
- `--infection-teleporter-test`: three real loopback UDP peers, rear/side placement, range and obstruction checks, immediate animated melee after a small step, charge resets, packet impairment, smoke/audio, snapshot size and night-vision recharge.
- `--infection-screamer-test`: class/input routing, per-life charges, reveal privacy/expiry, snapshot validation, animated mesh and offline recorded-sound playback.
- `--infection-loadout-test`: settings, controls, class tuning, consumption limits, collision, vision expiry, reloads, and per-round resets.
- `--infection-test`: two-to-eight-player respawn limits, both outcomes, disconnections, routes, and snapshot validation.
- `--infection-expansion-test`: classes, poison damage, added maps, and packet fragmentation.
- `--infection-expansion-nettest`: four real loopback UDP peers, packet loss/duplication, class selection, three flares, one vision use, Screamer selection/respawns/G activation/audio cue deduplication/team reveal, damage, and maximum-size fragmented snapshots.
- `--pvp-nettest`: existing multiplayer lifecycle, Infection conversion, tactics, map rematch, the host respawn choice, and exhausted-horde victory.
- `tools/capture-infection.ps1`: actual-renderer views `picker`, `nightvision`, `flares`, `survivor`, `infected`, `attack`, `scream`, `poison`, `poison-ready`, `poison-windup`, `poison-recharge`, `poison-hit`, `poison-fade`, `flight`, `teleport`, `teleport-ready`, `teleport-blink`, `teleport-blocked`, `recharge`, `knightmare`, `knightmare-far`, `knightmare-back`, `knightmare-side`, `knightmare-50`, `knightmare-55`, `harpy`, `teleporter-face`, `teleporter-side`, and `grapple`. These scripted visual fixtures are not multiplayer tests.

[Creature credits](extraction-mode.md#imported-creature-characters) and [soundtrack credits](../assets/infection/audio/CREDITS.md).

## Original Screamer validation — before the main merge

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
The normal `build` folder was not modified. These original checks used protocol 67.
The combined main merge requires protocol 68 on every LAN participant and rejects
mixed versions at the handshake.

## Main merge validation

Merged main `09a1aa6`, preserving its zombie recordings, class balance, host
respawn setting and human flare shortcut. The combined snapshot is IF8/network
protocol 68; older protocol 67 builds are rejected before joining.

Compiled all 435 C++ files and linked the engine and executables in isolated
`build_infection_merge_qa`, using the standard build pipeline with `-O0 -g0`
for this validation run. This is a test build, not a refreshed optimized review
build. The eight native suites below all exited successfully, with no failed
checks. The four-peer tests used real loopback UDP on one PC with simulated
loss and duplication; separate physical PCs were not tested during this merge.

| Native suite | Passing checks |
| --- | ---: |
| infection-screamer-test | 30 |
| infection-loadout-test | 28 |
| infection-test | 165 |
| infection-expansion-test | 37 |
| infection-expansion-nettest | 27 |
| matchsettingstest | 40 |
| pvp-nettest | 181 |
| pvp-health-test | 41 |

The Screamer regression also exercises recorded playback through the actual
field-audio path and verifies that the new positional growl channel cannot
mask the scream. The protocol, class preference, per-life charges, poison,
host respawn setting, round outcomes and existing PvP lifecycle checks pass
with the merged state.


## Teleporter and rechargeable night vision validation

Built in isolated `build_melee_review` with `build.ps1 -Out build_melee_review -MaxJobs 4 -SkipOptionalMaps` (443 C++ files). All ten targeted native suites exited successfully:

| Native suite | Passing checks |
| --- | ---: |
| infection-teleporter-test | 39 |
| infection-loadout-test | 31 |
| infection-screamer-test | 30 |
| infection-harpy-test | 25 |
| melee-regression-test | 28 |
| infection-test | 165 |
| infection-expansion-test | 37 |
| infection-expansion-nettest | 27 |
| pvp-nettest | 171 |
| nettest | 80 |

The new Teleporter suite uses a host and two clients over real loopback UDP. It checks the actual G input, destination and health agreement, no automatic damage, recovery, moving closer for animated melee, range boundaries, jumping targets, walls, ceilings, hazards, charge restoration on respawn and new rounds, plus 15% packet loss and 25% duplication. An eight-player state with teleport history and all flares fits the packet budget and reassembles out of order. Night vision tests verify the three-second duration, 55-second reuse boundary, duplicate rejection and replicated deadlines. Offline audio rendering verifies that the packaged horror cue is audible without clipping.

After smoothing the shared smoke sprite edges and varying teleport smoke rotation, the final build and all 39 Teleporter checks passed again. The actual OpenGL renderer was captured at 1280x720 and inspected for the six-card picker, purple smoke and rear warning, and the recharge countdown and filling bar. These are scripted renderer fixtures; multiplayer testing used peers on this PC, not separate physical PCs. All LAN participants need protocol 71 builds.

## Knightmare validation

Built the 445-file project in isolated `build_melee_review` with the normal dev profile and `-SkipOptionalMaps`. The playable `build` folder was not changed. Eleven targeted native suites passed, with **666 checks and zero failures**:

| Native suite | Passing checks |
| --- | ---: |
| infection-knightmare-test | 33 |
| infection-teleporter-test | 39 |
| infection-loadout-test | 31 |
| infection-screamer-test | 30 |
| infection-harpy-test | 25 |
| melee-regression-test | 28 |
| infection-test | 165 |
| infection-expansion-test | 37 |
| infection-expansion-nettest | 27 |
| pvp-nettest | 171 |
| nettest | 80 |

The Knightmare suite drives a host and two clients over real loopback UDP. Actual owner movement climbs a 12-metre tower and lands on its roof; every movement step checks the standing capsule against the tower. A subsequent animated claw strike removes 90 health on all peers. Further checks cover lateral steering, Space/G release, five-second reuse, stale releases, ceiling clearance, destroyed anchors, range, death/respawn, new rounds, and 15% packet loss with 25% duplication. Eight-player snapshots containing grapple history, teleport history and all flares fit the existing packet budget and reassemble out of order.

The first run exposed a release timestamp rounding into the future on clients. Explicit releases now serialize a terminal zero, and old release messages carry their rope serial so they cannot cancel a newer activation. The corrected 33-check suite passed twice, including after the model's face geometry was adjusted.

The OpenGL renderer was inspected at 1280x720 for the seven-card picker, nearby face glow in darkness, distant glow cutoff, side and rear cape views, and an active rope attached to a real map wall. The cloth uses a matte material response instead of the skin's flashlight highlight. Renderer captures are scripted fixtures, separate from the native gameplay/network tests. Separate physical LAN PCs and a live human play session were not available. All LAN participants must rebuild for protocol 72 / snapshot IF11.


## Infected balance and appearance follow-up

Updated gameplay validation: **674 checks passed, zero failures** across the
same eleven native suites. The focused suite counts are Teleporter 42, Harpy
26 and Knightmare 37. The eight regression suite counts remain 31, 30, 28,
165, 37, 27, 171 and 80 in the order listed above without those three focused
suites. Reports are saved locally as `headless-infected-polish-first.json`
and `headless-infected-polish-regressions.json` in `build_melee_review`.

The host/two-client scenarios verify two teleport charges per life, rejection
outside five metres, recovery and duplicate input handling, and the exact
30-second night-vision reuse boundary. Both high-mobility classes deal 45 HP
with a deliberate animated claw strike, including downward swings. Harpy
landings no longer call any automatic damage path. Its 13.44-metre leap and
Knightmare's 40-metre fall preserve health. Knightmare reaches the roofs of
12- and 32-metre test buildings through the ordinary movement/collision
solver. Tests also cover respawn, new rounds, host-local actions, observers,
15% packet loss and 25% duplicate packets, and eight-player snapshot limits.

These are real engine and loopback UDP tests on one PC. Separate physical
LAN computers and a live human play session were not available. Every LAN
participant must rebuild for protocol **73 / snapshot IF12**. The earlier
validation sections describe historical versions, not the current balance.

New render assets retain all eleven source movement/attack/death clips:
`harpy.bwm` has 3,073 vertices and 6,188 triangles; `teleporter.bwm` has 5,807
vertices and 10,574 triangles. Harpy uses ribbed arm membranes and cranial
quills instead of Screamer's hair/gown. Teleporter removes the original head
triangles and supplies a fully modeled skull, eye sockets, nose, lips, jaw
and ears. Its generated reference is an unmodified texture, not a generated
3D reconstruction. The head material blends the projected face into a matching
skin patch around the temples and scalp. The source prompt and provenance
are in `assets/extraction/creatures/teleporter-face-source.json`; derivative
asset credits remain in `assets/extraction/creatures/LICENSES.txt`.


The final OpenGL build was captured at 1280x720 and inspected in the actual
game renderer: Harpy on the ground and airborne, the seven-card selector,
Teleporter front/side/rear, nearby Knightmare, the active rope, and the distant
face. The 49.9-metre front view contains visible red face pixels; the 55-metre
view and 49.9-metre rear view contain none in the same gameplay region. The
crosshair is offset from the face for this check. Close-up eye/grin geometry
is unchanged by the distance compensation. Captures, engine hashes and the
pixel check are under `build_melee_review/infection-captures`. These are
scripted visual fixtures, not screenshots of a human LAN play session.

After the final head-material and distant-glow adjustments, the incremental
build succeeded and all 42 Teleporter checks passed again. The final report
is `headless-infected-polish-final.json` in the isolated review build.

## Anatomical head replacement validation

The Blender-authored replacements supersede the earlier head meshes above.
The final review build succeeded. Runtime meshes contain:

| Form | Vertices | Triangles | Retained clips |
| --- | ---: | ---: | ---: |
| Harpy | 7,129 | 13,374 | 11 |
| Knightmare | 8,167 | 16,371 | 11 |
| Teleporter | 6,019 | 10,485 | 11 |

`python tools/infected_heads/check_heads.py` passed on all three committed BWM
files: original head triangles absent, proportional skull bounds, finite and
bounded head/neck deformation across 315 frames per form (945 total), and
outward-facing Knightmare eye/grin normals. The latter guards against reversed
surfaces hiding the glow or collapsing its distance compensation.

The final `headless-infected-heads-final.json` run passed all 105 focused native
checks: Teleporter 42, Harpy 26 and Knightmare 37. These exercise actual engine
movement, melee, abilities, life resets and real loopback UDP peers on this PC.
Separate physical LAN computers and a human play session were not tested.

Actual OpenGL captures at 1280x720 were used to inspect the three heads together,
Knightmare's lit and dark face, Harpy's side silhouette, neck attachment and
the distant emission cutoff. The 49.9 m front capture has two red face pixels;
55 m and the 49.9 m rear capture have none in the same region. Capture manifests,
engine hashes and `head-glow-validation.json` are stored locally under
`build_melee_review/infection-captures`. These scripted fixtures are distinct
from the multiplayer tests.

The broader Extraction suite was also run: 491 checks passed and seven
ammunition assertions failed. The identical seven failures reproduced using
the older playable build's executable/DLL in `build_heads_baseline` (491/7),
so the head changes did not introduce them. They concern support eligibility,
loot-rule configuration and a hardcoded ten-firearm expectation. They remain
outside this visual refactor; this is not a clean full-suite result. Reports:
`headless-infected-heads-first.json` and
`build_heads_baseline/headless-older-build-extraction.json`.

Face image prompts/provenance and hashes are recorded in
`assets/extraction/creatures/infected-head-references.json`. The editable
Blender file packs the images; normal game builds load the committed runtime
assets and do not require Blender or Python. Protocol 73 / IF12 is unchanged.


## Complete infected bodies and movement

This revision replaces the three former Thin Zombie body variants entirely.
Harpy, Knightmare and Teleporter now use continuous anatomical body meshes,
seventeen-bone skinning and original per-form animation clips authored in
Blender. Their existing sculpted faces are retained, with the obsolete long
neck bridge removed and the new neck fitted beneath the jaw. Front/back body
references generated from those same faces supply the matching UV textures.
Images are reference/texture assets; they were not automatically converted
into a 3D model. Editable meshes, rigs, packed images and actions are in
`tools/infected_bodies/infected_bodies.blend`.

| Form | Body and movement | Vertices | Triangles |
| --- | --- | ---: | ---: |
| Harpy | Low four-limbed crawl/bound, diagonal footfalls, claws and forearm quills | 9,219 | 15,602 |
| Knightmare | Black hood and split mantle, unequal shoulders and dragging shadow-like steps | 12,487 | 21,653 |
| Teleporter | Pale veined skin, dark wraps, shoulder quills and quick high-knee birdlike steps | 8,993 | 15,187 |

Each has eleven clips and 311 baked frames. The renderer uses matte skin and
cloth materials with separate facial and emissive surfaces. Limb projection
follows the reference joints so side surfaces do not sample the background
between the image's limbs. Body and face textures preload during loading.
Normal builds use the committed BWM/PNG assets; Blender is an authoring tool,
not a runtime dependency. Credits, source hashes, prompts and rebuild commands
are in `tools/infected_bodies/README.md` and the creature `LICENSES.txt`.

The remote-player animation adapter now reads the actual travelled-distance
`animPhase` and normalized movement amplitude. Previously, the imported
characters sampled a stationary `walkPhase` and treated that amplitude as
metres per second, suppressing movement even while the player travelled.
Movement, rest, attack contact, leap/grapple and death use the same actor root.
The presentation fix changes no network positions or ability timing.

Harpy's first-person camera and damage volumes follow its low ground posture
and raised airborne posture. Bullets, thrown knives and host melee validation
share the new shape. Shots above the crawler no longer hit a standing ghost
head. The existing movement clearance hull remains conservative so this visual
change does not introduce new routes under low ceilings. Existing high leaps,
45-damage deliberate claws, no automatic landing damage, teleport charges,
grapple rules and Knightmare's 50-metre red-face cutoff remain in force.

All LAN players must rebuild together for protocol **74 / snapshot IF12**.

### Validation of the complete bodies

The final C++ build succeeded. Native checks were run through the actual engine:

| Suite | Passed |
| --- | ---: |
| Authored bodies, real animation adapter and Harpy shapes | 25 |
| Harpy movement, real firearm hits, claws and life cycle | 29 |
| Teleporter ability, combat and night vision | 42 |
| Knightmare rope, combat, falls and life cycle | 37 |
| Shared melee regressions | 28 |
| Infected expansion over UDP, including additional maps | 27 |
| Infected loadouts | 31 |
| Screamer regressions | 30 |
| Shared PvP over UDP | 171 |
| Total distinct checks | 420 |

The first broader run had one weapon-presentation timing failure (weapon 83)
in the PvP test's fixed 140 ms relay wait. Owner and host snapshots use separate
50 ms ticks. The harness now waits for the same actual pose assertions with a
600 ms deadline; it does not modify or fake network state. All 171 PvP checks
passed on the rerun. Logs are retained in the isolated review build:
`headless-infected-bodies-final.json` and
`headless-infected-bodies-delivery.json`. The final asset-only verification is
`headless-infected-bodies-assets-final.json`.

The Python audit decoded all 933 animation frames: valid normals/indices,
parser budgets, proportional heads, stable jaw/neck joins, loop seams, planted
supports and settled death poses passed. External and embedded scene shaders
were also compared. Final generated image hashes and pinned MakeHuman source
hashes match their provenance records.

Actual 1280x720 OpenGL captures were inspected in Foundry Crossing and Night
Depot: front/side/rear bodies, multiple gait phases, attack contact, death,
Harpy's airborne pose and the seven-class selector. Knightmare's cloak has
separate front/back vertices so opposite normals cannot cancel. The distant
face capture contains two red face pixels at 49.9 m and zero at 55 m or from
behind at 49.9 m. Capture manifests, engine hashes and the pixel check are in
`build_melee_review/infection-captures/body-glow-validation.json` and the capture
manifests alongside it.

These are engine tests, real UDP loopback peers on one PC and scripted rendered
fixtures. Separate physical LAN machines and a live human play session were
not available. This is focused validation, not a claim that every game mode is
bug-free. The older Extraction ammunition failures documented above are outside
this character refactor; that full suite was not rerun for this revision.


Final in-game visual fixtures (not concept renders):

![Harpy, Teleporter and Knightmare in Night Depot](images/infected-bodies-ingame.png)

![Harpy's four-limbed crawl in Foundry Crossing](images/infected-harpy-crawl.png)


## Infected mobility and combat balance validation (2026-12-06)

The C++ review build succeeded. The latest result for each of the eleven
native suites passed, covering 662 distinct checks:

| Suite | Passed |
| --- | ---: |
| Teleporter | 45 |
| Knightmare | 56 |
| Shared melee | 29 |
| Harpy | 29 |
| Shared PvP over UDP | 172 |
| Infected round rules | 165 |
| Infected expansion | 37 |
| Infected expansion over UDP | 27 |
| Infected loadouts | 31 |
| Screamer | 30 |
| Shared PvP health | 41 |

The first moving-human test exposed excessive sideways momentum: Knightmare
orbited the target during the claw wind-up. Human hooks now brake the full
velocity while world anchors retain their swinging motion. The final real
three-peer test closed a 14-metre approach to 1.26 metres, then applied exactly
45 claw damage on host, owner and observer. It also checks moving anchors,
ground/low-object hooks, intervening walls, destroyed anchors, life changes,
disconnections, conversion, cooldown boundaries and impaired UDP delivery.
The final Knightmare and PvP rerun passed all 228 checks. A PvP animation test
now waits up to 600 ms for the actual 20 Hz relay while holding the pre-contact
simulation pose; previously its fixed simulated-time wait could finish before
that network tick. Runner damage and two-hit conversion use actual melee input.

Teleporter tests verify 6.5-metre range boundaries, a 1.9-metre rear/side landing,
preserved held movement, a stationary miss, and real animated damage after an
8 cm approach within the former 1.2-second lockout. Duplicate damage, blocked
landings and packet loss/duplication checks passed. Those tests and the broader
unchanged-mode checks passed before the final body-hook braking correction;
the affected Knightmare and shared PvP suites were rerun after it.

Reports, per-suite engine hashes and logs are retained in the isolated review
build's `infected-mobility-validation.json`, using the `headless-infected-mobility-first`,
`headless-infected-mobility-reel` and `headless-infected-mobility-final` manifests.
Actual 1280x720 OpenGL captures of `grapple-human` and `teleport` in Night Depot
were inspected: the body tether and red target warning, plus purple arrival
smoke and the side/back warning. Capture manifests are in `infection-captures`.
These are scripted engine checks and real UDP peers on one PC, not a live
multi-PC LAN play session. That earlier revision required protocol 75; this update uses protocol 76.

## Standalone snow arena

**FROSTLIGHT VALLEY - SNOW** appears in the Infection map selector separately from **MAGICAL COOKIE LAND**. It reuses the actual snowy Christmas valley, forests, freight areas, villages and final house, with normal static building collision, open cabin windows, winter weather, distributed spawn points and Infection supplies. Christmas phase gates and siege state are not part of this arena. The original Christmas map keeps its campaign layout and destructible structures.

## Window, snow and redeploy validation

The review build passed 915 checks across 16 suites: window traversal (35), Screamer (35), expansion/maps (41), four-peer expansion networking (28), Knightmare (56), Infection rules (165), Harpy (29), Teleporter (45), equipment (31), imported bodies (25), PvP health (41), melee (29), PvP networking (172), Christmas world (42), Christmas structures (58), and Christmas LAN rounds (83).

The new three-peer test drives actual owner movement through a window, checks every swept collision step, rejects sealed or undersized openings and blocked interiors, cancels a route when the opening closes, attaches to a tree-sized support at 72 metres, retargets a human while airborne, fires a real rifle into the swinging player and verifies matching health. It also verifies class redeploy on the last available life, unchanged death/ticket counters, stale requests, full eight-player window snapshot reassembly, all 24 snow spawns and the actual final-house window. Four peers launch the snow map through the existing lobby/rematch path. Old navigation-only tests now exclude the large player-only snow layout, which has separate collision and supply-approach checks. The Christmas network test uses the current protocol handshake and named pistol identifier instead of obsolete constants.

Blender's asset audit decoded 958 animation frames with finite geometry and connected head/neck seams. Actual 1280×720 OpenGL captures of the snow arena and the folded vault pose were inspected. The body remains below 0.94 metres in the vault pose; entry uses a 1.15-metre collision hull.

Logs, per-suite binary hashes, capture manifests and the combined `infected-windows-validation.json` report are in `build_melee_review`. These are scripted engine tests and real UDP peers on one PC; no physical multi-computer LAN play session was available. Rebuild/update every LAN participant to protocol 76.


## Knightmare aggressive hunting

Knightmare takes **15% less damage from humans at all times**, including valid human melee hits. While actually moving through the air on an active rope, the existing **30% bullet reduction** stacks multiplicatively: he takes **85% of normal human damage on foot or while clinging**, and **59.5% of normal bullet damage during a moving grapple**. The host checks movement, ground clearance and the current life before granting the extra swing protection. Environmental damage and Knightmare claw damage are unchanged.

After travelling at least 1.5 m on a completed grapple, Knightmare has **three seconds** to land one **60-damage claw**. A miss does not spend it; the first successful hit does. The HUD displays the remaining window. Starting a new grapple, death, class redeployment or a new round clears the old bonus.

**Hold G as the rope brings you to a wall** to grip it for up to **eight seconds**. Look around freely; **release G** to grapple toward the new aim, or **Space** to drop. Retargeting respects the normal recharge, range and collision rules. An invalid aim drops the grip. Windows keep their existing vault route, and humans cannot serve as wall-cling surfaces. Destroying the wall, pausing, losing the held-input lease or reaching eight seconds releases the grip. Repeated hold packets cannot extend the timer. The HUD shows both the grip countdown and grapple recharge.

Harpy claws now deal **30 HP**, taking four deliberate hits to convert a normal unarmored 100-HP human. Landing itself still causes no damage. Earlier validation sections above describe their named historical revisions.

Validation for this update: **757 checks passed across 13 suites** on the review build. This includes 46 new predator checks, 57 Knightmare checks, 32 Harpy checks, 35 window checks, 165 Infection rules, 31 loadout checks, 35 Screamer checks, 41 expansion checks, 28 expansion-network checks, 45 Teleporter checks, 41 PvP health checks, 29 melee regressions and 172 shared PvP networking checks.

The new cases exercise real owner movement and clicked melee through three UDP peers: moving versus stationary armor, baseline human-damage resistance while clinging, the eight-second ceiling, missed and consumed ambushes, expiry, wall/human retargeting, destroyed walls, pause/fall behavior, stale life/rope requests, packet loss/duplication and death/respawn cleanup. The existing moving-human test also checks batched movement packets earning the ambush. Host-transfer eligibility is covered by snapshot round-trip checks, not a live host migration exercise.

The character selector was captured and inspected in the game renderer with Harpy's 30-damage claws and Knightmare's updated abilities. Results and the matching engine SHA-256 are in `build_melee_review/headless-predator-verified.json`; the capture is `build_melee_review/infection-captures/infection-11-picker.png`. These are engine tests and real UDP peers on one PC, not a physical multi-PC LAN play session. All participants must update to protocol 77.


## Teleporter flow validation (2026-12-06)

All 805 distinct checks passed across 14 native suites, including 48 new Teleporter flow checks. The three-peer tests exercise running and strafe momentum through turns, preserved vertical aim, live mouse input, the 150 ms blink and click buffer, one normal claw after arrival, real 85-damage contact, stationary misses, expiry and pause cancellation. Landing checks cover cramped corners, blocked approach steps, stairs and occupied or unsafe destinations. Target markers are hidden through walls and outside the view; the owner receives authoritative range, obstruction, recharge and charge-exhaustion results.

The networking checks use real UDP sockets with an owner, host and observer. Simulated 15% loss and 25% duplication still deliver one teleport and one valid claw, with matching health and moving bodies. Old-life messages, repeated requests, death/respawn and new rounds are covered. The first blocked-landing fixture enclosed the human inside a solid; it was corrected to surround only the rear and sides, with an additional assertion that the human stays at the intended position.

The other suites passed: Teleporter (45), predator abilities (46), Knightmare (57), Harpy (32), windows (35), Infection rules (165), loadouts (31), Screamer (35), expansion/maps (41), expansion networking (28), shared health (41), melee (29), and shared PvP networking (172).

Actual 1280x720 OpenGL captures of the ready marker, peak blink and LANDING BLOCKED message were inspected. Comparing ready and peak-blink captures found no changed pixels in the interior rectangle from (64,48) to (1216,672). The final capture-only fixture correction holds the selected Teleporter form; after that correction and rebuild, all 48 Teleporter flow checks passed again on the final executable. The broader run predates only that opt-in fixture correction.

Reports retain their respective engine hashes in `build_melee_review/headless-teleport-flow-verified.json`, `headless-teleport-flow-final.json`, and `teleporter-flow-validation.json`; screenshots and capture manifests are in `infection-captures`. These are engine tests and scripted renderer fixtures with real UDP peers on one PC. A physical multi-PC LAN play session and live host migration were not available. All participants must update to protocol 78 / IF16.


### Bileweaver flow validation (2026-12-06)

The review build passed **1,021 checks across 16 native suites**: 68 new poison checks, Teleporter flow and abilities, Knightmare/Harpy/window movement, Infection rules and loadouts, Screamer, expansion and four-peer networking, PvP health, melee, shared PvP networking, and ballistic cover. The cover audit checked 33 available maps; optional Shipment Source assets were absent and explicitly skipped instead of opening a startup error dialog.

The new three-peer poison suite exercises the actual G input and authoritative damage paths: movement and aim during wind-up, final-200-ms recharge/claw buffering, cancellation, grazing/missing/crouching/jumping human contacts, wall shielding, host and remote victims, direct-hit deduplication, 10 DPS at 10/20/33/100 ms ticks, fractional exposure, overlapping pools, lethal conversion, stale lives, respawn/rematch cleanup, and 15% packet loss with 25% duplication. The existing wet splash also rendered audible, non-clipping offline PCM.

The OpenGL renderer was captured and inspected at 1280x720 for readiness, wind-up, half recharge, confirmed green hit feedback, and fresh versus fading pools. After correcting only the opt-in capture fixture's wind-up status and pool placement, the build was repeated and all **68 poison checks passed again**. The final 629 source fingerprints match the review build. Reports retain their respective binary hashes in `headless-poison-flow-final.json`, `headless-poison-flow-delivery.json`, and `bileweaver-flow-validation.json` under `build_melee_review`; capture manifests are in `infection-captures`.

These are native engine tests, real UDP peers on one PC, and scripted renderer fixtures. A physical multi-PC LAN play session and live host migration were not tested. All LAN participants must update together to protocol **79 / IF17**.

### Fast grapple and infected movement validation (2026-12-06)

Knightmare now travels at 3.5 times the previous grapple cruise speeds, has up to 16.8 seconds to complete the route, and deals 55 normal claw damage (the existing earned ambush remains 60). Damped steering and persistent ledge phases prevent sideways orbiting and repeated ascent/crest transitions. Approach validation avoids cutting the rope check through window headers and roof lips. Swept capsule collision and approach braking remain active at the higher speeds.

All 20 Elm Court blue-glass windows have tested routes with crouched landings and room for the animated body. Only the selected pane is bypassed during that route; ordinary player collision, other walls and barred or bullet-blocking openings remain intact. The cable follows the evaluated hand mesh through the folded window pose. Teleporter reach is now 8.125 metres (25% farther), and Runner movement is doubled, including preservation of that speed when jumping.

Validation recorded 1,204 passing checks and two failures across 19 suites, taking the latest applicable result for each suite. The final executable passed all 103 new grapple-flow checks again: actual movement speeds, braking without orbiting, extended travel deadlines, thin-wall collision, all 20 real house panes at varied frame intervals, safe crouched/standing recovery, remote movement smoothing, Runner jumping, and three UDP peers crossing a window with 12% loss and 20% duplication. Knightmare (57), predator (46), windows (35), Teleporter (45), Teleporter flow (48), poison (68), loadouts (31), Harpy (32), Infection rules (165), Screamer (35), expansion (41), expansion networking (28), shared health (41), melee (29), shared PvP networking (172), Elm Court (15) and ballistic cover (148 across 33 available maps) also passed.

The two failures are existing SP-03 QUAKE specialty-launcher authentication/identity assertions in the LAN overhaul suite (65 passed, two failed). They reproduce identically on an isolated unchanged main build: all 629 baseline source fingerprints were verified against main commit a3906b9c4430338f43fec3edd8e046b242e5afdd and the cached engine stamp matched its DLL. They are not reported as passing or resolved by this update.

The final build has 630 matching source fingerprints. OpenGL captures at 1280x720 were inspected for normal rope attachment, the tucked window pose and the updated class selector. The final visual adjustment attaches the cable to the cached animated wrist; the final 103-check run followed that adjustment. The broader suite reports retain their earlier candidate binary hashes. Results, individual reports, baseline evidence and capture manifests are indexed in build_melee_review/grapple-flow-validation.json.

Testing used real UDP peers on one PC and scripted renderer fixtures; a physical multi-PC LAN session and live host migration were not tested. Optional Shipment Source assets were absent. All LAN participants must update together to protocol 80 / IF17.

### Knightmare frame breach

Aim at a usable window or door frame within 80 metres. A red bracket marks the opening; tap G twice within 280 ms to rush automatically to its far side. This uses four times the normal world-grapple cruise speed (196 m/s), with braking at the opening and landing. No held input is needed. Space releases the cable. A single tap at a marked frame still starts the normal grapple when the double-tap interval ends; normal object/human grappling and held wall clings remain available.

The host chooses and validates the route, glass and landing. Doorways, open windows and thin transparent glass panes use the same geometry checks, including bullet-blocking glass for the breach. The pane remains intact for ordinary movement. Painted windows on solid walls, sealed doors, blocked landings and openings narrower than the folded character are rejected. Frame traversal does not automatically damage a camper; claws still require a deliberate valid attack. The existing grapple recharge and earned ambush apply.

Frame-breach validation (2026-12-06): 872 checks passed across 12 selected native suites, using the latest applicable result for each suite. The final executable passed all 96 new frame tests again after a capture-fixture-only correction. Those cases cover real double-tap input, single-tap fallback, UI/death cancellation, range boundaries, 196 m/s cruise, safe arrival, thin-wall sweeps, blocked interiors, glass collision, stale/duplicate requests, snapshot round-tripping, and a remote owner crossing glass with 12% packet loss and 20% duplication. Host, owner and observer agree on the final body location.

Real-map targeting checks include all 20 Elm Court panes, all 42 upper-floor courtyard windows across both Wooden Palace castles, and representative frames in Frostlight Valley and The Train. The test arena was corrected to use matching bounds and cleared door-collider references on every peer; normal map geometry is still tested separately. No geometry or gameplay assertion was removed to obtain a pass.

Other selected suites passed: grapple flow (103), windows (35), Knightmare (57), predator abilities (46), Harpy (32), Infection rules (165), poison (68), expansion networking (28), shared health (41), melee (29), and shared PvP networking (172). The first five precede the final tall-frame targeting refinement; every report retains its own engine hash. The two unrelated specialty-launcher assertions previously reproduced on unchanged main remain documented above and were not rerun for this addition.

The final 632 source fingerprints match the review executable. Actual 1280x720 OpenGL captures show the ready bracket, second-tap prompt and folded character with the cable attached to its hand. Capture fixtures retain a human participant so normal victory rules stay active. Reports and capture hashes are indexed in build_melee_review/frame-breach-validation.json. Networking was tested with real UDP peers on one PC; physical multi-PC LAN play and live host migration remain untested. Everyone must update together to protocol 81 / IF18.

### Knightmare pursuit controls

Completed grapples now hand movement back at ordinary running speed in the held movement direction. Sprint, crouch, analog input, low ceilings and claw recovery affect that speed. Releasing movement still brakes; cable speed is never carried into ordinary running. Window and roof arrivals use the same handoff, with the existing camera spring and collision solver.

One G input is remembered during the final 200 ms of grapple recharge or claw recovery. It uses the current aim when both are ready. Double-tapping a frame during that interval preserves the frame-breach gesture; a single tap retains the normal double-tap decision interval. Additional taps cannot stack or prolong the queued action. Menus, death, respawn, class changes, round changes and Space cancel it.

A marked opening stays selected for up to 150 ms after a small aim slip. A deliberate turn or a different valid opening changes the target immediately. Range, intervening cover, the passage and the landing are checked again while retaining the lock and by the host before launch.

The first connected ambush claw within the existing three-second window removes up to one second of remaining grapple recharge. The reward is consumed once with the ambush; misses, blocked hits and protected humans cannot award it, and unused reductions cannot be saved for a later grapple. The host replicates the reduced deadline. Protocol 82 retains IF18 and permits only this bounded reduction; all LAN participants must update together.
Pursuit validation (2026-12-07): **1,043 checks passed across 15 selected native suites**. The final executable passed all 92 new pursuit checks, covering running/sprinting arrival at 10/30/60/120 Hz, roof and window exits, crouch/headroom, analog input, recharge and claw buffering, fresh aim, double-tap intent, cancellation, frame-lock grace, newly blocked passages, range limits, animated misses/hits, single-use refunds, snapshot bounds, respawn and rematch. A remote owner completed buffered breaches and earned a synchronized refund with 12% packet loss and 20% duplication; a separate remote recharge check fired after the host deadline.

The other 951 checks passed in frame breach, grapple flow, windows, predator abilities, Knightmare, Infection rules, loadouts, poison, Teleporter flow, Harpy, expansion networking, shared PvP health, melee and PvP networking. The delivery rebuild changes only two assertion labels from that regression build; production code is identical. The first pursuit fixture was corrected to put its test wall between the actual collision capsules and give its roof sufficient depth for a ledge landing; no gameplay assertion was removed.

Retained-target validation averaged 0.131 ms/update on Elm Court and 0.187 ms/update on Wooden Palace in this environment, with 240 target updates on each real map. Actual 1280x720 OpenGL captures of the queued-action and ambush-recharge HUD were inspected. All 634 source fingerprints match the final build. Individual reports, binary hashes and capture manifests are indexed in `build_melee_review/pursuit-validation.json`.

Networking used real UDP peers on one PC. A physical multi-PC LAN play session and live host migration were not available. All LAN participants must update to protocol 82.

## Runner and surface running update (2026-12-07)

Runner's movement multiplier is 1.82 instead of 2.60: a 30% reduction. Its airborne
speed limit and remote extrapolation limit also decrease by 30%. Real movement
measured 14.378 m/s with the tested sprint loadout. Health, stamina and damage are
unchanged. All LAN participants need the matching protocol 85 build.

Ceiling Stalker now follows solid player collision across walls, ceilings,
floors, ramps and roof edges, independent of material. Its compact body is swept
through each movement step. Held input follows corners; mouse yaw steers along
the surface without rolling the camera. G still supports a validated outside
window/door entry, Space drops and LMB deliberately pounces. Destroyed support
releases the grip. Non-solid decorations, empty sky, water and blocked passages
cannot be traversed as surfaces.

Validation: 847 checks passed, zero failed, across 11 native suites on the final
executable. The 118 Stalker checks include 30/60/120 FPS and 100 ms hitches,
inside corners, roof ascent/descent, four ramp orientations, glass, collision,
body hit detection, support destruction, pounce combat and real window entry.
Three independent Game instances used actual localhost UDP to verify surface
movement, shared normals and damage, including 12% loss and 20% duplication.
The other suites cover Runner movement, loadouts, Infection rules, poison,
windows, Harpy, melee, PvP networking, general movement and body animation state.
This was not a physical multi-PC LAN session.

The wall and ceiling animations were also inspected in actual OpenGL Elm Court
captures. A rendered G-entry/pounce run completed and reduced the human's health
from 125 to 60. The local review executable is `build_melee_review/Breach.exe`;
matching runtime files are in the same folder. Portable results, source commit,
engine fingerprint and commands are in `infected-surface-tests.json`. Captures
and detailed logs remain in the local review build.

## Comeback powers (protocol 108)

Each has its own host toggle ("INFECTION: ..."), all ON by default. Code: `src/infection_powers.cpp`.

| Power | Side | How it works |
| --- | --- | --- |
| Antidote gun | Humans | Offered when 2 or fewer humans remain (3+ players at start, 2+ infected). Y selects it, fire or G shoots. A hit turns that infected back into a human, respawns them and adds 60s. One cure per round; misses only cost the 4s reload. |
| Last stand | Humans | Every 3 kills by the last survivor: 12m shockwave that stuns for 3s, full health, full ammo. |
| Emergency siren | Humans | Hold E at 3 breakers (3s each). The horde can hold E to drain them. All three full stuns every infected for 5s, once per round. |
| UV lamp | Humans | Y selects, G plants or picks up. Within 6m infected are slowed and lose ropes and grips. 10s per player per round, no recharge. |
| Alpha evolution | Infected | After 60s without a conversion, H: Patient Zero (or any infected if gone) is bigger, tougher, faster for 20s. |
| Horde blackout | Infected | B: spends 3 respawns to cut lights and flashlights for 10s. 45s reuse. |
| Corpse nest | Infected | N, on the ground, 10m from any human: a respawn point for 4 spawns. A flare landing within 3m burns it. |

Infection now runs on every visible map. Maps without authored supply routes derive them from their spawn points.
