# Original operator hands and weapon handling

Five original visual sets are provided for first-person hands: Ghost's dark
tactical gloves, Price's worn tan leather, Soap's olive combat gloves, Farah's
fitted earth-tone gloves, and neutral brown leather for the default operator.
The source references show front, back, side and grip views. They guide actual
3D geometry and materials; they are not displayed as flat hand images.

No Counter-Strike hand models or textures are used by this feature. References,
source material images and runtime textures are included with the repository
and copied by the normal build asset step. No separate local model import is
needed for these hands.

![Five operator hand sets in the game renderer](operator-hands-preview.jpg)

The preview pairs actual AK reload and inspect frames for each set. It is a
labelled contact sheet of unretouched renderer captures, not concept art.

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
change reach, trigger alignment or gameplay. A separate continuous sleeve
follows the wrist, elbow and shoulder through fixed-length two-bone arm IK.
The elbow pole adapts to the actual wrist direction. Curved sleeve centre lines
and transported cross sections preserve elbow volume and join the glove cuff
without a pinched joint.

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
  physical receiver catches. The imported AK's reload turns the complete gun
  around the firing wrist so both wrists retain a natural bend.
- M24 bolt handling clears the stock. Garand and Kar98 stock grips keep the
  firing sleeve below the sights, and clip loading leaves the receiver visible.
  The RPG has its own front-grip and aim placement, keeping the rear tube in
  front of the camera instead of inheriting the M320's short-launcher position.
- Heavy support guns, long rifles, shotguns/launchers and compact weapons have
  distinct supported sprint carries and mass-dependent motion.
- Coupled hand/prop reach fitting supports knife, grenade and drone actions.
  A small shoulder arc accompanies ADS transitions; FOV settling is independent
  of frame rate, while final sight alignment remains unchanged.

Existing reload/ammunition commitment, ADS and gameplay timings remain in
place. The changes do not alter weapon damage, ammunition capacity or balance.

## Material assets

`assets/operators/hands/references/{variant}.png` contains the design views.
`sources/{variant}.png` contains an original generated four-quadrant material
image. Each runtime variant directory contains `albedo.png`, `normal.png`,
`roughness.png` and `material.json`.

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
.\tools\capture-operator-hands.ps1 -Build <folder>
```

The asset suite exercises actual geometry, mirrored hands, welded material
seams, skinning and the bundled maps. The handling suite runs the production
input, reload, ammunition and pose paths for five variants and 27 weapons,
plus gadget and role-selection cases. The embedded environment option forces
the compiled neutral mesh; it does not disable the bundled material textures.

The capture helper launches the actual OpenGL renderer on a private inactive
desktop and writes images, per-case logs and a binary-hash manifest. A smaller
review can use `-Only ghost-idle,price-idle,soap-reload,farah-inspect,default-idle`.
Frozen poses complement input-driven tests; they are not a gameplay frame-time
benchmark or evidence of testing on separate LAN computers.

## Validation

The Windows review build completed successfully. Final engine SHA-256:
`FEE3B9FA22916ECF10CF2D24222EDEEF3C12E813167EC38F37DBDB86CEA019D3`.

- The final isolated `--alltests` run passed all **60 suites**, with **6,126
  passing checks and zero failures**. This includes the existing game modes,
  combat, ammunition, multiplayer lifecycle and the new hand checks.
- `--operator-hands-test`: **1,253 passed**, exercising all five sets and all
  27 weapons, input-driven aiming, reload completion/cancellation, magazine
  and action contacts, switching, knife/throws/devices and role selection.
  Additional surface checks catch the WWII sleeve obstruction and RPG camera
  intersection; M4 inspection stays in frame and cancels through real input.
- Anatomical asset tests: **68 passed** without OpenGL; **69 passed** in the
  actual renderer, including retained GPU texture handles across role changes.
- Forced embedded-mesh fallback: **63 passed** on the final binary.
- Separate real loopback UDP suites passed on the final binary: Juggernaut
  **28**, Rocket Riot **37**, Desert Eagle **20**, anti-air **40**. These use
  connected host/client instances on one PC, not separate LAN devices.
- Existing focused checks also passed: hands **201**, reloads **296**, imported
  AK **27**, Desert Eagle **18**.
- The complete material suite passed **14/14**. Eleven source-free tests cover
  PNG filters, malformed input, bounds, quadrant separation, padded edges,
  normals, roughness, provenance and preserving files after failed conversion.
  Three actual-asset checks verify source/runtime hashes, albedo correspondence
  and distinct variants. Those three explicitly skip without `--assets`.

The completed visual set contains **152 distinct native OpenGL scenarios** at
1280x720: all registry weapons at idle/run and firearm ADS/reload, additional
seating poses, all five operator sets, knife/throw actions, anti-air, catches,
inspection and the GPU-cache check. The review manifest retains the actual
binary hash per image: 127 unaffected cases from `4215F4B9`, 20 corrected
M24/Garand/Kar98/RPG poses from `7FDC1BBE`, and five final cases from `FEE3B9FA`.
The documentation preview uses ten unchanged AK views from the first group.
No old failed obstruction image is presented as a corrected result.

An initial Zombie Mode soak exceeded its 25ms worst-update limit while the
renderer sweep ran concurrently. In the final isolated run all soak checks
passed; the previous failing map's worst update was 19.417ms. The anti-air
network fixture was also updated to send the existing WWII Space-key respawn
request instead of expecting automatic respawn. Production respawn rules
were not changed.

The meshes are authored approximations of the generated references, not
photogrammetric reconstruction. Normal and roughness maps are image-derived
estimates. Render captures and automated input/UDP fixtures do not replace a
long human playtest or a LAN session on separate physical computers. The M4's
existing stock remains prominent at some reload angles, although its grips,
catch interaction and inspection framing were checked.
