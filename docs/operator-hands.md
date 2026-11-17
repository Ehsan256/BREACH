# Operator hands, anatomical arms and weapon handling

Five original visual sets are provided for first-person hands: Ghost's dark
tactical gloves, Price's worn tan leather, Soap's olive combat gloves, Farah's
fitted earth-tone gloves, and neutral brown leather for the default operator.
The source references show front, back, side and grip views. They guide actual
3D geometry and materials; they are not displayed as flat hand images.

No Counter-Strike hand models or textures are used by this feature. References,
source material images and runtime textures are included with the repository
and copied by the normal build asset step. No separate local model import is
needed for these hands.

The [current arm preview](operator-arms-refactor-preview.jpg) and
[current AK reload](operator-arms-refactor-reload.gif) show the refactored rig
in the actual game renderer. Capture details and test results appear below.

The [older operator preview](operator-hands-preview.jpg),
[AK reload animation](operator-hands-reload.gif) and
[earlier arm comparison](operator-arm-comparison.jpg) document the prior rig.
They are preserved as historical renderer captures and do not show the current
arm, elbow, wrist or lighting changes.

## Geometry, selection and shared rig

The offline authoring tool sculpts a continuous anatomical surface from shaped
palm, thumb-web, finger and cuff fields, then extracts a closed triangle mesh.
It uses the generated multiview references as design guidance. This is authored
3D geometry, not automatic image-to-3D reconstruction. Rounded fingertips,
thumb opposition and joined finger roots are part of the mesh. Material seams
duplicate UV vertices without separating the underlying surface.

All variants use the same 16-bone hand rig: palm plus three bones for each of
five digits, with at most two normalized influences per vertex. The left hand
mirrors geometry and normals and reverses triangle winding. Bone lengths and
weapon grip sockets stay shared, so selecting a different operator does not
change reach, trigger alignment or gameplay.

The arm uses a 33 cm upper arm and 31 cm forearm, with shoulder protraction
capped at 7.5 cm. A body-referenced pole keeps the elbow on a consistent outward
branch, with deterministic positions derived from the smoothed wrist target.
This avoids frame-rate-dependent branch selection. The two bone lengths remain
fixed throughout motion. The exact elbow circle is constrained below the eye line and to the
appropriate side of the chest. A minimum reach prevents the elbow from folding through the upper arm.
Rendering and geometry inspection consume the same resulting rig.

Ordinary wrist flex and pronation leave the upper arm independent. Beyond a
65-degree wrist bend, up to 0.30 radians of bounded shoulder adjustment can
relieve an extreme grip while staying on the same feasible elbow arc. This
adjustment follows the palm's forward direction and ignores axial wrist roll.

The sleeve has shaped wrist, forearm, elbow and upper-arm cross-sections, with
extra rings around the cuff and joint. Straight limb shafts meet at a localized
elbow crease. The cloth has lateral elbow width, an outer elbow contour,
restrained folds and a sewn seam; its normals come from the posed triangles.
Wrist pronation is measured separately from elbow motion. Forearm cloth roll
is bounded to 120 degrees and unwinds at a finite rate instead of accumulating
complete turns. The distal cuff matches the glove's rotated outline through
periodic radial-profile interpolation. This avoids a full-turn angle seam or
accumulated winding during repeated reloads. Rotation fades before the elbow,
leaving the upper-arm surface independent of hand twist.

Each glove cuff bends at the actual wrist and joins the forearm using its own
mesh length. Deformation interpolates the sculpt's longitudinal cage rows so
thin triangles cannot flip merely from sampling a curved bend. Cuff normals
are derived from the resulting triangles and welded across material seams.
This leaves every palm and finger vertex unchanged. Earlier
whole-arm curves and a rigid cuff could bow the forearm and pinch the wrist;
the current rig separates bone motion from the local cloth folds.

Ghost uses segmented dark knuckle and finger protection; Price has rounded
leather pads; Soap uses flexible ribbed protection. Farah has a narrower glove
with restrained olive joint and cuff bands. The default pair uses softer
leather and narrow seam accents. These details are mapped onto the sculpted
three-dimensional surface.

`Game::viewHandSkin()` follows the player's selected operator. The local
Juggernaut and WWII soldiers use the neutral pair; other Juggernaut challengers
retain their own selection. Leaving those roles restores the chosen operator.
Invalid selections also use the neutral pair. `viewHandSelect()` rebuilds the
hand/sleeve meshes when that selection changes while retaining cached material
textures; shutdown releases the texture cache.

