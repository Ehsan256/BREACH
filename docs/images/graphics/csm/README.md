# Desert cascaded-shadow checkpoint

This checkpoint adds stable, overlapping camera cascades to Desert Outpost.
LOW, indoor/other maps, `MW4_NOCSM`, and custom `MW4_SCENEFS` overrides use the
existing single-map renderer. It does not complete the graphics plan or arsenal.
Physical surfaces also require a valid shared frame block: `MW4_NOUBO` and any
automatic block/compiler fallback select the single-map renderer. Legacy actors
retain their tested individual cascade uniforms while surface blocks are valid.

| Tier | Cascades | Tile resolutions | Shadow distance | D16 atlas payload |
| --- | --- | --- | --- | --- |
| LOW | Existing single map | Existing preset | Existing camera fit/fade | No new atlas |
| MEDIUM | 2 | 2048, 1024 | 80 m | 12 MiB |
| HIGH | 3 | 2048, 1024, 1024 | 130 m | 12 MiB |
| ULTRA | 4 | 4096, 2048, 1024, 1024 | 220 m | 48 MiB |

Far tiles deliberately use lower resolutions than the plan's initial all-tile
targets. The original single-map texture remains allocated for fallback; the
table is additional atlas payload, not measured total driver-resident memory.
Allocation tries D16 and then D24, validates the FBO and queries actual precision.
`MW4_CSMFAILALLOC=1` injects invalid formats into both real allocation attempts
to exercise cleanup and single-map recovery.

Splits mix linear and logarithmic distances (log weight 0.45). Each overlapping
slice fits a rotation-invariant sphere, rounds its radius, and snaps light-space
XY to whole texels. The next cascade includes the previous cascade's 12% blend
band (bounded to 1.5–5 metres). The last band fades to unshadowed lighting.
Vertical sun directions choose a nonparallel up vector. The fitting approach
follows the principles in Microsoft's
[cascaded-shadow documentation](https://learn.microsoft.com/windows/win32/dxtecharts/cascaded-shadow-maps).

The existing Intel-safe single-map PCF body is retained. Atlas taps clamp within
their tile, including the hardware PCF rim, and overlap blends evaluate both
maps. Normal/depth bias scales in world units. This driver produced repeatable
blank captures for several alternative shader shapes despite successful
compilation/linking; they were rejected. A stochastic transition rendered but
offered little benefit and was also rejected. The capture validator now rejects
single-colour images rather than accepting their valid PNG structure alone.

Static opaque depth batches combine materials in 16-metre cells before AO
tessellation, preserving every original oriented triangle and actual bounds.
Actors, terrain patches and vegetation use conservative receiver-depth culling:
their bounds sweep away from the sun down to Desert's lowest receiver floor.
This keeps off-slice blockers whose shadows reach the slice. Near-horizontal sun
directions disable that extra cull. Per-plant bounds include lean and wind.
Only Desert uses the floor assumption; this is not yet a global-map contract.

The frame block expands from 768 to **1,184 bytes** with four matrices, tile
rectangles, sampling/blend data, split ends and camera forward. Existing offsets
through byte 768 stay stable. Legacy/uniform fallback programs receive the same
cascade fields individually when CSM is active. Native gameplay, collision, RNG, weapon IDs and
protocol 36 are unchanged.

All **47 suites / 4,381 checks pass**, including 71 dedicated graphics checks.
The test log and manifest are retained here. Runtime section comparison links
the stripped review DLL to the tested development DLL; all 681 local runtime
assets were copied and hashed. Individual `MW4_NOCSM` comparisons are retained
separately from the full five-map preset sweep. HIGH remains above the 16 ms GPU
target; this checkpoint leaves budget recovery open.

`capture-graphics.ps1` now supports bounded continuous camera sequences in one
process/context. Every image is linked to a native frame/camera CSV and checked
against it. Fixed poses and continuous translation/rotation are visual evidence;
they do not replace long interactive play, zoom/FOV transitions or global-map QA.

SSAO, remaining lighting/art/FX/post, global rollout and all 50 additional
weapons remain pending. No complete Desert slice or complete-plan claim is made.

Final evidence: **126 images** validate against the final DLL and local assets,
including four 24-frame sequences. Allocation failure, disabled UBO and the old
custom scene each recover pixel-identically to the single-map control (zero RGB
delta). See `fallback-parity.json`. Final MEDIUM is **63?77 FPS** across five maps.
Desert GPU: LOW **10.16**, MEDIUM **12.41**, HIGH **16.91**, ULTRA **17.97 ms**;
MEDIUM p95 **18.38 ms**, HIGH p95 **24.01 ms**. Smoothness and HIGH headroom remain
open. The original 1/4/8/8 tap policy remains; final preset tuning is outstanding.

`diagnostics/pre-gate-isolated` and `pre-gate-single` retain an earlier
same-binary comparison: +1.20/+1.90 ms GPU at MEDIUM/HIGH. The fallback gate
changes only the unavailable-buffer path. `diagnostics/rejected-concurrent`
contains deliberately excluded timings overlapping an interactive game.
Separate tile clears caused measured stalls; compression/fast-clear is a
possible explanation, not a measured driver counter.

`gate-image-parity.json` records 99 byte-identical retakes and 27 changed PNG
hashes, including the intentionally repaired uniform fallback. Pixel magnitudes
for the overwritten older retakes are unavailable; no all-image parity claim is
made. Changed retakes were reviewed in a contact sheet. `promotion.json` records
all 681 copied assets, matching runtime sections and preserved player settings.
