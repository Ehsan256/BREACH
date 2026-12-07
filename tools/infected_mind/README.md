# Mind Controller source

`build_mind.py` authors the runtime mesh and the editable `mind_controller.blend`
scene. Run with Blender 4.5 in background mode from the repository root:

```powershell
& $env:BREACH_BLENDER --background --factory-startup --python tools/infected_mind/build_mind.py
```

The generated front/side/back sheet remains unchanged in
`assets/extraction/creatures/textures/mind_controller_body.png`. The exact prompt,
tool mode and image hash are in `reference.json`. Joint-aware UV projection uses
the front and back surfaces; the profile guides the authored crown and head.

The model contains continuous CC0 MakeHuman anatomy and skin weights from
`../infected_bodies/source`, an original tapered sculpt, volumetric crown and
shoulder ridges, a closed organic shroud and small neural strands. The exported
BWM contains seven baked clips over 17 bones. IK preserves every bone's length;
the export asserts the maximum error and records it in the model JSON.

The skull and neck belong to the body topology. The red strands are depth-tested
geometry with a separate emissive material. There are no face billboards, external
model downloads, runtime Blender requirements or additional point lights.

The model uses metres, Y up and -Z forward. Body scale in game is 0.92, shared
with the existing upright infected collision convention; the crown is decorative.
The renderer blends the cast through the torso and both full arm chains so the
legs can continue walking. Death settles backward onto the ground.

The inherited base license and provenance remain in
`assets/operators/MAKEHUMAN_CC0.txt` and
`tools/infected_bodies/source/provenance.json`.
