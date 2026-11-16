# Batch 10: Pilgrim, Javelin, Cyclone, Quake and Asterion

Specs 46-50 complete original source geometry for all fifty designs: 150 LODs,
named assemblies, shared materials, documented sockets and reversible authoring
coordinates. The final five are registered as IDs 72-76 and compile. Focused
functional checks, 60 native views and all 51 suites / 5,349 checks pass.
No GPU acceptance is implied.

[Five-view sheets](../images/graphics/arsenal/batch10/review/) use the same metre
scale. A [separate detail sheet](../images/graphics/arsenal/batch10/pilgrim-detail/)
shows Pilgrim's curved wooden grip, rounded strap and small front bead. Javelin
uses a long open outer tube, shoulder structure and large carry bridge. Cyclone
has a six-tube capped exterior cluster, broad housing and side feed module.
Quake has a short thick front, lower drum and separate support handle. Asterion
uses layered polygonal emitter rings, a side cell and recessed indicator housings.

Side and three-quarter sheets were opened. Rail supports were added where the
first heavy-weapon profiles showed a gap above their curved receivers. The
launcher cartridge is a separate animated part hidden at idle. Native firing
and reload captures validate the front loading track. Asterion's embedded
indicators, cyan fire/tracer/light and energy report are implemented.

## Whole-arsenal comparison

`tools/audit-arsenal-silhouettes.py` compares all 1,225 pairs in side and
three-quarter views at one metre scale. [Ranked results and pair sheet](../images/graphics/arsenal/all-pairs/)
support manual inspection; overlap numbers alone do not establish art acceptance.

The initial comparison exposed Mastiff/Undertow at 0.937 side overlap. Undertow
was revised with a lower receiver, thinner curved stock/pad, slimmer grip and
long smooth oval fore-end. Its grooves follow that curved surface. The revised
pair is 0.789 side / 0.760 three-quarter. The highest remaining side overlap is
Viper/Outrider at 0.834; their barrel length, hammer, upper profile and furniture
remain distinguishable. The closest-pair sheet was opened and reviewed.

The [Undertow revision](../images/graphics/arsenal/batch10/undertow-revision/)
supersedes its earlier batch-05 geometry sheet. Source now registers all fifty
additions / 77 total weapons; the last five pass focused and native checks. The
72-weapon checkpoint passes all 51 suites / 5,265 checks plus 80 networking and
201 standalone zombie checks. Remaining graphics phases and deferred GPU
acceptance stay open.

## Final gameplay candidate

| ID | Weapon | Feed | Capacity | RPM | Reload base |
|---|---|---|---:|---:|---:|
| 72 | Pilgrim | Attached cylinder | 6 | 195 | 2.85 s |
| 73 | Javelin | Front-loaded projectile | 1 | 30 | 3.80 s |
| 74 | Cyclone | Right-side module | 160 | 1100 | 6.40 s |
| 75 | Quake | Lower drum | 6 | 100 | 4.50 s |
| 76 | Asterion | Left-side energy cell | 30 | 360 | 3.20 s |

Pilgrim reuses the articulated cylinder/hammer/loader family. Cyclone's front
cluster rotates while its feed module remains independently handled. Asterion
uses cyan fire/tracer/light, no casing, embedded emission and an original
synthesized energy report. Javelin and Quake have separate ballistic and blast
profiles; source weapon identity is retained through authenticated network
flight, exact ammunition refunds and delayed blast credit. Protocol is 44;
profile version 13 migrates the preceding 72-weapon roster. Outgoing revolver
holsters now retain the crane pose.

## Functional and native validation

The final focused run passes 575 weapon, 501 hand, 182 Armory, 96 profile,
84 graphics, 36 combat-reaction and 485 experience checks. All 67 LAN checks pass,
including authenticated launcher identity, original-weapon ammunition refunds,
delayed credit, actual remote firing serials and independent launcher/hand-grenade
cooldowns. Actual firing serials include projectiles without changing hitscan
accuracy statistics; Practice still counts one hit per shot across blast victims.

All 25 [first-person](../images/graphics/arsenal/batch10/medium/), 15
[world](../images/graphics/arsenal/batch10/world/) and 20
[Armory](../images/graphics/arsenal/batch10/preview/) views were opened as pose
sheets. Javelin and Asterion reload views were additionally inspected at full
size. Four control captures cover emission-off and legacy-weapon-shader paths.
The emission comparisons retain localized pixel changes in FP and preview.
[Five-view LOD sheets](../images/graphics/arsenal/batch10/final-models/) use shared
batch bounds, correcting the cropped high-resolution review framing. The
[whole-arsenal pair audit](../images/graphics/arsenal/batch10/final-pairs/) again
compares all 1,225 pairs.

The first complete run fails one stale PvP protocol assertion (43 instead of the
deliberate 44); all 80 standalone networking and 201 zombie checks pass. The
corrected build recompiles only `pvp_test.o`; all other compiled object hashes
match the native-reviewed build. Both source snapshots, mapped PE proofs,
object receipts and the failed run remain in
[validation](../images/graphics/arsenal/batch10/validation/). The corrected full
run passes all 51 suites / 5,349 checks, all 80 standalone networking checks and
201 standalone zombie checks.

The auxiliary offline audio harness validates the two new reports but retains
one existing `air_rumble` duration flag. The 72-weapon audio source reproduces
the same flag; both logs are preserved. This auxiliary issue remains open for
the combat FX/audio pass. GPU benchmarks remain deferred at the user's request;
continuous motion/performance acceptance and the remaining graphics phases stay
open. The primary runtime and separate main folder are untouched.

The subsequent [rumble-tail correction](../images/graphics/audio-tail-fix/README.md)
resolves that auxiliary duration flag. The complete offline audio harness then
reports zero flagged items, and all 36 combat-reaction checks pass.
