# World War 2

World War 2 is a separate team PvP ruleset. Blue is **Allies**, red is **Axis**. The first faction to 75 kills wins; the time limit is ten minutes. It uses the existing LAN lobby, authoritative health and score, two-second respawn, kill confirmation, approximate radar, teamwork rewards and rematch flow.

## Playing

Choose **WORLD WAR 2** from the main menu. This selects **Saint-Martin 1944** and opens multiplayer setup. Select **YOUR TEAM**, then host or join. The lobby browser labels the factions for a selected WWII lobby. Everyone must use the updated build (network protocol 19).

For offline play, choose **PLAY**, select **DEATHMATCH**, set **PVP MODE** to **WORLD WAR 2**, choose a faction and enable offline bots. The mode can also run on other registered PvP arenas.

Each life receives all three faction weapons. Use **1 / 2 / 3**, **Q**, the mouse wheel or **X** to switch. Each life also receives two frag grenades, one smoke grenade and one air-support marker; **Y** cycles them and **G** throws. Quick melee remains on **V**. Modern attachments, operator signature weapons, drones, flashbangs, perks and killstreak equipment are disabled in this mode.

| Slot | Allies | Axis | Magazine / reserve on spawn |
|---|---|---|---|
| 1 | M1 Garand, semi-automatic rifle | Kar98k, bolt-action rifle | 8 / 48 and 5 / 30 |
| 2 | M1A1 Thompson, automatic SMG | MP40, automatic SMG | 30 / 120 and 32 / 128 |
| 3 | M1911A1, pistol | Walther P38, pistol | 7 / 35 and 8 / 40 |

The Garand trades rapid follow-up shots for a smaller magazine. The Kar98k has higher damage and a slower bolt cycle. SMGs handle close combat; pistols are finite backup ammunition. Loadouts refill on a new life or round, never on repeated network snapshots or opening a menu. Host damage validation rejects modern and opposing-faction weapons. These six weapons are excluded from modern loadouts, Extraction loot and the existing fourteen-stage Evolution ladder.

## Map and presentation

**Saint-Martin 1944** is an original fictional French village, with enterable houses, ruined roofs, a church and accessible choir balcony, a disabled tank, fountain square, market stalls and garden flanks. Spawn courts use staggered exits. The central and flank routes remain connected, with cover breaking the cross-map sightlines. Its stable map key is `saint_martin` (index 24).

Six original 3D weapon meshes have separate moving actions and reload components: wood stocks, steel receivers, iron sights, magazines, rifle clips, pistol slides and the Kar98k bolt. Reloads use the existing animation/event and ammunition system. The Garand plays a metallic ping after its last round. Gunfire reuses existing audio samples with weapon-specific mixes.

The weapon polish replaces the rounded placeholder receivers with machined planes, open muzzle bores, separate controls and barrel bands. The Garand has a double-stack en-bloc clip, the Kar98k a five-round stripper clip and bent bolt, the Thompson a side charging handle, and the MP40 a tubular receiver, folding stock and ribbed phenolic furniture. The pistols have distinct slides, ejection openings and grips; the P38's front sight stays on its exposed barrel while the slide cycles.

Finishes use generated albedo and normal maps: oiled walnut, laminated rifle wood, checkered walnut grips, marbled phenolic resin, blued steel and matte phosphate steel. These materials are shared by first-person and remote weapons. Rear apertures/notches and front posts use a common sight-line definition, including camera eye relief, so all three viewmodel presets retain alignment. These are physical iron sights, with no full-screen scope overlay.

Allied khaki/olive and Axis field-grey uniforms have different helmets, tunics, webbing, ammunition pouches, boots and first-person sleeves. They reuse the existing anatomical head and limb assets and articulated animation system. Uniforms are selected by the authoritative faction, independent of the player's modern operator setting. Weapon meshes are authored in `models_world_war_guns.cpp`, uniforms in `models_world_war.cpp`; existing asset credits remain in `CREDITS.md`. This is a WWII-themed game mode, not an exact equipment or ballistics simulation.

## Validation commands

Run from the build directory, with the repository's `assets` directory one level above:

```powershell
.\Breach.exe --ww2-test --mute
.\Breach.exe --ww2-nettest --mute
.\Breach.exe --alltests --mute
.\Breach.exe --maptest --mute
.\Breach.exe --pvp-nettest --mute
.\Breach.exe --pvp-social-nettest --mute
.\Breach.exe --evolution-test --mute
.\Breach.exe --evolution-nettest --mute
```

