# Christmas Nightmare

Select **Play → Game Mode → Christmas Nightmare** to enter **Christmas Valley**.
The mode also appears in the LAN host lobby. All peers need the same rebuilt
version (network protocol 49). Normal builds include the new map, character
meshes, texture atlas, and audio; no separate map installer is needed.

## The chase

One participant becomes Santa in an automatically piloted sleigh. Everyone else
becomes a gingerbread runner. Cross a 300 × 900 metre snow valley, using covered
shelters to break Santa's line of sight, and reach the Christmas house at the
north end. The five main shelters connect a logging camp, covered crossing,
village, ice grotto, and Christmas market. Smaller refuges fill the long gaps.
The final house contains a decorated tree, fireplace, gifts, and family figures.

Santa can look, aim, fire, reload, and switch through the full weapon roster.
The reindeer choose changing flight targets across the valley and around active
runners; movement keys do not steer them. Reserve ammunition is replenished,
but ordinary reloads still apply. Gadgets are disabled for this mode.

Cookies run normally with unlimited sprint stamina. **Left mouse** throws a
snowball; aim ahead of the moving sleigh. **Hold F** while stationary beside a
snow pile to refill. Cookies start with five snowballs and can carry eight.
A hit blurs Santa's view for two seconds, with repeated hits capped at four
seconds. Shelters block both gunfire and snowballs. Snowballs distract Santa;
they do not kill him.

Cookies have 100 health. Death starts a two-second respawn countdown and returns
the player to the beginning, with three seconds of spawn protection. Reaching
the house completes that player's escape and protects them for the remainder
of the turn. Dead cookies do not keep their position along the route.

## Rotation and points

Each Santa turn has eight seconds of preparation and up to five minutes of
chasing, followed by a six-second intermission. Initial Santa order is shuffled.
Every connected participant gets one Santa turn per match rotation. A late
joiner enters as a cookie and is added to the remaining rotation. A Santa
disconnect ends that turn; fewer than two participants pauses the chase.

| Action | Points |
| --- | ---: |
| Reach each main shelter for the first time in a turn | 10 |
| Escape into the final house | 100 |
| Eliminate a cookie as Santa | 10 |

Repeated shelter visits and repeated arrivals do not award points. Santa's
score has a ten-second per-victim cooldown to discourage farming respawns.
The highest total wins after the complete rotation; tied leaders draw.
The final board shows points, escapes, and Santa eliminations. Press **Enter**
to ready for a rematch or **Esc** to leave.

Offline matches include bots that follow the shelter route, collect snow,
throw snowballs, and take turns as Santa. LAN uses the existing authenticated
UDP lobby, player movement, weapon damage, health, and respawn systems. The host
owns roles, score, flight, snowball impacts, escape status, and phase timing.
Christmas snapshots are fragmented to stay below the existing packet limit;
clients assemble and validate complete snapshots before applying them.

## Art and sound

The cookie bodies, icing, articulated limbs, Santa, sleigh, and reindeer use
original three-dimensional meshes. The material atlas and bundled voice/music
assets are documented in [the asset provenance](../assets/christmas/README.md).
Santa's taunts and “YOHOHOHO!” use the voice volume control; original winter and
home scores use music volume. Cookie blur is a framebuffer effect, with frost
around the edges, and does not require higher graphics settings.

## Repeatable verification

Use an isolated build folder so testing does not alter the normal play build:

```powershell
./build.ps1 -Out build_christmas_review -MaxJobs 4 -SkipOptionalMaps -UsePch -StripDebug
./tools/run-headless-tests.ps1 -Build ./build_christmas_review -Label christmas -Suites christmas-test,christmas-world-test,christmas-game-test,christmas-audio-test,christmas-nettest
./tools/capture-christmas.ps1 -Build ./build_christmas_review
```

The native suites exercise pure rules, collision along the complete route,
actual gameplay damage and respawns, audio mixer output, and host-plus-client
UDP behavior. The capture helper launches real OpenGL scenes on an inactive
desktop and records binary/asset hashes with its results. Automated local UDP
clients do not replace a playtest on multiple physical computers.

## Validation on 25 November 2026

The Windows build completed with the w64devkit toolchain. The following native
Christmas checks passed:

| Suite | Passed | What was exercised |
| --- | ---: | --- |
| Rules | 72 | Rotation, scoring, flight, swept snowball collision, bounds, snapshots |
| World | 26 | Real capsule traversal, five roofs, entry/spawn clearance, geometry budgets |
| Game integration | 40 | Actual firearm hits, shelter cover, deaths, respawns, full bot journey, host End Match |
| Audio | 17 | Bundled WAV contents and offline mixer routing, volume, mute, cleanup |
| UDP multiplayer | 40 | Host and two clients, first-shot aim, health, snowballs, late joins, disconnects, rotation, rematch, invalid packets |

The complete bot journey after dying took 127.8 simulated seconds, passed all
five shelters, and reached the house. The capsule route test traversed 931.4m.
The host owns every score, snowball inventory change, hit, escape, and respawn.
The network tests caught and fixed an existing first-flick-shot ordering race:
hit reports now carry validated aim at fire, while position, life, weapon policy,
damage limits, and lag-compensation checks remain host controlled.

Fourteen native OpenGL captures passed on the final build: twelve world,
character, sleigh, first-person, and blur scenes at quality 1, plus the clear/hit
blur pair at quality 0 with postprocessing disabled. The actual images were
inspected. This caught and corrected beige snow materials, a clipped distant
valley, an obstructing sleigh cockpit in Santa's aiming view, and overlapping
weapon labels. The final view uses a 1,100m Christmas-only far plane; Santa's
first-person cutaway preserves the full sleigh for observers and shadows.
Blur affects the scene and weapon while leaving the HUD readable.

Final review engine SHA-256:
`28FA0CFB33D5F30BC2A775E3A5C3F6978C0D591FC771F8F312B9F1A2010EC078`.

Twenty-one other mode/regression suites passed **1,755 checks**, including
ordinary PvP networking, Rocket Riot, Knockout, Juggernaut, Hunt, Train, Castel,
Wooden Palace, Extraction, lobby/settings, C130, air support, and anti-air.
Four broader legacy suites are not green:

- `nettest`: 79 pass / 1 fail. Its LCFG fixture omits the required stamina field.
- `pvptest`: 441 pass / 26 fail. Evolution fixtures assume a fixed M4 start and
  complete weapon coverage despite the current sampled weapon rotations.
- `menu-test`: 24 pass / 15 fail, followed by an access violation. It selects
  removed home-screen mode shortcuts and subsequently uses an invalid fixture.
- `zombietest`: 200 pass / 1 fail. A timing threshold failed at 26.435ms; the
  same check still reported bounded corpses and no frozen enemies.

These were compared with an isolated copy of the existing main build. All 543
source hashes in that build's receipt match main commit `02846b2`, and its DLL
hash matches the original. Main reproduces the network and menu failures
exactly. Its PvP suite fails 21 cases, then 18 on a second run because the stale
fixture depends on sampled weapons. Main also fails the Zombie timing check at
27.033ms. The normal player build and configuration were left untouched.

Logs and binary-hash manifests are in `build_christmas_review`; baseline proof
and comparisons are in `build_christmas_baseline`. These generated directories
are not committed. Local UDP tests are automated on one computer; physical LAN
latency, a human multiplayer balance session, and a sustained GPU frame-rate
benchmark have not been verified.
