# Sky, shared wind and Desert ambient lighting

This checkpoint adds cached cloud density, sky-driven diffuse/specular lighting
for Desert physical materials and foliage, and world-space Desert dust. It is
part of the Desert slice; terrain, rock replacement, shadows, the remaining art
passes and all 50 additional weapons are still open.

- All **47 suites pass**, with **4,350 PASS lines**, including 32 material/model/
  sky/weather/probe checks and eight vegetation checks. See [validation](validation.txt),
  [raw run](alltests.log) and [manifest](alltests.json).
- **20 serial 1080p benchmark rows**: [report](report.md), [CSV](benchmarks.csv).
  MEDIUM across five maps is **64-80 FPS**. The full-sweep numbers remain the
  reference, rather than the faster narrow comparison below.
- **34 reviewed 1920x1080 PNGs**, each with a log and capture metadata:
  [coverage/hashes](capture-validation.json), [review](review.md).
- The frozen stripped review DLL matches all ten mapped runtime sections and
  execution/ABI header fields of its development source: [comparison](runtime-copy.json).
- All **299 attributed asset payloads** and generated shader fallbacks validate:
  [receipt](asset-validation.json). Cloud density is original generated linear R8
  data; the probe captures the game's own procedural sky.

| Desert tier | Average FPS | GPU ms | World ms | p95 wall ms |
|---|---:|---:|---:|---:|
| LOW | 115 | 5.97 | 2.81 | 9.67 |
| MEDIUM | 74 | 10.53 | 4.41 | 16.88 |
| HIGH | 58 | 14.19 | 6.85 | 20.95 |
| ULTRA | 53 | 15.81 | 6.91 | 21.81 |

The MEDIUM average passes 60 FPS, while p95 remains slightly above 16.7 ms.
HIGH's GPU time fits 16 ms, but synchronized wall time on this iGPU exceeds
16.7 ms. No result for a discrete GPU is inferred.

The [same-binary Desert comparison](ab-enabled/report.md) isolates the combined
change: **10.83 -> 10.04 ms GPU**. Sky is **1.17 -> 0.36 ms**, FX **0.49 ->
0.00 ms** (rounded), world **3.56 -> 3.99 ms** including IBL. Shadows, enemies
and viewmodel timings are unchanged to two decimals. This is a **0.79 ms net
saving**. The larger -2.72 ms cross-checkpoint full-sweep delta is not attributed
entirely to these changes; unrelated passes vary with system conditions.

Night's full-sweep MEDIUM result is 13.07 ms GPU, +1.41 ms over the previous
checkpoint. A [same-binary night control](ab-night-enabled/report.md) changes
only the sky path and records **11.93 -> 11.25 ms**, entirely in sky
(0.99 -> 0.31 ms). World/enemy/weather remain essentially unchanged. Both
measurements are retained; the control does not replace the full sweep.

The 256-square R8 cloud field costs approximately 85 KiB including mips.
Probe payloads are 0 KiB on LOW (nine SH coefficients only), 64.0 KiB at MEDIUM,
256.0 KiB at HIGH and 1024.0 KiB at ULTRA. These are texture payload sizes,
not driver resident VRAM, which this driver does not expose.

`MW4_OLDSKY=1`, `MW4_OLDWEATHER=1`, `MW4_NOIBL=1` and `MW4_NOWIND=1` are
comparison controls. `sky-fallback/` deliberately captures an invalid external
sky fragment shader; the engine recompiles the legacy sky and retains the
old ambient path. The valid frozen shader was restored byte-for-byte afterward
(SHA256 `A043903C129465D743C1BFC9DF35CAEFB4AE71B20548B5AD08E8D399DD4088BF`).
Its intentional compiler error and differing capture-time shader hash are evidence
of this negative case. Canonical source assets were never changed for that test.

One initial full run failed the existing zombie T46 movement-window check.
The isolated suite then passed 183 checks, and the complete quiet rerun passed
all 47 suites. [The initial raw failure](initial-alltests-failed.log) is retained;
its cause has not been established. No assertion was weakened. The test reporter
now serializes plain strings instead of recursive PowerShell provider metadata.

The older material capture manifest also had nested PowerShell array wrappers.
All 54 original records were recovered without changing their fields or images:
[recovery receipt](../materials/capture-manifest-recovery.json),
[coverage](../materials/capture-validation.json).
