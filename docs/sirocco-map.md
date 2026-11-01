# SIROCCO

SIROCCO is a desert PvP arena built with the game's existing textured geometry,
collision, navigation, lighting and material system. It appears in the normal
map selector and supports all PvP rules, including Evolution. Its stable map key
is `sirocco` and its command-line map number is `23`.

The layout follows the familiar route relationships of Dust II: long A and a
corner pit, middle double doors, an elevated short/catwalk approach, and upper
and lower tunnels leading to B. The geometry, dimensions, decorative models,
lettering and material combinations are authored for this engine. No map files,
textures or props were imported from Counter-Strike. The visual reference was
[Valve's Dust II retrospective](https://www.counter-strike.net/dust2/).

- **A:** a raised platform with separate long, short and blue-spawn ramps.
- **B:** a kasbah courtyard reached through tunnels, double doors or a low
  mantle window. The tunnel skylight and fixtures keep silhouettes readable.
- **Mid:** a narrow sightline through wood-and-iron doors, with lower tunnel and
  short routes connecting both sides.
- **Spawns:** six candidates per team behind physical screens; sixteen FFA and
  Evolution candidates distributed across the routes.
- **Objectives:** two authored bomb sites, three ground-level Domination
  points, and a three-zone Hardpoint rotation. No item farming or special map
  damage rules are added.

The playfield is 104 by 100 metres. Stair risers and ramps use the same collision
definitions as their visible geometry. Off-map buildings and towers give the
skyline depth; small decorative details do not add snagging collision boxes.

`Breach.exe --sirocco-test --mute` checks the built map's spawn clearance,
navigation, floor alignment, doors, stairs, ramps, pit exit, bullet-blocking
walls, tunnel skylight, mode rules and geometry budget. The general
`--maptest --mute` suite also checks SIROCCO alongside existing maps.

Example native views for visual inspection:

```text
Breach.exe --map 23 --demo --static --mute --freecam 42,2,8,0,0 --shot long.png
Breach.exe --map 23 --demo --static --mute --freecam 0,2,12,0,0 --shot mid.png
Breach.exe --map 23 --demo --static --mute --freecam 11,4.1,4,0,0 --shot short.png
Breach.exe --map 23 --demo --static --mute --freecam -28,2,-23,0.6,0 --shot b.png
```
