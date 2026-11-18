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
Y to open/cancel and B to cancel. Saved kits belong to the selected Armory loadout,
with a separate fallback for Arsenal. Unsupported mode equipment uses a temporary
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
