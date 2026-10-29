# Credits and asset licences (audit)

Audit of everything shipped under `assets/` plus bundled source. Per-file provenance: `assets/sfx/LICENSES.txt`, `assets/pbr/LICENSES.txt`.

| Path | Content | Source | Licence | Attribution required |
|---|---|---|---|---|
| `assets/sfx/*.wav` (98 files) | recorded gun, reload, explosion, footstep and impact sounds | OpenGameArt, 15 sources: Free Firearm Sound Library, zer0_sol, Joaken, StarNinjas, BMacZero, number99, looneybits, Cokabear, ripple182, qubodup/Fantozzi, Thimras, HaelDB/bart/Clint Bellanger, Hazmat Harry, frances | CC0 | no (credited anyway) |
| `assets/pbr/*` | ground, asphalt, concrete, metal, wood, fabric textures | ambientCG: Ground079S, Asphalt026C, Concrete036, MetalPlates001, Planks023A, Fabric066 | CC0 1.0 | no |
| `assets/extraction/materials/*.jpg` | Blackwater concrete and corroded metal materials | Poly Haven: eye-candy.xyz, Amal Kumar; see `assets/extraction/LICENSES.txt` and `materials/sources.json` | CC0 1.0 | no |
| `assets/extraction/audio/*.wav` | Blackwater exploration, threat, boss and evacuation music | yd (Factory ambiance, Insistent), congusbongus (Ancient caverns), OpenGameArt; sources and file hashes in `assets/extraction/audio/sources.json`, terms in `LICENSES.txt` | CC0 1.0 | no |
| `src/stb_image.h` | image loader | Sean Barrett (nothings/stb) | public domain / MIT | no |
| `assets/brand/*` | Breach logo and icon | project original | project | n/a |
| `assets/operators/models/*.obj` | operator head and uniform anatomy | MakeHuman graphical assets, adapted for the game; see `assets/operators/ASSET_SOURCES.md` | CC0 1.0 | no |
| `assets/operators/textures/*_head.png` | operator surface textures | authored from the supplied operator reference; see `assets/operators/MATERIAL_PROMPTS.txt` | project artwork; third-party character likenesses | see source notes |
| `assets/faces.png`, `assets/operators/operators.png` | enemy face sheet, operator portraits | faces.png: emotion reference sheet (RAYAN NPC, per package README); operators.png: no provenance recorded | UNKNOWN | open item: confirm before a public release |
| other sounds | UI, hits, pickups, voices, music, remaining footsteps | synthesized at startup in `src/audio.cpp` | project | n/a |

## Audit result

- Every file in `assets/sfx` is covered by `assets/sfx/LICENSES.txt` (listed by sound group); it states all sources were checked as CC0 on the OpenGameArt page on 2026-10-25. That is a page check, not legal review, and sample content was verified by waveform statistics only.
- Open items: licence of `faces.png` (reference sheet owner) and provenance of `operators.png`. Names such as "Captain Price", "Soap", "Ghost", "Farah" and real firearm names (M4A1, AK47, Deagle, MP7, SPAS) are third-party marks; fine for a hobby build, review before any commercial release.
- The in-game Credits screen (plan I12) is not part of this change; this file is its source text.
