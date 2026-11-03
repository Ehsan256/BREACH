# Armory surface brief

Mode: Operate. Native main-menu/pause-menu extension of BREACH's existing Arsenal.

## Direction contract

**THESIS:** Inspect a collection, understand a build, and save the next deployment in one continuous workflow. Weapon presentation leads; numeric changes are readable and truthful.

**OWN-WORLD:** Inherit BREACH's dark desaturated green/charcoal panels, warm amber action accent, crisp light text, native condensed headings, and squared controls. Solid surfaces and quiet dividers; status always has a text label.

**STORY:** Browse categories and visible locked entries, open Gunsmith, compare stock/candidate values, then equip a primary or secondary in a named loadout. Selection and activation are distinct.

**FIRST VIEWPORT:** Category rail left; readable actual-model cards center; selected weapon details and action right. Gunsmith swaps the center for a dominant rotatable model, with seven compact slot selectors and numeric stat deltas nearby. Persistent loadout strip below; clear back and save status above.

**FORM:** User-confirmed extension of the existing Arsenal, code-led. No new visual-world selection. Keyboard focus and mouse use identical rectangles. Preview orbit/zoom never changes the live player camera. Subtle selection feedback respects reduced effects settings.

**FINISH:** unreviewed and undocumented is unfinished; this build ends with the finish review, the verdict, DESIGN.md, and every shipping raster carrying its provenance.

## Verification

Inspect 1280x720, 1920x1080, and a compact 4:3 layout, including collection, Gunsmith, cosmetics, rename, locked options, and pause return. Use the separate Win32 desktop. Reuse existing/generated engine models and camo materials; no new external artwork required.

Final visual verdict: **PASS**. Reviewed all 27 captures at 1280x720, 1920x1080,
and 1024x768, including full-size checks of the repaired cosmetic caption,
preview-reset control, reload label, and rename keyboard. Collection, build
comparison, skins, charms, locked choices, rename, save failure/retry, and pause
return retain distinct readable controls. The taller 4:3 layout shows more
collection/candidate rows rather than stretching the weapon.

Each resolution passed 150 preview checks (including GPU), 190 UI checks,
and 73 graphical-flow checks on Intel UHD Graphics 730 / OpenGL 3.3. Captures
and contact sheets are in `build_armory/graphics_validation/`; the desktop was
never activated. Saved profiles and all live ammunition/camera values remained
unchanged by rendering. The fixture deliberately uses read-only storage for its
save-failure scene; persistence success/recovery is covered by the data suite.

Rendering limits remain explicit: sticker data has no decal renderer; internal
ammunition and internal-magazine changes do not invent external geometry.
