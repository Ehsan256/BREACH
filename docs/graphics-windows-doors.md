# Graphics + interactive windows/doors (branch muse/graphics-windows-doors)

Base: main 82810f6. NET_PROTO 117 (all LAN players need this build).

## What changed
- Every manifest window (GK_WINDOW) is now transparent glass: see through it,
  fresnel reflection + sun glint, mullions, crack web on weak hits, shatters
  with shards + sound on strong hits / melee / explosions. Broken pane leaves
  jagged rim shards; hole is shootable and passable. Bullet continues through.
- Every manifest door (GK_DOOR) has a hinged leaf: press E near it to open /
  close (prompt shows). Animated swing away from opener, handle/hinges/kick
  plate, creak + latch + thud sounds, collider follows the leaf, bots and
  enemies push doors open, explosions blow them open.
- LAN: host-authoritative. Clients request via MI WD, host validates and
  broadcasts EV glass/door state; host rebroadcasts changed state every 10 s
  for late joiners.
- Graphics: stronger multi-octave detail textures (gfx_detail setting 0/1/2,
  default 2), longer normal/detail distances, ground splat patches on large
  planes, wall grime skirting + cap trim, window sill ledges, vegetation wind
  and grass distance up, richer post grade. OpenGL 3.3 unchanged; tuned for
  i5-12400 / UHD 730 / 32 GB (quality tiers still govern cost).

## Manual test
1. Build: .\build.ps1 (or build.bat) in repo root.
2. Run Breach.exe, pick a map with buildings (e.g. greybox / firing range /
   shoothouse / nuketown). Look through a window: transparent, reflection.
3. Shoot window once with a weak gun: crack web. Shoot again / rifle: shatter,
   shards, sound. Shoot through the hole. Melee (V) a pane. Grenade near pane.
4. Walk to a door: prompt "E OPEN DOOR". E opens (swing, creak), walk through,
   E closes. Bots/enemies open doors. Grenade blows door open.
5. LAN: host + client on this build (proto 117); break glass / toggle door on
   both sides; late joiner sees broken/open state within 10 s.
6. Headless: Breach.exe --alltests --mute (suite interactive-world).
