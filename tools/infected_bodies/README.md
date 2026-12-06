# Complete infected character source

The three bodies use continuous MakeHuman CC0 anatomy and skin weights,
remapped to 17 game bones in Blender. Each has a separately authored posture,
costume and eleven animation clips (twelve for Knightmare, including window vault). Their previous sculpted faces are retained;
the obsolete long neck bridges are removed, and the new body neck overlaps the
lower jaw. No Thin Zombie geometry or clips are used by these three characters.
Other Extraction enemies and Screamer keep their existing assets.

- Harpy: low quadrupedal crawl, alternating diagonal supports, climbing claws,
  forearm quills and a compact airborne pose.
- Knightmare: uneven shoulder carriage, dragging asymmetric steps, fitted hood
  and a split, moving mantle. Its vault bends the spine and folds the limbs through real windows. Existing red eyes/grin retain the 50 m cutoff.
- Teleporter: tucked clawed forelimbs, shoulder quills and quick high-knee steps.

`infected_bodies.blend` contains editable weighted meshes, armatures, actions and
packed references. The scene is Y-up, facing -Z, in metres. Display offsets do
not enter the runtime exports. The committed BWM files are below the engine's
16,384-vertex, 32,768-triangle and 64 MiB limits per character.

`references.json` records the exact prompts for the built-in image-generation
tool and hashes of the original PNG files. Images supplied front/back material
and anatomy references; they were not automatically reconstructed into 3D.
Actual geometry, UVs, skeletons and motion are authored by `build_bodies.py`
using Blender. No image is pasted onto a flat face card. Matte skin/cloth and
separate face materials use the existing OpenGL lighting system.

Original reference sheets: [Harpy](../../assets/extraction/creatures/textures/harpy_body.png),
[Knightmare](../../assets/extraction/creatures/textures/knightmare_body.png),
[Teleporter](../../assets/extraction/creatures/textures/teleporter_body.png).
Download the [editable Blender scene](infected_bodies.blend) or read the
[exact prompts and image hashes](references.json).

To rebuild with Blender 4.5 and validate with Python/numpy:

```powershell
$env:BREACH_BLENDER = 'C:\path\to\blender.exe'
python tools/infected_bodies/rebuild.py
python tools/infected_bodies/check_bodies.py
```

Rebuilding the older head sources is optional. If changed, run
`tools/infected_heads/build_heads.py` in Blender first, then rebuild these bodies.
The former `make-infected-variants.py` and `make-knightmare-model.py` entry points
now call this complete pipeline so they cannot restore the mismatched bodies.
Normal `build.bat` builds use committed assets and need no Blender/Python.

Runtime material tags in UV.x: body [0,1], head [2,3], emission [4,5]. Animation
contacts use phase 0.60, matching the existing attack release. Loops close at
their endpoints; death holds its final pose. Native `--infected-body-test` checks
the real asset loader and animation blending. The Python audit decodes every
baked frame, including normals, head proportions, jaw/neck proximity, ground
contact, material tags, budgets and source hashes. Visual fixtures accept
`tools/capture-infection.ps1 -Pose walk -Phase 0.25` (also idle/run/attack/death).

Source downloads and hashes are recorded in `source/provenance.json`. Anatomy,
rig and weights: MakeHuman Community, CC0. Weight authors: Data Collection AB,
Joel Palmius and Jonas Hauquier. Full terms are in
`assets/operators/MAKEHUMAN_CC0.txt`; runtime credits are in
`assets/extraction/creatures/LICENSES.txt`.
