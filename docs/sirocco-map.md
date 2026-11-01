# Dust II â€” classic map

Map 23 now uses the actual classic Counter-Strike 1.6 `de_dust2` geometry,
replacing the previous hand-built Sirocco approximation. The menu name is
**DUST II - CLASSIC**. The stable key `sirocco` remains compatible with existing
settings and lobby packets; `dust2` is also accepted by the map registry.

The imported map preserves the original face coordinates, texture mapping,
lightmaps, desert sky, double doors, tunnel passages, sloped terrain, stairs,
crates, and A/B sites. Coordinates convert at 0.025 metres per GoldSource unit,
with the original Z axis becoming engine Y. The engine's existing operators,
weapons, movement speed, PvP rules, postprocessing, and HUD remain in use.
This is the classic 1.6 map, not the later CS:GO/CS2 remake.

## Assets and reproduction

`assets/maps/dust2/provenance.json` identifies the source files by SHA-256 and
records the conversion. The supplied source was the user's local Counter-Strike
installation. Original map credit: **Dave Johnston (DaveJ)**; texture credit in
its map description: **MacMan**. Counter-Strike/Half-Life assets retain their
original ownership; they are not presented as newly authored or public domain.

The converter uses the [published Valve BSP v30 format](https://github.com/ValveSoftware/halflife/blob/master/utils/common/bsplib.h).
No Counter-Strike executable, game DLL, or engine code is included.

```powershell
python -m pip install pillow numpy
python tools/import_dust2.py --game-dir "path\to\Counter-Strike"
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Out build_dust2
```

Runtime assets are the three source-resolution texture/lightmap atlases,
`sky.png`, and `world.bin`. The converter resolves embedded textures first and
then the map's original `halflife.wad` / `cs_dust.wad` textures. Invisible
triggers, clip textures, and sky brush faces are excluded from the draw mesh.
Solid brush entities remain solid; the existing BREACH objective system owns
bomb rounds rather than importing Counter-Strike entity scripts.

## Engine integration

The imported world uses the original point, standing, and crouched BSP hulls
for movement, ground/ceiling clearance, visibility, and projectile collision.
The standing hull is the original 32 by 32 by 72 units (0.8 by 0.8 by 1.8 m),
with additional top clearance for taller native poses. Triangle ballistics
continue to test the visible mesh. World geometry uses three atlas material batches; source lighting bypasses
the procedural PBR textures and extra AO.
Other maps retain their existing box/ramp collision and materials.

Navigation samples the imported walkable faces at the existing 0.5 m spacing,
resolves box support on slopes, and verifies physical clearance between nodes.
The minimap floor plan is derived from those same surfaces. Team starts use
original CT/T locations; FFA/Evolution starts and Domination/Hardpoint zones
are placed on the imported floors. Search and Destroy uses the original A/B
site locations. Existing two-second respawns and drone rules are preserved.

## Validation commands

```text
Breach.exe --sirocco-test --mute
Breach.exe --maptest --mute
Breach.exe --alltests --mute
Breach.exe --pvp-nettest --mute
```

Set `MW4_PVP_TEST_MAP=dust2` to run the real loopback UDP PvP suite on this map.
Set `MW4_DUST2_DUMP=1` for a CSV of navigation layers during the map test.
Native view example:

```text
Breach.exe --map 23 --mode 1 --demo --static --mute --quality 1 --noscale --frames 120 --freecam -11,10,-20,0,0 --shot dust2-mid.png
```

## Verified results — 1 November 2026

Built with the latest `main` merge (`73af3f3`, teamwork/rematch features included).

| Check | Result |
| --- | --- |
| Original geometry comparison | All 17,936 imported vertex positions exactly match the transformed BSP vertices at float32 precision |
| Dedicated Dust II checks | 26 passed, including physical walks from both teams to both sites, short stairs, long approach, tunnel stairs, clearance, ballistics and map switching |
| Full map audit | 280 passed, zero failed; also executes the 26 Dust II checks |
| General regression runner | All 18 suites passed, including collision, weapons, zombies, bots, PvP and Extraction |
| Three-player UDP PvP on Dust II | 40 passed, including actual firearm hits, authority, kill credit, two-second respawns, packet loss, replay protection and FFA switching |
| Teamwork/rematch UDP regression | 25 passed |
| Native kill capture | Actual UDP opponent killed by firearm; health 0, one credited kill, one confirmation |
| Native drone capture | One charge consumed (3 to 2), scan active on the imported map |

Native 1600x900 views of mid, A, B, tunnels, a kill and a drone scan were
inspected in the running OpenGL renderer. Logs and screenshots are in
`build_dust2/`; the local executable is `build_dust2/Breach.exe`.
The network checks used real loopback UDP on one PC; separate physical LAN
machines were not available. Scripted demo captures use a fixed simulation
step and are not presented as an independent frame-rate benchmark.
