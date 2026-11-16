# Armory and Gunsmith

## Architecture

The Armory extends the native weapon, progression, menu, and rendering systems.

| Layer | Source | Responsibility |
|---|---|---|
| Base weapons | `src/game.h`, `src/weapon_roster.h` | Existing weapon identities and base gameplay values |
| Catalog and rules | `src/armory.h`, `src/armory.cpp` | Categories, attachment definitions, compatibility, effective statistics, ownership, and loadout operations |
| Player persistence | `src/progression.h`, `src/progression.cpp` | Career/weapon XP and persistent inventory |
| Live configuration | `src/armory_game.cpp`, `WeaponState` | Validated per-life configuration, distinct from saved edits and remaining ammunition |
| Native interface | `src/armory_ui.h`, `src/armory_ui.cpp` | Browsing, Gunsmith, cosmetics, loadout editing, and temporary interaction state |
| Rendering | `src/armory_preview.cpp`, `src/viewmodel.cpp`, `src/weapon_presentation.cpp` | Actual weapon assembly and independent preview camera |
| Networking | `src/armory_net.cpp`, `src/net.cpp`, `src/game_net.cpp` | Bounded configuration IDs and sender-specific validation/presentation |

`WeaponConfig` contains a base weapon ID, one stable attachment ID per slot,
skin, charm, and reserved sticker selections. `Loadout` combines two builds,
melee, grenade, and perk choices. `Inventory` stores independent ownership and
named loadouts. UI navigation, orbit, zoom, and drafts belong to UI state.

`armory::resolve()` and `armory::resolveWeapon()` derive build statistics from
the existing weapon definitions and structured attachment effects. Cosmetic IDs
are excluded from that calculation. Mode, upgrade, and situational combat
bonuses remain separate from the base build comparison.

Loadout edits are for the next deployment or respawn. Previewing, switching
weapons, and receiving appearance updates must not grant ammunition. WWII
faction arsenals, Evolution stages, and Extraction's finite ammunition rules
take precedence over ordinary loadouts.

Saving a primary or secondary activates that named loadout for the next spawn.
The Armory collection number-key buttons assign the selected weapon to 1–9 or 0; an
existing assignment swaps places. The default 0 assignment is RPG. These
bindings apply immediately, persist in the optional profile-v3 `wk` record,
and determine the normal wheel order. Unassigned weapons remain in the X menu.
The live weapon assembly uses saved skin, charm and attachment configuration,
including moving magazines and action parts.

Extraction deploys the selected primary with saved optics and cosmetics, strips
other attachment effects, and lets its existing supply ledger issue ammunition.
Loadouts configure weapons within the existing accessible arsenal; they do not
introduce an exclusive two-weapon inventory. **LEGACY START** uses the weapon
selected in match setup instead of a saved loadout.

## Controls and workflow

- Open **ARMORY** from the main menu or pause menu. Select a loadout in the
  bottom strip, then a category and weapon card.
- **OPEN GUNSMITH** / `F` opens the selected weapon; choose a slot and candidate,
  then **USE IN DRAFT** to update the draft. **SAVE AS PRIMARY** / `1` or
  **SAVE AS SECONDARY** / `2` commits that draft to the selected loadout. **ACTIVATE** selects the loadout
  for the next spawn. Merely inspecting a candidate does not save it.
- Drag the preview to orbit; wheel over it to zoom. `I/J/K/L` rotate,
  `+/-` zoom, and `R` resets the view. `Q/E` change category or Gunsmith tab.
- Arrow keys or the controller D-pad move focus; Enter / controller A activates.
  Tab cycles controls; Page Up/Down pages the collection or candidate list.
- Escape / controller B cancels an editor first, then returns from Gunsmith to
  collection, then to the originating menu. Leaving pause clears gameplay input.
- Create, rename, duplicate, reset/delete, and activate use the bottom controls.
  Rename uses an ASCII draft and offers an on-screen keyboard for controller use.
- The bottom **PRIMARY** and **SECONDARY** shortcuts open the corresponding
  saved build for editing.

