# Batch 09: Outrider, Palisade, Outlaw, Sundown and Kingsnake

Specs 41-45 have original source models, three LODs, named assemblies and sockets.
They are registered in source as candidate IDs 67-71; the build passes focused checks, and native
validation is pending. All fifty authored models passed the preceding 84-check
graphics suite. [Five-view geometry sheets](../images/graphics/arsenal/batch09/review/)
use one 900-pixel/metre scale, with native source hashes and LOD overlap recorded.

Outrider uses a rounded upper and wooden grip panels with an external hammer.
Palisade has the longest slide, a deep sculpted dust cover, flared magazine base
and compact mounted optic. Outlaw has a long round barrel and traditional grip.
Sundown shortens the barrel and uses a compact rubber grip with stronger cylinder
flutes. Kingsnake has the longest heavy polygonal front, broad frame and large grip.

The cylinder shells use real fluted exterior geometry; shallow chamber markings
are cosmetic face details. No internal action is modelled. Cylinder and hammer
assemblies remain separate for later pose integration. Pistol sight plates now
reach their reserved optic mounts, including the earlier four pistols.

Side and three-quarter sheets were opened. Review corrected rear sight/hammer
contacts, excessive front-sight height, cylinder proportions and gaps in the
rear frame/underlug. The final side sheet was opened again after those fixes.
The native bounds check alone did not catch every internal gap within a named
part; manual inspection remains required.

Geometry production is complete for this batch. Hand contacts, cylinder/slide
and reload presentation are implemented in source; the build passes 534 weapon, 471 hand, 181 Armory, 94 profile and 84 graphics
checks. Native captures, the quiet full suite and GPU acceptance remain open. The preceding 67-weapon build
passes all 51 suites / 5,175 checks, 80 networking checks and 201 standalone
zombie checks. GPU benchmarks remain deferred at the user's request.

## Gameplay candidate

| ID | Weapon | Capacity | RPM | Reload base |
|---|---|---:|---:|---:|
| 67 | Outrider | 10 | 300 | 1.90 s |
| 68 | Palisade | 14 | 330 | 2.05 s |
| 69 | Outlaw | 6 | 180 | 2.95 s |
| 70 | Sundown | 6 | 240 | 2.65 s |
| 71 | Kingsnake | 6 | 135 | 3.65 s |

Palisade uses its authored compact stock optic. Revolvers retain their cylinders,
swing them clear on a crane during reload and rotate them during firing. Their
hammers are separate moving parts. A held six-round speedloader appears only
while loading; spent cases leave during opening. Fixed cylinder capacities and
compact optics preserve their customization zones. Profile version 12 migrates
the 67-weapon roster without changing existing ownership or XP.

The initial focused run retained three spent-case failures. The inherited
Marshal profile requests an opening sound instead of emitting `RE_MAG_CLEAR`,
which the ejection path needs. A dedicated new-revolver profile now emits that
event after the cylinder opens, and all three reloads eject exactly their spent
cases while retaining the cylinder and conserving ammunition. Both runs are
retained in [validation](../images/graphics/arsenal/batch09/validation/).

## Native pose correction in progress

Three initial Outlaw views in [crane-before](../images/graphics/arsenal/batch09/crane-before/)
showed the open cylinder without a visible connection to its frame. They are
diagnostic evidence. Source now adds a fixed hinge bracket, a separately posed
`Cylinder_Crane` arm and rear shallow chamber markings. Cylinder spin is
independent of the arm; extra checks verify the hinge stays fixed. The corrected build and exports pass 540 weapon, 471 hand, 84 graphics and
136 Hunt world checks. Three corrected Outlaw views in
[medium-crane](../images/graphics/arsenal/batch09/medium-crane/) are reviewed; the
remaining native views and quiet full suite are complete. The updated
[model sheets](../images/graphics/arsenal/batch09/crane-models/) preserve the
side/three-quarter designs and closed crane connection across all three LODs. Outgoing holster snapshots still
need to retain this new crane assembly during the final integration pass.

## Corrected native and full-suite validation

All 25 first-person, 15 world and 20 Gunsmith views are reviewed and archived in
[medium-crane](../images/graphics/arsenal/batch09/medium-crane/),
[world](../images/graphics/arsenal/batch09/world/) and
[preview](../images/graphics/arsenal/batch09/preview/). The corrected runtime keeps
the crane attached, exposes rear chamber markings and retains loader hand contact.
The frozen 72-weapon build passes all 51 suites / 5,265 checks, 80 standalone
networking checks and 201 standalone zombie checks. GPU acceptance remains
deferred. The outgoing-holster crane snapshot fix is included in the next source
candidate and awaits its final integration validation.
