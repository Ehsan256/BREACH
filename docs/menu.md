# Menu navigation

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

- **Solo play:** Choose Survival, Deathmatch, Practice, Zombie or Extraction,
  then configure the match. Extraction and World War 2 also have home shortcuts.
- **Multiplayer:** Choose Host match or Join match before opening a session.
  Joining opens the live LAN browser with direct-address entry.
- **Map:** Enter or click opens the map list. Left/right still cycles maps.
- **Armory:** Weapons, Gunsmith and saved loadouts. **Profile:** progression,
  statistics and cosmetics.
- **Settings:** Controls, Audio, Video, Gameplay, Viewmodel and HUD. Changes save
  automatically. Mouse wheel scrolls long lists; the scrollbar also pages them.

Arrow keys / W and S navigate. Enter / controller A activates the focused
control; left/right adjusts values. Escape / controller B goes back. Home/End
jump to the start/end, and Page Up/Down move through lists. Q/E or controller
shoulders switch settings sections. F5 starts a match from its setup screen.

The deployment action is explicit: editing a setting or typing a lobby name
never starts a match. Returning from a page restores the originating selection.
The existing ASCII renderer and keyboard-binding conflict confirmation remain
the platform's input model.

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
