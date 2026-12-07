# Ceiling Stalker authoring

The original front/back reference sheet is `assets/extraction/creatures/textures/stalker_body.png`.
It was generated with the built-in image tool; `reference-prompt.txt` preserves the final prompt.
The PNG is used unchanged. It supplies surface references, not automatic 3D reconstruction.

`build_stalker.py` authors a continuous anatomical character from the existing CC0 MakeHuman
source and weights in `tools/infected_bodies/source`. See `assets/operators/MAKEHUMAN_CC0.txt` and `tools/infected_bodies/source/provenance.json`.
The sculpt, UV projection, limb poses and audio are original. There are no third-party game assets.
The mesh has a connected head, neck, shoulders and limbs. Two-bone limb solving preserves
upper/lower arm lengths while crawling. Nine clips are baked for the existing OpenGL renderer.

`stalker.blend` contains the editable weighted mesh, armature, actions and packed reference.
`assets/extraction/creatures/stalker.json` records topology, animation bounds and the BWM hash.
The engine consumes the baked BWM and PNG directly; players do not need Blender.

Rebuild from the repository root with Blender 4.5:

```powershell
& $env:BREACH_BLENDER --background --factory-startup --python tools/infected_stalker/build_stalker.py
```

The same script creates the original mono inhaling, scratching and heartbeat WAV files.
Their peaks are limited before encoding; they use the existing positional sound mixer.

Gameplay verification uses the native `--infection-stalker-test` suite, including independent
UDP host, owner and observer instances. Render probes are explicitly separate from gameplay
tests: `tools/capture-infection.ps1` supports `stalker`, `stalker-side`, `stalker-back`,
`stalker-ceiling`, `stalker-entry` and `stalker-pounce`. Verification results are recorded
in `docs/ceiling-stalker-validation.md` after running the final build.

`-View stalker-gameplay -Maps 12 -Frames 240` runs a rendered G-entry and clicked
pounce through actual Elm Court geometry. It logs the health delta and does not
override positions or phases after initialization. It complements the real UDP
headless tests; its other participants are scripted local fixtures.
