# Display and Very Low checkpoint — 2026-11-17

The settings menu exposes saved Windowed/Fullscreen and Very Low choices.
F11/Alt+Enter restore window placement, including maximized and popup startup
cases. The separate material profile retains original quality IDs and uses
smaller procedural textures, basic terrain/water shading, retained vegetation
geometry and 512px shadows. All 50 added weapons remain registered (77 total).

The archive contains 66 native records, including three rejected Medium cycle
views. These rejected images show coloured sharpening poles after switching
through 65% scale; matching older cycle captures did not prove visual validity.
The fix bounds the negative filter weight, keeping its denominator positive.
`fixed-cycle` Low/Medium/High/Ultra are the corrected native views, each with
five native assertions. Medium before/after cycling matches exactly with the
upscale pass forced in both runs; see `validation/upscale-fixed-comparison.json`.
Fort/oasis Very Low views also match their original basic-resolve images exactly.

The corrected build passes all 51 suites / 5,366 checks, plus 80 networking and
201 standalone zombie checks. Earlier focused checks pass 78 settings, 47 menu
and 94 graphics assertions. Native review adds five live assertions per cycle.

The pre-fix engine hashes remain in their capture manifests. The corrected
engine is `C9BC2F63A668136302139B5A449C29AD4AD6B38759A652BCABB923E2155D402D`.
Only `game_shaders.h` changes after the prior settings engine. Original/final
settings source snapshots and runtime-copy/asset receipts are under `validation`.
The frozen corrected runtime is `build_graphics_options_fixed`.

Visual review:

| Evidence | Verdict |
|---|---|
| `initial` | Very Low's simplified materials/vegetation are visible; ordinary Low retains detailed foliage. Lighting and cover remain readable. |
| `cycle`, `final-cycle`, `energy-cycle` Medium | Rejected: coloured edge/sky speckles. Preserved as diagnostics. |
| `cycle`, `final-cycle` Low | Clean restored ordinary Low; identical older/final pixels are source-consistency evidence only. |
| `energy-baseline` | Clean Asterion/world baseline before profile cycling. |
| `fixed-baseline`, `fixed-cycle` | No coloured poles, black scene or missing world; Low/Medium/High/Ultra restore ordinary materials with unchanged gameplay state. |
| `fixed-verylow` | Fort/oasis retain the same basic materials and exact pre-fix pixels. |
| `menu`, `final-menu-windowed`, `final-menu-fullscreen` | Final help explains display keys; labels and Very Low preset are legible. Earlier menu copy is historical. |
| `saved-modes` | Ordinary saved startup produces 1600×900 Windowed and 1920×1080 Fullscreen. Original private config bytes are restored. |
| `maps` / `sheets-maps` | The 27 default spawn views for IDs 0–26 load at Very Low. Pool Day (27) was omitted by the old capture-tool range; its coverage follows in the main-integration checkpoint. Coarse cover/materials are intentional. Several default poses face nearby walls; this is functional coverage, not full-map art acceptance. |
| `weapons`, `launcher`, `preview` | Representative rifle, shotgun, precision, LMG, pistol, rotary, launcher and energy poses retain geometry/held reload parts. Asterion Armory preview is intact with basic finishes. |

The native fixture checks collider signature, health, current weapon, grenades
and all 77 magazine/reserve accounts. It also verifies resource restoration
without a level rebuild and repeat-safe display keys. Six base-set upload
payloads are 6.00 MiB versus ordinary Low's 72.00 MiB; scanned material payload
accounting reaches zero in Very Low. These are not driver-resident VRAM figures.

GPU benchmarks remain deferred; no performance improvement is accepted from
fixed-step captures. This checkpoint does not complete the overall graphics
plan or promote the primary playable runtime. The separate main folder remains
untouched. Native capture manifests include arguments, environments, hashes and
logs; headless receipts are retained in `validation`.
