# Graphics overhaul architecture

Work happens in `D:\Game\BREACH`, branch `graphics-overhaul`. The separate
`D:\Game\BREACH-main` worktree remains untouched. C++17, Win32/WGL and OpenGL
3.3 core remain the supported stack. Rendering phases preserve protocol 36.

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
pipeline. Keep existing weapon indices 0..26; reserve appended indices 27..76 in
spec order. Before adding entries, migrate profile/save arrays and all fixed
32-slot assumptions, then deliberately version the affected network/save format.
Protocol 36 remains unchanged during the graphics foundation phases. The first
five rifles must pass integration tests and silhouette review before scaling up.

## Desert vegetation renderer

`vegetation.cpp` owns immutable imported plant meshes, per-map placements and
24 m culling cells. The model list contains four shrub variants, three dry
shrubs, five grass variants and two palms. Only referenced variants/atlases load.
The scanned green sprigs form five-stem clumps, and dry shrubs keep a lower
profile near their original native envelope. MEDIUM prepares 630 placements in
13 cells; LOW excludes grass and its atlases.
The imported Poly Haven glTFs sometimes reference RGB JPEGs without `alphaMode`;
the converter explicitly restores cutout/two-sided flags for the separately
supplied alpha atlas. This is covered by the model tests.

One common vertex shader deforms both color and shadow positions. Height-derived
branch/leaf weights drive sway/flutter; crown-envelope normals soften leaf-card
lighting. The fragment shader uses linear albedo, normal/ORM, GGX, two-sided
transmission, the existing Intel-safe PCF shape, fog and thermal presentation.
Shared hashed alpha and complementary LOD coverage avoid a different cutout rule
between color/shadow programs. LOW drops grass; MEDIUM uses a 25 m grass range;
HIGH/ULTRA extend it to 44/70 m and allow reduced-range grass shadows. Palms and
shrubs retain three LOD ranges on every tier.

Each visible model/LOD uses an `InstanceBatch` with matrix, tint/seed and fade /
wind / lean parameters. GL 3.3 instanced attributes have a per-object draw
fallback. Streaming uploads orphan their backing storage before reuse by the
second pass. Environment switches are cached outside placement loops: repeated
Windows CRT environment lookups caused a multi-millisecond CPU submission cost
in the first trial. `MW4_NOBUFFERORPHAN` isolates the streaming policy.

Replacement is deliberately visual. `NatureMeshScope` routes the original
primitive generation into `LevelKit::naturePhysics` while executing every
original RNG call and collider registration. `finish` temporarily includes those
triangles only when publishing the CPU ballistic world, then removes them before
visible AO/chunk baking. A failed model/shader/atlas preparation renders that
retained native mesh. Decorative grass has independent deterministic seeds and
does not enter collision, navigation or ballistics. The vegetation tests compare
triangle positions, final RNG state, collider flags/materials and sampled bullet
hits, and verify map-switch cleanup. GPU resources/atlases release on leaving
Desert and before deleting the GL context.

Controls: `MW4_NOVEG`, `MW4_NOGRASS`, `MW4_NOWIND`, `MW4_NOLODFADE`,
`MW4_NOINSTANCING`, `MW4_NODDS`; old material/PBR switches also retain native
vegetation. `capture-graphics.ps1` has close/mid/far plant views and a `-Frames`
option for repeatable wind comparisons. This renderer does not yet implement
cacti, yucca/tumbleweed, distant impostors, temperate trees, the shared weather-wind
connection or the global rollout. The full-sweep MEDIUM Desert result is 62 FPS /
13.25 ms GPU, with p95 wall 18.49 ms; additional passes require recovered headroom.

## Main integration (2026-11-15)

Fetched `origin` and merged `origin/main` at `3432ac4` in merge `765c302`.
This includes PR #28 (spatial world culling, remote-actor submission/caching,
actual LOW scaling, reconnect/spawn authority and CPU/presentation profiling) and
PR #29 (six Evolution weapons and protocol 36). Keep those changes during the
overhaul. The baseline tables/captures under `baseline/` predate this integration;
collect the next comparison from the merged renderer. There are now 27 existing
weapons; the 50 spec designs append at 27..76 for 77 total.

