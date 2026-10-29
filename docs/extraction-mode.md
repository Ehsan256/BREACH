# Blackwater Quarantine

Extraction Mode is a separate survival-horror campaign on a 92 by 390 metre map. Select **Extraction Mode** on the main menu, choose a difficulty and weapon, then deploy. For co-op, open Multiplayer, host with **MODE: EXTRACTION MODE**, and have the other players join that lobby. All players must use the same build (wire protocol 10). See [LAN synchronization](lan-synchronization.md) for movement buffering, shared throwables, diagnostics, and network validation.

The team begins at a field radio. Gather within 18 metres and hold **E** at the radio to start. Amber lamps, numbered containment gates and nearby objective markers lead north. Hold **E** at terminals and optional caches. **F** toggles the flashlight; near a downed teammate, holding F revives instead. Existing movement, weapons, operator signature weapons and weapon selection controls remain available.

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

The gates enforce chapter order. Interiors, side rooms and convoy flanks provide optional routes and ten deliberately placed team caches. Three records shorten the rescue delay by five seconds each. Supply caches replenish ammunition, medical lockers restore health and armor, and armories provide finite weapon-specific ammunition, armor and a grenade. Opening caches attracts extra creatures. Each cache can be claimed once per run; its reward applies to the connected team.

The rescue delay is 90 seconds solo, increasing modestly with the team. The aircraft approaches during the last 18 seconds, descends with rotating main and tail rotors, and holds for 45 seconds. Every living teammate must remain within the green boarding ring for two seconds. A complete squad wipe, missing the flight, losing the host or exhausting the 30-minute operation window ends the mission. Successful extraction awards a mission score bonus and displays time, kills, bosses, records, caches and survivor count. Enter starts another attempt on the host; Escape returns to the menu.

## Creatures and counterplay

These are new articulated procedural meshes, not the existing zombie models or face cards. Smooth shells, vertebrae, mandibles, tendons, luminous vents and separate limb segments provide the visual vocabulary. Movement drives gait phase; windups, exposure, strikes, lunges and collapse have distinct poses. Six ordinary archetypes and three bosses use the existing collision, pathfinding, weapon damage and rendering infrastructure, with a separate encounter director and combat state machine.

| Creature | Identity | Counterplay |
| --- | --- | --- |
| Stalker | Low, fast flanker | A directly aimed flashlight drives it back, including a remote player's beam |
| Ironhide | Armored heavy melee attacker | Break the shell or shoot its head; move during its long windup |
| Siren | Frail summoner with a loud windup | Kill it before its call finishes |
| Ceiling Lurker | Dormant crouched ambusher that lunges when disturbed | Watch the low silhouette and leave the marked strike |
| Bileweaver | Ranged area denial; retreats at close range | Leave the warning circle before the acid activates |
| Hunter | Persistent tracker using sight and reported gunfire | Break contact and change route; it searches the last known position |
| Furnace Warden | Armored charges alternating with a cover-blocked rupture | Bait a charge into cover, then exploit the recovery window |
| Choir Below | Three resonating heads and expanding floor hazards | Keep solid cover between the boss and the team when it sings |
| Harrow | Accelerating armored predator with a final lunge phase | Dodge sideways, preserve space and hit its exposed core |

Boss phases change at 66% and 33% health. Attacks lock their aim when the windup starts. Floor markings and sound cues precede damage; solid cover blocks blasts and hazard damage. Boss armor is a separate breakable budget. Their plates open while recovering. Ordinary health scales by 18% per additional player, boss health by 60%, damage by only 2.5%; encounter sizes and live counts are capped. Scaling is chosen when a creature spawns, so disconnecting does not heal or abruptly resize an existing boss. Future spawns use the current roster.

Starting ammunition is limited, signature weapons start without spare magazines, automatic supply rain and random trash drops are disabled, and passive healing only returns a player to 35 health after twelve safe seconds. Each boss defeat grants a finite ordinary-ammunition allocation to living operators. A revive preserves the operator's ammunition instead of granting the normal respawn loadout. There are no free respawns during a live campaign. Lethal damage starts a twenty-second bleed-out countdown. A valid four-second rescue pauses that countdown, and interruption resumes its remaining time. If the countdown reaches zero, the casualty is permanently eliminated and spectates. Living survivors can extract if a teammate cannot be rescued. Hold H to use scarce medical packs. See [rescue and healing](blackwater-rescue.md).

## Implementation boundaries

