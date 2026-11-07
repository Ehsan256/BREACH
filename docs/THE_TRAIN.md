# The Train

Choose **The Train** from the main menu or mode browser. Choose Blue or Red,
then deploy with offline bots or host/join through the existing LAN lobby.
All peers need the same current protocol build (see README). The authored train is also available
in Practice, Team Deathmatch and Free-for-All.

## Rules

- The round starts when both teams have participants. It lasts at most ten minutes.
- Red spawns in the locomotive's forward guard compartment. Reach the cab and
  hold **F for three seconds** to arm the dead-end route, then defend the controls.
- Blue spawns in the rear guard carriage. Reach the locomotive and hold **F for
  ten seconds total** to engage the emergency brakes and win.
- Each 25% of braking locks permanently. Interrupted partial progress decays
  after two seconds. Red can hold F for five seconds to clear unlocked pressure.
- Nearby visible opponents contest the controls. Dead, protected, airborne-roof,
  distant, or obstructed players cannot operate them. Firing interrupts local use.
- At 00:00, an armed route crashes the train and Red wins. Without an armed route,
  the train diverts safely and Blue wins. A completed brake application exactly
  at 00:00 wins for Blue; there is no overtime.
- Death has the existing two-second respawn delay. Each team always returns to
  its own end. Falling off the train is fatal. Kills do not finish this mode.
- If an entire team disconnects, a fifteen-second grace period allows return;
  remaining opponents then win. Deaths alone do not count as disconnections.

## Battlefield

Twelve carriages span 256 metres: a locomotive, passenger cabins, command and
engineering cars, three exposed freight platforms, and a rear guard compartment.
There are interior lanes, two exterior catwalks, four real roof staircases and
gantries over the open freight cars. Staggered cover breaks long firing lines.
Both spawn rooms have covered exits and bulkheads.

Station platforms, signals, trackside scenery, viaducts and an adjacent passing
train move past the battlefield. These exterior areas are scenery; players fight
on the main train. Accessible interiors and roofs remain attached to the train.
The repeating route alternates open country, stations, tunnels and a viaduct.
The final siding approaches at the end of the round.

Air support can strike exposed freight decks and roofs. Enclosed carriage roofs
and the moving tunnel ceiling provide real collision cover. A released AC-130
bomb checks for a tunnel entering its path, and the host replicates revised
impacts. Brake completion produces a deceleration; a crash produces a short
impact presentation before the ordinary rematch screen.

## Simulation and networking

Train-local coordinates keep movement, navigation, projectiles and networked
players on a stable physical frame. The host's round clock drives the scrolling
world and shared tunnel collision bounds. Clients smooth scenery between state
updates. Cosmetic travel never determines who wins.

`QR` is an authenticated control-input request containing round, sequence and
player-life identifiers. The host checks the current body, distance, sight line,
protection and a short renewable input lease. `QS` carries complete authoritative
objective state at five updates per second, with reliable milestone/results.
Late state cannot rewind clocks, stages or completed outcomes. The existing PvP
transport continues to own damage, deaths, spawns, scores and rematches.

## Verification entry points

- `Breach.exe --train-test --mute`: deterministic rules and actual Game integration.
- `Breach.exe --train-map-test --mute`: authored collision, walking, stairs and bot paths.
- `Breach.exe --train-nettest --mute`: real localhost UDP host, client and late peer.
- `Breach.exe --alltests --mute`: existing headless regression suites plus Train.
- `tools/capture-train.ps1 -Build <isolated build copy>`: native OpenGL captures
  on a private inactive Windows desktop. Render fixtures set up specific scenes;
  the walking fixture uses normal player movement. These captures are not a
  substitute for multiplayer gameplay tests or frame-time benchmarks.

## Delivery validation

Validated on Windows with the native MinGW/OpenGL build:

- Final full regression run: **35 suites, 3,558 logged passing checks, zero failures**.
- Train rules and Game integration: **65 passing checks**, including real F input,
  death/respawn and production C130 impacts against arriving/departing tunnels.
- Authored map: **17 passing checks**, including 20,820 physical movement samples,
  both side routes, the roof route, every staircase and bot navigation.
- Train networking: **36 passing checks** with a real localhost UDP host, client
  and late peer, including packet reordering, rematches and both victory paths.
- Nine additional UDP regression suites passed for PvP, C130, air support,
  destruction, Castel, Hunt, Extraction combat, Evolution and LAN synchronization.

The first combined regression/capture run hit the existing timing-sensitive
Zombie soak limit. Its isolated final rerun passed without changing that limit.
The physical LAN tests ran between processes on one PC; separate-device human
matches, high-latency links and competitive balance still need playtesting.
