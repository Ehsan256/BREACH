# Menu rebuild verification, 2026-11-10

Implemented native image cards for mode/map selection, direct competitive mode
choices, compatible map filtering, persistent host configuration, explicit host
start, shared host rules, host-simulated LAN PvP bots, manual Space respawn and
an illustrated gadget picker. Added 27 renderer-captured battlefield thumbnails.
The gadget picker uses native equipment silhouettes, keyboard selection and an
explicit Save action; saving does not respawn the player. Y opens it while dead.

Built `build/mw4_engine.dll` successfully with `build.ps1`. Network protocol is 32;
all players must update. The executable host itself was unchanged.

Runtime results:

| Check | Result |
| --- | --- |
| Menu | 43 passed, 0 failed |
| Match settings | Passed, 0 failures |
| Player experience, including LAN bot replica checks | Passed, 0 failures |
| Real UDP PvP | 48 passed, 0 failed |
| Broad PvP | 84 passed, 3 failed groups |

Broad PvP failing groups cover packet validation, existing gadget cycling/HUD
expectations and Evolution launcher behavior. These remain unresolved; the broad
suite is not green. This work did not establish a pre-change baseline for that
suite. Menu and match-settings failures observed during the initial audit were
resolved (the timer fixture now accounts for its own 50 ms simulation tick).

The first UDP attempt was stopped at 35 seconds by the harness; a subsequent run
with enough time completed all 48 checks successfully. Logs are under
`build/menu-rebuild-*.log`; `mw4.log` appends across invocations, so some earlier
copied logs also contain historical results. The final UDP log was cleared first.

Rendered checks passed for the mode browser and setup at 1280x720, and the mode
browser at 1024x768. Captures are in `build_menu_preview`: `modes-final.bmp`,
`host-final.bmp`, `modes-1024-final.bmp`. The host screenshot uses the menu capture
hook without opening a live socket. Some mode cards share a compatible-map image.
Physical controller, two-machine LAN, 1920x1080 and gadget picker visual checks
remain unverified.

Implementation and verification exceeded the requested ten-minute window.
