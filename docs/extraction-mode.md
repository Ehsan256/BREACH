# Blackwater Quarantine

Extraction Mode is a separate survival-horror campaign on a 92 by 390 metre map. Select **Extraction Mode** on the main menu, choose a difficulty and weapon, then deploy. For co-op, open Multiplayer, host with **MODE: EXTRACTION MODE**, and have the other players join that lobby. All players must use the same build (wire protocol 12). See [LAN synchronization](lan-synchronization.md) for movement buffering, shared throwables, diagnostics, and network validation.

The team begins at a field radio. Gather within 18 metres and hold **E** at the radio to start. Amber lamps, numbered containment gates and nearby objective markers lead north. Hold **E** at terminals; press **E** to collect nearby supplies. **F** toggles the flashlight; near a downed teammate, holding F revives instead. Existing movement, weapons, operator signature weapons and weapon selection controls remain available.

## Campaign

| Sector | Objective | Encounter |
| --- | --- | --- |
| Dead Air | Activate the field radio | Quiet insertion and team rally |
| The Empty Village | Recover the evacuation manifest | Stalkers and sleeping ambush predators; enterable houses |
| The Drowned Works | Restore pump power | Ranged bile attacks, sirens, a covered service conduit |
| The Furnace | Kill the Warden and release the blast door | Armored charging boss, pillars, industrial catwalk |
| Containment | Silence the Choir and recover the sample | Cover-dependent sonic attacks and delayed floor ruptures |
| Patient Zero | Kill Harrow and unlock the rescue corridor | Faster charges, escalating phases and reinforcements |
| Last Light | Activate the rescue beacon | Defend through the flight delay, then board together |

The gates enforce chapter order. Interiors, side rooms and convoy flanks provide optional routes and ten tracked caches. Three records shorten the rescue delay by five seconds each. Supply caches and armories grant finite, weapon-specific ammunition to living teammates; armories also provide a grenade. Medical containers hold shared finite stocks of individually carried treatment packs, used by holding **H**. The two medical lockers count toward the ten-cache total when their first pack is taken. Cache records and ammunition rewards cannot be claimed twice in one run.

The rescue delay is 90 seconds solo, increasing modestly with the team. The aircraft approaches during the last 18 seconds, descends with rotating main and tail rotors, and holds for 45 seconds. Every living teammate must remain within the green boarding ring for two seconds. A complete squad wipe, missing the flight, losing the host or exhausting the 30-minute operation window ends the mission. Successful extraction awards a mission score bonus and displays time, kills, bosses, records, caches and survivor count. Enter starts another attempt on the host; Escape returns to the menu.

## Creatures and counterplay