The main worktree was not checked out or written. Local duplicate reconnect
repairs were superseded by upstream fixes, with their patch retained only in
ignored build diagnostics. The integrated profiler preserves raw frame deltas,
separate input/update/render/presentation statistics, and benchmark-only GPU
completion on inactive desktops.

## Phase 1 implementation checkpoint (2026-11-16)

`material_ids.h` preserves physics IDs 0..6 and appends 22 physical visual materials (20 new scans and two dedicated canvas/plank exports).
Each descriptor explicitly names its original physical parent. Desert's palette
changes visual mesh buckets; collider/ramp/footstep material tags remain original.
Other maps retain their existing material assignments pending the complete slice.

Runtime `Vertex` is 64 bytes: the original 44 bytes plus tangent/handedness and
separate baked AO. Dust II still reads its original 44-byte disk vertices, then
converts them; its binary format is unchanged. Upload computes UV tangents, with
zero tangent handedness selecting derivative TBN for degenerate UVs/dynamic data.
PBR vertex tints are linearized once after removing the baked AO multiplication;
AO affects ambient lighting independently. Existing actor/viewmodel shading
keeps its original color convention until its dedicated pass.

Scanned materials use sRGB BC1 albedo, linear BC5 normals and BC1 ORM. DDS parsing
validates all dimensions, mip counts and payload bounds before allocating GL
textures. S3TC requires the runtime extension; BC5/RGTC is core in GL 3.3. JPG/PNG
fallbacks use a smaller image size. LOW drops a compressed mip. Map changes unload
unused new sets; quality changes reload them. Residency reports are texture
payload estimates plus a separately labelled 72 MiB legacy-material estimate,
not driver VRAM measurements. Render targets and specialized textures are outside
that material budget.

`assets/shaders/scene.frag.glsl` includes `pbr.glsl`; sibling includes are assembled
with depth/path checks. `tools/embed-scene-shader.py` regenerates the packaged
fallback. Existing shader overrides remain supported. `MW4_OLDPBR=1` restores the
previous scene shader and Desert palette; `MW4_OLDMATERIALS`, `MW4_NODDS`,
`MW4_NOTILING`, and `MW4_NOTANGENTS` isolate narrower comparisons. Normal maps use
the same hashed patch rotations as albedo/ORM, with tangent XY rotated back.

The clean pre-PBR merge passes all 46 suites; see `post-main/validation.txt`.
The new implementation is not accepted until its 47-suite run, image review and
GPU comparison pass. GPU baseline for Desert MEDIUM is 10.37 ms total / 2.98 ms
world at 1920x1080 output and 0.85 scale.


The material foundation now passes all 47 suites; its MEDIUM Desert result is
10.48 ms GPU (+0.11 ms over merged main). Legacy and PBR vertex/fragment programs
are specialized; PBR permutations are cached outside the four legacy/actor slots
and prepared when a map actually uses them. MEDIUM homogeneous materials use a
smooth macro albedo layer with coherent fine normals/ORM; patterned stone/brick
and HIGH/ULTRA blend full rotated/offset patches. `MW4_FULLTILING` forces that
more expensive path. Pixel-stochastic map selection was rejected for visible
close-up grain. Immutable world shadows/depth use an identical position-only
stream, with `MW4_NODEPTHSTREAM` as its A/B fallback.

The import foundation contains 53 plants: 51 Poly Haven variants and two palms
with original tapered trunks plus Yughues/Nobiax CC0 fronds. BMESH001 explicitly
stores 56-byte disk vertices, bounds, three distance ranges, named parts,
cutout/two-sided flags, tangent handedness and two wind weights. It converts into
the runtime Vertex ABI rather than reading that ABI from disk. LODs thin whole
alpha sprigs and preserve opaque skeletons and silhouette extrema; tiny grass
retains already-small topology. Imported glTF atlases keep top-first rows and
original UVs; palm OBJ V/normal-Y conversion is recorded separately. Actual
placement/instancing and the full slice remain under implementation.

