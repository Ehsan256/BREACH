---
name: BREACH native interface
description: Existing military presentation extended to the Armory and Gunsmith
colors:
  ink: "rgb(95% 94% 89%)"
  dim: "rgb(65% 72% 69%)"
  amber: "rgb(95% 62% 24%)"
  green: "rgb(49% 86% 59%)"
  red: "rgb(98% 56% 46%)"
  panel: "rgb(4.5% 6.4% 6%)"
  background: "rgb(1.9% 2.8% 2.6%)"
typography:
  display:
    fontFamily: Bahnschrift
  body:
    fontFamily: Bahnschrift
rounded:
  control: "0px"
spacing:
  gutter: "12px"
  margin: "24px"
---

# BREACH design system

Current flow: [front-end and loadout redesign](docs/MENU_REDESIGN_2026_11.md).
Loadouts now starts with a kit overview; management is a separate screen.
Customization uses explicit click selection and a single Save Changes action.
Hover and keyboard focus must never change a candidate or a saved item.

## Overview

Preserve the user-confirmed military visual style of the existing native game.
Dark green-charcoal surfaces, warm amber actions, squared controls, and actual
weapon geometry establish the identity. Armory is a task-oriented interface:
the selected weapon and readable configuration take priority.

## Colors

The frontmatter records the actual floating-point colors in `src/armory_ui.cpp`.
Ink is primary text; dim is secondary information. Amber identifies focus,
restrictions, and pending work; green identifies ownership/equipped states and
beneficial stat changes; red identifies adverse changes. Every status also has
words or signed numeric values.

## Typography

Reuse the native Bahnschrift font atlases: 72-pixel display and 30-pixel body
sources. Armory roles use explicit atlas scales: `.49` for the main heading,
`.62` for selected weapon titles, and approximately `.39–.48` for labels and
data, multiplied by the shared UI scale. Labels are uppercase ASCII. Long
single-line labels ellipsize within their own rectangles; explanatory text wraps.

## Layout

`armory::uiLayout()` in `src/armory_ui.h` defines the common drawing/hit-test
geometry. The layout is based on 1280×720 and scales to the available client
area. A left category/slot rail, central card grid or weapon preview, right
details column, and bottom loadout strip remain consistent across screens.
Collection and candidate lists page to fit. Tested target sizes are 1280×720,
1920×1080, and 1024×768.

Interactive Armory content uses client coordinates at HUD scale/opacity 1.
Gameplay HUD preferences must never offset visible controls from their targets.

## Elevation & Depth

Use opaque tonal panels and quiet one-pixel divisions. The model's material
lighting supplies depth. Preview rendering uses a separate cached framebuffer
and studio camera; the live world does not become the preview background.

## Shapes

Controls and cards have square corners. Selection and focus use narrow outlines
and tonal fills. No new decorative emblem or imported artwork is required.

## Components

- Main navigation pairs a left-hand destination list with contextual help and
  the current match setup. Retain the live battlefield behind the menu.
- Settings have six sections, a scrollable row list and a separate help column.
  `MenuLayout` shares physical-coordinate targets between drawing and input.
- Back and Deploy are pinned outside the scrolling body. Focus is amber with
  dark text; disabled options remain legible and explain their restrictions.
- Menu text and hit targets are independent of the gameplay HUD scale.

- Weapon cards show the existing model thumbnail, ownership, restrictions,
  equipped status, XP, and skin information.
- All seven slot selectors remain discoverable; unsupported choices are labeled.
- The candidate list permits inspection of locked items and explains requirements.
- The stat column compares the draft with the candidate using actual values.
- Rename is a bounded draft editor; cancel discards typing. Reset/delete use
  a focused confirmation. Failed saves retain a visible retry action.
- Mouse, keyboard, and controller actions share `UiControl` rectangles.
  Preview drag/zoom has independent state and changes neither weapon nor camera.

## Do's and Don'ts

- Keep visible ownership, compatibility, saved drafts, and deployed state distinct.
- Reuse actual weapon meshes and the shared assembly path across preview and play.
- Derive displayed combat values from gameplay helpers; never invent progress bars.
- Preserve the established font, colors, and mode-specific restrictions.
- Do not issue ammunition, save a candidate, or change the live build while browsing.

Asset provenance: weapon geometry is engine-authored in `src/models_weapons.cpp`,
`src/models_signature.cpp`, and `src/models_world_war.cpp`; skins use the existing
generated textures in `src/camo_gen.cpp`. Armory adds no external raster assets.

Finish review: 27 isolated-desktop captures passed visual review across 1280x720,
1920x1080, and 1024x768. Caption/control overlap and clipped fixed labels found in
the first review were corrected and rechecked. See `ARMORY_SURFACE.md` for the
verification record and documented native-renderer limits.