The nine roles use continuous imported character meshes with UV textures and interpolated skeletal animation, described under [Imported creature characters](#imported-creature-characters). Movement drives gait phase; windups, strikes, recovery and collapse use separate poses. Six ordinary archetypes and three bosses use the existing collision, pathfinding, weapon damage and rendering infrastructure, with a separate encounter director and combat state machine.

| Creature | Identity | Counterplay |
| --- | --- | --- |
| Stalker | Low, fast flanker | A directly aimed flashlight drives it back, including a remote player's beam |
| Ironhide | Armored heavy melee attacker | Break the shell or shoot its head; move during its long windup |
| Siren | Frail summoner with a loud windup | Kill it before its call finishes |
| Ceiling Lurker | Dormant crouched ambusher that lunges when disturbed | Watch the low silhouette and leave the marked strike |
| Bileweaver | Ranged area denial; retreats at close range | Dodge the visible spit projectile and keep out of its impact pool |
| Hunter | Persistent tracker using sight and reported gunfire | Break contact and change route; it searches the last known position |
| Furnace Warden | Armored charges alternating with a cover-blocked rupture | Bait a charge into cover, then exploit the recovery window |
| Choir Below | Gaunt resonant attacker with expanding floor hazards | Keep solid cover between the boss and the team when it sings |
| Harrow | Accelerating armored predator with a final lunge phase | Dodge sideways, preserve space and hit its exposed core |

Boss phases change at 66% and 33% health. Attacks lock their aim when the windup starts. Floor markings and sound cues precede damage; solid cover blocks blasts and hazard damage. Boss armor is a separate breakable budget; recovery exposes precision targets. Ordinary health scales by 18% per additional player, boss health by 60%, damage by only 2.5%; encounter sizes and live counts are capped. Scaling is chosen when a creature spawns, so disconnecting does not heal or abruptly resize an existing boss. Future spawns use the current roster.

Starting ammunition is limited, signature weapons start without spare magazines, automatic supply rain and random trash drops are disabled, and passive healing only returns a player to 35 health after twelve safe seconds. Finite cache and boss rewards draw from all compatible firearm types, including scarce specialist ammunition, under per-weapon campaign budgets. Emergency support remains ordinary ammunition only. A revive preserves the operator's ammunition instead of granting the normal respawn loadout. There are no free respawns during a live campaign. Lethal damage starts a twenty-second bleed-out countdown. A valid four-second rescue pauses that countdown, and interruption resumes its remaining time. If the countdown reaches zero, the casualty is permanently eliminated and spectates. Living survivors can extract if a teammate cannot be rescued. Hold H to use scarce medical packs. See [rescue and healing](blackwater-rescue.md).

## Implementation boundaries

- `extraction_rules.cpp`: campaign transitions, difficulty scaling, bounded snapshot codecs.
- `extraction_game.cpp`: custom AI, combat timing, caches, objectives, hazards and networking glue.
- `extraction_director.cpp`: finite route-aware pack scheduling, safe spawn validation and quiet windows.
- `extraction_combat.cpp`: authoritative toxic flights, collision, bounded projectile snapshots and attack events.
- `extraction_effects.cpp`: capped presentation, audio and visual attack effects without damage callbacks.
- `level_extraction.cpp`: deterministic modular level, collision and light placement.
- `extraction_models.cpp`: presentation channels, emergency fallback geometry and custom hit volumes.
- `extraction_assets.cpp`: bounded imported mesh loading, animated vertex sampling and material rendering.
- `extraction_ammo.cpp`: compatible loot selection, finite supply budgets and authoritative ammunition grants.
- `extraction_life.cpp`: damage, medical inventory, downing, rescue and permanent elimination.
- `extraction_render.cpp`: separate imported materials, objective UI, threat markings and animated helicopter.
- `extraction_test.cpp`: state rules, geometry, navigation, real combat hooks, assisted campaign runs and UDP integration checks.
- `extraction_asset_test.cpp`: real imported geometry, malformed asset rejection, material decoding and animation regressions.

The existing Net transport owns the sockets, handshake, reliability, roster, bot snapshots, damage messages, pickups and revives. `XR` carries complete versioned mission snapshots, `XH` bounded hazard snapshots, `XP` live toxic projectile snapshots, `XE` deduplicated reliable attack effects, and the existing `MI` channel carries expiring interaction/flashlight input. Extended `B` snapshots include creature identity, health ceiling, boss phase, locked aim, armor, recovery and charge. Only the host advances the mission or damages creatures. Late joiners receive the current state and enter at a prior cleared checkpoint. Disconnects remove players from future scaling and boarding requirements. Host migration is not implemented; a lost host produces an explicit failure screen.

World geometry uses the existing spatial chunks, frustum culling, baked ambient occlusion and collision grid. Textures are limited to 1K. Enemies and persistent hazards are capped, and expired corpses are removed. Ordinary modes retain their original directors and assets.

## Validation commands

```text
Breach.exe --alltests --mute
Breach.exe --extraction-test --mute
Breach.exe --extraction-nettest --mute
Breach.exe --nettest --mute
Breach.exe --netxtest --mute
Breach.exe --extraction --demo --static --mute --frames 12 --shot blackwater.png
Breach.exe --extraction --bench 22 --static --mute --quality 1 --scale 0.85
```

`--extraction` is equivalent to selecting the new mode and its campaign map. `MW4_EX_SCENE=0..8` stages native visual captures; `MW4_EX_ROSTER=1` adds the creature lineup in demo captures. These hooks do not affect normal play.

The campaign regression drives the actual director and AI with assisted combat and scripted positions. It proves progression and lifecycle behavior, not that a human has completed the campaign at every difficulty. The networking test uses real UDP sockets on loopback, including loss and duplication. Separate-machine LAN conditions, long human play sessions and subjective difficulty still need player feedback. Results from actual executed checks are recorded in the build validation log.

### Previous imported-model revision validation (2026-10-29)

| Check | Result |
| --- | --- |
| MinGW C++17 build including imported creature loader | Passed |
| Complete regression runner for the imported-model revision | **1,406 passed across all sixteen suites**, 0 failed; `build_polish/validation/critical-alltests.log` |
| Extraction solo suite with final imported assets | **198 passed, 0 failed**; `build_polish/validation/critical-final-models.log` |
| Nested imported-asset checks | **118 passed, 0 failed** in the same run; three real mesh files, ten texture maps and all nine roster variants |
| Full Extraction UDP campaign on the imported-model revision | **66 passed, 0 failed**; `build_polish/validation/critical-extraction-nettest.log` |
| LAN movement and shared explosives | **58 passed, 0 failed**; `build_polish/validation/critical-lan-overhaul-retest.log` |
| Existing transport and network extras | **34 + 37 passed, 0 failed**; `build_polish/validation/critical-nettest.log` |
| Focused UDP ammunition run | **29 passed, 0 failed**; `build_polish/validation/ammo-net.log` |
| Native deployment and incoming damage | Melee, ranged acid, downing and twenty-second bleed-out verified; `melee-after.log`, `ranged-after.log`, `melee-downed.log`, `melee-failed.log` in the validation directory |
| Final native imported-model captures | All nine walking variants and all three source rigs in attack/death poses inspected, with front/side/rear views and the corrected prone crawler; captures in `build_critical_visual/` |
| Native imported-model renderer benchmark | **10.97 ms GPU work**, 120 draw calls, 736K submitted triangles; `build_polish/validation/critical-benchmark.log` |

The solo checks exercise normal deployment protection expiry and real melee/ranged impacts, plus seeded loot for all four operators and all forty compatible operator/weapon grant–reload–fire combinations. The imported-asset checks reject malformed headers, truncated animation frames, invalid indices/normals and nonfinite or excessive bounds. They sample at least 1,350 animated poses, verify grounded finite geometry, head alignment, locomotion seams, melee variation, hit recoil, settled corpses and movement of passive LAN replicas. These CPU checks do not replace native visual inspection.

The full co-op run uses real UDP sockets on loopback with packet loss/duplication. It exercises actual host/client enemy damage, all ten compatible ammunition types, cumulative grant replay, simultaneous ordinary/rare pickup claims, shared objectives, the entire assisted campaign, rescue ownership and timer pauses, medical races, disconnect/rejoin, missed flight, restart and host loss. Separate physical PCs and extended human play sessions remain untested. Assisted combat and scripted positions establish progression and lifecycle behavior, not human completion or final difficulty balance.

The current full-runner result includes the 198 Extraction checks; the 118 nested asset checks are reported separately. The first LAN explosive rerun exposed fixture setup drift: it cleared the legacy player protection timer but left newly authoritative remote join shields active. The isolated blast fixture now verifies those fresh shields, then explicitly clears them before its damage checks; all original damage assertions remain unchanged. Natural five-second protection expiry is covered separately by the real deployment/update-loop tests. The original failing log remains beside the successful rerun.

The renderer benchmark ran the scripted furnace scene on Intel UHD Graphics 630 at 1600×900, medium quality and 0.85 render scale, loading all three imported mesh assets. The earlier baseline measured 13.07 ms GPU work, 493 draws and 1,079K triangles. The new CPU-side benchmark metric increased from 2.52 to 4.52 ms while GPU work decreased to 10.97 ms. The reported GPU time includes shadow rendering; the CPU-derived FPS figure is not an end-to-end presentation rate. This passive-creature fixture does not establish sustained performance during a full campaign fight or on other hardware.

## Art and audio

The environment uses downloaded Poly Haven Concrete Floor and Rusty Painted Metal albedo, OpenGL normal and roughness maps. Their individual download URLs, author credits and SHA-256 hashes are in `assets/extraction/materials/sources.json`; license notes are beside the assets. The helicopter, modular architecture and story props use engine-native geometry. Extraction creatures use the imported character assets described below. Dedicated stalker, choir and rotor sounds use the existing spatial sound bank. Three downloaded CC0 recordings by yd and congusbongus provide the Blackwater score; their credits, original URLs, processing details and SHA-256 hashes are in `assets/extraction/audio/`. Exploration, threats, containment bosses and evacuation crossfade between the recordings without restarting them. Music and master controls affect the score, combat/voice sounds duck it, and synthesized music remains the missing-asset fallback.

The Quaternius Ultimate Monsters pack was inspected as a possible source. Its stylized presentation did not suit this setting, and its older pack page's CC0 badge differs from the current QAL redistribution terms. No files from that pack are included.

### Imported creature characters

The nine enemy roles now draw continuous, UV-mapped character meshes from two licensed sources: [3D Horror Game Monster by HorrorGameMaker](https://opengameart.org/content/3d-horror-game-monster) (CC0) and [Thin Zombie by Rosswet Mobile](https://opengameart.org/content/thin-zombie-awake-zombie-asset) (CC BY 3.0). These replace the visible sphere-and-lathe characters. The muscular HorrorGameMaker rig supplies Ironhide, Bileweaver, Warden and Harrow. The gaunt Thin Zombie supplies Siren, Hunter and Choir, with an authored skeletal crawler adaptation for Stalker and Lurker. Continuous regional body changes, posture, scale and surface variations distinguish the roles; these are adaptations of two source characters, not nine separately sourced models.

`tools/convert_extraction_assets.py` runs in Blender 3.6 with automatic script execution disabled. It preserves the source UV surfaces and bakes the skeletal poses into a bounded indexed animation format. Each mesh has roughly 1,900–2,300 UV-split vertices and 3,300–3,600 triangles. Idle, locomotion, attack and death clips are sampled at 15 Hz and interpolated at render time. Source locomotion and zombie attack/death animations are retained; missing monster attack/death motions use the original rig's keyed poses, and the crawler uses a continuous four-limb skeletal pose. The converter and provenance explain the modifications.

The native renderer uploads one interpolated vertex buffer per visible creature per frame and reuses it in the color and shadow passes. Imported surfaces use the existing normal/roughness-capable shader, sRGB albedo and linear material maps. Ordinary actors retain their existing shader. Host and client presentation use replicated movement, windup, recovery and death state; passive network replicas still animate their measured movement. The original anatomical hit-volume budget and combat authority remain independent of mesh playback. A missing/corrupt asset is logged and uses the old emergency geometry; a valid review build must load all three shipped mesh files.

`assets/extraction/creatures/` includes the converted models, optimized textures, original and output hashes, modification notes and complete licenses. The game and shareable build need no Blender, Python, FBX SDK or internet connection. Reproduction commands are at the top of the geometry and texture conversion scripts.

## Combat and supply update

The current [encounter, emergency supply and attack update](blackwater-combat-polish.md) describes pacing, physical emergency crates, colliding poison and distinct boss attack animations, plus its own validation results.

The campaign now uses fixed weapon stats, a limited primary/sidearm/signature issue loadout, finite ammunition allocations, and occasional offscreen support caches. Armories no longer upgrade weapons. Protocol 12 is required for LAN sessions. See [combat balance and ammunition](combat-balance.md) for budgets, replication rules and validation.

## Presentation and playability polish

- Deployment, radio subtitles and mission results ease into view. Results hide combat overlays; a short input delay prevents an accidental immediate restart. Blackwater loading cards explain supplies, revives and boss counterplay.
- The campaign minimap now shows an 84-metre local area with a clamped objective diamond. The compass points toward that objective even when it is offscreen. Boarding shows how many survivors are in the ring and the shared hold progress.
- Continuous imported meshes replace the previous visible primitive body parts. Skeletal idle, locomotion, attack and death clips blend locally on both host and clients, including passive network replicas. Textures, body proportions, posture and scale distinguish creature roles; short hit reactions and exposed-target cues retain combat feedback.
- Inspect cancellation and the transition from running to reloading ease back to the ready pose. Treatment, rescues, recovery and downing release sniper zoom. Holding the treatment key at full health no longer blocks firing.
- Armor breaks, phase changes and flashbangs interrupt charges. Charge warnings show the body's swept corridor, including the rounded end caps. Final movement uses the remaining charge duration, so a long frame cannot extend the rush beyond its warning. Terminal interactions require clear line of sight.
- Menu/focus transitions clear pending fire, aim, scroll and queued actions. Holding Escape or F11 does not repeatedly toggle modes. Operators are chosen before deployment and stay fixed during a Blackwater operation, preserving their issued ammunition account.
- Automatic render scaling reduces resolution when overloaded, including when the chosen base scale is below 90%. It never raises GPU work in response to a slowdown or exceeds the selected base scale. Initial render targets use the actual client dimensions.
- Font atlas cells use the actual GDI line height and isolated padding, preventing neighboring glyph fragments from appearing above large headings.

These changes use protocol 11. Use the same build on every co-op PC. The gameplay suite includes actual charge hit/dodge/interruption and terminal-cover checks; imported model checks run alongside the older fallback-rig transition checks. Offline audio checks render past every complete recording loop, test transitions and volume/fallback behavior, and check for clipping and silence. Native render previews can stage results with `MW4_EX_RESULT=1` (success) or `2` (missed flight) together with `--demo --shot`; those previews are not completed campaign runs.

## Incoming damage regression

The deployment protection countdown previously lived in `updateSpecials`, which Extraction deliberately skips. `deploy()` set it to five seconds, but normal Extraction play never reduced it; `extractionLifeDamage` consequently rejected every host/solo hit. Existing combat tests manually cleared that field and did not exercise deployment. The countdown now belongs to the common gameplay timer, while Extraction damage uses the authoritative life slot's protection clock for every participant, including newly connected clients. Solo pause freezes gameplay; the live LAN simulation keeps protection clocks running. Revival retains its short configured protection.

Melee impacts now validate the attacker's current reach, elevation and line of sight as well as its locked aim region. Ranged acid casts recheck cover at release, and radial hazards cannot originate inside solid walls. Each completed strike resolves once; acid damage retains its one-second tick. Health snapshots drive client health, armor, hurt sound and flash; local hits also drive directional indicators. Bileweaver attacks now launch a colliding ballistic projectile from the animated mouth. Its real impact leaves a grounded acid pool; walls block the flight and the pool's damage.

Native verification uses `MW4_EX_COMBAT_PROBE=melee` or `ranged` with `--extraction --demo --static --shot <file>` and `MW4_SHOTDT=0.05`. It places one active creature and leaves deployment, AI, damage and life-cycle clocks running normally. Before the fix, the melee capture still showed 100 health and five seconds of protection after 12 simulated seconds. Afterwards, the regular-difficulty melee run showed 100 → 77 → 29 → 0 health, downing at 20.2 seconds, then permanent elimination and mission failure after the 20-second rescue window. The ranged run visibly lost health to successive acid ticks. These are scripted native gameplay captures, not human playthroughs.

The final imported-model build repeated these native checks: the melee capture shows 77 health, the ranged capture shows 35 health, and the long melee run records permanent elimination at 40.2 simulated seconds with the failure screen visible. The captures and their execution log are in `build_critical_visual/` (`combat-melee-240.png`, `combat-ranged-240.png`, `combat-melee-850.png`, and `mw4.log`).

The previous revision's executed counts and source logs are consolidated in [previous imported-model validation](#previous-imported-model-revision-validation-2026-10-29). Native damage captures used ordinary enemy damage and deployment clocks; campaign completion tests used assisted combat. Neither establishes a full human playthrough or performance on other PCs.
