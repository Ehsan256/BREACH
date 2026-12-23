# Menu navigation

Current redesign: [November front-end and loadout redesign](MENU_REDESIGN_2026_11.md).
The main menu no longer lists individual modes. Loadouts opens a kit overview,
and weapon appearance changes require a click followed by Save Changes.
Historical verification below applies to the earlier layout.

The native menu retains BREACH's Bahnschrift typography, charcoal surfaces,
amber focus and live battlefield backdrop. Its task is to make the next action
obvious with a mouse, keyboard or controller.

## Surface direction

- **Mode:** Operate. Players choose a match, find friends and prepare equipment.
- **Thesis:** A readable navigation list with explanations beside the selection.
  Solo modes, multiplayer and preparation have distinct entry points.
- **Visual language:** Inherit `DESIGN.md`. Quiet opaque panels keep the map from
  competing with text; amber is reserved for focus and the deployment action.
- **First viewport:** BREACH at the upper left, primary navigation beneath it,
  the selected destination's explanation and current setup on the right.
- **Interaction:** One row model and shared client-coordinate rectangles drive
  mouse targets, keyboard/controller focus and rendering. Back and deployment
  actions stay visible while long lists scroll.
- **Completion:** Build, behavioral regression checks and rendered inspections
  at 1280x720, 1920x1080 and 1024x768.

## Navigation

The front end and pause settings are `uikit` screens (`src/menu_screens.cpp`).
The row model and actions stay in `src/menu.cpp`.

- **Top navigation:** Play, Multiplayer, Loadouts, Operators, Profile, Settings.
  Q/E or the controller shoulders move between them.
- **Play:** Quick Play (tick modes and maps, then Start with bots), Custom Match,
  Campaign, Survival and Zombie.
- **Multiplayer:** Host or browse. The browser has map thumbnails, filters and
  Direct IP. The host roster shows team, ready state, ping, level and operator.
- **Setup:** solo and hosted matches use one page in one order: mode, map, you,
  opponents, rules, start. A choice the mode does not use is absent, not greyed out.
- **Mode and map:** Opened as pickers; Back returns to setup. Maps are limited to
  those the mode supports. The current map is kept when it is valid; otherwise the
  screen says which map replaced it and why.
- **Match Settings:** Rules, Players and Host actions, for the current mode only.
  Changes before a match apply at once; during a match they wait for Apply. F8 opens it.
- **Loadouts:** Gun 1 to Gun 4, any type in any slot, picked from a picture grid with
  filters, sorting and search. Explosives are not offered in Infection.
- **Settings:** Controls, Mouse & Controller, Audio, Video, Gameplay, HUD,
  Accessibility and Weapon View, with search. Changes save automatically. In a match
  the current mode's controls come first and other modes' options stay out of the page.

One source decides what a mode uses: `modeUse()` in `src/mode_catalog.cpp`. The map rule
is `menuMapAllowed()` in `src/menu.cpp`. Menus, Match Settings, Quick Play and the
rematch vote all ask them, so add a new mode or map there. Result columns and the winner
rule are shared by the results screen and the Tab scoreboard (`src/match_stats.cpp`).

Arrows / D-pad navigate, Enter / A activates, left/right adjusts, Escape / B goes
back. Leaving a hosted or joined lobby, quitting, resetting bindings and kicking a
player ask for confirmation. F5 starts a match from its setup screen.

## Multiplayer and equipment improvements

The mode browser offers competitive modes directly and uses distinct battlefield
artwork with objective emblems. Highlighting a card shows that same artwork in
the large preview; browsing does not change the selected match map.

Joining players wait for the host to start. Match Settings exposes host rules,
bots and a Teams list. With team switching enabled, clicking your own team row
requests an authenticated change; the host validates it and assigns the new
spawn. It preserves scores/deaths and the connection. Hunt and live Search &
Destroy rounds restrict changes. Incoming humans displace the newest bots when
needed; a full human roster rejects another join without removing existing humans.

Space queues a respawn request and waits for the host's cooldown and spawn grant.
The screen shows a pending request; it never requires repeated key presses.
Controller A requests respawn. On the death screen, Y opens the illustrated
gadget picker. Use arrows and Space to select, Enter to save, and Y/Escape to
cancel. Controller equivalents are arrows/D-pad and A to select, X to save,
Y to open/cancel and B to cancel. Saved kits belong to the selected loadout,
with a separate fallback outside them. Unsupported mode equipment uses a temporary
compatible selection without overwriting the saved preferences.

## Verification

Verified on Windows on 2026-11-03 using `build.ps1 -Out build_menu`:

- `--alltests --mute`: all 23 suites passed, including 27 menu checks and the
  merged Armory, gunship, WWII, Extraction and PvP suites.
- `--maptest --mute`: 292 checks passed.
- `--nettest --mute`: network reliability, discovery, authentication and real
  loopback sessions passed (34 + 37 checks).
- `--pvp-nettest --mute`: 46 real-UDP gameplay checks passed.
- `--gunship-test` and `--gunship-nettest --mute`: 56 and 34 checks passed on the
  merged tree, confirming the menu rewrite did not disturb the new support gadget.
- Menu tests exercise navigation, return focus, explicit deployment, text entry,
  scrolling, slider hit targets and reachable controls at five viewport sizes.

Run timing-sensitive regression tests separately from graphical capture. An
initial concurrent run exceeded the zombie soak's 25 ms update budget; the
isolated rerun passed with the original thresholds and simulation code.

Controller mappings use the existing XInput-to-menu-key path. Physical gamepad
testing and screen-reader accessibility are not covered by these checks; the
native OpenGL renderer retains its existing ASCII-only text model.

## Pictures and explanations

Texts live in `src/guide.cpp`: goal, how it plays and a tip for every mode; the place, where to
go and a tip for every map. Size and night come from the map itself, and `matchLimits()` reads
score and time from the rules that will run, so never type those numbers into a text.

Pictures are 1280x720 JPGs: `assets/ui/maps/<map id>.jpg` shows the place without people and
`assets/ui/modes/<key>.jpg` (keys in `modeArtKey()`) shows the mode being played. A mode without
its own picture falls back to its map. They are taken in the game with `src/photo_studio.cpp`,
which runs only when `MW4_STUDIO` names a script. The commands are listed at the top of that file.
`--menutest` fails when a visible mode or map lacks its picture or any part of its text.
