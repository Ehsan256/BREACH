# Display mode and Very Low

Video settings now include a Fullscreen/Windowed choice. Fullscreen uses the
monitor's borderless desktop size. F11 and Alt+Enter share the same switch;
held-key repeats are ignored. The previous window placement is restored when
leaving fullscreen. A borderless capture/startup also has a valid normal-window
restore rectangle. The choice is stored as `fullscreen` in `breach.cfg`.

Very Low is a separate material profile, stored as `very_low`, while preserving
the original quality numbers (0 Low, 1 Medium, 2 High, 3 Ultra). It is available
through both Quality Preset and Graphics Quality. Its preset starts at 65%
render scale with dynamic resolution enabled. Choosing an ordinary preset
clears the profile. Existing configuration files default to ordinary quality
and windowed mode when the new keys are absent.

| Resource or effect | Very Low |
|---|---|
| Six base world material sets | 256px procedural sets; external 1K sets bypassed |
| New scanned world materials | 128px basic parent material; physical shading bypassed |
| World normal/roughness sampling | Disabled |
| Weapon finishes | 128px shared procedural maps; scanned finish cache released |
| Vegetation | Retained basic geometry; decorative scatter and scanned atlases omitted |
| Terrain | Existing heightfield/LOD geometry with a small albedo/one-shadow-tap shader |
| Water | Existing surface mesh with basic colour shading |
| Environment probe and screen AO | Disabled and released |
| Sun shadow target | 512px, including enlarged maps |
| Bloom/weather | Existing Low tier disables them |

Changing profile reloads material resources and shaders without rebuilding the
level. Collision and gameplay data retain their existing geometry and state.
`--verylow` or `MW4_VERYLOW=1` selects the profile for an isolated review run;
these overrides do not mark settings dirty. An explicit ordinary `--quality`
overrides a saved Very Low selection unless the Very Low override is requested.

The new checks cover config round trips, owned Win32 window transitions and an opt-in
`MW4_SETTINGS_CYCLE=1` native fixture that restores ordinary materials and window
bounds while checking collision surfaces, health and all 77 ammunition accounts.
Native review also found an existing unstable sharpening coefficient when a
resolution change enabled the separate upscale pass. The neighbour weight is
now bounded so the filter denominator stays positive. Rejected Medium captures
are retained alongside the corrected Low/Medium/High/Ultra views. A forced
upscale baseline and post-cycle Medium view match exactly.

Capture/review tools accept the `VeryLow` tier. Benchmark tooling accepts it too,
but no GPU benchmarks are being run while the user's game remains open. No new
frame-time or performance acceptance is claimed. The native evidence includes
all 27 existing map spawns, representative weapons/reloads and Armory preview,
saved startup modes, and live material/window transitions. These are functional
checks; coarse Very Low geometry and obstructed default spawn poses do not count
as completed art acceptance for those maps.

[Evidence, receipts and validation limits](images/graphics/display-very-low/README.md).
