# Christmas Nightmare

Select **Play / Game Mode / Christmas Nightmare**, or host it in the LAN lobby.
All peers need the same rebuilt version. Builds bundle the map, original
character and weapon meshes, texture atlas and twenty audio clips.

The host's **Christmas Stages** setting selects **All 3 Stages**, **The Hunt**,
**House Siege**, or **Magical Cookie Land**. Set it before deploying, or change it
in **Match Settings / Match** and restart the match. Standalone stages start at
their own location and finish on their own result screen. Hosts can set the bot
count in the lobby or add and remove bots through **Match Settings / Bots** in
any stage. Siege and Cookie Land bots enter the current stage as Cookies.

## Cookie Land in Evolution

Select **Evolution / Map / MAGICAL COOKIE LAND** for the standalone golden
realm. It reuses the actual biscuit castles, candy gardens, bridges and honey
lake, with 24 free-for-all spawn pockets and normal Evolution rules. The winter
journey, phase gates and Christmas objectives are absent. Practice also offers
this map. LAN hosts and clients need the same updated build (protocol 57).

`tools/test-cookie-land.ps1` checks the production geometry without launching
the renderer: all 8 checks pass, covering spawn clearance, spacing, walkable
connectivity, perimeter collision, valid mesh indices and clean rebuilds.
Changed game sources and menu regressions pass syntax checks. The new menu
regressions, rendered gameplay and LAN matches have not been run for this map;
no full game rebuild was performed for this addition.

## The three-stage round

| Stage | Duration | Cookies | Santa |
| --- | --- | --- | --- |
| The Hunt | 5 minutes | Follow the snowy shelter route and reach the house | Automatically piloted sleigh, existing weapons |
| House Siege | Up to 3 minutes after 8 seconds of preparation | Use guns and defenses to win the kill race | On foot, 1,000 health, 28-damage indoor rifle |
| Magical Cookie Land | 2 minutes | Escape to the Honey Lake; snowballs and regeneration | On foot with one weak basic pistol |

Hunt arrivals earn 100 points once per cookie, with an individual named banner
and the spoken line **A COOKIE HAS REACHED THE HOUSE!**. Arrivals remain alive
and mobile, collecting weapons and preparing the house. At Hunt timeout,
remaining living cookies move to the house with their health and life intact.
Hunt deaths respawn after two seconds at the valley start. In standalone Hunt,
all connected Cookies reaching the house ends the stage early. At timeout, at
least one arrival wins for the Cookies. During Siege, both roles respawn after
two seconds: Santa outside the front entrance and Cookies inside the house.
Cookie Land deaths remain permanent. Pending Siege respawns complete when the
full campaign moves to Cookie Land.

| Starting Cookies | Cookie team kills of Santa | Santa's kills of Cookies |
| --- | ---: | ---: |
| 1 | 3 | 5 |
| 2 | 4 | 10 |
| 3 | 5 | 10 |
| 4+ | One more per added Cookie | 10 |

The Siege HUD and **Tab** scoreboard show both targets and the time left. The
first side to its target wins immediately. If neither side reaches its target
in three minutes, Siege is a draw. A standalone Siege ends there. In the full
campaign, the Siege result is announced as Cookie Land opens. During Siege and
Cookie Land, living Cookies heal 14 HP per second after four seconds without
damage.

All house walls, roof tiles, doors and window surrounds can break progressively
in the siege. Santa uses the indoor rifle to remove the nearest layer and
gradually open the house. **F** collects supplies, repairs nearby barricades
and sets traps. The
HUD shows house integrity, materials, trap state and the nearest interaction's
cost and health. Every defense resets on the next round.

Cookies have three original firearms, each dealing exactly **60 damage** to
Santa per successful hit: Gingerbread Blaster (10 rounds), Candy Cane Repeater
(16) and Marshmallow Launcher (4). Each has its own ammunition, cadence and
reload. **1-3** select owned guns, **4** selects empty hands during the siege
(and snow during the Hunt/Kingdom), **R** reloads, **right mouse** aims and **F**
collects a nearby weapon. Six pickup stations can be
claimed once per player per round. Santa takes 17 successful cookie hits from
full health. A cookie earns 50 points for killing Santa; Santa earns 10 per
cookie kill. Duplicate death events cannot award points twice. Respawning
cookies retain their collected weapons with fresh magazines and finite reserves;
a cookie without a gun receives a blaster. Timber and supply claims do not reset
on death. Living players retain their current health when Kingdom begins.