- `extraction_rules.cpp`: campaign transitions, difficulty scaling, bounded snapshot codecs.
- `extraction_game.cpp`: host director, custom AI, combat, caches, objectives, hazards and networking glue.
- `level_extraction.cpp`: deterministic modular level, collision and light placement.
- `extraction_models.cpp`: nine articulated creatures and matching custom hit volumes.
- `extraction_render.cpp`: separate imported materials, objective UI, threat markings and animated helicopter.
- `extraction_test.cpp`: state rules, geometry, navigation, real combat hooks, assisted campaign runs and UDP integration checks.

The existing Net transport owns the sockets, handshake, reliability, roster, bot snapshots, damage messages, pickups and revives. `XR` carries complete versioned mission snapshots, `XH` bounded hazard snapshots, and the existing `MI` channel carries expiring interaction/flashlight input. Extended `B` snapshots include creature identity, health ceiling, boss phase, locked aim, armor, recovery and charge. Only the host advances the mission or damages creatures. Late joiners receive the current state and enter at a prior cleared checkpoint. Disconnects remove players from future scaling and boarding requirements. Host migration is not implemented; a lost host produces an explicit failure screen.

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

### Executed validation (updated 2026-10-29)

| Check | Result |
| --- | --- |
| Fresh MinGW C++17 engine build | Passed |
| Full regression runner | 1,326 checks passed across all 16 suites |
| Extraction solo suite | 128 passed; campaign completed through the real update loop with assisted combat |
| Extraction UDP integration | 48 passed; host and two client Game instances, real loopback sockets, campaign completion under packet loss/duplication |
| Existing network transport / network extras | 34 + 37 passed, including real socket sessions |
| Offline audio bank and mixer | Zero flagged items, including every new sound variation |
| Native OpenGL captures | Menu, village, furnace, nine-creature lineup and landed helicopter inspected |
| External materials | All six downloaded file hashes verified against the asset manifest |

The co-op checks exercise remote weapon hits, incoming damage while paused, shared cache claims, hazard snapshots, team boarding, death, ammunition-preserving revival, disconnect, late join, missed flight, restart and host loss. They do not establish connectivity between two separate physical PCs.

Earlier campaign asset/audio checks and renderer captures remain recorded above. The 2026-10-28 furnace renderer benchmark on Intel UHD Graphics 630, 1600×900 output, medium quality and 0.85 render scale measured 14.04 ms of GPU work per frame, about 479 draw calls and 1.10 million submitted triangles including shadow passes. It uses a scripted camera and passive creatures, not a full combat performance guarantee. The existing benchmark's CPU-derived FPS number is not a reliable end-to-end presentation rate and is not used here.

An initial incremental build contained inconsistent cached objects; a fresh build removed the access violation. The existing zombie soak's 25 ms maximum-update assertion also caught a 26.9 ms scheduling spike on the first clean run. The complete idle rerun passed with the threshold unchanged. The first clean-run log is retained beside the local review build for comparison.

## Art and audio

The environment uses downloaded Poly Haven Concrete Floor and Rusty Painted Metal albedo, OpenGL normal and roughness maps. Their individual download URLs, author credits and SHA-256 hashes are in `assets/extraction/materials/sources.json`; license notes are beside the assets. The helicopter, monsters, modular architecture and story props use engine-native geometry. Dedicated stalker, choir and rotor sounds use the existing spatial sound bank. Three downloaded CC0 recordings by yd and congusbongus provide the Blackwater score; their credits, original URLs, processing details and SHA-256 hashes are in `assets/extraction/audio/`. Exploration, threats, containment bosses and evacuation crossfade between the recordings without restarting them. Music and master controls affect the score, combat/voice sounds duck it, and synthesized music remains the missing-asset fallback.

The Quaternius Ultimate Monsters pack was inspected as a possible source. Its stylized presentation did not suit this setting, and its older pack page's CC0 badge differs from the current QAL redistribution terms. No files from that pack are included. The existing engine has no general FBX/glTF animation importer; this implementation uses its articulated mesh system rather than introducing a second rendering/animation pipeline.

## Combat and supply update

The campaign now uses fixed weapon stats, a limited primary/sidearm/signature issue loadout, finite ammunition allocations, and occasional offscreen support caches. Armories no longer upgrade weapons. Protocol 10 is required for LAN sessions. See [combat balance and ammunition](combat-balance.md) for budgets, replication rules and validation.