`tactical_hands.cpp` reads the bounded `TACGLV01` mesh format, validates vertex,
index and skin-weight data, and supplies meshes and materials to `ViewHands`.
Each variant includes `hand.bin`, `mesh.json` and a reviewable geometry-only
`hand.obj`. A baked neutral anatomical mesh is also compiled into the engine
for missing or rejected mesh files. Missing textures use restrained neutral
material values so the new geometry remains visible.

## Design references

The public synopsis of Bungie's
[The Art of First Person Animation for Destiny](https://www.gdcvault.com/play/1022297/The-Art-of-First-Person)
describes responsive, physical first-person motion developed around gameplay
constraints. Only that session synopsis was consulted; no claim is made to
have reviewed its full presentation or Bungie's implementation.

Epic's [Two Bone IK documentation](https://dev.epicgames.com/documentation/en-us/unreal-engine/animation-blueprint-two-bone-ik-in-unreal-engine)
separates the end-effector contact from a joint target that controls the middle
joint, and describes socket-driven contacts and optional stretching/twisting.
Its [Twist Corrective documentation](https://dev.epicgames.com/documentation/unreal-engine/animation-blueprint-twist-corrective-in-unreal-engine)
describes driving deformation from the relative twist between reference frames.

These are conceptual references. BREACH implements its own C++ arm solver,
surface deformation and contact tracks; it does not embed Unreal animation
nodes or import animation clips from those games. The chosen dimensions,
shoulder bound, elbow pole and cloth profiles are authored parameters for this
viewmodel, rather than values supplied by those references.

## Weapon handling

The same pair handles all 27 weapon entries, including modern, WWII and
Evolution weapons, as well as knife, grenade, recon-device and anti-air actions.
Motions are authored for BREACH's existing pose and contact system. No external
game's original hand-animation clips are imported or replayed.

- Magazine poses distinguish service-pistol magazines, rifle magazines,
  belt-box handles, loose rounds and clips. Support hands follow actual moving
  slides, charging handles and catch controls, including signature and WWII
  actions that previously remained static during the hand motion.
- Reload interpolation avoids overshooting short contact movements. M4 return
  pacing and weapon-family contact poses keep seating and charging readable.
  M4 and Desert Eagle support hands move directly from the magazine to their
  physical receiver catches. Charging grips point along the forward reach,
  rather than bending the support wrist backwards. The imported AK turns the
  complete gun around its firing grip and returns directly from the charging
  handle to the support grip.
- M24 bolt handling clears the stock. Garand and Kar98 stock grips keep the
  firing sleeve below the sights, and clip loading leaves the receiver visible.
  The RPG has its own front-grip and aim placement, keeping the rear tube in
  front of the camera instead of inheriting the M320's short-launcher position.
- Heavy support guns, long rifles, shotguns/launchers and compact weapons have
  distinct supported sprint carries and mass-dependent motion.
- Coupled hand/prop reach fitting supports knife, grenade and drone actions.
  A small shoulder arc accompanies ADS transitions; FOV settling is independent
  of frame rate, while final sight alignment remains unchanged.

Reach fitting now uses the same bounded arm reach as the rig and moves the
shared weapon root with its held hands. Reload grip orientations are authored
around measured magazine, slide and charging-handle sockets. This preserves
the contact point while letting the forearm approach from a plausible side.
Socket paths, carry poses and receiver presentation are adjusted together so
the shoulder cannot conceal an unreachable hand target by translating far
forward.

Existing reload/ammunition commitment, ADS and gameplay timings remain in
place. The changes do not alter weapon damage, ammunition capacity or balance.

## Material assets

`assets/operators/hands/references/{variant}.png` contains the design views.
`sources/{variant}.png` contains an original generated four-quadrant material
image. Each runtime variant directory contains `albedo.png`, `normal.png`,
`roughness.png` and `material.json`.

Sleeve cloth and glove leather have separate lighting responses. Cloth uses
subdued highlights and a weak fabric-colored sheen; leather retains a stronger
roughness-controlled highlight and a restrained neutral grazing reflection.
Both responses follow scene illumination. Removing their constant blue edge
light reduces the vinyl-like appearance without replacing the original maps.

| Runtime ID | Variant | Surface direction | Vertices per hand | Triangles per hand |
| --- | --- | --- | ---: | ---: |
| 0 | `ghost` | Charcoal leather and dark protection | 10,150 | 17,104 |
| 1 | `price` | Worn tan leather and olive sleeve fabric | 9,853 | 16,556 |
| 2 | `soap` | Olive glove materials and subdued blue-gray sleeves | 10,737 | 17,404 |
| 3 | `farah` | Earth-tone woven fabric and fitted soft protection | 9,565 | 16,428 |
| 4 | `default` | Brown leather and neutral tan sleeves | 9,480 | 16,328 |

Vertex counts include UV splits. The sleeve is built separately at runtime.

Every atlas uses the same four equal quadrants: back material at the upper
left, palm suede at the upper right, sleeve cloth at the lower left and
protective rubber or trim at the lower right. PNG rows are loaded top first;
increasing V moves down the source image. A 1024-square runtime atlas has an
eight-pixel extruded gutter around each quadrant's 496-square usable region.
UVs stop at texel centres inside those gutters to reduce filtering seams.
The viewmodel repeats source detail three times across glove islands and eight
times across the sleeve island, giving the cloth a finer scale. Sampling stays
inside its material quadrant and uses explicit gradients across wrap seams;
the normal-map tangent basis keeps the original continuous mesh UVs.

Albedo is resampled exclusively within each source quadrant, so unrelated
materials do not mix at their borders. Normal detail and roughness variation
are conservative estimates from local image luminance after broad variations
are removed. They are not photogrammetry or measured physical surface data.
Roughness also uses distinct bases for leather, suede, fabric and rubber.
The viewmodel shader consumes the actual per-pixel roughness map for these
materials; other weapon materials retain their existing scalar roughness.
Normal RGB uses tangent-space positive Y and neutral AO in alpha.
Hand albedo is decoded from sRGB before lighting, while normal and roughness
data remain linear. This preserves the generated charcoal, tan and olive
colours through the existing final display conversion.

Each material manifest records source and runtime hashes, image dimensions,
UV bounds and derivation settings. It records a source filename, never an
absolute machine-specific path. Original generation prompts and reference
provenance are retained in
[generation.json](../assets/operators/hands/generation.json) and
[materials-generation.json](../assets/operators/hands/materials-generation.json).

## Rebuilding geometry

Normal builds consume the bundled meshes and textures. Optional mesh authoring
uses `tools/build_tactical_hands.py`, NumPy and scikit-image's marching-cubes
implementation. The authoring environment used Python 3.12, NumPy 2.5.5 and
scikit-image 0.26.0; it is separate from the game runtime.

```powershell
python -m pip install --target .tools/mesh-python numpy==2.5.5 scikit-image==0.26.0
python tools/build_tactical_hands.py --spacing 0.0028
```

Use `--variant ghost` to rebuild one variant. Export verifies a single connected
closed surface before recording the mesh metadata. Rebuilding `default` also
updates `src/tactical_hand_fallback.inl`; rebuild the engine to include that
embedded fallback. Restart the game after changing bundled mesh or material
files because the runtime caches loaded assets.

## Rebuilding materials

The converter uses Python 3.9 or newer and the standard library. It does not
generate replacement artwork or fetch assets. Normal game builds use the
prepared checked-in PNGs and do not need Python for these materials.

```powershell
python tools/build_operator_hand_materials.py --source assets/operators/hands/sources/ghost.png --variant ghost
python tools/build_operator_hand_materials.py --source assets/operators/hands/sources/price.png --variant price
python tools/build_operator_hand_materials.py --source assets/operators/hands/sources/soap.png --variant soap
python tools/build_operator_hand_materials.py --source assets/operators/hands/sources/farah.png --variant farah
python tools/build_operator_hand_materials.py --source assets/operators/hands/sources/default.png --variant default
python tools/test_operator_hand_materials.py --assets assets/operators/hands
```

The converter requires an opaque square, non-interlaced 8-bit RGB/RGBA PNG
with four equal quadrants. It verifies PNG checksums and bounds decompression.
Invalid source data is rejected before existing output is touched. Runtime
maps are deterministic for a given source and conversion settings.

## Reproducing native validation

Use an isolated review build so tests do not change normal player settings.

```powershell
.\tools\run-headless-tests.ps1 -Build <folder> -Label hands -Suites operator-hands-assets-test,operator-hands-test,hands-test
.\tools\run-headless-tests.ps1 -Build <folder> -Label embedded -Suites operator-hands-assets-test -Environment @{MW4_TACTICAL_HANDS_EMBEDDED='1'}
.\tools\run-headless-tests.ps1 -Build <folder> -Label regression -Suites alltests
.\tools\capture-operator-hands.ps1 -Build <folder> -Label arms-stills -ArmReview
.\tools\capture-operator-hands.ps1 -Build <folder> -Label arms-motion -Motion -SweepWeapons 8,0,9,26 -SweepSkin 2 -CaptureFps 60 -MotionStride 2
.\tools\capture-operator-hands.ps1 -Build <folder> -Label arms-sweep -ReloadSteps .12,.36,.52,.60,.75,.84,.94 -SweepWeapons 8
```

The asset suite exercises actual geometry, mirrored hands, welded material
seams, skinning and the bundled maps. The handling suite runs the production
input, reload, ammunition and pose paths for five variants and 27 weapons,
plus gadget and role-selection cases. The embedded environment option forces
the compiled neutral mesh; it does not disable the bundled material textures.

The capture helper launches the actual OpenGL renderer on a private inactive
desktop and writes images, logs and a binary-hash manifest under
`<folder>/operator-hands-captures/<label>/`. An existing label is rejected to
preserve earlier evidence; omitting it creates a timestamped run. `-ArmReview`
selects 35 AK poses covering all five operators in idle, ADS, sprint and reload
fractions .28, .52, .69 and .88. A smaller review can use
`-Only ghost-idle,price-idle,soap-reload,farah-inspect,default-idle`.

`-Motion` starts a real reload through input and records every second rendered
frame by default, including the approach and return. `-CaptureFps` controls the
fixed simulation rate and `-MotionStride` controls the sampling interval. The
probe verifies completion and ammunition and logs wrist angles and arm
landmarks. The manifest records the frame files, operator, simulation rate,
stride and engine hash. Frozen poses and sequences support visual review;
their fixed timestep is not a gameplay performance benchmark.
`MW4_ARM_AUDIT=1` on the handling suite additionally writes every 120 Hz reload
pose to `operator-arm-audit.csv` for tracing wrist angles and elbow continuity.

## Validation of this revision

The Windows C++17/O2 review build was compiled from clean objects, including all
334 engine translation units and the executable host. The final engine SHA256 is
`301FF6CC6C4650FAB337752019E45CF8821F379291D2A508DD77ADBDC242FD70`.

| Final-build check | Result |
| --- | --- |
| Operator handling, all five styles and 27 weapons | 2,306 passed, 0 failed |
| Hand reach, framing, trigger and sight geometry | 201 passed, 0 failed |
| Reload logic and animation continuity | 296 passed, 0 failed |
| Bundled operator meshes and materials | 93 passed, 0 failed |
| Forced embedded fallback mesh | 88 passed, 0 failed |
| Standalone PvP, including reconnect subtests | 466 passed, 0 failed |
| Standalone Zombie, including AI subtests | 183 passed, 0 failed |
| Python material-pipeline tests | 14 passed, 0 failed |

The expanded handling suite checks fixed bone lengths, shoulder travel and
elbow placement, wrist flex/pronation independent of the upper-arm surface,
measured sleeve cross-section area and width, straight limb shafts, and actual
skinned cuff face orientation and enclosed volume. Reload coverage includes the
AK .52 pose and every weapon/operator combination. Equal-time production
sprint, aim and reload samples are compared at 30, 60 and 240 FPS. Repeated
full wrist rotations also test actual sleeve vertex continuity, outward faces
and return to the original surface without accumulated winding. Contact,
ammunition, interruption and completion-time checks remain in place.

Preserved local manifests are `headless-anatomical-coach-final.json`,
`headless-anatomical-release-final.json` and
`headless-anatomical-release-embedded.json` in `build_anatomical_arms_review`.
They record the same final engine hash and the individual native logs.

The earlier broad `alltests` run passed 57 of 60 suites. It found a Coach reload
pose problem, a Zombie update-time spike, and reconnect assertions. The Coach
pose was corrected and the entire operator suite rerun successfully on the
final binary. The final standalone PvP and Zombie reruns also passed, but that
does not erase the earlier failures or establish that the broad runner is
consistently green. The broad run also passed Extraction, Hunt, Castel, Train,
Evolution, Juggernaut, Rocket Riot, WWII, air support and other existing suites.

An unchanged-main comparison used commit `29b423e` (identical tree to the
verified `4f0b7af` build). PvP/reconnect passed there. Its first Zombie run
passed; a later run retained a frozen zombie in T44 and T46. Frozen-enemy test
failures therefore reproduce on main. The candidate's update-time spike and
reconnect failures did not reproduce in those baseline runs. No test thresholds
or unrelated AI/network gameplay code were changed to obtain passing results.

Renderer evidence is preserved under the `anatomical-release-stills` and
`anatomical-release-motion` capture labels. These use the same final engine and
cover all five operator styles, changed sight/ready poses, and real-input AK,
pistol, RPG and Coach reload sequences. The linked preview and GIF are derived
from those actual game frames. Earlier SPAS, Trident, anti-air and other captures
remain available under `anatomical-final-stills`/`anatomical-final-motion`; they
document earlier candidates, not the final binary.
The final visual review found no detached visible cuffs or blocked sights.
Several elbows are outside the normal camera view and some firing wrists are
occluded by their guns; those stills do not establish their hidden shape.

The native multiplayer suites use real local UDP peers. No multi-PC human LAN
play session was performed. Fixed-step renderer captures establish appearance
and animation continuity, not a live gameplay performance benchmark.