Cookies start Siege with a Gingerbread Blaster if they have no gun and at least
two timber. All three barricades start built with tougher panels. The front
panels span the doorway from jamb to jamb. One timber restores a barricade
during preparation or repairs up to 55% of each damaged section during combat.
All barricades open when Cookie Land begins.

At siege timeout, **THE COOKIE KINGDOM HAS OPENED!** announces the back portal.
Existing damage is preserved. Cookie guns are removed and snowballs slow and
briefly stagger the pursuer. Beyond the gate are a golden landscape, honey
village, candy cover, bridges, hiding routes and the Honey Lake. Route guidance
points toward the escape. Entering the lake creates a golden splash and makes
that cookie safe. All remaining cookies escaping ends the round immediately.
At timeout, unresolved cookies are lost; any successful escape wins for the
cookie team, otherwise Santa wins.

## Movement, cover and abilities

The Hunt retains its snowy valley, five shelters and mint route guidance.
Mountain triangles and closed rock skirts provide movement, sight and bullet
collision. Hunt shelters use layered destruction cells: bullets drill small openings
and RPGs break wider exposed patches. Unsupported roofs do not
automatically collapse. Freed cells stop blocking movement and bullets in the
same update, lamps detach, and snowfall passes through roof openings.

Cookies have unlimited sprint stamina and permanent **1.65x movement speed**
throughout Phase 1, including after respawning. The former Q Sugar Rush
ability is removed; later phases use normal movement speed. **Left mouse** throws snow; **hold F**
at a snow pile packs more. A Hunt snowball blurs Santa for 3.5 seconds (stacked
maximum 6) and freezes new fire for 1 second. Kingdom hits use a shorter slow
and stagger. Already launched projectiles continue. Snowballs do not damage
Santa. Distraction points have cooldown and per-round limits.

| Key | Ability | Effect | Cooldown |
| --- | --- | --- | --- |
| E | Icing Guard | Absorbs up to 45 damage for 4 seconds | 20 seconds |

Icing crystals and HUD timers communicate the remaining shield ability.
Health, shields, pickups, damage and ammunition remain host-owned. Custom
requests carry match, life and stage identity; stale requests cannot affect a
new phase or repaired structure.

Santa has **one tracker dog per connected Cookie in the Hunt**, thrown with **G**. Each dog selects
one living cookie, preferring a different target if another dog is already
tracking. It drops from the sleigh, chases with world collision and reveals
that cookie through cover with a locator and map marker. The target sees an
exposure warning. Dogs deal no damage and vanish after **five seconds**; death,
disconnection, a new life or the end of the Hunt cancels tracking. Charges do
not refill until the next Santa turn. The host owns launches and targets;
clients receive bounded dog state through the existing campaign channel.

## Results and continuous rotation

In the full campaign, the shared result screen freezes combat for six seconds,
shows team victory and the round stats, then starts the next Hunt automatically.
Everyone serves as Santa before the next shuffled cycle. The same Santa never
immediately repeats when another participant is available. Late joins enter
a Hunt as cookies; later-stage joins wait safely for the next round.
Temporary transport outages retain the player's vulnerable body, life, score,
role and ammunition during the existing reconnect grace. Leaving the lobby or
exceeding that grace commits departure and resolves encounters without
replaying scored events.

Shelter progress, arrival, escape, Santa eliminations and team victories earn
points. Arrival serials persist across rounds so repeated snapshots do not
replay old celebrations.

## Art and sound

Biscuit characters, icing, Santa anatomy/clothing, sleigh and reindeer are
actual 3D meshes. Santa walks with articulated legs and aiming arms in stages
2 and 3. Three cookie firearms have distinct cached bodies, feeds and actions,
attached biscuit grips, recoil and reload motion. Models are never rebuilt
every rendered frame.

