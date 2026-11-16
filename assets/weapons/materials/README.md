# Shared arsenal finishes

Ten original, seamless 256-square surface finishes, authored by the BREACH
contributors and released under CC0. These are prepared assets; runtime binding
and acceptance are tracked in `docs/GRAPHICS_OVERHAUL_PLAN.md`.

Run `python tools/bake-arsenal-materials.py` from the repository root. Each set
contains sRGB color detail, a linear OpenGL +Y normal, and linear ORM
(R occlusion, G roughness, B metallic). Color maps multiply the part's authored
vertex tint; they deliberately carry no logos or baked lighting. Shared maps
preserve consistent texel density across a finish. Mesh UVs orient wood grain
and brushed detail.

BC1 color/ORM and BC5 normals contain full mip chains. Color mips are averaged
in linear light and normal mips are normalized. DDS rows are flipped for direct
OpenGL upload; JPEG/PNG fallbacks keep top-down image rows. Per-image checksums,
roughness means and metallic values appear in `sources.json`; each folder
contains a licence.

One compressed set occupies 174,816 texture payload bytes including mips. Ten
sets occupy about 1.67 MiB if all are resident. This is texture payload size,
not a driver-reported VRAM measurement. Only finishes actually used should be
loaded; far weapons share the same maps and reduce geometry instead.
