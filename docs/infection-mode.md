# Infection

Host a multiplayer lobby and select **Infection**. Night Depot is the default arena and Foundry Crossing is also available. The host can switch into Infection through the in-match Gameplay tab in Match Settings. Everyone needs a build with the same multiplayer protocol.

The lobby waits for two connected humans. The ten-second preparation period gives everyone time to spread out. At outbreak the host draws Patient Zero from players who have yet to start an outbreak in the current rotation. In a stable lobby, everyone gets a turn before anyone repeats. The first round of a fresh rotation also excludes the previous Patient Zero. After the first successful infection by Patient Zero, their bonus health, speed, and respawn profile expire. If the only Infected player disconnects, the remaining Survivors win. New arrivals during an active outbreak enter as Infected.

Survivors use a compatible primary and sidearm from the existing loadout or receive the M4A1 and G22 defaults. Each weapon starts with two reserve magazines. Search the map for health and ammunition. The Infected use the same movement controller and take over converted Survivors after a short respawn delay. Use the fire button or the existing melee bind to claw.

Survivors play under the full Arena Chaos blackout from deployment through the end of the round. Ordinary map lamps and baked lamp glow switch off. Fog limits readable detail to about 9.5 m. The arenas have fog, hidden enemy nameplates, and no falling snow. Gunfire briefly lights nearby surfaces, and dim amber markers guide players toward key doorways and crossings. Restored sectors have steady light. The random Blackout event dims backup lights further.

Press **F** during preparation or the hunt to light a narrow area up to 7.5 m away. The beam aims slightly downward to catch floors, stairs, and nearby cover. It also exposes you to Infected who can see it within 32 m. During the hunt, after 24–38 seconds of cumulative use, the beam flickers and drops out for 1.5–2.5 seconds. It comes back on automatically if the switch is still on. Survivors hear their heartbeat when an Infected player comes close with a clear line of sight. Claw attacks wind up for 0.36 seconds, with a short directional rasp and reduced movement speed.

Ammo and health sit on routes with two traversable approaches. Night Depot has supplies at the warehouse, west service road, rail crossing, plaza, and checkpoint. Foundry Crossing has supplies in both channels and at the north bridge approach and south court. These placements apply to Infection rounds.

For the Last Survivor, the game restores health to 125 and grants a speed bonus and one ammunition refill. The Infected briefly see a direction to a ten-metre area near the Survivor every 20 seconds. A duel skips the immediate ammunition refill and delays its first location pulse to 40 seconds. The results screen offers Play Again, a map vote, and a host control for changing modes without leaving the session.

## Sound and field actions

- Metal and rail sprinting carries farther to Infected players. Walking and crouching have shorter audible ranges. Slides make a directional scrape, with a splash in marked depot puddles or shallow water.
- Survivors get one distraction bottle per round. Use the grenade binding to throw it along the direction you face. It lands up to 12 m away or short of the first solid object. Its clatter is audible in the world.
- Press **E** near one of the first two marked supply sectors to use its breaker cabinet. Power lights that sector for 15 seconds. The cabinet door slams shut with a directional metal and electrical sound. Power can be used again after 35 seconds.
- The Last Survivor sees a three-second warning before their location pulse. The pulse holds the area sampled at the end of that warning, leaving time to double back or switch floors.

## Readability and pacing

The round sounds the final five seconds of preparation and the final ten seconds of the hunt. The HUD shows nearby sector names, the Infected claw's wind-up and recovery, and a sidearm hint when the primary is nearly empty. Ammo caches grant two reserve magazines for each equipped weapon and can restock once, 45 seconds after collection. Random events vary between consecutive events and expire before the final 25 seconds.

## Starting balance

| Players | Round duration | Patient Zero HP | Patient Zero respawn |
| --- | ---: | ---: | ---: |
| 2 | 3 min | 150 | 3 s |
| 3 | 4 min | 175 | 2.5 s |
| 4 | 4 min | 200 | 2 s |
| 5–6 | 4 min | 225 | 2 s |
| 7–8 | 5 min | 250 | 1.5 s |