The Kingdom blends golden lighting and warm fog, gold motes, portal sparks,
floating cookies and lake splashes. A golden score becomes urgent in the last
30 seconds. Speech includes arrivals, phases, proximity taunts and team
results; effects include wood cracks, footsteps, portal and honey splash.
Voice, music and effects follow their respective volume sliders. See the
[asset provenance](../assets/christmas/README.md) for original geometry,
textures and offline audio generation.

## Hunt speed and tracker update (28 November 2026)

Permanent Hunt speed replaces Q. Tracker dogs use original cached, articulated
3D geometry, airborne launch movement, ground collision, shadows and remote
position interpolation. Protocol 56 and campaign snapshot version 5 require
matching builds across the lobby.

Validation: 222 standalone rules checks pass, covering permanent speed,
role/phase restrictions, exactly two dog charges, duplicate inputs, target-life
changes, five-second expiry and malformed snapshots. Changed sources pass
C++ syntax checks. Updated gameplay and socket regressions are included but
were not executed; there is no new full game build or rendered LAN validation
for this update, following the request to push without rebuilding.

## Timed Siege update (28 November 2026)

Cookie damage, scoring, respawns, stage-boundary handling and the sealed front
barricade now use the rules above. All LAN players need protocol 55 builds;
older layouts and respawn rules cannot join.

Validation: 200 standalone rules checks passed, including 84 complete timed
rounds with repeated deaths, respawns, score accounting and snapshot decoding
for two, four and eight participants. Changed gameplay and integration-test
sources passed C++ syntax checks. The existing campaign, collision and LAN
regressions were updated for the new rules but were not executed in the game.
No full game build or rendered LAN session was run for this update, following
the request to push without another build. Earlier results below refer to
previous versions.

## PvP round audit (28 November 2026)

This follow-up separates a temporarily reserved network peer from a final
departure. Previously, the reservation between authenticated reconnect packets
could end Santa's round or reset a cookie's life. A reserved body now remains
in the host's campaign and can still take damage; stale movement is ignored
until recovery. Explicit departures retain their existing round rules.

Bounded roster retirement now assigns a distinct admission serial. If clients
miss the intermediate removal of a player, a new record using the same ID no
longer makes them reject every subsequent campaign snapshot. Life and replay
guards remain in place for ordinary respawns and reconnects. Input, cooldown,
shot and presentation caches discard the retired admission. All peers must use
protocol 54; older builds cannot join this version.

Escaped cookies no longer leave an invisible body blocking structural shots.
Their scoreboard record remains, but only living campaign bodies obstruct
Santa's bullets.

The four-process lifecycle fixture is available with:

```powershell
./tools/test-christmas-lan-render.ps1 -Build ./build_christmas_review -Lifecycle
./tools/test-christmas-lan-render.ps1 -Build ./build_christmas_review -Lifecycle -Impaired
```

It scripts placements and stage deadlines while using real rendered processes,
UDP, weapon controls, health, deaths, respawns and the normal rematch launch.
Its scenarios include mixed team results, a timed outgoing network blackout,
a fresh Siege join and old-match packet replay.

Validation completed before the requested immediate push: the standalone
campaign rules suite passed 195 checks, including 84 full-clock rounds across
two, four and eight participants. The review build compiled and linked
successfully. The later fixture-only synchronization adjustments have not
been rebuilt. The new Game integration/socket regressions and four-process
lifecycle fixture have not been run; earlier audit receipts below refer to
their earlier builds, not this revision. Full LAN verification remains pending.

## Campaign audit (26 November 2026)

The audit fixes the following reproduced failures and code-path defects:

- Invalidated collision grids used a stale box/ramp boundary. Appending a
  collider then using the fallback ray query could index a nonexistent ramp
  and crash. Fallback queries now use the current collider array.
- Late Siege/Kingdom joins could receive a live spawn before their eliminated
  role arrived. Hosts no longer grant spectator spawns; clients buffer genuine
  future-life grants until matching living role metadata arrives.
- Frozen phases accepted remote movement. Pose updates now respect preparation,
  results, one-player pauses and Santa's protected siege preparation.