The displayed stats are build values before situational wave/perk bonuses.
Damage is per bullet/pellet, range is the hitscan limit, spread is in degrees,
and empty reload includes the actual weapon-specific charge/shell phases.
Movement/recoil are multipliers; skins and charms change none of these values.

## Add a weapon

1. Append an ID in `src/weapon_roster.h`; never reorder save/network identities.
2. Add the actual base definition to `WEAPONS` in `src/game.h`, including
   damage, cadence, capacity, spread, reload, falloff, and hit multipliers.
3. Extend the existing model, animation, sound, and mode-specific weapon
   integration as described in `docs/signature-weapons.md` where applicable.
4. Add `WeaponMeta` in the Armory catalog with category, collection, and
   operator eligibility. Use the base definition's name rather than a second
   display-name table.
5. Explicitly opt the weapon into compatible attachment masks. Review its
   assembly sockets, moving parts, and preview bounds.
6. Add stock/configured gameplay and compatibility coverage. Do not expand
   Extraction's separate ammunition roster automatically.

## Add an attachment

1. Append an `AttachmentId`; zero always means the weapon's stock part.
2. Add an `AttachmentDef`: slot, label, description, weapon mask, XP requirement,
   and typed `Effects`. Set optic/suppression properties only when relevant.
3. Use multiplicative effects for gameplay tradeoffs. A multiplier of one is
   neutral. Keep cosmetic information out of the effects.
4. Add or reuse its shared weapon-assembly geometry. Internal ammunition mods
   need no external mesh; external parts must appear in gameplay and preview.
5. Extend wire encoding if the new ID exceeds its current bounded range.
   Unknown or wrong-slot IDs must be rejected or normalized at input boundaries.
6. Verify actual firing, reload commits, movement/handling, stat comparison,
   ownership, and remote presentation—not only the menu label.

To add a slot, append its slot identity, extend the fixed configuration fields
and their persistence/network schema, and provide compatibility and assembly
rules. The UI consumes the catalog rather than weapon-name conditionals.

## Add a skin or cosmetic

Weapon camos use the existing generated-material cache in `src/camo_gen.cpp`
and names/unlock rules in `src/progression.cpp`. Append IDs without changing
existing meanings. Extend validated ranges, persistence, and network bounds
together when the catalog grows.

Grant ownership through `armory::grantSkin(inventory, weapon, skin)` or the
corresponding charm/sticker grant, independently of weapon ownership. Select
the cosmetic in a `WeaponConfig`, normalize it against the inventory, and save
the profile. Cosmetic grants never add attachment effects or unlock the base
weapon. Sticker slots are reserved data; they do not imply a decal renderer.

## Saving and migration

Inventory and loadouts are part of `profile.dat` beside the executable, using
`BREACHPROF 2`. The record retains career statistics, weapon XP, challenges,
identity cosmetics, and the five legacy class records. New inventory records
store owned item IDs and the full configurations of named loadouts.

Version-1 profiles migrate on read. Three loadout slots are created initially;
used fourth/fifth legacy classes and their active selection are retained. The
first successful migration save preserves the original as `profile.dat.v1.bak`.
XP unlocks add ownership and never revoke independently granted items.

Saves are checksummed, flushed to a temporary file, and replaced atomically.
`profile.dat.bak` retains the previous valid record. Malformed/truncated input
recovers from that backup, then defaults if neither record is usable. A profile
from an unsupported future version is opened read-only rather than overwritten.
Test/screenshot sessions also keep profile saving disabled.

Committed loadout edits save explicitly. A failed save remains visible and can
be retried. Names use the existing bounded ASCII font/input model. Storage
supports up to twelve loadouts; increasing the bound requires reviewing the
parser and layout limits together.

Older pre-Armory executables do not understand version-2 inventory fields;
their writers cannot preserve those fields. Keep the current executable with
its profile, or use the preserved version-1 backup when deliberately reverting.

## Verification

