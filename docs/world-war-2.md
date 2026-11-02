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