- Retained disconnected identities could fill the campaign roster forever.
  Retirement preserves active escape outcomes and in-flight projectile owners,
  then permits finished-result retirement so a paused full lobby can recover.
- Snowballs launched beyond projectile bounds could invalidate snapshots.
  Snow/ability/house requests now also carry stage identity and consume refused
  clicks so retransmission cannot activate them after a cooldown or refill.
- Cookie fire used the previous frame's aim; reload ignored rebound keys, and
  the early weapon-update return retained recoil, flash and sniper zoom state.
  These now use current input, rebound reload actions and a dedicated smooth
  camera/aim update. Saved gun attachments cannot contradict stock LAN stats.
- Remote Santa reports now check authoritative cover, range and ground-stage
  cadence. Visibility includes standing heads above cover and respects crouch.
  Escaped bodies no longer appear as living targets or block weapon traces.
- Structural impacts could damage cover outside combat. House interactions now
  require visibility; repair checks the full player hull; Kingdom clears the
  front barricade; bots breach the doorway before chasing indoor defenders and
  can pursue cookies back outside.
- Stage weapons, snow poses, arrival speech and escape effects follow current
  life/stage state. Repairs and baselines no longer sound like wood damage.
  Shutdown releases the campaign's cached graphics/audio resources.

All LAN participants must rebuild together: protocol **53** rejects builds
without stage-bound action inputs.

Final review engine SHA-256:
`FE08086B029F7CD890E873988C677F09878088F48294F77296814B1E3C3FAAE7`.
All **578** recorded source/header fingerprints match the build.

The final focused run passes **596 checks, zero failures**: health ordering 41,
rules 183, world 42, game/campaign 85, input/spawn audit 39, audio 29, presentation 18,
destruction 55, destruction UDP 36 and campaign UDP 68. It includes actual remote
RPG launch/impact, blocked and visible firearm hits, duplicate/cooldown rejection,
all three cookie weapons, eliminated joins and reordered valid respawns.
Receipt: `build_christmas_review/headless-christmas-audit-final.json`.

Targeted standalone before/after runs reproduced movement/boundary and roster
failures before their fixes. Seeded lifecycle/codec testing exercises 3,600
operations in the committed rules suite; a separate 160,000-operation harness
also passed. These do not replace rendered testing or human playtesting.

Another **27 regression suites pass 2,101 checks**, covering normal PvP UDP,
lobbies, match settings, structures, Rocket Riot, Knockout, Juggernaut, Hunt,
Train, Castel, Palace, Extraction, gunships, air support, anti-air, traversal,
HUD, WWII and PvE balance. The outdated WWII assertion now checks the actual
two-rotation Evolution ladder instead of assuming twenty stages.
Receipt: `build_christmas_review/headless-christmas-audit-regressions.json`.

Three additional suites are **not green**; they are not included in that total:

| Suite | Current passed/failed | Existing baseline passed/failed |
| --- | ---: | ---: |
| Network general | 79 / 1 | 79 / 1 |
| PvP aggregate | 449 / 26 | 440 / 27 |
| Evolution standalone | 97 / 21 | 101 / 17 |

The unchanged `02846b2` baseline also fails these suites. Its recorded hashes
match that commit's networking, PvP and Evolution sources. The lobby fixture
omits the required stamina field from `LCFG`, so the parser rejects its malformed
packet before the test's unavailable-map check. Evolution fixtures still assume
one twenty-stage ladder and a fixed opening rifle, while the current game uses
two randomized rotations. Their failure counts vary with selection: two further
baseline Evolution runs produced 103/15 and 100/18. This audit does not claim
those broader suites pass or that every varying assertion has been resolved.
Baseline receipts: `build_christmas_baseline/headless-christmas-audit-preexisting.json`,
`headless-christmas-audit-preexisting-evo2.json` and
`headless-christmas-audit-preexisting-evo3.json` in that same directory.

### Final rendered LAN checks

Two sequential runs used the final engine hash above, with three independent
BREACH processes, OpenGL contexts and actual localhost UDP connections:

