# Arsenal batch 01: validation in progress

**Open regression:** later Desert scene captures are corrupt with CSM enabled
in these PBR arsenal candidates. The earlier frozen CSM/legacy-rifle runtime
and the newer single-shadow control render correctly. Desert timing rows are
retained as diagnostic data, not performance acceptance. No affected runtime
has been promoted. A separate fallback prewarming crash was traced to a
five-entry material table and corrected with shared finish definitions;
forced-shader-failure and explicit-legacy poses are now pixel-identical.


Five additional fictional rifles occupy append-only IDs 27–31. The original
27 weapons retain their IDs. This batch is implemented, but final visual and
performance acceptance is still open. It does not complete the 50-weapon brief.

| ID | Weapon | Distinguishing geometry | LOD0 / LOD1 / LOD2 triangles |
|---|---|---|---|
| 27 | AR-01 Vanguard | Conventional receiver, open handguard, solid stock | 15,880 / 5,670 / 1,448 |
| 28 | AR-02 Morrow | Slim body, open skeleton stock, iron sights | 15,028 / 5,368 / 1,496 |
| 29 | AR-03 Bastion | Reinforced receiver, broad solid stock and front collars | 16,776 / 6,238 / 1,536 |
| 30 | AR-04 Kestrel | Bullpup body and rear magazine | 15,820 / 5,640 / 1,352 |
| 31 | AR-05 Sable | Curved magazine, spine stock and slanted handguard ribs | 17,032 / 6,246 / 1,772 |

Canonical geometry is authored in `src/models_arsenal_rifles.cpp`, with a shared
rail optic in `src/models_weapons.cpp`. Every LOD retains named major assemblies,
an open muzzle and detachable magazine. All designs and the ten shared material
finishes are original CC0 work. No external firearm models are used.

The native model convention is metres, +Y up, muzzle −Z. Packaged authoring
exports use +X forward, +Z up and the primary grip as origin; metadata records
the reversible rotation, translation and animation pivots. Native runtime poses
retain their calibrated origin. OBJ exports are review/authoring assets; the
runtime builds the canonical geometry directly.

The physical weapon path uses the same GGX kernel as world materials, sRGB
colour textures, tangent normal maps and packed AO/roughness/metallic maps.
BC1/BC5 mip chains have image fallbacks. LOW selects 128-square maps; other
tiers use 256-square maps. Missing shader or finish resources retain the legacy
procedural path. `MW4_NOWEAPONPBR=1` selects that path explicitly.
Third-person rifles share world shadowing, fog and sky ambient. LOD thresholds
are 12 and 30 metres; `MW4_NOARSENALLOD=1` retains near geometry for comparison.

Validation after the main merge and storage migration passed all 51 suites /
4,620 checks, plus 80 standalone networking checks.
Additional checks cover reload ammunition conservation, firing and damage,
hand contacts, slot 31 upgrades and profile migration. Versions 1–3 profiles
gain the new rifles while preserving prior ownership and XP; explicit ownership
in a current profile is preserved. Protocol 42 combines main's Hunt catalog,
the arsenal, 96-entry upgrade tables and three-word shop ownership, with a
matching roster-count handshake.

Two defects found during review were corrected: new rifles initially lacked
reload tracks, and the world weapon shader initially selected a fallback that
disabled shared frame data and cascaded shadows. Initial images and benchmark
logs remain diagnostic evidence, not accepted full-feature measurements.
The final 1080p sweep reached 60–76 FPS on MEDIUM; Desert averages 16.62 ms
(12.34 ms GPU), Tower 16.44 ms (12.72 ms GPU). Margin is small and slower-frame
budgets remain open. HIGH Tower is still 17.41 ms GPU. The no-op uniform-call
guard is pixel-identical but showed no clear speedup and is optional. Owned-name
uniform lookup and finite-radius lighting are pixel-identical in their native
comparisons. Tier light caps are 2/4/6/12, with transient lights taking priority.

Twenty preview/cosmetic captures pass live GL state checks. Corrected reload and
side-facing world smoke captures validate; the final complete capture set and
fallback comparisons are being collected. Extraction supply compatibility is
tracked separately. Forty-five additions remain beyond this first batch; the
second five rifle models now have native geometry checks. Unfinished graphics
phases remain open in `../GRAPHICS_OVERHAUL_PLAN.md`.