The WWII UDP test creates an Allies host and an Axis client on loopback, fires actual shots with all six weapons, verifies health, kill credit and delayed deaths on both peers, checks invalid weapon reports, then verifies respawn, rematch and a return to modern PvP. It does not replace testing on separate physical LAN machines.

Native visual capture uses the actual OpenGL renderer and an optional real UDP opponent:

```powershell
$env:MW4_PVP_PROBE='ww2'
.\Breach.exe --demo --static --mode 1 --pvp-mode 7 --map 24 --frames 180 --shot ww2.png --mute
```

Optional capture variables: `MW4_WW2_AXIS=1`, `MW4_WW2_WEAPON=14..19`, `MW4_REMOTE_WEAPON=14..19`, `MW4_ADS=1`, `MW4_RELOADT=0..1` and `MW4_REMOTE_RELOAD=0..1`. These are inspection hooks, not normal gameplay settings.

## Recorded validation — 2026-11-02

Windows w64devkit build succeeded (`build_ww2/Breach.exe`). The following commands completed with exit code 0:

| Check | Result |
|---|---|
| WWII gameplay and geometry | 56 passed, including a physical player walk up the church stairs |
| WWII real UDP combat | 20 passed; all six guns killed and credited correctly on both peers |
| Complete regression runner | All 19 suites passed, including Zombie and Extraction |
| Map audit | 292 passed; no opposing spawn visibility, five alternative routes between sides, reachable balcony |
| Existing PvP UDP | 46 passed |
| Teamwork and rematch UDP | 25 passed |
| Evolution | 22 rules checks and 18 game-integration checks passed |
| Evolution UDP | 49 passed, including the complete ladder and final katana win |

An earlier regression run had one Zombie soak timing failure (a 26.993 ms worst update); its gameplay checks passed. The complete rerun passed, with that scenario's worst update at 6.737 ms. No timing threshold was relaxed.

Native OpenGL captures on Intel UHD Graphics 630 were inspected for all six first-person guns, both remote faction uniforms, the map overview, iron sights, rifle/SMG/pistol reload poses, the 720p menus, and a real UDP kill with the normal red elimination confirmation. Tests use loopback on one PC; separate physical LAN devices and a long human balance playtest remain unverified. Local logs and captures are retained in the ignored `build_ww2` directory.

### Weapon polish validation — 2026-11-02

Rebuilt `build_ww2/Breach.exe` and its engine DLL after incorporating the latest main-branch character changes. `--ww2-test` passes **80 checks**, including triangle-level sight clearance, recessed muzzle bores, mesh budgets, and actual ADS transforms for all six guns in all three framing presets. `--ww2-nettest` passes **20 checks**, including real shots, deaths and kill credit for every faction weapon on a loopback host/client pair.

The final full regression run passes **19 of 20 suites**. The remaining failure is the Zombie T46 soak's 25 ms update-time budget: one run recorded 36.280 ms on map 4, the repeat recorded 30.152 ms on map 0. Corpse bounds and movement checks passed. An earlier full run passed all 20 suites; the timing threshold was not changed. This performance-test instability remains unresolved.

Inspected native OpenGL hip-fire and ADS captures for every updated gun, plus reload captures for all six and their remote held models. Final hip/ADS captures are `build_ww2/polish-final-14..19-hip/ads.png`; test logs use the `polish-final-` prefix. The P38 front-sight pedestal and M1911 barrel opening were corrected during this review. No new downloaded assets are required. Separate-device LAN testing remains unverified.


### C130 gunship support

Cycle **Y** to C130 and press **G** while grounded to link. Each life receives two sorties, each with two separately targeted barrages. A 1.25-second link animation precedes targeting; the flight stays on station for up to 75 seconds. Move the mouse to aim the sensor, press **LMB** once per strike, use **RMB** or the wheel to zoom, and press **Y** to leave. Leaving forfeits that sortie's unused rounds, while any second sortie remains available. The second strike automatically closes the sensor. Already-fired barrages continue after departure or the caller's death.

The sensor renders the actual map from beneath an orbiting C130. Visible living characters glow red, terrain stays cold, and green identifiers mark visible friendlies. Solid buildings obscure the sensor; the display does not reveal players through walls. The aircraft has a full 3D airframe, four spinning propellers, navigation lights and a departure path. The caller sits on the ground holding a controller and can be shot, stabbed or bombed. Camera movement never moves the ground hitbox. Seated head, torso and extended-leg hitboxes follow the displayed pose.