| Transport | Host checks | Client 1 | Client 2 | Failures |
| --- | ---: | ---: | ---: | ---: |
| Normal | 65 | 51 | 51 | 0 |
| 10% outgoing loss, 12% duplication on every socket | 66 | 52 | 52 | 0 |

That is **167 normal and 170 impaired assertions**, excluding summary rows.
Every peer observed three complete Hunt/Siege/Kingdom rounds, the next Hunt,
four shelter restorations, three destruction events, nine health-preservation
observations and all three shared results. Every player served Santa once
before the next rotation. The impaired run recorded actual reliable retries:
3,726 on the host, 71 on client 1 and 62 on client 2.

The extended fixture uses ordinary movement controls for two cookie spawn
stretches per participant (32.0-35.2 metres in total), ordinary **F**, fire and
**R** inputs for pickups/shots/reloads, and ordinary movement into the Honey
Lake. First-person cookie grips, recoil and full reload playback render while
the gun is owned. Each peer verifies that magazines refill by consuming finite
reserve ammunition. Initial damage/destruction is seeded through authoritative
gameplay functions; middle-route positions and phase deadlines are scripted.
File barriers only wait for already-observed UDP state and do not transport
health, ammunition, roles or mission state.

| Run | Host peak/final MiB | Client 1 peak/final MiB | Client 2 peak/final MiB |
| --- | ---: | ---: | ---: |
| Normal | 1970.6 / 1833.8 | 1988.4 / 1955.8 | 1974.8 / 1828.0 |
| Impaired | 2039.1 / 1816.3 | 1983.5 / 1809.1 | 2012.1 / 1871.7 |

The existing repeated-weapon-cache assertion passed in all six processes;
post-warmup committed-memory limits passed, and every process exited normally.
Receipts and individual logs/screenshots:

- `build_christmas_review/christmas-lan-native-3979fd6713/manifest.json`
- `build_christmas_review/christmas-lan-native-30e853effe/manifest.json`

Repeat with `tools/test-christmas-lan-render.ps1 -Build build_christmas_review`,
then the same command with `-Impaired`. These are automated local networking
and rendering checks, not separate-PC LAN, human balance, complete-route input
playthroughs or FPS benchmarks. Packet duplication/loss is injected through the
existing transport test hook; these native runs do not inject packet reordering.

Eight additional native captures were inspected on the final engine: the three
cookie guns, reload pose, grounded Santa, Kingdom, shared victory and individual
house arrival. The views confirm current equipment, readable health/ammunition,
protected-house ability labels and hidden escaped bodies. All eight processes
exited successfully. Receipt: `build_christmas_review/christmas-q1-captures.json`
(filter by the final engine hash; earlier captures retain their older hashes).

## Initial three-stage campaign validation (before audit)

The Windows build on `feature/christmas-siege-kingdom` completed and its final
review engine SHA-256 is:
`E3CD2008E7BBFA7419F9E5D09FFC815229F30E6ADF7E76B6858F8D0B1D0FA232`.
The earlier delivery records below are retained history, not current results.

The final build passes **495 focused checks with zero failures**:

| Suite | Passed | Coverage |
| --- | ---: | --- |
| Rules | 159 | Three phases, fair continuous rotation, health preservation, wins, late joins, disconnected respawns and snapshots |
| World | 42 | Real capsule traversal, Kingdom routes, house/portal/lake geometry and mountain collision |
| Game integration | 82 | Real attacks, all three cookie guns, finite magazines/reloads, stage equipment, defenses, projectile bounds and bot progression |
| Audio | 29 | All twenty bundled WAV files and actual offline mixer routing/volume/cleanup |
| Health ordering | 41 | Current/new-life health application and stale/duplicate rejection |
| Shelter destruction | 43 | Progressive damage, stage protection, repair and restoration |
| Destruction UDP | 34 | Shared holes, baselines, stage/life validation and reset |
| Mode UDP | 65 | Three actual game instances, stage input, health, pickups, disconnects and synchronized campaign transitions |

Receipt: `build_christmas_review/headless-campaign-final.json`.

