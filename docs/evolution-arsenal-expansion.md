# Evolution arsenal expansion

SP-01 Javelin damage increases from 640 to 3,200. The separate human/self blast budget also increases fivefold, from 65 to 325, so the change reaches PvP health. The existing 8 m blast radius, arming distance and cadence stay intact.

Twenty appended weapon IDs (77-96) join Evolution's seeded random basket. The existing 20/30/40-gun settings still run two rotations and finish with Katana. Each rotation samples without replacement. The shuffle now mixes all seed bits before selecting swaps, removing the old low-bit bias against high weapon IDs in short baskets. These guns are an Evolution collection, with stock attachments, rather than new normal-mode number-key assignments.

## Weapons

Damage is the base value before distance, armor, hit location and mode rules. Shotgun damage is per pellet; Evolution's existing close-range shotgun multiplier still applies. Manticore and Fusebox use human/self blast budgets of 170 and 140 respectively, with distance falloff and line-of-sight checks. Reload is the base tuning time; empty-bolt operations and individually inserted shells follow the mechanical reload state machine.

| Weapon | Role | Magazine | Damage | RPM | Reload base (s) |
|---|---|---:|---:|---:|---:|
| AR-11 HARRIER | Assault Rifle | 30 | 30 | 780 | 2.2 |
| BR-12 IRONWOLF | Assault Rifle | 20 | 58 | 300 | 2.65 |
| BP-13 NIGHTFALL | Assault Rifle | 36 | 32 | 700 | 2.9 |
| CAR-14 SIDEWINDER | Assault Rifle | 25 | 35 | 650 | 2.1 |
| AR-15 LANCER | Assault Rifle | 24 | 42 | 480 | 2.5 |
| SM-09 FIREFLY | Smg | 40 | 20 | 1100 | 1.8 |
| SM-10 RICOCHET | Smg | 28 | 30 | 750 | 2.15 |
| PDW-11 HORNET | Smg | 50 | 21 | 900 | 2.6 |
| SM-12 WHIRLWIND | Smg | 64 | 23 | 820 | 3.2 |
| SG-07 DOORBREAKER | Shotgun | 6 | 12 x 8 pellets | 75 | 3.4 |
| SG-08 JACKHAMMER | Shotgun | 10 | 9 x 8 pellets | 230 | 3.3 |
| SG-09 SAWBUCK | Shotgun | 4 | 17 x 6 pellets | 65 | 2.8 |
| DMR-07 SENTINEL | Sniper | 16 | 65 | 240 | 2.9 |
| SR-08 WHITEOUT | Sniper | 5 | 145 | 48 | 3.3 |
| SR-09 BLACKFIN | Sniper | 7 | 120 | 60 | 3.1 |
| LM-07 CITADEL | Lmg | 75 | 31 | 670 | 4.4 |
| LM-08 CHAINSAW | Lmg | 100 | 25 | 900 | 5.4 |
| LM-09 LONGHORN | Lmg | 40 | 42 | 460 | 3.6 |
| SP-05 MANTICORE | Launcher | 1 | 450 | 28 | 3.7 |
| SP-06 FUSEBOX | Launcher | 1 | 260 | 45 | 2.5 |

## Models and handling

Native 3D meshes use the existing physical weapon materials, UV mapping and three model detail levels. Different receivers, wooden/folding/precision stocks, tube loads, curved/straight magazines, drum feeds, top feeds and belt boxes give the weapons distinct silhouettes. Precision optics have clear apertures; muzzle devices are hollow.

Every gun has measured primary/support grips, magazine and charging contacts, individual ADS/sprint recovery and recoil tuning. Reload tracks use the shared ammunition commit/cancel state machine and first-/third-person presentation. Pump and bolt actions, upward top-magazine exchange, individual shells, front-loaded launcher rounds and detachable magazines follow their mechanical families. Existing weapon audio is reused by category.

The ownership mask grows to four 32-bit words so weapon 96 survives save/load. Previous 77-weapon profiles migrate without changing existing IDs. Network protocol 58 rejects mismatched older rosters; LAN participants need matching builds.

## Validation

- Native Windows build succeeded (417 translation units). Linking uses an object response file to support review directories whose object paths exceed Windows' command-line limit.
- `--evolution-expansion-test`: 133 passed, 0 failed. Includes 768 two-rotation scenarios, 4,096 short-basket distribution checks, all 20 reload/cancel paths, save migration, ownership bit 96, and Javelin's AI/player damage budgets.
- `--arsenal-model-test`: 7 passed, 0 failed across all 70 native Arsenal models and 210 LOD meshes. Checks geometry, assemblies, muzzle apertures and clear optics.
- `--evolution-test`: 139 passed, 0 failed. Includes real input, cooldowns and reloads for every new gun, actual Javelin PvP blast falloff, ordinary-mode restrictions and match lifecycle.
- All 120 per-weapon hand assertions for the 20 additions pass: anatomy across three FOVs and three aspect ratios, bounded reach, grip contact, ready framing, trigger contact and movement poses. The complete `--hands-test` still reports 22 ready-framing failures for older Arsenal weapons.

### Wider-suite limitations

These checks were run, but are **not** reported as a blanket regression pass:

- `--reloadtest`: 603 passes / 54 failures. No failure names reference the 20 new weapons. Failures include older sway expectations, the M320 fixture, retired weapon selection and older revolver contacts.
- `--armory-test`: the inventory/profile unit section passes 75/75; the wider suite reports fixed-M4 Evolution expectations and Armory layout/action assertions. The network eligibility expectation was updated to distinguish retired and Evolution-only guns.
- `--nettest`: 79 passes / 1 failure in the LCFG unavailable-map launch fixture.
- `--lan-overhaul-test`: 65 passes / 2 failures for its retired SP-03 Quake fixture. Both Javelin authentication/replication checks pass, as do armed client-projectile damage and reliable duplicate-damage checks.

These older failures have not been compared against a separately compiled baseline during this change. They remain visible in the QA logs rather than being suppressed. The final Evolution UDP suite passes 261/261 checks. Three peers run over actual loopback UDP: a full 41-stage match, rematch, late join, disconnect, and separate real-shot/death/promotion checks for all 20 new weapons. This is a single-machine network test, not a physical multi-PC LAN session.

The final focused suites total 540 passing checks. Native game captures were generated and visually inspected for all 20 additions: 100 first-person views covering idle, ADS, two reload phases and live firing. Nine third-person views cover Hornet, Whiteout and Longhorn in idle, ADS and reload, with three operator models in each frame. The capture runner verified the requested weapon/pose, successful exits and active PBR materials. Aim apertures, magazine seating, support grips and moving parts were reviewed in the actual renderer. These sampled frames and numerical animation tests are not a substitute for extended human playtesting.

Local review executable: `build_evolution_expansion_review/Breach.exe`. Capture receipts: `weapon-reviewed-a-captures.json` in that build, `build_evo_capture_b/weapon-reviewed-b-captures.json`, and `build_evo_capture_c/weapon-reviewed-c-captures.json` plus `weapon-world-captures.json`. Final focused test receipt: `build_evolution_expansion_checks/headless-verified.json`. These local build artifacts are not committed.
