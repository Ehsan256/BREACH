# Terrain and rock image review

Reviewed all 32 PNGs through tier/subject contact sheets, with full-resolution
inspection of the terrain cliff, rock/plateau and oasis surface views.
`capture-validation.json` records dimensions and image/runtime hashes.

- Eighteen MEDIUM/ULTRA scenes cover spawn, oasis, rocks, market, tents, fort,
  overview, enemies and explosion. The existing reference poses remain usable.
- Six further root captures cover LOW/HIGH oasis/terrain and MEDIUM/ULTRA relief.
  The continuous dune/mesa background replaces disconnected ellipsoids/boxes.
  Signed triplanar mapping avoids vertical UV stretching on steep faces.
  Large mesa faces still expose the coarse heightfield silhouette and repetitive
  geology; these need an art/LOD refinement pass.
- `surface-detail/` contains two HUD-free MEDIUM oasis/rock views. Rock scans,
  up-facing dust and ground contact shading read at player distance. The plateau
  has a less regular rim and recessed side bands while keeping its flat cap.
  Its ramp remains a visibly simple primitive and still needs the building pass.
- `contact-control/` disables ground contact shading at the identical oasis
  pose. Added occlusion is confined to ground near props; the direct sun stays
  unchanged. Current palm shadow edges still show the single-map PCF limitations.
- Two `image-fallback/` views use 512-square RGB arrays. Colour, normal decoding
  and layer coverage remain plausible; lower texture detail is expected.
- Two `native-control/` views disable arrays and rigid replacement. Native
  floor/background/rocks render without gaps. The overview clearly shows the
  previous disconnected background shapes versus the continuous heightfield.
- `shader-fallback/` intentionally compiles an invalid external terrain shader.
  The native geometry fallback renders the overview successfully. Shader source
  is restored after capture; the logged compile error is intentional.

LOW has a harder boundary between its dominant soil/sand layers and omits grass,
as expected from its inexpensive path. MEDIUM/HIGH use smoother two-layer
transitions; ULTRA can include more layers. Palms are greener after documented
linear calibration, but dark interiors, baked diffuse lighting and angular tips
remain. The oasis is still flat cyan water, and cacti still have unsuitable
legacy surfaces. These are next art tasks, not accepted final-quality examples.

These fixed frames do not prove continuous wind, camera rotation, LOD transition
stability or absence of shadow shimmer. Temporal review remains open.
