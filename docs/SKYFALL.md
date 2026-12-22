# Skyfall

Free-for-all ring-out on a railless platform over the fog, solo with bots or LAN.

- The Flint-Knock is the whole kit: the ball does 1 damage, its shove is the weapon. Every hit throws the victim equally far, whatever the range or their own movement, and the ball goes exactly where the crosshair points. Melee does 15 and shoves too.
- First to six ring-outs wins, or the leader after four minutes. Falling on your own costs a point.
- A shove credits you for six seconds. It never carries over to the victim's next life.
- Spawns are protected for three seconds: a protected player cannot be shoved.
- The safe ring shrinks at 1:00, 1:50, 2:40 and 3:30 (to 10.5, 8, 6 and 5 m) after a five-second warning. Three seconds outside it is a ring-out.

Rules: `src/skyfall.h/.cpp`. Game glue: `src/skyfall_game.cpp`. Arena: `src/level_skyfall.cpp`. Tests: `Breach.exe --alltests --suites skyfall --mute`.
