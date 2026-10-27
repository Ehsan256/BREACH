# BREACH

Native C++17 / OpenGL 3.3 tactical shooter for Windows (Win32 + WGL, no engine dependency).
Solo survival / deathmatch / zombie modes, plus LAN co-op over UDP (port 25900).

## Build

Needs the w64devkit toolchain at `%USERPROFILE%\tools\w64devkit` (or `g++`/`windres` on PATH).

    powershell -File build.ps1            # builds build\Breach.exe + build\mw4_engine.dll
    powershell -File build.ps1 -Out mybuild

Run `build\Breach.exe` (keep `assets\` next to or one level above the exe).

## Useful flags

`--demo --mute --shot <png> --frames N --map 0-4 --weapon 0-4 --quality 0-2 --net host|join --ip <addr> --coltest --reloadtest`

LAN: allow UDP 25900 through the firewall (`allow-lan-firewall.ps1`, run once as admin).

`--settingstest` runs the headless settings / key-binding test (results in `mw4.log`). Screenshot hooks: `MW4_MENUPAGE=page,tab,row`
(page 0 main, 1 play, 2 multiplayer, 3 settings), `MW4_MENUANG=<rad>` (menu camera sweep), `MW4_PAUSE=1|2` (pause menu / pause settings), `MW4_SHOTLOAD=1` (loading card).

## Settings and release package

Settings (sensitivity, FOV, volumes, quality, crosshair, key bindings, damage numbers, auto reload) live in `breach.cfg` next to the exe
(`key=value`, saved from the in-game Settings menu; delete it to reset). Code reads them through the global `g_set` (`src/settings.h`).
Choose Ghost, Captain Price, Soap, or Farah from **Settings > Gameplay > Multiplayer Character** or the multiplayer lobby's **Character** row.
Use the arrow keys, 1-4, or the portrait cards, then confirm. The choice is saved as `character_skin` and shared with LAN players; it changes appearance only.
Press V for an alternating knife stab/slash, or a katana cut while holding the katana. Damage lands during the strike and is blocked by walls.
The M4 uses a large gun-mounted 3x optic with transparent glass and a chevron reticle. The rifle stays visible while aiming; the M24 keeps its full-screen sniper scope.
`powershell -File package.ps1` makes a clean build and writes `dist\Breach\` + `dist\Breach.zip` (exe, dll, assets, README.txt, firewall script).

## Assets and licences

- `assets/pbr/` - ambientCG textures, CC0 (see `assets/pbr/LICENSES.txt`).
- `src/stb_image.h` - public domain (Sean Barrett).
- All sound effects are synthesized at startup; no sample files are used.
- `assets/brand/` - Breach logo and icon.
