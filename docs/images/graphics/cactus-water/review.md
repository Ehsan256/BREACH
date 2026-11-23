# Cactus and oasis image review

Reviewed all 38 PNGs through four tier contact sheets and the twelve-case extra
sheet, plus full-resolution cactus and water close-ups. The phase capture
validator checks each PNG/log/manifest record and its runtime hash.

- Eighteen MEDIUM/ULTRA reference scenes cover spawn, oasis, rocks, market,
  tents, fort, overview, enemies and explosion. New cacti read clearly in the
  rock/tent views; the oasis loses the flat cyan disc. Existing reference cameras
  remain usable and unrelated subjects remain consistent.
- Eight root close-ups show cactus and water at all four tiers. Cactus arms
  bend smoothly, caps are rounded and the dedicated skin follows the ribs.
  An early repeating-wax-band trial was rejected; final stem/arm V maps once.
  Spines are near-range details. LOW is softer but retains the outline; its water
  uses an ambient reflection approximation while MEDIUM+ can sample sky specular.
- Three `native-control/` images restore original brown ground-textured cacti
  and the cyan pond at identical HUD-free poses. `surface-detail/` supplies the
  matching new oasis overview.
- Two `image-fallback/` images disable compressed textures. Skin colour,
  normal decoding, water coverage and shoreline remain plausible with the
  documented lower-resolution image path.
- `draw-fallback/` disables instancing. The rooted nonuniform cactus transform
  and opaque parts render through the CPU draw path. Grass is reduced by that
  existing fallback policy.
- `ambient-fallback/` disables IBL. Water keeps its bottom/absorption and
  ambient reflection approximation, without sampling an unavailable cube.
- Three additional `wind/` images, plus the root MEDIUM frame-30 view, compare
  active/frozen frames 30 and 120. The water-centre ROI changes visibly with
  wind and is nearly unchanged when frozen; residual post grain is documented
  in `wind-comparison.json`. These stills do not prove continuous animation or
  absence of shimmer during camera motion.
- `shader-fallback/` intentionally compiles an invalid water fragment shader.
  The original cyan pond renders successfully. Its expected error log and
  capture-time shader fingerprint are retained. The valid frozen shader is
  restored byte-for-byte; all other fingerprints match.

Water does not reflect nearby palms/walls yet and its depth is an analytic
visual approximation. It has no screen-space scene refraction or SSR. Palm
interiors remain dark and angular; the single-map PCF shadows still show noisy
edges. The new cactus arms approximate retained original bullet proxies. More
woody vegetation/species, terrain LOD transitions, CSM/AO, buildings/props and
the remaining art work are still open. These are accepted foundation assets,
not a claim that the full Desert slice reaches the final quality bar.
