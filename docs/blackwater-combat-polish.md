# Blackwater encounters, supplies and attacks

This update extends Black Water Quarantine on top of the existing campaign and imported creatures. Ordinary modes keep their directors, weapon rules and character assets. LAN peers must all use protocol 12.

## Encounters

The 390-metre route now receives small packs around the team's current position, side-room approaches and objective lanes. Solo sector reserves are 14, 18, 20, 22, 24 and 24 enemies, followed by 42 during the rescue wait and 12 during boarding. These are finite reinforcement budgets, not simultaneous populations or mandatory kill counts. Extra participants increase the reserves and active caps; concurrent counts remain capped at 28, and solo caps range from 9 to 15. Bosses and their summons count toward live populations. Siren and boss reinforcements consume the same finite reserve, preventing indefinite caller farming. Stage reserves are established when entering the sector; current living participants determine concurrent caps.

Packs arrive roughly every 6–12 seconds when space and resources permit. Every third ordinary pack creates a 10–15-second recovery window. Side-room visits add a small once-only pressure event, callers and dormant ambushers have their own population caps, and an entirely dry team with nearby threats gets a reinforcement pause while reaching emergency supplies. The opening radio rally stays quiet. Players can move through a cleared sector without an endless wave generator following them.

Spawn candidates must fit physical geometry, remain behind unlocked gates, have complete navigation to a living operator and stay away from players and existing creatures. Nearby visible spawns are rejected. Telegraphed summons use a shorter safety distance but the same collision, gate, route and budget requirements. Pursuit uses the existing navigation hull; charges sweep their scaled combat hull. Large bosses stop farther from the player while waiting for attacks so their forward poses do not engulf the camera.

## Emergency ammunition

The host evaluates all compatible loaded and reserve rounds, equipped weapon, usable alternatives, nearby threats, objectives, team resources, recent grants and remaining accessible loot. A sustained real shortage can create a marked physical crate even after every ordinary container and normal grant budget is exhausted. Placement prefers the player's actual forward direction and avoids walls, enemies and active or telegraphed hazards. Players must reach the crate and press E; creation itself grants no rounds.

Only practical ordinary ammunition is eligible: M4, G22, SPAS-12, MP7, AK-47 and Deagle, with weapon-specific portions. Sniper, minigun, launcher and signature scarcity is unchanged. There is one reserved emergency crate at a time, eight claims per player, an 18-second collection cooldown and a shared finite allocation ceiling based on peak team size. Host-owned cumulative grants and pickup tombstones prevent duplicate collection and delayed-packet resurrection. Disconnecting or leaving a reservation behind can transfer or retire it, without refunding its allocation. See [combat balance](combat-balance.md) for configuration and exact budgets. Deliberately exhausting every finite reserve can still leave the team without ammunition.

## Attacks and networking

The same three imported meshes and their UV materials remain in use. Authored skeletal clips now distinguish light/heavy melee, spit, scream, slam, charge and lunge patterns. Windup reaches the authored impact pose when the host releases the attack; recovery plays the remainder over the actual recovery duration. Baked mouth, head and chest socket tracks align projectile origins and precision hit volumes with these poses. Locomotion and death clips remain intact, with reusable animation buffers and stable heavy-body proportions.

Bileweavers launch a visible gravity-driven projectile at the locked target. Swept world collision and rounded player capsules decide the real impact; missing cannot secretly damage the old target. Splash effects stay at contact, while a bounded, unobstructed projection places toxic runoff on the floor. A poison pool applies one tick per second. Warden and Harrow alternate charges/lunges with slams; slams strike once after anticipation, respect radius and solid cover, and create separately warned ground eruptions. Each eruption hits once, then its aftermath expires.

The existing UDP transport carries bounded `XP` projectile snapshots and reliable, deduplicated `XE` presentation events. Extended bot snapshots carry recovery duration; hazard and supply snapshots include ground height. Clients render these states and never calculate attack damage. Replica pose clocks advance between snapshots for at most 0.20 seconds, holding before an unconfirmed impact or transition. This smooths presentation without predicting hits. At most eight toxic projectiles and twelve gameplay hazards can exist concurrently. Victory/failure retires live projectiles and lets presentation effects expire.

## Audio and presentation effects

Toxic launches, toxic splashes, heavy impacts, slams, and attack vocals now have distinct cues, with sixteen variations in total. Heavy impacts and slams layer the existing licensed recordings; every cue also works without recorded assets. Vocals respect the voice slider, impacts respect the SFX slider, and both respect master volume. Each cue is limited to two or three simultaneous voices within the existing 64-voice mixer.

Combat presentation never applies damage. Projectile trails, splashes, expanding impact rings, debris, brief lights, and nearby camera shake follow authoritative attack events. The effect state has fixed storage for 32 pulses, 32 trails, and 64 recent event IDs. Particle admission has a 96-particle burst budget and a 125-particle-per-second refill, with additional quality-dependent shared particle caps. Sound admission allows four immediate cues and seven per second thereafter; vocals have a separate cooldown. Camera shake requires an unobstructed nearby impact and respects the existing camera-effects setting.