Regular Infected retain the two-second respawn. Choose **INFECTED FORM** in the lobby or press **C** during play/death to cycle the form used on the next infected spawn. Changing the preference never heals a living player or changes their current attack.

| Form | Base HP | Movement | Claw damage / cooldown | Ability |
| --- | ---: | ---: | --- | --- |
| Runner | 150 | 120% | 100 / 0.8 s | Original fast infected |
| Bileweaver | 125 | 105% | 45 / 1.0 s | RMB launches toxic spit every 5 s |
| Ironhide | 450 | 72% | 180 / 1.35 s | Heavy Extraction brute |

Patient Zero scales the selected form's health by the original lobby-size bonus. Bileweaver spit travels through the world: 30 direct-hit damage, then a three-second ground pool dealing 6 damage every half second within 2.3 metres. Solid cover and floor separation block pool damage. The host owns trajectory, collision, damage, conversion, cooldowns, and request deduplication; clients cannot supply poison damage. Shots end when their owner dies or disconnects. Bileweaver and Ironhide reuse the existing textured, animated Extraction assets. Configure class balance in `infectionClassDef` and the round, fog, and event settings in [InfectionConfig](../src/infection.h). Every participant needs the same build after tuning. Measure time to first infection, Last Survivor escape rate, and wins per side in human playtests before treating these values as final.

The results screen reports the time to the first claw conversion and the duration of the Last Survivor chase. The host also records both timings, the nearest named sectors for the first conversion and final chase, map, player count, and winner in `mw4.log`. Environmental deaths do not count toward the first claw conversion. Use these timings to distinguish opening hunts that stall from final chases that end too quickly.

## Integration and checks

The mode adds an Infection extension to the host's existing PvP state snapshots. Existing life-numbered spawn and health messages carry deployment and damage. The host validates melee range, cover, and cooldown, resolves deaths before the deadline it owns, and publishes the terminal result through the same lobby and rematch paths as the other modes.

The original materials are generated on the existing zombie and first-person hand meshes. Fog and ambient light are applied through the current renderer. The sampled background track goes through the Music slider. [Soundtrack credits](../assets/infection/audio/CREDITS.md)

`--infection-test` checks round profiles for two to eight players, route geometry, conversion, results, events, and the soundtrack offline. `--pvp-nettest` includes a four-client Infection round and map rematch over loopback UDP, covering flashlight and claw wind-up replication. Both are headless.

| Area | Files |
| --- | --- |
| Round, tuning, and snapshot extension | `infection.h`, `infection.cpp`, `pvp.h`, `pvp.cpp`, `pvp_health.cpp`, `net.h` |
| Gameplay, materials, HUD, and audio | `infection_game.cpp`, `infection_field.cpp`, `game.h`, `game_setup.cpp`, `game_update.cpp`, `game_net.cpp`, `game_render.cpp`, `hud_fx.cpp`, `viewmodel.cpp`, `audio.h`, `audio.cpp` |
| Existing maps, menu, and multiplayer lifecycle | `level_foundry.cpp`, `menu.cpp`, `menu_draw.cpp`, `lobby.h`, `lobby.cpp`, `match_settings_game.cpp`, `match_settings_ui.cpp`, `pvp_postmatch.cpp`, `pvp_postmatch_ui.cpp` |
| Shared equipment and life hooks | `air_support.cpp`, `armory_ui.cpp`, `juggernaut_game.cpp`, `pvp_bots.cpp`, `pvp_evolution_game.cpp`, `world_war.cpp` |
| Verification | `infection_test.cpp`, `pvp_test.cpp`, `pvp_net_test.cpp`, `pvp_teamwork_test.cpp`, plus mode and protocol assertions in the Christmas, Juggernaut, Knockout, and Rocket Riot tests |


## LAN and rendering changes

Protocol 63 adds class selection and poison state. All participants need the updated executable and engine; earlier protocol versions are rejected by the handshake.