Each designation uses the existing 10-metre air-support area with four seconds of red smoke before seven visual impacts. C130 deals five times its original damage: 475 against players and 4.75 times maximum health against AI before existing damage modifiers. An exposed normal player dies from one hit; each barrage can hit a life only once. These strikes intentionally damage friendlies and the caller as well as opponents. Friendly kills do not award enemy-kill points. Solid roof cover and existing spawn protection remain effective. Ordinary purple air support retains its previous friendly-fire rules. PvE uses the existing enemy damage/armor and player-health rules. Blackwater retains its downed/revive rules after a lethal hit. C130 is available in every solo, co-op and PvP mode except Evolution; Blackwater revives do not refill either sortie.

The host authorizes both life charges, two rounds per sortie, cooldown, surface/line-of-sight target and all damage. Requests carry match epochs, life IDs, flight IDs and increasing request IDs. Duplicate or stale commands cannot spend extra rounds, repeat damage or restore a finished flight. The host locks the operator's body and rejects normal firearm/throwable reports while linked. Late observers receive the current aircraft and remaining rounds; death, disconnection and match transitions close the link.

All participants need protocol 23 builds. Run `--gunship-test` for gameplay/model checks and `--gunship-nettest` for real UDP host, client and teammate checks. Native OpenGL captures use `MW4_PVP_PROBE=gunship`, `gunship-ground`, `gunship-aircraft` or `gunship-impact` with the existing demo command; optional `MW4_GUNSHIP_ZOOM=0..1` inspects optical zoom.


Classic Dust II uses its visible-geometry triangle tree for aerial target and cover queries because its original movement hull seals the sky as solid. Courtyards remain targetable from above, tunnels retain physical roof cover, and normal movement/firearm collision remains unchanged. The overhead pass renders both sides of its interior-facing ceiling surfaces so covered players are also visually hidden. Larger campaign maps raise the aircraft's orbit to keep their ground inside sensor range. Healing, reviving, resupplying and katana attacks are unavailable while operating the controller and resume after exit.

#### Gunship validation — 2026-11-02

The final Windows build succeeds and `--alltests` passes **all 21 suites** (including Zombie, Extraction, PvP, WWII and both support gadgets). `--gunship-test` passes **56 checks**, including actual Dust II assets (457 exposed floors and 76 roofed floors in the sampled grid), one-sortie/three-strike limits, replay rejection, body vulnerability, cover, friendly/self damage, seated mesh bounds, katana/input conflicts, and Blackwater healing/revive locks. `--gunship-nettest` passes **31 checks** on a real three-participant UDP session, including seated leg hits, seated headshot death, misses above the seated head, spoofed requests, late observers, disconnections, self damage and co-op damage. Existing air-support UDP passes **25**, WWII UDP **20**, base networking **34**, and network extensions **37** checks.

Native OpenGL captures on this PC verify the thermal world at wide and optical zoom, green friendly indicators, the seated controller operator, the four-engine aircraft overhead, and real red-smoke barrages in both Saint-Martin and classic Dust II with the connected target's health falling to 5. Logs and captures are retained in the ignored `build_ww2` directory. Separate physical LAN devices and a prolonged human balance session remain untested.

#### Main integration validation — 2026-11-03

Merged the Armory update while preserving WWII weapon presentation and C130 controls, seated-body authority, thermal rendering and damage. Protocol 21 combines the two incompatible protocol 20 branches. The Armory equipment catalog includes C130 without changing its per-life allowance, and trusted kill notifications accept its weapon identity while raw client damage reports remain restricted.

The Windows build succeeds. The final full run passes **21 of 22 suites**, including Armory, PvP, WWII, Extraction and gunship. The previously documented Zombie T46 timing check remains intermittent: the initial run recorded 36.733 ms on map 2, and the final run recorded 35.556 ms on map 4 against its unchanged 25 ms budget. Its corpse and movement checks pass; this timing failure remains unresolved.

Real loopback UDP tests pass **34 gunship checks**, **20 WWII checks**, **25 air-support checks**, **34 base networking checks** and **37 network-extension checks**. Added gunship checks verify a remote caller receives enemy kill credit and player XP without held-weapon XP, and a repeated kill notification cannot award either twice. Native C130 thermal and Armory Gunsmith captures were inspected on a separate, never-activated desktop. Final logs and captures use the `pr18-final-` and `merge-validation-` prefixes in `build_ww2`; the unchanged transport checks use `pr18-merge-`. Separate-device LAN testing remains unverified.

#### C130 balance validation — 2026-11-03

