# Batch 04: Lumen, Badger, Wisp, Mastiff and Breach

Specs 16-20 reserve gameplay IDs 42-46. Source integration adds three SMGs and
two pump shotguns; the roster is 47, profile version 7, protocol 43 with matching
roster-count negotiation. A version-6 profile migration preserves all prior
ownership/XP and grants the newly introduced IDs.

All five have original named assemblies, socket transforms and three decreasing
LODs. [Five-view geometry sheets](../images/graphics/arsenal/batch04/geometry/)
use the same metre scale. Lumen's narrow wire stock, Badger's curved magazine,
Wisp's short raised optic bridge, Mastiff's long twin tubes and Breach's short
tactical pump give distinct primary silhouettes. In-game acceptance is pending.

Mastiff and Breach commit one shell at a time, hide the animated shell at idle,
use their actual underside loading ports and move the pump together with the
support hand. They reject detachable magazine and blocking foregrip attachments.
Badger and Rook accept foregrips; the other SMGs retain their authored support
contacts. Shared sound selection and casing ejection cover local/remote/bot paths.

The 47-weapon build passes 50 of 51 suites / 4,855 PASS lines; the sole failed
suite is the existing zombie T44 movement audit. All 80 network checks pass.
After reload-pose changes all 381 weapon checks pass again. Geometry passes
83 dedicated graphics checks, including all forty models currently authored.

[Native evidence](../images/graphics/arsenal/batch04/) contains 25 first-person,
15 world and 20 live-preview captures. All contact sheets were opened and
reviewed. Corrections supersede seven initial cases: `fire60/` replaces Wisp's
fire case, `shell-pose/` replaces four shotgun reload views, and `optic-fixed/`
replaces two shotgun optic previews. The original files remain as diagnostics.
The effective coverage is sixty cases, with binary/asset hashes per capture.

Wisp's original 90-frame fire capture exhausted its magazine and showed reload;
the 60-frame replacement shows live firing/casing ejection with ammunition left.
The new tool default uses that shorter fire interval. Shotgun reloads move the
stock away from the camera and bring the loading hand into view. The preview
fixture selects a compatible red dot when ACOG is unavailable, and logs the
actual optic ID. Full-size Wisp fire, Mastiff reload and Mastiff optic images
were opened in addition to the sheets.

GPU benchmarks are deferred at the user's request. The zombie failure, final
all-suite rerun and performance gate remain open. This batch is not accepted or
promoted yet.
