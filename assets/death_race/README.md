# Death Race vehicle references

The two original concept images were generated on 2026-12-09 with the built-in image generation tool, before authoring the corresponding vehicle meshes. No third-party vehicle model is included.

- `concepts/ravager.png`: low red off-road racing buggy with a wedge nose, exposed roll cage, reinforced ram bumper, large tires and a prominent exposed rear gunner chair.
- `concepts/warden.png`: taller blue military technical with a boxy hood, split windshield frame, round protected lamps, armored side panels and an open rear platform with a swivel gunner chair.

Both prompts requested a single unoccupied vehicle in a three-quarter front-side view, approximately five metres long and two and a half metres wide, realistic weathered metal, a visible integrated rear seat/backrest/footrest, no fixed turret, no people, no text and a neutral studio background. The second prompt explicitly required a different silhouette from the first.

- `concepts/orthographic.png`: supplementary side and rear studies of both designs, generated from the two original references.

These PNGs are design references. The game renders actual multi-part geometry authored in `src/death_race_render.cpp`: separate body, metal trim, rubber/interior, lamps, tire, rim and swiveling chair meshes. The images are not billboards or substitutions for 3D geometry.

Phase 2 extends those same models with four independently deforming body panels, paint scuffs, punctured tires, suspension travel, separate brake lamps, and a framed transparent rear window. `src/death_race_glass.cpp` reuses the existing optical-glass shader. The exposed gunner pedestal and rotating chair are retained. Boost bottles, repair crosses and shield pickups are also cached 3D meshes; ice markings and snowbanks are authored into the circuit geometry.

Five original procedural sound cues are synthesized by `synthRace` in `src/audio.cpp`: engine, Nitro, wind, skid and tire impact. The engine changes pitch with speed and shifts through five gear bands. Existing metal impacts, landings, explosions, armor and health pickup cues provide the remaining feedback. No new external audio, textures, model downloads or runtime dependencies are required for Phase 2.

The driver/cockpit follow-up adds original cached 3D geometry in `src/death_race_cockpit.cpp`: a stitched steering rim and polished spokes, two hinged metal/rubber pedals, gauge bezels and needles, geometric panel lettering and seven-segment readouts, vents and guarded switches. These are physical scene meshes animated from vehicle state, with no external assets or new texture dependencies.