Completed checks on 2026-10-29:

- The standalone `src/audio_test.cpp` suite finished with **0 flagged items**. It checked waveform bounds, variation selection, pitch and positioning, voice limits, combat stress, volume routing, reverb, score transitions, and full recorded-track loop boundaries. The generated mono sound bank measured **15.9 MB**. Evidence: local `build_combat_audio/validation.log`.
- A targeted local attack-audio harness passed **16/16 checks with recordings** and **16/16 with `MW4_NOSAMPLES=1`**: all five cues were audible, the correct volume bus muted each cue, repeated bursts respected each cue's voice cap, and master mute silenced the combined output. Evidence: local `build_combat_audio/attack_audio_validation.log` and `attack_audio_fallback_validation.log`. This temporary harness is not part of the shipped game.
- The integrated extraction run passed the **21 presentation-effect assertions** in `runExtractionEffectsTests`: duplicate and reordered events, fixed pool capacity, expiry, particle and sound budgets, trail reuse, invalid elapsed time, duplicate presentation side effects, and unchanged player health. The enclosing check is recorded in local `build_blackwater_combat/solo-latest.log` as `PASS bounded attack effects and presentation cannot cause damage`.
- Read-only renderer review confirmed that combat drawing does not change OpenGL blend/depth state and restores its material parameters. Particle and light lifetimes use the existing bounded cleanup paths.

## Final executed validation (2026-10-29)

| Check | Result and local evidence |
| --- | --- |
| Native MinGW C++17 engine and launcher build | Passed; `build_blackwater_combat_compile.log` |
| Full regression runner | **1,410 passed across 16 suites**, zero failures; `build_blackwater_combat/alltests-complete.log` |
| Extraction solo integration, included in runner | **202 passed**; normal deployment protection, real enemy damage, downing/rescue, ammo, assisted campaign and mode isolation |
| Additional nested assertions | **126 imported assets, 90 director, 39 emergency supply, 31 combat, 21 effects**, all passed; reported separately from the runner aggregate |
| Full Extraction real UDP campaign | **68 passed**; `build_blackwater_combat/lan-complete.log` |
| New nested real UDP assertions | **10 supply + 21 combat passed**; same log, including actual reload/fire, simultaneous claims, poison/slam health agreement, replay suppression, bounded replica clocks and 28 actual creatures under packet loss/duplication |
| Existing LAN movement and explosives | **58 passed**; `build_blackwater_combat/lan-movement-complete.log` |
| Transport and network extras | **34 + 37 passed**; `build_blackwater_combat/transport-complete.log` |
| Shipped creature provenance | All **19 runtime, metadata and license hashes** matched their manifest |
| Native OpenGL inspection | Visible poison flight/trail/pool, incoming health loss, boss impact/debris, denser village/downing, three source-rig attack previews, emergency box and actual collection/reload/fire; `build_blackwater_visual/` |
| Native renderer benchmark | Intel UHD 630, 1600×900, medium, scale 0.85: **11.07 ms GPU**, 120 draws, 736K triangles; `build_blackwater_visual/benchmark-final.log` |

The director checks exercise eight fixed seeds across all eight combat stages, then sustained 4/8-participant fixtures on the actual map. They reach concurrent caps of 20/24 and 28/28, hold them for over 140 simulated seconds, validate collision/navigation and conserve the finite reserve after partial clears. Actual Siren attacks consume the final allocation and cannot summon after exhaustion. These positioned participant fixtures do not establish eight-PC performance.

In the native emergency scenario, all ten caches and every ordinary budget were exhausted and all magazines/reserves were empty. A marked MP7 crate appeared five metres ahead. Scripted E interaction collected 40 rounds; actual reload and fire left 39. The regular-difficulty poison capture showed health falling from 100 to 84.4 after natural protection expiry. The slam capture showed 43 health and depleted armor after its telegraphed impact. Native screenshots use scripted camera/input fixtures and the real renderer, AI, damage and inventory paths; they are not human playthroughs.

The first full runner exposed a stale PvP assertion expecting protocol 10; it now checks protocol 11, and all original gameplay assertions pass. An early route test used a larger hull than pursuit movement; it now checks the actual 0.34m/1.82m navigation hull, while separate charge tests retain the scaled combat corridor. Original failing local logs are retained alongside successful runs.

The benchmark is the existing passive-creature furnace scene. Its CPU-side average was 4.92 ms; that metric is not an end-to-end FPS measurement. It does not prove sustained boss-fight performance. Network tests use real UDP sockets on one PC with injected loss/duplication; separate physical LAN PCs, long human difficulty sessions and listening to the final in-game mix remain unverified. Audio waveform checks establish numerical behavior and do not substitute for listening.
