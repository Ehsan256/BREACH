# Movement, physics, hands and texture plan

Status: initial movement/camera/connected-hand motion pass implemented; remaining
phases planned. Date: 2026-11-17. [First-pass delivery](MOVEMENT_HANDS_PASS_01.md).

Follow-up: main's anatomical operator hands are merged; grounded slide, running
fire presentation and deployment Armory are implemented in
[Movement and deployment loadouts](SLIDE_AND_DEPLOY_LOADOUTS.md). No runtime
acceptance or additional gameplay tests were performed for this follow-up.

Reference: https://claude.ai/artifact/BGY1SztrAYcJQHSsnHHGmp

The public page was reachable, but its playable content could not be retrieved.
No reference gameplay has been observed. Its exact movement, animation and
material properties remain unconfirmed. An HTML/source export is the preferred
reference; a gameplay recording can establish appearance and timing, but cannot
establish exact physics parameters. Do not describe an assumed feature as
something observed in that artifact.

All work belongs in `D:\Game\BREACH` on `graphics-overhaul`. Keep the separate
main folder and main branch untouched. Planning does not authorize restarting
the unfinished graphics-overhaul project. This plan covers the requested feel,
hands and related material work, building on that project's existing systems.
The user's no-tests instruction remains active: no game tests, native captures
or GPU benchmarks. Implementation may compile; runtime acceptance remains open.

## 1. Establish the target

Extract or observe the following before claiming a reference match:

| Area | Record from reference |
|---|---|
| Ground movement | Walk/run/sprint speeds; acceleration; release-to-stop time; direction changes; diagonal speed |
| Air movement | Jump height and duration; gravity; air steering; momentum retention; repeated-jump behavior |
| Stance and traversal | Crouch height/timing; head clearance; stairs/slopes; mantle/ladder/water behavior if present |
| Camera | Mouse response; FOV; sprint/ADS transitions; bob, strafe roll and landing dip |
| Hands and guns | Scale/framing; grip contacts; idle/movement/sprint poses; ADS alignment; recoil and recovery |
| Actions | Equip/holster; reload phases; interaction/device poses; interruption and return timing |
| Surface style | Albedo, roughness, normal detail, lighting, texture scale and apparent sharpness |

Use a short common sequence: idle, look around, walk, strafe/reverse, sprint/stop,
crouch/stand, jump/land, approach a wall, ADS/fire, reload, switch weapons and
interact. Source values must be converted to BREACH's world units before use.
Treat slide, prone, wall-running and first-person legs as scope decisions after
reference inspection, rather than inventing them as reference requirements.

## 2. Movement and collision foundation

Primary files: `src/game_update.cpp`, `src/collision.*`, `src/traversal.*`,
`src/water.cpp`, `src/rpg_game.cpp` and player state in `src/game.h`.

- Consolidate movement tuning: speed, ground acceleration, braking/friction,
  air control, gravity, jump impulse, stance heights and transition times.
- Keep normalized diagonal input and responsive mouse input. Apply weapon mass,
  ADS, stamina, water and mode modifiers through one documented speed policy.
- Use bounded controller substeps where needed for collision stability. Consume
  jump/stance input events once per frame, rather than once per substep. Avoid a
  wholesale rewrite of weapon clocks or the game's simulation timestep.
- Improve starts, stops and reversals; jump ascent/descent and landing response;
  crouch head clearance; grounded detection; stair/curb transitions; slope and
  wall sliding. Resolve movement against real collision geometry.
- Retain existing mantle, ladders, swimming and blast-launch behavior. Make
  entry, exit and interruption return to a valid stance with valid clearance.
- Keep collider footprints, spawn bounds, navigation and ballistic geometry
  unchanged unless a specific collision defect requires a separately recorded fix.

Output: one coherent controller profile, with the old tuning retained as a
rollback reference. Reference-specific numerical values remain pending phase 1.

## 3. Camera and weapon motion

Primary files: `src/game_update.cpp`, `src/viewmodel.cpp`, `src/game_render.cpp`
and `src/settings.*`.

- Separate gameplay position/aim from visual eye motion and weapon-root motion.
  Cosmetic bob, sway, roll and recoil must not silently change hit registration.
- Drive motion from actual velocity, acceleration and contact events; avoid
  independent bob/shake systems accumulating the same movement twice.
- Add consistent spring response for start/stop inertia, strafing, sprint entry,
  crouch, takeoff, landing, ADS, recoil and settling. Use time-based damping.
- Keep irons/optics aligned with the aim direction throughout ADS transitions.
  Blend recoil into recovery without snapping the gun or resizing hands.
- Reuse Camera Effects strength and viewmodel FOV/framing options. Provide a
  calm camera option while retaining readable hand actions and weapon operation.
