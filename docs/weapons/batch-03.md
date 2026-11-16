# Arsenal batch 03: build and validation in progress

Source IDs 37-41 register SMG-01 Piper, SMG-02 Mantis, SMG-03 Switchback,
SMG-04 Vesper and SMG-05 Rook. The 42-weapon build passes all 51 suites / 4,781 checks and 80 standalone
network checks. Native capture and performance acceptance remain in progress.

The five designs have 15 native LODs: straight compact Piper, wedge-shaped
Mantis, long-magazine Switchback, smooth Vesper with a smoked magazine window,
and broad reinforced Rook. Only Rook accepts a foregrip. Piper and Switchback
use iron sights; the other three have small authored optics. The magazine
window is a tinted surface with an opaque backing, not an internal mechanism.

All 45 authored rifle/SMG LODs pass 80 native graphics checks, including
winding, normals, scale, muzzle opening, connected assemblies and decreasing
LOD counts. A disconnected Rook stock/pad was corrected before this passing
run. Side/top/front/rear/three-quarter sheets use shared physical scale.

The renderer now draws actual named glass separately from opaque parts in
first-person, preview and near world models. This is a cheap Fresnel alpha
surface, without refraction or screen-space reflections. `MW4_NOARSENALGLASS=1`
provides the opaque fallback. World glass is sorted back-to-front and rendered
after the sky and other world translucency; depth writes are off and state is
restored. Lower world LODs omit glass.

The scalar uniform cache shares state between aliases of the same GL program;
raw array-location access invalidates cached scalars and relinking resets the
cache. Live driver readbacks cover aliases, array tails and relinking. Four
native view pairs are pixel-identical with `MW4_NOUNIFORMVALUECACHE=1`.
Matched two-map CPU submission improves by about 0.25 ms, while GPU/total wall
variation prevents attributing the full frame difference to caching.

The 37-weapon cache build reaches 79/76/63/64/63 FPS at 1080p Medium across
maps 0-4. Raw p95 remains 14.37-18.40 ms and p99 14.88-20.51 ms.
A full run has one zombie movement audit failure (4,712 passing checks); the
isolated zombie suite then passes 187 checks. Both results are retained.
The subsequent 42-weapon full run passes 4,781 checks and its standalone
network suite passes 80 checks. Earlier diagnostic failure evidence is retained.
The candidate is not yet accepted or promoted; captures and benchmarks continue.