## Sky, shared wind and Desert environment probe

`sky_environment.*` bakes the sky's four periodic value-noise octaves into a
256-square linear R8 field with mips (~85 KiB). The external sky GLSL and its
generated embedded fallback retain the existing day/night palette, sun/moon,
Classic and thermal branches. Both cloud-lighting samples remain unconditional
for the Intel compiler. `MW4_OLDSKY` restores the previous per-pixel noise path.
A failed default sky compile recompiles the legacy sky; explicit user shader
override failures retain their previous behavior.

`weatherWind` supplies gust velocity to foliage. `weatherWindTravel` analytically
integrates it for cloud drift and world-space Desert dust, avoiding time multiplied
by a changing velocity. Dust uses bounded deterministic 16 m cells, smooth cell/
near/far fades, tiny instanced alpha billboards and normal scene depth testing.
LOW omits it. Missing instancing or a dust shader failure restores the old overlay;
`MW4_OLDWEATHER` forces that overlay. Rain/snow and non-Desert dust keep the old
implementation until their map rollout. `MW4_NOWIND` stops wind drift/sway.

`environment_probe.*` captures the procedural sky on map/lighting/quality changes
using the same sky program, a temporary RGBA16F target and an owned quad. The
capture excludes direct sun/moon discs and supplies a ground hemisphere. Cubemap
face directions follow the OpenGL convention. Readback is projected with solid-
angle weights into nine real SH coefficients convolved for Lambert irradiance/pi.
GGX importance sampling (64 Hammersley samples) produces a roughness mip chain;
the scene uses an analytic split-sum DFG fit and one cubemap lookup. Map ambient
luminance calibrates probe exposure; encounter lighting modulates its gain.

The probe currently activates only for Desert physical scene materials and
foliage. Legacy actors/materials and other maps keep their ambient lighting.
LOW captures at 16 square for SH only; MEDIUM/HIGH/ULTRA use 32/64/128 square
GGX cubemaps, with 64/256/1024 KiB payloads. These allocations are logged
separately from the material budget; they are not driver resident VRAM. Shader
unit 4 holds the cube and unit 5 holds sky noise. Capture restores framebuffer,
viewport, program, VAO/buffer, texture bindings, masks and enable state.
Direct lighting is unaffected by material AO; indirect diffuse/specular use AO.
`MW4_NOIBL` restores the previous ambient path. A legacy/failed sky without the
capture contract also disables IBL safely. Interior probe overrides and global
physical material migration remain part of the later map rollout.

The checkpoint passes 47 suites and records 34 image reviews plus a full 20-row
sweep in `images/graphics/sky-ibl/`. The same-binary Desert comparison saves
0.79 ms GPU including the added IBL cost. The initial zombie T46 failure and
subsequent passing isolated/full runs remain documented. Terrain, real rocks,
CSM/SSAO, continuous temporal QA, the remaining model/FX/post work and all 50
additional weapons remain open.

### Desert heightfield, material arrays and rigid instances

`terrain.*` builds a seeded 385-square, one-metre heightfield covering a 384 m
square. Wind-warped dune ridges, eroded mesas and a distant mountain ring replace
the old disconnected background primitives. The central 72 m square remains
exactly flat, preserving the existing compound, doors, ramps and spawn heights.
`terrain_render.*` uploads 144 patches with three indexed grid LODs and two-sided
skirts. Bounds select visible patches in the world, prepass and shadow pass.
The four central patches use a separately compiled flat-surface shader; relief
patches use triplanar mapping. Shader permutations are prepared at map load.
There is no continuous geomorph yet; skirts hide cracks, but temporal transition
review remains required before the whole terrain phase can close.

