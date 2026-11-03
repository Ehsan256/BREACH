# BREACH

<!-- impeccable:product-schema 1 -->

## Platform

Native Windows desktop game (Win32 / C++ / OpenGL).

## Users

Shooter players browsing their collection and preparing weapons before a match or next respawn.

## Product Purpose

An integrated Armory makes collection, customization, and saved loadouts understandable and playable in the existing game.

## Operating Context

Mouse, keyboard, and existing controller navigation; main-menu and pause-menu access. Edits are saved for the next deployment or respawn. Browsing never issues ammunition.

## Capabilities and Constraints

- Preserve existing weapon access, XP, attachment/camo progression, and all saved classes. Confirmed by the user.
- Three initial loadouts, expandable storage; retain additional migrated legacy classes.
- Seven data-driven attachment slots; compatible configurations drive actual gameplay statistics.
- Independently owned cosmetics never change gameplay statistics.
- Keep WWII, Evolution, Extraction, Zombie shop, and networking policies intact.
- Reuse actual weapon geometry for interactive previews.
- Keep feature development on its branch. Verify graphical runs on a never-activated desktop.

## Brand Commitments

BREACH's existing military visual style. The user approved a fast category/card browser, weapon-focused Gunsmith, and loadouts along the bottom.

## Evidence on Hand

`src/menu.cpp`, `src/progression.*`, `src/models_weapons.cpp`, `src/viewmodel.cpp`, and the existing weapon and mode regression suites.

## Product Principles

1. Preserve player investment.
2. Present actual gameplay values and honest restrictions.
3. Keep persistent choices separate from live ammunition and action state.
4. Make the weapon the visual focus without slowing browsing.
