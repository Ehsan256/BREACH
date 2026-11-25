# Christmas Nightmare

Select **Play → Game Mode → Christmas Nightmare** to enter **Christmas Valley**.
The mode also appears in the LAN host lobby. All peers need the same rebuilt
version (network protocol 50). Normal builds include the new map, character
meshes, texture atlas, and audio; no separate map installer is needed.

## The chase

One participant becomes Santa in an automatically piloted sleigh. Everyone else
becomes a gingerbread runner. Cross a 300 × 1,170 metre snow valley, using covered
shelters to break Santa's line of sight, and reach the Christmas house at the
north end. The five main shelters connect a logging camp, covered crossing,
village, ice grotto, and Christmas market. Smaller refuges fill the long gaps.
The final house contains a decorated tree, fireplace, gifts, and family figures.
The route is 30% longer than the original valley, with freight sidings, a
waterwheel sawmill, market and bakery stalls, a boathouse, a fenced garden and
greenhouse, and a tram-stop flank. These provide additional paths and temporary
cover between the five scoring checkpoints.

## Destructible shelters

Shelter walls, roofs, supports, attached trim, snow caps and lights belong to
the destruction system. Each structural tile has three physical layers.
Bullets remove the first layer they actually hit, making a small local opening;
subsequent shots can drill through the exposed inner layers. RPGs strip a wider
patch of exposed tiles. Blast visibility is evaluated before any cells are
removed, so one explosion cannot tunnel through all layers in the same frame.
Player damage remains governed by the existing weapon rules.

Broken geometry releases its movement, sight and projectile collision at the
same time, with short-lived splinters and snow dust. Attached lamps go out when
their support is destroyed, and snowfall can pass through roof openings.
The destination house is deliberately excluded and always remains protected.
All shelters are restored at the start of every Santa turn and every rematch.
Offline Santa bots can also shoot through successive layers of cover.

The host owns destruction. Shot requests carry the match, turn, life and
layout identity; duplicate or stale requests cannot damage a repaired shelter.
Small reliable updates share new holes, while bounded, compressed full states
bring late joiners up to date. A complete baseline is validated before it
changes collision, and an older baseline cannot undo newer damage. Geometry
updates use the existing reliable channel with queue backpressure.

Destruction uses clipped authored surfaces on approximately 1.25 metre tiles,
not arbitrary fracture simulation. Individual tiles can all be removed;
unsupported roofs do not cause an automatic whole-building collapse. This
keeps progressive destruction predictable and prevents a single hit from
erasing an entire refuge.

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
./tools/run-headless-tests.ps1 -Build ./build_christmas_review -Label christmas -Suites christmas-test,christmas-world-test,christmas-game-test,christmas-audio-test,christmas-nettest,christmas-structure-test,christmas-structure-nettest
./tools/capture-christmas.ps1 -Build ./build_christmas_review
```

The native suites exercise pure rules, collision along the complete route,
actual gameplay damage and respawns, audio mixer output, and host-plus-client
UDP behavior. The capture helper launches real OpenGL scenes on an inactive
desktop and records binary/asset hashes with its results. Automated local UDP
clients do not replace a playtest on multiple physical computers.

## Validation on 25 November 2026

The original mode delivery (`479dd8e`, protocol 49) completed its Windows build
with w64devkit and passed the following checks. This is the retained baseline
record; the expanded-map/destruction validation is recorded separately below.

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

Original delivery review engine SHA-256:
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

## Expanded valley and destruction validation

The updated Windows build passes **264 Christmas checks**:

| Suite | Passed | Coverage |
| --- | ---: | --- |
| Rules | 79 | Expanded bounds, safe house, flight, scoring and snapshots |
| World | 30 | 1,167.9m real capsule route, new districts, roof seams and sanctuary |
| Game integration | 43 | Actual combat, bot cover penetration, escape, death and turn restoration |
| Audio | 17 | Asset and mixer checks |
| Shelter destruction | 28 | Real rifle/RPG paths, physical holes, complete removal, protection and reset |
| Destruction UDP | 26 | Remote fire, RPGs, late joins, reordered baselines, delayed reset headers and readiness |
| Mode UDP | 41 | Host plus two clients, roles, health, snowballs, exact escape rewards and rematches |

The rifle fixture required three actual trigger pulls to penetrate three roof
layers. Its first shot removed one cell. The actual RPG fixture removed 39 of
1,701 cells in that shelter while deeper layers still blocked fire. Clearing
every cell removed all associated collision; restoring the next turn rebuilt
cover without adding colliders. Repeated maximum blasts did not damage the
final house. Neither weapon's player-damage configuration was increased.

The runtime contains 58,437 cells across 74 captured structural groups and
58,627 total colliders. Intact geometry totals 709,903 authored triangles;
closed internal cut faces are generated only around damage. Roof colliders
follow the visible slopes, with explicit oblique seam checks. Christmas bots
continue to use authored routes rather than allocating the generic large-map
navigation grid.

The RPG regression exposed a Windows-header macro named `near`: it erased a
local identifier, accidentally measuring blast distance from the world origin.
Renaming the variable restored real impact-relative blast selection. A separate
regression ensures delayed throwable headers cannot restore holes belonging to
the current Christmas turn. Clients wait for a complete building baseline
before moving or using weapons; the HUD explains that short synchronization.

The final mode-network fixture also waits for an actual positive-time host tick
and both client acknowledgments before judging an arrival. Pumping transport
with zero simulation time does not run scoring, so a fixed transport-only wait
had intermittently judged the arrival before its escape reward was processed.

Final review engine SHA-256:
`F7D672623146B02F076D2433FB0BA1CE5E73DCEC111EFC996B50EEE05E05DA74`.
Test logs and the matching receipt are in
`build_christmas_review/headless-christmas-final.json`.

The final build also passes **1,807 checks across 23 regression suites**, covering
Palace destruction and its UDP replication, ordinary PvP networking,
lobby/settings, Rocket Riot, Knockout, Juggernaut, Hunt, Train, Castel, Wooden
Palace, Extraction, C130, air support and anti-air. The matching receipt is
`build_christmas_review/headless-christmas-regression.json`. The broader legacy
fixture failures recorded above remain outside this update's passing suites.

Nineteen native quality-1 captures passed and were inspected, including intact,
bullet-damaged, RPG-damaged and completely removed shelter states, the new
freight/market/mill districts, and the destination house. Those captures use
engine hash
`D4398AE0EFBE6E8EB39954BDBAF004CF4EF2226ABEC8DE97F06D08D3C06B445C`;
only the network-test arrival timing fixture changed afterward. Two additional
quality-0 captures of the damaged shelter and protected house passed and were
inspected using the final engine hash above. Capture receipts are
`christmas-q1-captures.json` and `christmas-q0-captures.json` in the review build.
The low-quality receipt also retains two older blur captures with their own
recorded hash; those are not counted as new validation.

The graphics captures use a fixed simulation step and are not frame-rate
benchmarks. Multiplayer validation used actual local UDP host/client instances;
separate physical LAN machines and human balance sessions were not tested.