Four scanned layers (desert sand, gravel, dry soil, sandstone) live in three
`sampler2DArray` textures: sRGB colour, linear normals and linear ORM. Core 3D
upload entry points are loaded in `gl_loader.*`. `material_array.*` validates
matching DDS formats, dimensions and mip chains, then concatenates each mip's
compressed layer payloads. The current Intel path accepts BC1/BC5 arrays; four
1K layers occupy 10.67 MiB including mips. LOW drops the top mip. If compressed
upload is unavailable, bounded 512-square image arrays (smaller after mip bias)
preserve colour space and flip source image rows. Loading is atomic: a failed
quality reload retains the previous complete material/program set. Arrays share
the existing 96/192/384/512 MiB material allocation budgets and conservative
72 MiB legacy estimate; allocation totals are not measured resident VRAM.

`surface_sampling.glsl` supplies signed, right-handed projection bases and
coherent colour/normal/ORM samples. Projected tangent normals are perturbed
relative to the geometric normal, so neutral normal maps remain neutral at
axis transitions. Triplanar weights suppress negligible axes. Terrain weights
combine slope, paths, oasis soil and seeded spatial variation, then use material
AO as a bounded height proxy to sharpen transitions. LOW takes one dominant
layer/axis; MEDIUM and HIGH blend the strongest two layers; ULTRA can add the
remaining contributors. Normal sampling fades at 12/24/40/55 m. Smooth macro
colour variation reduces repetition without independently randomizing maps.
The current array anisotropy ceiling is 4x on all tiers.

The same triangulated heightfield supplies world/ballistic ray queries, walker
support and navigation floor heights. Bounded grid DDA tests the actual mesh
triangles instead of an approximate bilinear surface. Flat-compound fast paths
preserve the original one-sided world-ray plane at Y=0.01, two-sided ballistic
policy and movement heights. `NavGrid` accepts an optional base-floor callback;
other maps still use zero. Rendering-resource failure disables heightfield
replacement and restores the native geometry/ground path together. The new
`NavGrid` member requires a consistent rebuild of every dependent game object.

Rigid rocks reuse the cell/instance renderer, with nonuniform transforms, zero
wind weights, three geometry LODs, longer visibility ranges and their own GGX
triplanar shader. Eight original fractured forms and one original eroded,
flat-topped plateau are generated by `tools/gen-rocks.py`. Rock scans and
sandstone scans remain independently attributed. Up-facing surfaces receive
a little scanned sand: MEDIUM samples sand colour/roughness, HIGH+ also its
normal/ORM. Shared point/spot lighting now reaches leaves, rocks and terrain.
The seeded Desert selection currently loads 650 placements, 14 cells, 22 models
and nine atlases; declaration count is 23 because one rock variant is not chosen.
Legacy palm diffuse is calibrated by a runtime linear RGB factor
`(1.9, 2.36, 1.9)` on fronds only; the source texture pixels remain unchanged.
This helps readability but does not remove the source's baked shading.

Original floor/rock/cliff geometry is temporarily retained solely around native
ballistic extraction, like the existing vegetation proxies; collider flags and
RNG calls remain intact. The new rock silhouette approximates its old physical
proxy, so visual edges are not an exact triangle match. Ground proxies are
excluded from visible mesh batching. A separate terrain-layer audit and rigid/
plant instance material audit complement the original native-builder audit.

A bounded analytic contact bake produces an R8 ground visibility texture over
the compound, including original static colliders and rotated visual rock
bounds. It costs 16/64/256/256 KiB across the four tiers and multiplies indirect
lighting only. It does not replace screen-space AO for characters or moving
objects. SSAO integration must reduce this bake's strength to avoid stacking
occlusion. `MW4_NOTERRAIN`, `MW4_NOARRAYS`, `MW4_NOTERRAINAO` and `MW4_NOROCKS`
provide independent comparisons; existing old-material/instancing controls retain
their native fallbacks. The terrain module remains Desert-only during the slice.

### Cactus models and the oasis surface

`tools/prepare-cacti.py` prepares three original ribbed column cactus variants
with curved Hermite arm paths, rounded caps and close-range spine geometry.
The three LODs contain 6,170 / 1,600 / 620 triangles; spines appear only at LOD0.
Skin and spines are opaque, one-sided, zero-wind geometry, unlike leaf cards.
An opaque material branch in the existing plant shader retains the same GGX/
IBL/point/spot pipeline with a lower waxy roughness floor. Rooted nonuniform
instances preserve the original cactus height and approximate its old width.
The old procedural cactus still executes into the retained native ballistic
proxy, with the same collider and no extra map RNG consumption. `MW4_NOCACTI`
selects the old cactus independently of other vegetation.