Final focused Armory result: **477 checks passed**: 51 inventory/persistence,
58 deployed-gameplay, 190 UI, 33 build-network, and 145 CPU assembly checks.
The full regression run passed **21/21 suites**; map validation passed across
all **25 maps**, including WWII, with **304 logged map/ladder checks** (292 main
checks plus 12 ladder checks) and **140 ballistic-cover checks**.
All **nine dedicated network suites** listed below also passed on the final
linked build; `build_armory/regression-results.json` records all twelve successful
test commands, with per-command logs beside it.
The graphical fixture passed **27/27 captures**, with 150 preview checks
(including GPU), 190 UI checks, and 73 graphical-flow checks at each resolution.
All captures were visually reviewed. Hardware: Intel UHD Graphics 730, OpenGL
3.3, at 1280x720, 1920x1080, and 1024x768.

`Breach.exe --armory-test --mute` runs the Armory integration checks.
`Breach.exe --alltests --mute` includes the Armory alongside the existing mode,
weapon, progression, networking, and map-experience regression suites.

The private validation runner is `build_armory/run_checks.ps1`; it also runs
`--maptest`, `--nettest`, `--pvp-nettest`, `--extraction-nettest`,
`--evolution-nettest`, `--ww2-nettest`, `--lan-overhaul-test`,
`--air-support-nettest`, `--pvp-drone-nettest`, and `--pvp-social-nettest`.
It checks flag names against the headless dispatcher before launching and keeps
separate `*-final.log` files. The graphical runner is
`build_armory/graphics_validation/run_graphics.py`.

Coverage includes independent ownership grants, all five migrated legacy
classes, corrupt/future-version saves, reload commits and cancellation, actual
mode-to-mode deployment, delayed-kill XP, Extraction's first and repeated
authoritative snapshots, sender/life/epoch rejection, UI navigation and save
failure, mesh partition area, GPU cache reuse, and live-ammunition/camera isolation.

Use an isolated profile directory for manual checks. Verify a build at spawn,
firing and reloading, skin changes, save/restart recovery, and pause-menu
return. Graphical automation uses the separate never-activated Win32 desktop.

Local progression files are recoverable game saves, not authenticated online
entitlements. Network compatibility validation does not turn the existing
client-reported firearm hit system into full server-side ballistic simulation.

## Installed build

The verified build is installed at
`C:\Users\CNE\mw4-opengl-improvements\build\Breach.exe` (`MW4.exe` remains an alias).
Open **ARMORY** from the main or pause menu. Installation replaced only the four
runtime binaries and verified identical SHA256 hashes; the three existing
profile/settings files retained their original hashes.

- Binary backup: `build\backup-before-armory-20261102-212207` in that installation.
- Install receipt: `build_armory/install-receipt.json` in this worktree.
- Engine SHA256: `DE3C99491FEA54B35A44ED119C85AECA8B2B14F341F74C762809BEB16628E59D`.
- Source branch: `feature/armory-inventory`; `main` remains at `8ada16d`.
- Multiplayer peers must use matching current protocol builds.

## Rendering and compatibility limits

- Stock and customized previews reuse engine weapon meshes, moving parts,
  materials, attachment sockets, and the shared first-person/remote assembly.
  The cached framebuffer redraws only when build, orbit, zoom, or size changes.
- Internal ammunition and tube/internal-magazine upgrades have no decorative
  external model. Sticker IDs are reserved for a future decal renderer.
- WWII weapons remain faction-only with stock appearance; fixed signature and
  sniper optics retain their authored compatibility. Operator-signature access
  remains separate from cosmetic ownership.
- This native ASCII HUD does not add Unicode/IME input or screen-reader semantics.
- Protocol 20 transmits only compact active-build IDs, including firing identity
  in hit reports and kill confirmations. Delayed launcher kills retain their
  firing-weapon XP; grenade and air-support kills do not award held-weapon XP.
  Health resolution remains host-owned; client-reported firearm
  hits receive compatibility, life/epoch, sender, and damage-bound validation.
- Physical two-computer LAN sessions and human balance playtesting remain manual
  follow-up; automated networking checks use local UDP peers.