- PvP snapshots over 900 bytes are split into at most eight bounded packets. The receiver authenticates the host address, expires incomplete assemblies, validates the reconstructed state, and never applies partial snapshots. A Windows oversized-datagram error discards that datagram without abandoning the rest of the receive queue.
- Periodic Infection health refreshes use replaceable unreliable messages. Damage, spawn, and conversion events remain reliable. This avoids filling the reliable resend queue with obsolete idle health refreshes.
- Infection team conversions no longer also request a generic team-switch respawn. Infection retains ownership of life numbers and respawn timing.
- Double-speed Infection movement allows the same 24 m/s extrapolation ceiling as the fast Rocket Riot event, instead of clamping remote actors at 15 m/s.
- The dark survivor view culls geometry beyond fully opaque fog and skips directional shadow draws when its sunlight is suppressed. Other modes retain their fog behavior. External and embedded shaders use the same short survivor flashlight range.
- The three added maps use existing authored spawn points for supply caches. Train scenery follows the shared match clock; falling off the train causes an authoritative death and infected respawn.

`--infection-expansion-test` exercises classes, poison damage and cover, map spawn/cache geometry, and bounded packet reassembly. `--infection-expansion-nettest` uses four actual loopback UDP participants, including packet loss and duplication. `tools/capture-infection.ps1` renders the forms in the real maps; these scripted captures are visual checks, not multiplayer playtests. `MW4_INFECTION_FULL_DRAW=1` in a demo is an A/B benchmark reference that retains the original 400-metre draw distance and directional shadow submissions.


## Verification for the class/map update (2026-11-30)

- Clean isolated build succeeded. The original Infection suite passes 120 checks; class/map/poison/packet tests pass 37; the four-peer Infection UDP suite passes 14; the existing PvP LAN suite passes 172; PvP health passes 41. The new map browser and form selector are included in the 37-check suite.
- The UDP suite runs a host and three real loopback clients, with 12–15% artificial loss and 15–20% duplication. It verifies class preference, spawn life, remote spit, identical damage, conversion, rematch, and all three added maps. A saturated eight-player snapshot is also delivered intact to those three clients. This is not an eight-computer or office-WiFi test.
- The general network suite passes 79 checks and fails its existing `LCFG refuses an unavailable map` check on both the untouched main build and the changed build. Its accompanying extended network suite passes 37. Two additional timing-sensitive loss checks failed while graphics captures competed for resources and passed when rerun without that load. The legacy menu suite has the same 15 failures and access violation on untouched main; those failures concern removed mode shortcuts. The new Infection menu checks pass independently.
- Native OpenGL captures cover all three infected forms on Night Depot, Wooden Palace, The Train, and Cookie Land, plus survivor darkness/flashlight and attack poses. The new forms load the existing `horror.bwm` character (2,310 vertices, 3,584 triangles, 11 clips) with the Bileweaver and Ironhide proportion/material profiles. Existing creature asset licenses remain packaged. Graphics asset validation reports 328 payloads and zero errors.

Rendering A/B sample on Intel UHD 630, 1280×720, quality 1, render scale 1, VSync off: 90 warmup frames plus 360 timed frames per map. Both sides use the same build and Infection fixture; the reference enables the former 400-metre draw range and directional-shadow submissions. This isolates rendering work, not LAN latency.

| Map | Reference average | Optimized average | Reference → optimized draws | Reference → optimized P95 |
| --- | ---: | ---: | ---: | ---: |
| Night Depot | 22.44 ms | 21.26 ms | 244 → 172 | 34.25 → 29.81 ms |
| Wooden Palace | 13.64 ms | 13.89 ms | 242 → 142 | 19.17 → 20.20 ms |
| Cookie Land | 21.38 ms | 11.90 ms | 242 → 142 | 28.32 → 16.98 ms |

Night Depot was repeated separately after a large outlier in the initial sweep. Its repeated P99 was 46.46 → 56.43 ms, so occasional stalls remain. Palace's frame time was approximately unchanged despite fewer submissions. Human balance, different graphics hardware, and the actual office LAN still need playtesting.