The dedicated Cactus 001 skin is authored by Katsukagi / 3DTextures.me under CC0;
it is not presented as a scan. Source hashes and provider licence links are
recorded alongside the runtime atlas. It uses BC1 colour, BC5 normals and BC1
ORM with image fallbacks. Each stem/arm maps the vertical skin once, avoiding
obvious repeated wax bands. Top-first atlas rows and downward V require the
documented green-normal conversion. The imported material's height map remains
in provenance; runtime geometry supplies the ribs, rather than displacement.

`water_surface.*` replaces the Desert oasis's opaque cyan disc with an opaque
optical composition of a scanned dry-soil bed, wavelength-dependent Beer
absorption, water-IOR Fresnel reflection and sky-cube radiance. One/two/three
analytic travelling ripple terms supply LOW/MEDIUM/HIGH+ normals and a small
bed-UV refraction offset, without another texture or full-screen colour copy.
Direct sun and local lights add restrained water glints; existing PCF shadows
reach the bed while indirect reflections stay independent of those shadows.
LOW and disabled probes use an ambient reflection fallback. This is the cheap
sky-reflection path, not dynamic scene SSR or screen-space refraction.

An 80-triangle disk renders at the unchanged native Y=0.0275 surface, including
the depth prepass. The original pond cylinder still builds into retained
ballistic geometry and emits its original collider. The analytic 1.1 m visual
basin affects colour only; swimming, movement, bullets and simulation water
depths do not change. A separate water material audit records that distinction.
Resources are prepared before map geometry selects replacement; shader/material
failure restores the native pond, and a failed quality reload retains valid
previous resources. `MW4_OLDWATER`/`MW4_NOWATER` select the old surface, and
`MW4_NOWIND` freezes ripple travel. Other maps remain on their native water path.

### Shared surface frame data

`frame_constants.*` now packs a 1,184-byte std140 uniform block using complete 16-byte slots:
camera/time, sun/ambient/fog, the shadow matrix/settings, twelve point lights,
the flashlight, nine sky SH coefficients with their gain/specular settings,
and four shadow-cascade matrices/atlas/split/blend fields. The first 768 bytes
retain the original offsets; the cascade extension begins at byte 768.
RGB point colours and SH coefficients expand to vec4 stride explicitly; static
layout assertions and headless packing checks guard the CPU/GLSL contract.
The GL driver reports each linked block's minimum size before it is bound.
One small orphaned buffer update feeds the opted-in surface programs per frame.

`frame_constants.glsl` keeps the individual-uniform declarations as its fallback.
Physical world, terrain, foliage/rocks and water opt in; legacy actor/viewmodel
programs keep their existing contract. Arbitrary `MW4_SCENEFS` sources without
the named block are left unchanged. Shader objects register/forget block use on
compile/destruction so recycled GL program IDs cannot keep a stale classification.
Initial allocation, missing entry points, block/link failure or `MW4_NOUBO=1`
select the original path. The original 768-byte checkpoint passed all 47 suites /
4,371 checks. Twenty-eight images
validate, including five pixel-identical default/uniform/recovery/custom-source
pairs. The full MEDIUM sweep is 69-82 FPS; Desert 11.50 ms GPU / p95 15.80 ms.
The same-binary sample adds 0.25/0.28 ms GPU at MEDIUM/HIGH and does not establish
a CPU speedup. Treat this as shared infrastructure. The full HIGH sample is
18.00 ms GPU; budget recovery remains open. See `images/graphics/frame-ubo/`.