Another **26 regression suites pass 2,019 checks** on the final build, covering
other modes and their shared networking/gameplay systems. One additional WWII
suite reports 81 passes and one failure: its old assertion expects Evolution
to have twenty stages, while the unchanged registry has 41 (twenty guns twice,
then Katana). The exact 81/1 result reproduces on the untouched main baseline
`02846b2`; both `world_war_test.cpp` and `pvp_evolution.h` match that baseline by
SHA-256 and were not changed for this feature. This pre-existing fixture failure
is reported separately, not counted among the passing suites. Receipts:
`build_christmas_review/headless-campaign-regressions.json` and
`build_christmas_baseline/headless-campaign-ww2-baseline.json`.

The final rendered LAN soak passes **146 assertions** (58 host, 44 per client),
excluding its three summary rows. Three independent processes each use a real
OpenGL context and the existing localhost UDP connection. Every peer observes
three complete Hunt/Siege/Kingdom rounds and a fresh fourth Hunt: ten stage
states, four shelter restorations, three live destruction states, nine health
and preservation checks, and three shared cookie victories. All participants
serve as Santa before the next cycle. Authenticated weapon pickup/fire requests
consume ammunition and a host-traced bullet damages ground Santa. The damaged
cookie's 78 health survives both stage transitions; Kingdom clears firearms,
lake arrival resolves the shared result, and the winner freeze rejects damage.
Every peer remains connected through the final assertions.

| Rendered peer | Warm private MiB | Final private MiB | Peak private MiB |
| --- | ---: | ---: | ---: |
| Host | 1,873.4 | 1,710.5 | 1,950.6 |
| Client 1 | 1,822.2 | 1,879.3 | 1,962.5 |
| Client 2 | 1,878.4 | 1,922.3 | 1,972.6 |

Repeated weapon-cache requests retain their GPU handles and allocate zero
additional mesh bytes. Post-warmup memory stays within the tested 384 MiB
allowance. Receipt:
`build_christmas_review/christmas-lan-native-d0ff6bccd8/manifest.json`.

**Twelve native captures passed and were inspected on that same engine hash**:
three cookie firearms, reload pose, ground Santa, the siege house, Kingdom,
back gate, Honey Lake, shared result, individual arrival and the original Hunt
route. This review corrected oversized first-person gun framing, legacy ammo
labels showing through replacement panels, the camera-fixture health value,
arrival timing, a blocked-looking portal view and the overly saturated world
presentation. Final images show attached cookie grips and a visible reload,
readable 820/1000 Santa health, the named arrival banner, amber/plum Kingdom
sky, the clear back passage, urgent lake timer and team standings. Native
receipts and asset hashes: `build_christmas_review/christmas-q1-captures.json`
(select entries with the final engine hash; older captures retain older hashes).

This is actual rendered localhost UDP testing on one PC, using scripted player
positions and shortened deadlines. It does not establish physical LAN latency,
human multiplayer balance or sustained FPS. Fixed-frame captures are not a
frame-rate benchmark. The art is original procedural 3D with a generated
surface atlas, not scanned/purchased character assets; the golden honey water
is stylized opaque geometry, not a fluid simulation. Speech is bundled offline
Windows TTS, with original synthesized music/effects. All twenty audio files
were generated and validated; no missing external asset or online service is
required at runtime.

Implementation entry points: `christmas.cpp` and `christmas_game.cpp` own the
campaign/runtime; `christmas_combat.cpp` and `christmas_ground_bots.cpp` own the
mode weapons and ground AI; `level_christmas.cpp`, `christmas_siege_world.cpp`
and the structure files own the new realm and defenses; `christmas_render.cpp`,
`christmas_models.cpp`, `christmas_audio.cpp` and the sky shaders provide the
presentation. `christmas_probe.cpp`, `christmas_lan_soak.cpp` and the two native
PowerShell tools provide repeatable rendered verification.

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

## LAN memory repair and cookie abilities

The reported round-two crash was traced to the rendered Santa weapon. Every
cookie observer called `buildWeaponMesh` on every frame. That function uploaded
new vertex/index buffers and replaced existing GL names without releasing them.
The play-build crash report recorded `std::bad_alloc` at roughly 32 GB committed
memory; an unchanged-build rendered fixture reproduced continuous growth even
with its turn frozen. The round transition was not required to trigger the leak.

