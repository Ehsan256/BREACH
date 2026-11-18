# Screen-space ambient occlusion candidate

The new screen AO pass is opt-in with `MW4_SSAO=1`; `MW4_NOSSAO=1` wins.
Preset defaults stay disabled while the user defers GPU benchmarks. LOW retains
baked AO. MEDIUM evaluates six samples at half resolution, HIGH twelve at half
resolution, and ULTRA sixteen at full resolution. No performance acceptance or
frame-time claim is made yet.

The pass reads opaque world/terrain/water depth before world colour, reconstructs
metric view positions from the actual projection, and applies a depth-aware
3x3 filter. A two-channel half-float pair stores occlusion and eye depth. Its
viewport follows render scale without reallocating targets; allocation changes
follow window size and the preset's resolution divisor. Odd dimensions use
explicit viewport-to-texture mapping, and upsampling clamps to the rendered
rectangle. Surfaces in front of prepass geometry reject background occlusion.

Physical world, terrain, rocks and foliage multiply ambient/IBL by AO. Direct
sun and local-light BRDF terms retain their existing calculation. Material
micro-AO is retained, while baked geometry/contact AO relaxes only where screen
AO contributes. Instanced geometry and dynamic actors are not extra depth
occluders in this candidate. Their retained contact shading remains necessary.
Legacy colour paths keep their existing ambient policy.

Failure to compile shaders or create targets restores baked/sky ambient.
`MW4_SSAOFAIL=1` exercises that path. `MW4_SSAO_READBACK=1` checks the twelfth
enabled frame's raw AO buffer for finite bounded output and logs its range;
ordinary gameplay performs no readback. Shutdown releases AO shaders and targets.

Depth now has a separate GPU pass, with AO measured separately after it. Older
benchmark logs included depth in `world`; the reporting tool compares
`world + depth` across both layouts. Its parser accepts historical logs without
separate depth/AO fields. This accounting change does not imply a speedup.

The focused candidate passes 90 graphics and 72 settings checks. All 62 native
records plus four confirmation/smoke captures are reviewed, including 16 tier/pose
pairs, twelve finite non-white raw AO readbacks, odd dimensions, motion and
first-person handling. Three original pre-AO disabled pairs are exact; the
Medium oasis pair's 21-pixel difference is retained, and an independent pre-AO
repeat and post-fix disabled control both match the original reference exactly.
Two failure controls and the Armory preview pair are pixel-identical.
The full gate passes all 51 suites / 5,356 checks, 80 standalone networking checks
and 201 standalone zombie checks after a separately committed authenticated
handshake retry correction. The original failure and deterministic reproducer
are retained. See [evidence](images/graphics/screen-ao/README.md).
Broader scene coverage and deferred GPU acceptance remain open. This note does
not close Phase 3 or the graphics overhaul.
