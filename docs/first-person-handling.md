# First-person handling

Reference-driven movement, camera, hands and material work is tracked in
[MOVEMENT_PHYSICS_HANDS_PLAN.md](MOVEMENT_PHYSICS_HANDS_PLAN.md).
[The first movement/connected-hand motion pass](MOVEMENT_HANDS_PASS_01.md) is
implemented and compiled without runtime tests; no artifact match is claimed.

The previous viewmodel mixed weapon geometry, grip offsets, hand scaling and animation overrides in one renderer. Some ADS poses shrank the hands, several weapons inherited a generic trigger curl, and reload or attachment overrides could replace the intended support contact. Reach corrections alone also pushed some otherwise valid grips out of the gameplay camera.

The revised system keeps weapon-specific geometry and grip configuration in `weapon_handling.cpp`. Both hands retain fixed anatomical dimensions. A constrained two-bone arm solver supplies shoulder, elbow and wrist placement, while articulated finger poses fit the trigger, grip, foregrip and magazine contacts. The renderer and regression tests consume the same pose and glove skinning data.

The original procedural glove mesh now has webbing, shaped knuckles, open wrist connections and stitched fabric material detail. Albedo and normal textures are generated at runtime. No downloaded character, animation or motion-capture asset is required.

The handling states cover movement, sprint, ADS, recoil, reload cancellation, bolt actions, weapon holstering, devices and reviving. Existing reload events still determine when ammunition transfers; the hand animation does not grant ammunition.

## Handling graph

`handling_graph.*` selects one first-person state from `LocoState` plus the current actions and reads that state's pose for the weapon class from `assets/tuning/handling/<class>.json` (Ctrl+F5 reloads). Every change of state is inertialized from the previous pose and velocity. Breathing, footstep bob, inertia, look sway, landing kick and recoil are additive layers on top. Quick melee with a gun in hand is a gun bash (`gunBash` in each class file; 0 brings back the knife stab). Damage, reach and timing match the old knife; the katana and infected claws are unaffected. `MW4_LEGACY_HANDLING=1` restores the previous composition.

## Verification

`Breach.exe --hands-test --mute` drives all twenty weapon profiles through the production pose calculation. Checks include fixed limb dimensions, grip and trigger contact, ready-position framing, three viewmodel FOVs, three aspect ratios, movement, continuous recoil, crouching, jumping, landing, hurt poses, attachments, every reload, and ammunition conservation. Dynamic transition sequences run at 30, 60 and 144 FPS for representative rifle, pistol, sniper and machine-gun profiles.

`Breach.exe --reloadtest --mute` retains the existing weapon-operation and near-wall presentation checks. Native rendered captures supplement the numerical tests; contact accuracy alone is not a visual-quality guarantee.

The system remains procedural. The finite-pose checks do not prove that every possible camera offset, attachment combination or animation interruption is free from mesh intersection. The game has no prone movement state to validate.

Final native review prompted two additional corrections. The Sandstorm optic now uses separate inner, outer and rim surfaces with correct normals and triangle winding, removing the torn-looking scope rim. M134 and Bastion support contacts remain on their modeled grips while the ready poses sit farther from the camera. Their large receivers and stocks still occupy substantial space, especially during a Bastion reload; their geometry has not been shrunk to disguise that limitation.

## Native before and after captures

These are unretouched captures from the game's renderer at 1280×720, converted losslessly from BMP to PNG. They show the actual first-person camera; the before captures precede this refactor.

| Pose | Before | After |
| --- | --- | --- |
| M4 ready | [Capture](images/handling/before-m4-idle.png) | [Capture](images/handling/after-m4-idle.png) |
| MP7 ready | [Capture](images/handling/before-mp7-idle.png) | [Capture](images/handling/after-mp7-idle.png) |
| G22 aiming | [Capture](images/handling/before-g22-ads.png) | [Capture](images/handling/after-g22-ads.png) |

The final scope review is documented separately: [Sandstorm before the mesh correction](images/handling/before-sandstorm-idle.png) and [after correction](images/handling/after-sandstorm-idle.png). Its sniper ADS remains aligned and unobstructed.
