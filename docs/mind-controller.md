# The Mind Controller

Select **MIND CONTROLLER** in **Choose Your Infected**. The ninth form has
140 HP, slightly reduced movement speed and 40-damage claws. Its strength is
disabling a human so the other infected can close in.

- Aim at a human and press **G**. A red targeting bracket confirms acquisition.
  There is no distance limit; solid geometry still blocks the initial lock.
- A successful lock disables the human's movement, aiming, shooting, melee and
  equipment for exactly two seconds on the host's match clock.
  A passenger still rides the supporting Night City lift; paralysis cannot leave
  the human suspended in the elevator shaft.
- The victim sees a bright red nightmare version of the existing night vision,
  an explicit countdown and the controller's name. Distant scenery becomes
  visible; walls still occlude geometry. Other players keep their normal view.
- Recharge finishes 40 seconds after activation. Failed acquisition costs no
  recharge. Respawning or changing infected type does not bypass the cooldown.
- Killing/disconnecting the controller, or death/conversion/disconnection of the
  target, immediately invalidates the lock. A new match clears all lock history.
  A second controller cannot extend a human's existing lock.

## Implementation

The host handles the existing authenticated `MI IF` action and chooses the
target from accepted player bodies. The reliable PvP snapshot publishes the
target/life, frozen pose and millisecond deadlines. Normal pose ownership is
temporarily gated on the host, and combat/equipment requests are independently
rejected there. The owning client freezes its controls and renders the local
effect from the same state. Expiry does not depend on receiving an unlock packet.

Protocol **90** / infection snapshot **IF20** uses the two-second lock. Older
clients require five-second snapshot deadlines, so all players in a match must
update together. Class IDs 0–7 are unchanged.

Human equipment now includes **five flares per round**, with **20% brighter**
dynamic lighting and flare emission. Burn time, light radius and the renderer's
nearby-light budget are unchanged. Five-charge replication, HUD counts and
per-player flare sound identifiers use the shared allowance.
The flare follow-up passed 261 checks across the loadout, expansion networking,
Knightmare, Teleporter, window traversal and Mind Controller suites. Four real
localhost UDP peers agreed on the five-charge limit despite loss and duplication;
an eight-player snapshot with all five flares per player also passed transport checks.

## Character assets

[Character reference](../assets/extraction/creatures/textures/mind_controller_body.png)
and [exact generation prompt](../tools/infected_mind/reference.json).

The image was generated with the built-in image tool and is stored unchanged.
It supplies a modeling reference and UV material, not a flat face card or an
automatically reconstructed model. The actual character uses continuous CC0
MakeHuman anatomy, an authored gaunt sculpt, three-dimensional bone crown,
neural strands and layered organic shroud. Skin and head remain connected.
Its seven clips cover idle, walk, run, claw attack, psychic cast, channel and death.
Small depth-tested red surface emissions do not add map-wide point lights.

[Editable Blender source](../tools/infected_mind/mind_controller.blend),
[reproducible authoring script](../tools/infected_mind/build_mind.py),
[mesh budget and animation bounds](../assets/extraction/creatures/mind_controller.json).
The reused base's [CC0 license](../assets/operators/MAKEHUMAN_CC0.txt) and
[source hashes](../tools/infected_bodies/source/provenance.json) remain in the repository.

Rebuild assets with Blender 4.5:

```powershell
& $env:BREACH_BLENDER --background --factory-startup --python tools/infected_mind/build_mind.py
```

Ordinary players need only the normal build; Blender is not a runtime dependency.

## Validation commands

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File build.ps1 -Out build_melee_review -MaxJobs 8 -SkipOptionalMaps
./tools/run-headless-tests.ps1 -Build build_melee_review -Label mind-controller -Suites infection-mind-test
./tools/capture-infection.ps1 -Build build_melee_review -Maps 34 -View mind
./tools/capture-infection.ps1 -Build build_melee_review -Maps 34 -View mind-red
```

The native integration test runs three real game instances through localhost UDP.
Graphics probes run the actual renderer; pose fixtures are labeled separately
from the real activation/expiry probe. These are not a substitute for testing on
separate PCs over physical LAN.

## Recorded validation — 7 December 2026

These original results and captures precede the two-second balance update.

The Windows development build completed successfully. The latest passing results
from 14 native suites total **1,003 checks, zero remaining failures**:

| Suite | Passed |
| --- | ---: |
| Mind Controller | 63 |
| Infection core | 176 |
| Infection expansion / expansion networking | 41 / 28 |
| Screamer / Harper / Knightmare | 35 / 32 / 57 |
| Teleporter / poison thrower / ceiling stalker | 45 / 68 / 118 |
| Melee regression / PvP health / PvP networking | 29 / 41 / 172 |
| Night City | 98 |

The first broad run caught an ammo-sharing action-code collision and an outdated
fragmentation test fixture. Mind control now uses action `Q`, preserving human
ammo sharing on `M`. The fixture supplies a valid snapshot epoch and reassembles
fragments before checking the lobby state. Infection core, PvP networking and
Mind Controller suites were rerun successfully after those corrections.

Mind tests cover host-to-client and client-to-host activation, a third unaffected
observer, 500-metre targeting, wall occlusion, five-second expiry, forty-second
recharge, duplicate/lost packets, frozen owner pose rejection, actual claw damage
and lethal conversion, respawn/class-change cooldown preservation, cleanup,
moving lifts, fragmented snapshots and the real animated mesh. Transport tests
use localhost UDP, including simulated loss and duplication; no separate-PC LAN
session was available.

The actual Night City renderer was inspected from front, side and back, along
with the nine-form selector, targeting UI and red vision. The rendered gameplay
probe acquired the human through the real ability handler, held forward/jump and
mouse input during paralysis, and released the effect after **5.017 seconds**
(the first rendered update after the exact five-second deadline).

The walking, channeling and grounded death poses were also inspected in-game.
Red vision rendered correctly at quality levels 0 and 1.
Review captures: [character](images/mind-controller/character.png),
[red vision](images/mind-controller/red-vision.png),
[infected selector](images/mind-controller/selector.png).

Local logs and machine-readable manifests are in
`build_melee_review/headless-mind-controller-final*`,
`build_melee_review/headless-mind-controller-confirmed*` and
`build_melee_review/infection-captures/`. Earlier failed runs remain in those
logs; the confirmation manifest records the corrected results.
