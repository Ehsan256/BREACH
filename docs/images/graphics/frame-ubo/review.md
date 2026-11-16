# Shared-frame image review

Reviewed all 28 PNGs through four tier sheets and the six-case extra sheet,
plus full-resolution water/foliage views during implementation. The change is
intended to preserve appearance; it adds no new art or full-screen pass.

- Eighteen MEDIUM/ULTRA reference scenes cover spawn, oasis, rocks, market,
  tents, fort, overview, enemy and explosion subjects. Existing terrain, cacti,
  water and vegetation remain consistent with the previous checkpoint.
- Four water close-ups exercise every tier, including LOW's SH-only ambient
  path and the higher-tier sky cubes.
- Two `uniform-control/` cases disable the shared buffer. Water and dynamic
  explosion lighting match their default counterparts pixel-for-pixel.
- `ambient-off/` disables the probe and preserves the ambient fallback.
- `custom-scene/` loads the pre-UBO scene fragment and sibling chunks from the
  frozen cactus/water build. The custom interface remains usable and the image
  is pixel-identical to the default source.
- `layout-fallback/` forces an oversized active block. The buffer-size guard
  rejects it, then compiles the uniform path. `compile-fallback/` forces an error
  only in the block branch. Both recover with pixel-identical images. Frozen
  shader content is restored afterward; asset hashes identify the negative cases.

The paired image checks are in `image-parity.json`. They do not establish
continuous shadow/wind/LOD stability. The existing single-map PCF edge noise,
dark palm interiors, missing nearby-object water reflections and coarse distant
geology remain visible. CSM/AO and the remaining Desert art are still needed.
