# Ceiling Stalker validation

Implemented on `feature/ceiling-stalker`, based on main `39b3323`.
Validation date: 2026-12-07.

## Playing the new form

Choose **Ceiling Stalker** in Settings > Gameplay > Choose your infected.
It is the eighth card, with a portrait rendered from the actual character.
All LAN participants need protocol 83 / Infection snapshot IF19.

- **G:** lock a visible wall, ceiling or reachable doorway/window within 32 m.
  An outside frame entry travels through the opening and climbs to its interior
  ceiling in one action. Upper windows can use a clear exterior ascent around
  porch cover. Every segment sweeps the full body against world collision.
- **WASD:** crawl while attached. Forward climbs a wall; strafe follows it.
  The camera stays upright and mouse look remains responsive.
- **Space:** drop without fall damage, or cancel an entry awaiting the host.
- **LMB while attached:** inhale for 240 ms, then pounce toward the chosen aim.
  A connected pounce deals 65 damage once, with a seven-second recharge.
  A miss has 700 ms recovery; a hit has 280 ms recovery and slides clear of
  the victim's body. Space cannot cancel the recovery penalty.
- **LMB on the ground:** existing animated claws, 40 damage. Movement and
  ordinary drops alone do not deal damage. Standard health is 120, with no
  added armor or immunity to bullets while climbing.
- **Camper sense:** humans staying within a 1.25 m area for five seconds cause
  intermittent, broad directional heartbeat arcs within 15 m. No silhouette,
  floor, exact distance or precise position marker is supplied by this sense.
  Relocating, dying or changing team clears the target.

The existing class redeployment, life stamps, infection conversion, respawn
limits, lobby and match outcome logic remains in use. The host validates
ability requests and pounce contact. Reliable requests, bounded snapshots and
the existing owner movement transport carry the new state.

## Actual assets

The original front/back image is
[`stalker_body.png`](../assets/extraction/creatures/textures/stalker_body.png).
It was created with the built-in image tool and is retained unchanged. The
[final prompt and mode](../tools/infected_stalker/reference-prompt.txt) and
[authoring notes](../tools/infected_stalker/README.md) are included.

The game uses an actual continuous, weighted 3D body and head, authored from
the existing CC0 MakeHuman source. The reference is UV mapped onto that mesh;
it is not an image reconstruction service or a face billboard. The body has
7,939 vertices, 12,842 triangles and nine baked clips: idle, walk, run, ceiling,
attack, inhale, pounce, recover and death. Limb solving preserves bone lengths.
The connected neck and shoulders remain part of the body while inverted.
Matte skin uses the existing lighting/material pipeline. A killed ceiling
body falls toward the floor instead of remaining suspended.

- Runtime mesh: [`stalker.bwm`](../assets/extraction/creatures/stalker.bwm).
- Editable rig, weighted mesh and actions: [`stalker.blend`](../tools/infected_stalker/stalker.blend).
- Original authored audio: `assets/sfx/stalker_{inhale,scratch,heart}_0.wav`.
- [Credits and source licenses](../assets/extraction/creatures/LICENSES.txt).
- Image SHA256: `2b65b7aeac102d25aaeaa2226bf3444dbfc6563e4eba7145ec02ca62a70c0c90`.
- Mesh SHA256: `1db171194d633d428e2f1a747d5a99e0041ef98c7be897924b7b16de25fd3bb0`.

## Gameplay evidence

`--infection-stalker-test` passed **84 checks**. It creates independent host,
owner and observer Game instances connected through real localhost UDP.
It exercises G and LMB input, normal player movement, collision, snapshots,
health, infection conversion and respawn rather than merely compiling helpers.

Coverage includes 120/60/30 FPS and 100 ms frame hitches; outside doorway entry;
ceiling crawl; wall-to-ceiling transitions; stable mouse aim; safe drop;
pending-input cancellation; blocked and out-of-range routes; cover blocking
pounces; vulnerable miss recovery; spawn protection; real rifle hits on a
ceiling body; exact 65-damage pounces; 40-damage animated ground claws; lethal
conversion; no duplicate kills; class change; rematch and disconnection cleanup;
camper classification; malformed snapshots; and all three packaged sound samples
rendering audible, unclipped output through the offline mixer.

Remote entry, rifle damage and lethal pounce conversion were exercised with
**12% packet loss and 20% duplication**. All three instances agreed on health
and team outcomes. Eight simultaneous active routes encoded and decoded in a
1,653-byte snapshot, within the existing 7,200-byte budget.

Actual G-driven movement reached ceilings through **all 20 Elm Court glass
openings**. Two additional successful outside-to-ceiling routes each were
executed in Wooden Palace, Frostlight Infected and The Train. This does not
claim exhaustive coverage of every opening in every map.

