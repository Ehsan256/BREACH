# BREACH

Native C++17 / OpenGL 3.3 tactical shooter for Windows (Win32 + WGL, no engine dependency).
Solo survival / deathmatch / zombie modes, plus LAN co-op over UDP (port 25900).

## Build

Needs the w64devkit toolchain at `%USERPROFILE%\tools\w64devkit` (or `g++`/`windres` on PATH).

    powershell -File build.ps1            # builds build\Breach.exe + build\mw4_engine.dll
    powershell -File build.ps1 -Out mybuild

Run `build\Breach.exe` (keep `assets\` next to or one level above the exe).

## Useful flags

`--demo --mute --shot <png> --frames N --map 0-2 --weapon 0-4 --quality 0-2 --net host|join --ip <addr> --coltest --reloadtest`

LAN: allow UDP 25900 through the firewall (`allow-lan-firewall.ps1`, run once as admin).

## Assets and licences

- `assets/pbr/` - ambientCG textures, CC0 (see `assets/pbr/LICENSES.txt`).
- `src/stb_image.h` - public domain (Sean Barrett).
- All sound effects are synthesized at startup; no sample files are used.
- `assets/brand/` - Breach logo and icon.