## Presentation and playability polish

- Deployment, radio subtitles and mission results ease into view. Results hide combat overlays; a short input delay prevents an accidental immediate restart. Blackwater loading cards explain supplies, revives and boss counterplay.
- The campaign minimap now shows an 84-metre local area with a clamped objective diamond. The compass points toward that objective even when it is offscreen. Boarding shows how many survivors are in the ring and the shared hold progress.
- Creature legs use joined two-bone poses with planted stance feet. Idle, windup, charge, armor opening, recovery and death blend locally on both host and clients. Muted flesh, tapered limbs, claws and recessed weak points replace the brighter round shapes without adding draw parts.
- Inspect cancellation and the transition from running to reloading ease back to the ready pose. Treatment, rescues, recovery and downing release sniper zoom. Holding the treatment key at full health no longer blocks firing.
- Armor breaks, phase changes and flashbangs interrupt charges. Charge warnings show the body's swept corridor, including the rounded end caps. Final movement uses the remaining charge duration, so a long frame cannot extend the rush beyond its warning. Terminal interactions require clear line of sight.
- Menu/focus transitions clear pending fire, aim, scroll and queued actions. Holding Escape or F11 does not repeatedly toggle modes. Operators are chosen before deployment and stay fixed during a Blackwater operation, preserving their issued ammunition account.
- Automatic render scaling reduces resolution when overloaded, including when the chosen base scale is below 90%. It never raises GPU work in response to a slowdown or exceeds the selected base scale. Initial render targets use the actual client dimensions.
- Font atlas cells use the actual GDI line height and isolated padding, preventing neighboring glyph fragments from appearing above large headings.

These changes retain protocol 10. Use the same build on every co-op PC. The gameplay suite includes actual charge hit/dodge/interruption and terminal-cover checks; the animation checks exercise all nine rigs through 3,240 transition frames. Offline audio checks render past every complete recording loop, test transitions and volume/fallback behavior, and check for clipping and silence. Native render previews can stage results with `MW4_EX_RESULT=1` (success) or `2` (missed flight) together with `--demo --shot`; those previews are not completed campaign runs.

## Incoming damage regression

The deployment protection countdown previously lived in `updateSpecials`, which Extraction deliberately skips. `deploy()` set it to five seconds, but normal Extraction play never reduced it; `extractionLifeDamage` consequently rejected every host/solo hit. Existing combat tests manually cleared that field and did not exercise deployment. The countdown now belongs to the common gameplay timer, while Extraction damage uses the authoritative life slot's protection clock for every participant, including newly connected clients. Solo pause freezes gameplay; the live LAN simulation keeps protection clocks running. Revival retains its short configured protection.

Melee impacts now validate the attacker's current reach, elevation and line of sight as well as its locked aim region. Ranged acid casts recheck cover at release, and radial hazards cannot originate inside solid walls. Each completed strike resolves once; acid damage retains its one-second tick. Health snapshots drive client health, armor, hurt sound and flash; local hits also drive directional indicators. The ranged creature uses a delayed acid area attack, not a colliding projectile.

Native verification uses `MW4_EX_COMBAT_PROBE=melee` or `ranged` with `--extraction --demo --static --shot <file>` and `MW4_SHOTDT=0.05`. It places one active creature and leaves deployment, AI, damage and life-cycle clocks running normally. Before the fix, the melee capture still showed 100 health and five seconds of protection after 12 simulated seconds. Afterwards, the regular-difficulty melee run showed 100 → 77 → 29 → 0 health, downing at 20.2 seconds, then permanent elimination and mission failure after the 20-second rescue window. The ranged run visibly lost health to successive acid ticks. These are scripted native gameplay captures, not human playthroughs.

Polish validation on 2026-10-29: a fresh Windows build passed 1,351 checks across all 16 suites (including 143 Extraction checks and 57 settings/input checks), plus all six nested creature-animation checks. Extraction's real UDP campaign passed 50 checks; LAN synchronization passed 57 and the existing transport suites passed 34 + 37. Offline audio validation reported zero flagged items, including 21 score checks. Networking used localhost; separate physical PCs and extended human campaign play were not tested. Native captures were inspected at 1600x900 and 1280x720. A scripted furnace benchmark at medium quality and 0.85 scale on Intel UHD 630 measured 13.07 ms of GPU work, 493 draws and 1.079 million submitted triangles; this is not an end-to-end FPS or full-combat guarantee.