- Coordinate near-wall lowering with hand contacts. Lowering a mesh must not
  let the muzzle or an interaction reach through a collider.

Output: one motion pipeline with clear ownership of aim, eye and gun transforms.

## 4. Hands, arms and weapon handling

Primary files: `src/weapon_handling.*`, `src/viewhand.*`, `src/viewmodel.cpp`,
`src/weapon_logic.*`, `src/models_weapons.cpp` and `src/models_arsenal.*`.

Extend the current fixed-scale hands, articulated fingers, weapon sockets and
two-bone arm solver. Do not replace them with independent animation offsets.

- Primary hand: palm/grip fit, index finger on/off trigger, wrist alignment and
  stable shoulder/elbow reach. Support hand follows its real grip or foregrip.
- Preserve contact through walking, sprinting, crouching, jumping, landing, ADS,
  recoil and weapon switching. Maintain continuity when changing action state.
- Reload hands touch the magazine, shell, cylinder, charging handle or bolt
  throughout the appropriate phase. The held component follows the same
  transform used to render that component.
- Cover tactical/empty reloads and existing class operations: detachable
  magazines, shell-fed shotguns, pumps, bolts, levers, revolver cranes/cylinders,
  LMG feeds/covers, rotary weapons, launchers and energy weapons.
- Cover holster/draw, inspection, melee/katana, grenades, pins, drones/devices,
  interaction and revive poses. Add traversal hand contact where applicable.
- Define interruption priority and return poses: death/downed, device/revive,
  traversal, committed reload operations, firing, ADS and locomotion. Preserve
  existing gameplay interruption rules and ammunition transfer events.
- Match remote weapon/body presentation to the shared action state. Improve foot
  placement and stance transitions without making cosmetic limbs authoritative
  hitboxes. Add a visible first-person body only if confirmed as a target feature.

Output: convincing contact and transitions across all 77 weapon profiles, with
shared class behavior and small weapon-specific corrections where necessary.

## 5. Hands, weapons and world materials

Primary files: `src/weapon_presentation.cpp`, `src/viewhand.cpp`,
`src/material_loader.cpp`, `src/basic_world.*` and `assets/shaders/`.

- Match the reference's material style after inspection: glove fabric/leather,
  sleeve detail, skin where applicable, metal/polymer/wood, and nearby world surfaces.
- Correct physical texture scale, normal strength, roughness and lighting before
  increasing resolution. Keep hands readable in sunlight, shade and interiors.
- Reuse existing authored/CC0 assets and compressed texture tooling. Record any
  new asset's source/license; do not import unknown-license artifact assets.
- Preserve Very Low's cheap materials and small textures. Quality settings may
  change visual detail, but must not alter movement, aim or required hand contact.
- Coordinate world material changes with `GRAPHICS_OVERHAUL_PLAN.md`; avoid
  duplicating its unrelated environment, tree and advanced post-effect backlog.

## 6. Integration and delivery order

| Order | Deliverable | Completion requirement |
|---|---|---|
| A | Reference sheet and tuning specification | Observed details separated from assumptions; missing evidence recorded |
| B | Movement/camera slice on existing greybox/range | Controller, collision, eye and gun motion use the documented ownership model |
| C | Representative hands slice | Rifle, pistol, shotgun, precision rifle, revolver, LMG, launcher and katana action families implemented |
| D | Full roster and traversal | Shared handling applied to all 77 profiles; devices and traversal transitions covered |
| E | Materials and mode integration | Very Low retained; Evolution rotations, PvP/PvE rules, bots and remote presentation preserved |
| F | Build and handoff | Compile, document changes/limits, preserve settings and install in this folder |

Keep commits small by subsystem. Avoid repeated global-header edits and large
screenshot archives. Compile at coherent milestones instead of after every
tuning adjustment. Push only to `graphics-overhaul`; never merge into main as
part of this work.

Network changes must retain existing movement ownership, immediate local input
and remote interpolation (`src/net_motion.*`). Replicate any necessary new action
state through the existing authenticated transport. Preserve host-owned weapon
damage/progression and Evolution's shared rotation. Bump protocol only when the
wire contract changes; do not network cosmetic spring or finger values each frame.

## Acceptance and current limits

The intended acceptance criteria are responsive movement, stable collision,
aligned ADS, fixed-size hands, continuous contacts, correct action interruptions,
unchanged ammunition/progression authority, readable materials and playable Very Low.
Review movement across stairs, ramps, imported BSP maps, water and traversal;
review representative weapon actions at different frame rates and aspect ratios.

Those are future runtime review criteria, not permission to run tests now.
Under the user's current instruction, delivery can establish a successful build
and documented source changes; it cannot establish reference fidelity, visual
quality or performance acceptance. Record those limits honestly. The artifact
source/recording is still needed to finalize its specific target behavior.
