BREACH - tactical shooter (Windows, OpenGL 3.3)
================================================

START
  Double-click Breach.exe. Keep Breach.exe, mw4_engine.dll and the assets folder together.
  Settings (sensitivity, FOV, volumes, key bindings, crosshair ...) are saved to breach.cfg
  next to Breach.exe; delete that file to reset everything.

DEFAULT CONTROLS (all rebindable in Settings > Controls)
  W A S D        move                 Mouse         look
  Shift          sprint               Left button   fire
  Ctrl / C       crouch               Right button  aim down sights
  Space          jump                 R             reload
  G              throw frag grenade   V             knife
  1-9, 0         select weapon        Q / wheel     next weapon
  Esc            pause menu           F11           fullscreen
  Tab            scoreboard (LAN)
  M24 sniper: wheel switches 4x / 8x, hold Shift to hold your breath.

MENU
  Play        solo match (mode, map, start weapon, difficulty)
  Multiplayer host or join a LAN match (leave the address empty to auto-find a host)
  Settings    controls, audio, video, gameplay
  Keyboard: arrows or W/S select, A/D or arrows change, Enter confirm, Esc back. The mouse works too.

LAN PLAY / FIREWALL
  Breach uses UDP port 25900. The first time Windows asks, allow Breach.exe on Private networks,
  or run allow-lan-firewall.ps1 once as Administrator. Both PCs need the firewall rule.
  If auto-discovery finds nothing, type the host's IPv4 address in Multiplayer > Join.

COMMAND LINE (optional)
  --map 0-2  --mode 0-3  --diff 0-3  --weapon 0-9  --quality 0-2  --net host|join  --ip <addr>
  --noscale  --scale 0.4-1.0  --mute  --menu

THIRD-PARTY CONTENT AND LICENSES
  assets\pbr\      ambientCG textures, CC0 1.0 public domain (see assets\pbr\LICENSES.txt)
  stb_image        public domain (Sean Barrett), compiled into the engine
  Sounds           synthesized by the game at startup; no sample files are shipped
  Enemy faces      emotion reference sheet (RAYAN NPC), assets\faces.png
  Breach logo and icon (assets\brand) are original artwork for this project.
