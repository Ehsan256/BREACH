# Shared surface frame constants

Physical world, terrain, foliage/rocks and water now read common lighting from
one 768-byte std140 buffer, including camera/time, sun/ambient/fog, shadow
settings, point/spot lights and sky SH/specular parameters. Legacy actors,
viewmodels and older custom scene shaders retain their individual uniforms.
This is shared rendering infrastructure for the next lighting steps; the
measurements do not establish a CPU speedup.

- All **47 suites / 4,371 checks pass**, including **61 graphics checks**:
  [validation](validation.txt), [raw run](alltests.log), [manifest](alltests.json).
- **28 reviewed 1920x1080 PNGs** and their logs/metadata validate:
  [review](review.md), [coverage/hashes](capture-validation.json).
- **Five paired cases are pixel-identical**: ordinary water, explosion/point
  lighting, oversized-block recovery, compile-error recovery and an older custom
  scene shader. See [image-parity.json](image-parity.json).
- The driver reports the expected **768-byte block** for every participating
  program. Initial allocation, unsupported entry points, block/link/compile
  failure or `MW4_NOUBO=1` use the original uniform path.
- The [frozen runtime](runtime-copy.json) verifies **681 local assets** and all
  ten mapped PE sections/ABI fields: [PE comparison](runtime-copy.pe.json),
  [source fingerprints](source-inputs.json). All 310 attributed payloads and
  generated shader fallbacks validate: [asset receipt](asset-validation.json).

The playable `build/` uses this frozen runtime and all 681 verified local
assets. [Promotion](promotion.json) preserves its player-configuration hash and
[PE comparison](promotion.pe.json) verifies the copied code. A private desktop
water-view smoke capture passed after promotion. `BREACH-main` stays clean.

| Desert tier | FPS | GPU ms | World ms | p95 wall ms | p99 wall ms |
|---|---:|---:|---:|---:|---:|
| LOW | 108 | 6.18 | 2.92 | 10.23 | 10.98 |
| MEDIUM | 69 | 11.50 | 5.36 | 15.80 | 17.34 |
| HIGH | 47 | 18.00 | 9.36 | 26.15 | 30.00 |
| ULTRA | 48 | 17.73 | 9.18 | 23.21 | 24.26 |

The [20-row full sweep](report.md) spans **69-82 FPS on MEDIUM**. Desert p95
meets 16.7 ms in this run; p99 does not. HIGH headroom remains open. The full
step is -0.64 ms GPU at MEDIUM and +2.48 ms at HIGH versus the preceding sweep,
including timing variation; those deltas are not a measured optimization gain.

A same-development-binary [uniform/shared comparison](ab-shared/report.md)
records MEDIUM **11.57 -> 11.82 ms GPU**, world **5.36 -> 5.52 ms**, CPU submit
**2.530 -> 2.529 ms**. HIGH is **15.28 -> 15.56 ms GPU**, world **7.92 ->
8.12 ms**, submit **2.831 -> 2.838 ms**. The [control](ab-uniforms/report.md)
is retained. This narrow sample shows a small GPU cost and no clear CPU benefit.
The mapped-section receipt links its development binary to the stripped frozen
copy. Retain the complete full sweep as the reference, including its slow HIGH
sample. Recover budget before adding a HIGH full-screen pass.

The first GPU attempt safely fell back because an older loader constant used
`GL_UNIFORM_BUFFER_SIZE` (0x8A2A) as the target. `GL_UNIFORM_BUFFER` is corrected
to 0x8A11; a compile-time guard prevents that regression. All **51** locally
declared numeric GL constants match the official Khronos core/extension headers:
[audit](gl-constant-audit.json). [The initial fallback log](initial-uniform-fallback.log)
is retained. No image or timing from that inactive-buffer attempt is presented
as proof of the working buffer path.

`layout-fallback/` deliberately inserts extra fields into the frozen shader
block. The driver reports **1,024 bytes**, which the CPU rejects before drawing;
the shader recompiles through its uniform path. `compile-fallback/` adds an
error only inside the UBO branch and also recovers. The ordinary scene remains
pixel-identical in both cases. Canonical source files are never changed for
these tests. [Asset restoration](asset-restoration.json) records the two expected
capture-time hashes and the restored valid shader. `custom-scene/` uses the
pre-UBO shader from the frozen cactus/water build; its files are pinned in
[custom-scene.json](custom-scene.json).

The 768 bytes describe the current buffer store, not measured driver-resident
memory or temporary orphaned backing stores. A generated main-reference DLL
also had debug symbols removed to recover **785.4 MiB**; all runtime sections and
ABI fields remain identical: [receipt](main-reference-symbols.json). This was
inside `BREACH/build_main_verified`, not the user's `BREACH-main` working tree.

CSM/SSAO, more species/impostors, continuous temporal QA, remaining art/FX/post
and other-map rollout remain open. All 50 additional weapons remain unstarted.
This checkpoint does not complete the Desert slice or the complete plan.
