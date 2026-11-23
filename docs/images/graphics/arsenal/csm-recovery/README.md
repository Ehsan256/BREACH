# Arsenal shadow and fallback recovery

The frozen 42-weapon review runtime renders Desert correctly after replacing
the two atlas shadow lookups inside `shadowCascade` with explicit base-level
`textureLod(..., 0.0)` sampling. The single-map filter, cascade splits, blend
bands, PCF tap loop and radius are unchanged. Embedded fallbacks are regenerated.

Implicit texture derivatives in divergent cascade-selection flow are undefined;
explicit LOD is appropriate for this non-mipmapped depth atlas. This is consistent
with the failure and successful control, rather than proof of a specific driver
compiler defect. See the texture lookup rules in the
[GLSL 3.30 specification](https://registry.khronos.org/OpenGL/specs/gl/GLSLangSpec.3.30.pdf).

## Visual evidence

`before/` preserves the corrupt Medium oasis scene. `tiers/` preserves native
captures, logs and the manifest for oasis, rocks and spawn at all four presets.
All twelve images were opened as the labelled `tier-sheet.png`: natural scene
colour, visible geometry and sun shadows return; no black/rainbow striping.
The LOW single-map control remains normal. Medium/High/Ultra retain their active
cascades. The foliage density and shadow footprint vary with the preset as expected.

`world/` contains two additional reviewed Desert captures with AR-10 and SMG-05
on three passive operators. The scene and held weapons render normally.
These are functional screenshots, not benchmark results or full character-art
acceptance. `motion/` adds eight reviewed frames from one Medium context while
moving and rotating past the oasis. The native camera trace and all eight
screenshot records validate; the short sequence has no recurring black/striped
frames. Wider cascade-boundary/temporal review remains open.

`runtime.json`, `runtime.pe.json` and `source.json` identify the frozen review
copy. Its 827 local assets were verified, and stripping preserves mapped PE
sections. Subsequent source models and gameplay integration are tracked separately.

## Legacy material crash

Material prewarming indexed a five-weapon fallback table with later arsenal IDs.
The debugger located the out-of-bounds read in `gunMaterial`. A bounded selector
now maps all fifty brief numbers to the ten shared finish definitions. Invalid
brief/slot inputs are rejected, and dedicated headless checks cover the range.

`fallback-legacy/` and `fallback-shader/` contain idle SMG-01 and reloading
SMG-04 captures through explicit legacy rendering and forced weapon shader
compile failure. Both pairs are pixel-identical; hashes are recorded in
`fallback-pixel-comparison.json`. Both paths complete without the prior crash.

## Validation limits

Thirty authored models / ninety LODs pass 82 dedicated graphics checks. The
saved geometry run predates the fourth gameplay batch. The zombie audit still
has an intermittent T44 failure; both the failure and trace-enabled passing run
are retained in `validation/`. A passing rerun does not resolve that failure.

The user explicitly asked to keep the separate main game running and defer GPU
benchmarks. No new performance result is claimed. Earlier corrupt Desert timing
rows remain diagnostic and withdrawn from acceptance. The playable `build/`
checkpoint has not been promoted, and `D:\Game\BREACH-main` remains untouched.