The first GPU probe correctly selected the uniform fallback because an older
loader definition had used `GL_UNIFORM_BUFFER_SIZE` (0x8A2A) as the buffer target.
The target is now corrected to 0x8A11. All 51 manually declared numeric GL enums
were compared against the official Khronos core/extension headers with zero
remaining mismatches; the validation receipt is in the checkpoint folder.
This change uses GL 3.1 API block binding, supported by the fixed GL 3.3 target;
it does not use the newer GLSL `layout(binding=...)` syntax. See the
[Khronos API reference](https://wikis.khronos.org/opengl/GLAPI/glUniformBlockBinding)
and [standard block layout](https://registry.khronos.org/OpenGL/specs/gl/glspec31.pdf).

### Desert cascaded shadows

`cascaded_shadow_math.*` creates two/three/four overlapping camera slices on
MEDIUM/HIGH/ULTRA. Spherical fits keep radius independent of camera rotation;
light-space XY snaps to whole texels. A compact D16 atlas has 2048/1024 near/far
tiles on MEDIUM, adds another 1024 tile on HIGH, and uses 4096/2048/1024/1024 on
ULTRA. FBO allocation checks precision and falls back through D24 to the
existing single-map renderer. LOW and other maps keep the old camera fit/fade.

The Intel-safe original PCF kernel remains available. Atlas taps clamp within
tile boundaries and a bounded 12% overlap blends the two cascades. The final
overlap fades to sunlight. Matrix/depth bias uses bounded world-space offsets;
the normal kernel radius stays constant because several alternative GLSL
shapes produced blank frames on the target driver. A full atlas clear avoids
the submission stalls seen with separately cleared tiles.

`depth_mesh.*` builds additional position-only static shadow batches in 16-metre
cells before AO tessellation. Geometry and oriented triangle positions remain
unchanged. Conservative depth-interval culling sweeps actors/patches/plants away
from the sun to Desert's lowest receiver floor; horizon directions skip this
additional cull. Per-plant bounds include palm lean and shared wind. This floor
assumption is deliberately limited to Desert pending global-map validation.

CSM requires valid shared surface constants on this driver. `MW4_NOUBO` or an
automatic block/compiler fallback selects the working single-map path; legacy
actors retain individual cascade uniforms when surface blocks are valid.
`MW4_CSMFAILALLOC` tests actual failed texture/FBO allocation cleanup.
`MW4_NOCSM` selects the single-map control. Atlas payload is additional to the
retained fallback shadow texture, not total driver-resident memory.

The final code passes 47 suites / 4,381 checks (71 dedicated graphics checks).
Continuous capture now records multiple frames in one process/context with a
native camera CSV; validation checks frame correspondence and rejects blank PNGs.
Preset benchmarks refuse concurrent game instances and record both start/end
process lists. See [the CSM checkpoint](images/graphics/csm/README.md) for visual
evidence, measured costs and outstanding budget/rollout limits.

## Arsenal storage expansion

The playable roster remains append-only, with original IDs 0–26 and additional
brief IDs 27–76. Storage reserves 96 entries independently of which batches are
registered. Inventory and XP arrays use that capacity; attachment compatibility
and shop ownership use three explicit 32-bit words. No shift uses an entire
weapon ID as its shift count. Word boundaries 31/32 and 63/64 are tested.

Profile versions through 4 retain their original decimal `owned` low word.
When a batch grows the roster beyond 32, its version 5 or later profile adds
`owned_extra <middle> <high>`. Missing extra words, duplicates and overflows are
rejected. Explicit prior ownership stays intact; only newly introduced roster
entries are granted by migration. Older executables continue treating future
profile versions as read-only.

Protocol 42 carries the 96-entry upgrade table and `SHF2` shop handoff with three
ownership words. These bounded lines fit the existing datagram limit. The
protocol and roster-count handshake reject incompatible live builds. Capacity
work is under validation; it does not register unbuilt weapon models.

`build.ps1 -UsePch` optionally precompiles an output-local shim that includes
the original `game.h`, following the [GCC precompiled-header workflow](https://gcc.gnu.org/onlinedocs/gcc/Precompiled-Headers.html).
Only files that already include `game.h` first use it. Compiler/options/header
hashes and the PCH binary checksum guard reuse; object receipts include its
transitive dependencies. The ordinary build path remains available. A native
probe confirmed PCH consumption and identical object disassembly.


## Arsenal glass and uniform state

Arsenal geometry has opaque metal/polymer/rubber plus separately named glass.
Near world glass is queued and sorted after world sky/translucency; first-person
and preview glass use their actual magazine/optic transforms. This is tinted
Fresnel alpha, not refraction. `MW4_NOARSENALGLASS=1` disables it.

Scalar uniform values are cached by program, type, exact value and invalidation
epoch. Shader aliases share that program state. Public raw location access
invalidates all scalars because array writes can cover several locations; relink
and destruction reset ownership. Matrices remain uncached. Driver readbacks
exercise aliases, array tails and relinking; four cache-control captures have
identical pixels. `MW4_NOUNIFORMVALUECACHE=1` restores native writes.

The final arsenal checkpoint has roster 77, profile version 13 and protocol 44. The
roster-count handshake rejects older staged builds even when protocol matches.
All fifty additions compile and pass focused functional/native validation. The
complete 77-weapon build passes all 51 suites / 5,349 checks. GPU acceptance is
deferred; see the batch-10 evidence for the remaining visual/performance limits.
Pistol sights, slide rails and mounted optics belong to the moving action;
frame accessories retain frame sockets. Source grouping is shared across
first-person, world and Gunsmith render paths.

Atlas shadow comparison uses explicit base-level `textureLod` in `shadowCascade`.
Explicit lookup restores corrupt Desert output on the development driver,
consistent with undefined implicit derivatives through varying cascade-selection
branches. The single-map filter and PCF loop are
unchanged; see [recovery evidence](images/graphics/arsenal/csm-recovery/README.md).

Terrain and rock surface sampling receive explicit world-position derivatives
computed before varying layer branches. Medium/High may omit a secondary terrain
layer only when its maximum height contribution cannot enter the blend band.
`MW4_FULLTERRAINBLEND=1` restores both samples; Ultra always samples both.
Performance and matched-image acceptance for that optimization remain pending.

Tube-fed arsenal shotguns use individual ammunition commits, hidden idle shell
meshes and gun-local loading-port contacts. Pump actions move the fore-end;
Riptide keeps its vertical grip fixed and charges a separate action. Magazine upgrades
and blocking underbarrel grips are rejected. Local, bot, replay and remote fire
use the same sound-family selector. Arsenal rifles/SMGs eject on fire; pumps
eject once during the rack. Longview uses a short recessed box and a firing-hand
bolt cycle; its heavy casing ejects during that cycle. Native action meshes share
FP/world transforms.

Revolver cylinders remain in the magazine assembly but never detach or use the
box-magazine visibility path. One shared crane/spin transform supplies first-person
and world poses. The hammer is a separate action, and a held six-round loader
uses the sixth world-weapon slot during reload; the seventh local mesh slot
holds the independently posed cylinder crane. This stride is renderer dispatch,
not a network field. No extra network fields
are required; the existing reload phase, action fraction and shot serial drive
these cosmetic assemblies. Ammunition remains owned by the existing event machine.

The final specialty integration carries the firing weapon in throwable snapshots.
The host checks it against the authenticated equipped launcher and derives blast
rules from its own weapon profile; client damage, radius and velocity are bounded
by those rules. Flight state retains the weapon through switching, rejection
refunds and delayed blast/XP credit. Protocol 44 deliberately rejects older peers;
legacy 20-field fixture records retain the M320 fallback. Original M320 and RPG
blast behavior is preserved. Javelin and Quake have distinct speed, gravity,
arming distance and blast budgets.

Cyclone's cluster rotates around its authored axis. Its right-side ammo module
and Asterion's left-side cell withdraw laterally; Javelin's single projectile is
hidden at idle and loaded through the front. Asterion emits no cartridge cases;
its cyan pulse, tracer and startup-synthesized report are distinct from ballistic
weapons. Embedded `Indicators` are drawn as opaque emission, separately from
optic glass. `MW4_NOARSENALEMISSION=1` disables that lighting term. The viewmodel
shader uses the same bounded emission control; legacy shader fallback retains
colored inserts. Sixty final-batch native views and four emission/legacy controls
are reviewed. Actual firing serials include projectile weapons without changing
hitscan accuracy statistics; host launcher cooldowns are separate from the
ordinary throwable request throttle.

## Temperate tree authoring

`tools/gen-temperate-trees.py` builds two original metric pine variants using the
existing BMESH001 writer. It restores four pinned Poly Haven needle maps from
the committed source receipt, isolates the connected alpha island, and produces
BC3/BC5/BC1 maps with image fallbacks. Bark is a separate scanned opaque part.
Explicit three-level geometry preserves the first-LOD needle clusters while
reducing curved-card and branch detail; the far models retain about 14% of near
triangles. The converter's original connected-sprig path remains its default.

`VEG_TREE` is appended to the local visual instance kinds. It uses existing
wind, material loading, cell culling, shadow and distance-fade paths; no network
field changes. `MW4_TREECHECK=1` selects a metric review stage, and
`MW4_TREELOD=0..2` / `MW4_NOTREES=1` supply review/disable controls. Ordinary map
placement remains pending. The build passes all 51 suites / 5,351 checks with
55 native records reviewed, including a pixel-identical instancing fallback.
See [evidence and limits](images/graphics/temperate-pines/README.md).

`VEG_DEAD_TREE` adds a bare pine snag and spreading dead tree without changing
live pine selection. Both are original connected bark geometry, reuse the
scanned bark atlas, and share tree culling, distance/fade, wind and shadows.
`MW4_TREECHECK=dead` selects their isolated metric stage. The authored-LOD writer
declares bounds enclosing every LOD, while preserving the near mesh's metric
anchor and wind scale. [Evidence and remaining map work](images/graphics/dead-trees/README.md).

`VEG_BROADLEAF` adds two original scaffold/crown variants. The leaf atlas uses
pinned CC0 maps clipped by source UV coverage, with no source 3D positions or
normals imported. Authored cards anchor their photographed stems to the wood.
Middle LOD preserves all clusters; far LOD reduces card curvature, fine wood
and inner crossed cards while retaining the outer silhouette. Tree scaling
follows height so broad crowns retain their proportions. The existing pine and
dead-tree stage is rechecked. [Native evidence](images/graphics/broadleaf/README.md).

## Screen ambient occlusion

`screen_ao.*` evaluates view-space depth occlusion after opaque depth and before
world colour. Its RG16F targets carry AO and eye depth for bilateral filtering
and foreground rejection. Projection coefficients come from the active camera;
odd and scaled viewports map pixel centers into the rendered rectangle without
sampling unused borders. Shared world, terrain, rock and foliage shaders bind
the result on texture unit 9 and apply it to ambient/IBL only. Material micro-AO
remains; baked geometry AO relaxes only where screen AO contributes.

The pass is opt-in with `MW4_SSAO=1`, disabled by `MW4_NOSSAO=1`, and off on LOW.
Shader/target failure restores existing baked shading. Instanced geometry and
actors do not become depth occluders in this candidate. Independent Armory
preview rendering remains unaffected. Tier policy, failure controls, memory and
validation limits are documented in [the checkpoint](images/graphics/screen-ao/README.md).

## Display and Very Low resources

The saved display mode, F11 and Alt+Enter use one borderless/windowed transition
with normal/maximized placement restoration. `very_low` is separate from the
existing quality IDs. A live profile change reloads the six base materials,
releases scanned material/foliage/probe/AO resources and selects `basic_world.*`
for terrain/water. Existing geometry and physics remain authoritative. Ordinary
profiles restore their material resources without rebuilding the level.

`MW4_SETTINGS_CYCLE=1` exercises both directions and display keys on the owned
review window, checking collider bounds, health and every weapon ammunition
account. The separate upscale filter bounds its negative neighbour coefficient
to avoid division poles at midtone edges. [Controls and resource policy](DISPLAY_GRAPHICS_OPTIONS.md).
