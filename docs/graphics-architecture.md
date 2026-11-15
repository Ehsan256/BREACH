# Graphics overhaul architecture

Work happens in `D:\Game\BREACH`, branch `graphics-overhaul`. The separate
`D:\Game\BREACH-main` worktree remains untouched. C++17, Win32/WGL and OpenGL
3.3 core remain the supported stack. Rendering phases preserve protocol 34.

## Phase 0: measurements and repeatable captures

`gfx_perf.cpp` owns asynchronous GPU pass timers and CPU update / render submit
measurements. CPU timing is enabled only with F3, `MW4_PERF`, or `--bench`.
Update includes controller input, simulation and tutorial updates. Submit includes
rendering and nonblocking GPU query collection; it excludes `SwapBuffers` and may
include driver waits. These are CPU wall durations, not CPU utilization. GPU pass
times remain the primary metric for evaluating rendering features.

`[load] materialTextures` measures decoding, resampling and uploading the six world
sets. `shaderCompile` is cumulative shader compilation/link time. Map `meshUpload`
includes VBO and IBO upload bytes during that build, including the AO-baked copy.
`textureUploadTotal` counts cumulative uploads through the shared texture helpers,
including mips. Neither counter is resident VRAM: deletions are not subtracted,
render targets and specialized texture uploads are not included. NVX / ATI VRAM
queries run only when their corresponding extension is advertised. The reference
Intel driver exposes neither; resident VRAM must be reported as unavailable.

The loader already provides instancing, UBOs, compressed texture uploads, blits,
MRT and framebuffer layer functions. `glTexStorage2D` is optional and requires
`GL_ARB_texture_storage` in the 3.3 context, even if a pointer is returned.
Future consumers must check the complete function group and keep a 3.3 fallback.

`tools/graphics-common.ps1` launches the game on a private Windows desktop with a
fresh environment stripped of inherited `MW4_*` overrides. It never switches the
user's desktop. `capture-graphics.ps1` fixes simulation time via `--shot`, disables
AI / firing and uses fixed map poses. Camera direction follows the engine's
`(-sin(yaw)*cos(pitch), sin(pitch), -cos(yaw)*cos(pitch))` convention; numeric CLI
values use invariant formatting. Freecam currently retains the viewmodel/HUD.

`bench-graphics.ps1` runs all five reference maps serially at 1920x1080 with
governor/vsync disabled and preset scales 0.75 / 0.85 / 1 / 1. Each map uses 90
warm-up frames and 360 measured frames, retaining the existing benchmark path and
14 passive soldiers. Benchmark initialization now sets `demoStatic` so the normal
demo update cannot silently enable movement/autofire. Older benchmark numbers
are historical context; compare future changes against this corrected baseline.
Benchmark mode also completes each GPU frame after swapping. A private desktop
otherwise permits unbounded CPU queueing, producing impossible wall FPS and GPU
samples delayed into later maps. This synchronization is benchmark-only, outside
the measured CPU submit interval. Wall frame statistics use the raw clock delta;
the simulation still retains its existing 0.5..100 ms timestep clamp.
Run benchmarks after compilation/captures finish. Saved JSON
contains command, environment and engine SHA256; logs retain the full startup and
pass measurements. Screenshot manifests merge pose/tier entries when recapturing
a subset, so a later run cannot discard earlier tiers from the index.
The scale is a requested setting: LOW currently disables post processing and
draws directly at the native viewport, so its 0.75 value does not reduce scene
resolution. Keep that limitation explicit until the preset/render-path work.

`audit-materials.ps1` joins the geometry report emitted by `--alltests` to shipped
texture dimensions and the existing `assets/pbr/LICENSES.txt`. It records all seven
native material slots per map, including unused slots, optional missing AO,
procedural fallback, channel layout and known mismatches. It audits the native
world material table; specialized imported maps, operators, weapons, UI and FX
have separate textures and are not a complete per-surface audit yet.
The existing scene shader already samples AO from normal-map alpha; a separate
AO sampler is unnecessary. ORM migration must preserve that existing occlusion.

## Decisions for Phase 1 and the Desert Outpost slice

These are implementation decisions, not claims that the features already exist.

- Keep `MatId` as the index into a material table. Add sRGB albedo, linear normal,
  linear ORM (R AO, G roughness, B metallic), optional emissive/height and scalar
  fallbacks. Migrate Desert Outpost's unrelated surfaces to distinct material IDs.
- Implement GGX / Smith-Schlick / Schlick lighting in linear space. Preserve the
  previous shading path behind `MW4_OLDPBR=1` for measured image comparisons.
  Establish vertex tint color space before changing it across all renderers.
- Compute tangents at mesh upload and retain derivative TBN for unsupported
  meshes. Verify armory, extraction and thumbnail renderers before rollout.
- Split shader features into assembled GLSL chunks while retaining `MW4_SCENEFS`
  overrides. Cache only needed variants. Add a per-frame UBO after material state
  is stable; do not combine this with simulation changes.
- Offline conversion packs ORM, normal convention and mips into DDS; prefer BC1/
  BC3 for albedo/ORM and BC5 for normals when supported. BC7 requires BPTC and is
  optional. Decode JPG/PNG as the fallback. Keep source textures outside git and
  record all source IDs, URLs and licenses before importing runtime assets.
- Use a compact `.bmesh` import format with explicit version, bounds, material
  slots, LOD ranges and tangents. Extend existing OBJ import code rather than
  introducing a second parser. Trees require bark and alpha leaf submeshes.
- Target render order: shadow maps, depth, optional AO, opaque PBR, sky, FX,
  optional Ultra effects, viewmodel, existing HDR/post. New full-screen passes
  require measured GPU costs. Preserve the Intel-safe shadow/cloud shader shapes.
- Build and review one complete Desert Outpost slice before extending the art
  direction to the other maps. Quality tiers and `MW4_*` A/B switches accompany
  every expensive feature.

## Arsenal boundary

The 50 additions in `WEAPON_ARSENAL_SPEC.md` are Phase 5W, after the shared material
pipeline. Keep existing weapon indices 0..20; reserve appended indices 21..70 in
spec order. Before adding entries, migrate profile/save arrays and all fixed
32-slot assumptions, then deliberately version the affected network/save format.
Protocol 34 remains unchanged during the graphics foundation phases. The first
five rifles must pass integration tests and silhouette review before scaling up.