A separate OpenGL run used `-View stalker-gameplay -Maps 12 -Frames 240`.
After setup it used real G/LMB actions without overriding movement or phases.
Its log confirmed outside entry into Elm Court, then one pounce reducing the
Last Survivor's health from **125 to 60**. The run completed without a crash.
This rendered scenario uses scripted local opponents; it is separate from
the real UDP gameplay tests above.

Posed renderer inspections cover front, side, back, ceiling, frame entry,
pounce and the eight-card picker. They are visual inspection fixtures,
not additional multiplayer tests.

[Front](images/ceiling-stalker-front.png),
[attached ceiling body](images/ceiling-stalker-ceiling.png),
[pounce pose](images/ceiling-stalker-pounce.png),
[class picker](images/ceiling-stalker-picker.png).

## Build and regression results

Built with `build.ps1 -Out build_melee_review -MaxJobs 8 -SkipOptionalMaps`.
The playable executable is `build_melee_review/Breach.exe`. All 465 C++ files
were accounted for by the incremental build; final source fingerprints match
the build receipt, and the packaged model, texture and three audio files match
their repository sources byte for byte.

The test run contains **1,700 passing checks** and **seven existing Extraction
ammunition failures**. Results below use the corrected Harpy fixture's rerun.
The [machine-readable test receipt](ceiling-stalker-tests.json) preserves suite
arguments, timestamps, engine hashes, counts and the baseline failure lines.

| Native suite | Passed | Failed |
| --- | ---: | ---: |
| infection-stalker-test | 84 | 0 |
| infection-test | 165 | 0 |
| infection-loadout-test | 31 | 0 |
| infection-screamer-test | 35 | 0 |
| infection-poison-test | 68 | 0 |
| infection-teleport-flow-test | 48 | 0 |
| infection-harpy-test | 32 | 0 |
| infection-knightmare-test | 57 | 0 |
| infection-pursuit-test | 92 | 0 |
| infection-frame-test | 96 | 0 |
| infection-grapple-flow-test | 103 | 0 |
| infection-window-test | 35 | 0 |
| infection-predator-test | 46 | 0 |
| infection-expansion-nettest | 28 | 0 |
| infected-body-test | 25 | 0 |
| pvp-health-test | 41 | 0 |
| melee-regression-test | 29 | 0 |
| pvp-nettest | 172 | 0 |
| extraction-test | 491 | 7 |
| extraction-combat-nettest | 22 | 0 |

The original Harpy fixture used hardcoded class 7 as an invalid class. Class 7
is now Ceiling Stalker. The fixture now checks `INFECTION_CLASS_COUNT` and its
rerun passes all 32 checks. This last rebuild changed only that test source;
the gameplay implementation was unchanged after the 84-check Stalker run.

The seven Extraction failures are one depleted-ammunition support assertion,
two loot-rule configuration assertions and four operator ammunition-inventory
assertions. All seven reproduce, with the same 491 passing checks, in the
pre-feature `build_grapple_baseline` executable. Its recorded ammunition code,
weapon registry and Extraction test sources match main. No Extraction ammunition
rules were changed for this feature. These failures remain unresolved and are
not reported as passing.

Local evidence files:

- `build_melee_review/headless-stalker-delivery.json`: 84 Stalker checks.
- `build_melee_review/headless-stalker-regressions.json`: initial 19-suite run.
- `build_melee_review/headless-stalker-final-harpy.json`: corrected fixture rerun.
- `build_grapple_baseline/headless-stalker-baseline.json`: pre-feature comparison.
- `build_melee_review/infection-captures/`: renderer logs, PNGs and capture manifests.

Gameplay/regression engine SHA256:
`6ab20b33a555a64d212db42b48aab8f4707f15a96a6ff53ba6dadc51c922a366`.
Final engine after the test-only rebuild:
`5c0c8893c11449c2785f5c2b27adf7e18e82dfc0226a3fb97eebd29a611c0e71`.
Pre-feature comparison engine:
`c1828abbeb802757a57524fba6286a8acacf7f3610992aec05ddbc3f0e4f6126`.

Re-run a suite using:

```powershell
.\tools\run-headless-tests.ps1 -Build build_melee_review -Label stalker-check -Suites infection-stalker-test -TimeoutSeconds 300
.\tools\capture-infection.ps1 -Build build_melee_review -Maps 12 -View stalker-gameplay -Frames 240
```

## Limits

Network tests used real UDP on one PC, including simulated loss and duplicates.
Separate physical LAN computers and a human-operated group play session were
not available. Timing, collisions and authoritative outcomes were tested, but
these results do not guarantee a bug-free game or performance on every PC.
Sealed walls and openings too small for the collision body deliberately reject
entry. The model uses baked clips with the existing renderer, not a new runtime
physics or automatic reconstruction system.