The Windows build succeeds. C130 gameplay passes **78 checks**, including two sorties with two strikes each, all eight PvP modes with Evolution excluded, every solo mode, lethal damage against armored players and AI, Extraction downed-state behavior, and real Dust II roof cover. A three-participant loopback UDP session passes **38 checks**, including both same-life sorties, remaining-charge replication, stale messages, lethal friendly/enemy/self hits, respawn replenishment and co-op deaths. Regular air-support UDP passes **25 checks**; networking and its extensions pass **34** and **37** checks respectively.

The full regression run passes **21 of 22 suites**. The unchanged Zombie T46 timing budget still fails on maps 0, 2 and 4 (182.355, 49.738 and 27.306 ms against 25 ms); corpse bounds and movement checks pass. This existing timing problem remains unresolved.

Native captures on a never-activated desktop verify two strike indicators and one reserve sortie after launch. An actual C130 impact kills the connected full-health target with one strike (`peerHealth=0`, `rounds=1`, `charges=1`) while the operator remains alive. Logs and captures use the `c130-rebalance-` and `c130-regression-` prefixes in `build_ww2`. All peers require protocol 22; separate-device LAN testing remains unverified.


### Anti-air launcher and aircraft destruction

The ANTI-AIR gadget is available wherever C130 is available, excluding Evolution. Select it with Y, equip or holster with G, hold RMB to track an aircraft and press LMB once the 1.25-second lock completes. Y also holsters the launcher. The launcher carries three missiles per life and has a 1.6-second firing cycle. A lock requires a clear line of sight, the aircraft inside the aiming cone and a distance below 500 metres. Missiles home toward the actual moving aircraft and collide with solid cover. Two hits destroy its 100-point airframe (60 damage per missile). Firing guns, throwing grenades, reviving and healing require holstering first.

Each connected owner receives a distinct airframe stripe color, also shown in target markers and the aircraft display. A pilot sees lock and incoming-missile warnings, warning sounds, an airframe-health bar and damage feedback. A hit produces smoke; destruction produces a rolling fiery departure and immediately closes the operator's camera. Friendly aircraft are valid targets and are labeled FRIENDLY in the launcher display. A player cannot lock their own C130.

Destruction permanently disables that owner's C130 for the current match. The crossed-aircraft BROKEN gadget indicator remains after respawn, and the second sortie cannot be used. A new match/restart clears the loss. The shooter keeps their own C130. Aircraft damage does not kill the ground operator; already-designated bombardments continue. Blackwater revives do not refill missiles or restore a destroyed aircraft.

Locks, cooldowns, ammunition, aircraft health and missile impacts are host-owned. Clients send equip, aim and fire requests; they cannot submit damage or claim a completed lock. Epoch/life/request checks reject stale commands, and late observers receive aircraft destruction and launcher state. All players must use protocol 23.

Focused checks: `--anti-air-test` and `--anti-air-nettest`. The gameplay suite is also included in `--alltests`.


#### Aircraft defense validation � 2026-11-03

The Windows build succeeds. Anti-air gameplay passes **50 checks**; the real three-participant loopback UDP suite passes **39 checks**, including locks, incoming warnings, both missile impacts, operator release, actual death/timed respawn with support still broken, late joins after wreck expiry, match reset, colors, stale requests and co-op damage. The existing C130 gameplay/UDP suites pass **78/38**, normal air-support UDP passes **25**, base networking/extensions pass **34/37**, and PvP drone gameplay/HUD checks pass **53**.

The full run passes **23 of 24 suites**. The previously documented Zombie T46 timing check remains unresolved: map 4 reached **25.747 ms** against its unchanged 25 ms budget. Its corpse bounds and movement checks pass; no other suite failed.

Six native OpenGL captures on a separate, never-activated desktop exercise the actual UDP gameplay: completed launcher lock, incoming missile warning, the first impact reducing aircraft health to 40%, the second impact returning the living operator to the ground with a BROKEN C130 slot, distinct aircraft paint, and a remote player holding/aiming the launcher. The sight remains transparent and hands align with its grips. Probe modes are `MW4_PVP_PROBE=aa-lock`, `aa-warning`, `aa-damage`, `aa-broken`, `aa-aircraft`, and `aa-held`, using the existing demo screenshot command. A final HUD capture verifies that match status remains visible with the launcher; the drone/HUD regression checks pass 53 checks. The launcher also draws the existing recon and nearby air-support warning layers. Captures/logs use the `air-defense-hud-`, `air-defense-native-`, `air-defense-final-`, and `air-defense-` prefixes in `build_ww2`. Separate-device LAN testing remains unverified.

The incremental build also tracks `net.h` for the rendezvous executable so a protocol change cannot leave the bundled matchmaking service on the previous protocol.