Santa now uses the normal lazy held-weapon cache, and `buildWeaponMesh` itself
returns when that weapon already owns live meshes. Repeated draws reuse the
same GPU objects. An opt-in rendered LAN regression checks mesh handles and
upload counts, observes all Santa turns, damages and restores shelter cover,
readies all peers through real rematches, and records committed memory.

The new shield test also exposed a life-ordering issue: a player snapshot could
advance a client's life before the spawn/Christmas state arrived, retaining
the previous life's high vital sequence. The first health packet of the new
life was then rejected as old. A deterministic regression reproduces that
ordering with a previous sequence of 31 and a new-life sequence of 1, alongside
old-life and duplicate-packet rejection checks. Adopting a genuinely newer life
now clears health, hit-feedback and impact sequence metadata. Repeated packets
for the same life keep their sequence guards intact.

Run that regression after building:

```powershell
./tools/test-christmas-lan-render.ps1 -Build ./build_christmas_review
```

The new abilities use the existing authenticated mode-input channel. Cooldowns,
shield consumption, snowball rewards and Santa's firing restriction are host
owned. The updated tests include actual input and movement, damage that exceeds
the shield, replayed requests, current-life validation, and remote gun/launcher
requests during the snow freeze. Mountain regressions compare movement and
ballistic rays against the rendered slopes and exercise diagonal edge/corner
crossings without blocking the main escape route.

The repair build passes **350 focused checks**: rules 103, world 36, actual game
integration 50, audio 17, destruction 28, destruction UDP 26, mode UDP 49 and
health ordering 41. The new ordering regression failed deterministically before
the fix; the final run accepts valid damage while rejecting old-life and
duplicate health packets. Receipt: `headless-christmas-lan-final.json`.

Another **25 regression suites pass 2,003 checks**, covering ordinary PvP LAN,
Palace destruction/LAN, lobby/settings, Rocket Riot, Knockout, Juggernaut, Hunt,
Train, Castel, Wooden Palace, Extraction, gunship, air support, anti-air,
traversal and HUD layout. Receipt: `headless-christmas-lan-regressions.json`.
An additional Armory suite reports 176 passes and 25 failures. All 25 failure
lines reproduce exactly, in order, on the isolated pre-change main build
`02846b2` (543 matching source hashes, zero mismatches). Its five Armory test
files are unchanged through main `9db9037`. These existing loadout/UI fixtures
are not counted among the passing regression suites. Baseline receipt:
`build_christmas_baseline/headless-christmas-armory-baseline.json`.

Final repair engine SHA-256:
`22DD148B6B78277BBAA2C3D5A597B487A94C1FFC9EC94DF346A08C5EBF7EC39A`.

On that exact DLL, the rendered LAN soak passes **119 checks** across three
independent game processes. Each observes nine Santa turns across three match
epochs, including two real ready/rematch launches, nine shelter damage states
and nine restorations. Every peer remains connected through final validation.
Final private memory is 1,668.0 / 1,676.1 / 1,673.7 MiB, compared with warm values
of 1,643.9 / 1,648.4 / 1,643.4 MiB; the peak across the three is 1,801.1 MiB.
Repeated weapon-cache requests preserve the same GPU handles and upload zero
additional mesh bytes. Receipt:
`build_christmas_review/christmas-lan-native-794594291a/manifest.json`.

Four final native captures (`cookie-route`, `cookie-powers`, `blur-hit`, and
`valley`) pass on that DLL and were inspected. They show readable ability
timers, active icing cues, shelter bearing/distance and visible route markers,
the stronger snow impairment with a legible HUD, and the closed mountain rim.
Their hashes and fixture results are in `christmas-q1-captures.json`; other
entries in that manifest retain their earlier build hashes.

This is actual rendered localhost UDP testing on one PC, with shortened turn
deadlines for the regression. Separate physical PCs and human match balance
have not been tested. Fixed-step captures are not a frame-rate benchmark.
