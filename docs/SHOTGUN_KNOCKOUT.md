# Shotgun Knockout

Shotgun Knockout is a red-versus-blue RPG ball match in Thunderdome Stadium. Both teams use the RPG. Blast the ball into the opposing net, rocket-jump over the defense, and eliminate opponents to contribute points.

- A goal scores **5 team points**. An enemy elimination scores **1**.
- The match lasts **five minutes**. The higher team score wins. A tie enters overtime until one team takes the lead.
- Blue defends the blue goal at the negative-Z end; red defends the opposite end. Players spawn on their own side.
- The ball resets to the center after a goal, with a three-second kickoff countdown. The match waits when either team is empty.
- Each player carries an RPG with replenishing ammunition. Fire at the floor to rocket-jump. Teammates are protected from friendly RPG damage; self-damage remains reduced for rocket jumps.
- Normal blast radius is **4.5 m**, half Rocket Riot's 9 m. The Double Explosions event increases it to 9 m.

The stadium has a continuous circular retaining wall and visible upper containment net. Wide side ramps lead to elevated combat decks while the central pitch stays open. Both end stands carry live, three-dimensional scoreboards with team points, goal counts, and the match timer. The ball uses a curved 32-panel football mesh with recessed seams and subtle illuminated piping; its motion, spin, floor marker, and HUD direction indicator follow the shared ball state.

All ten Rocket Riot events are shared: Blackout, Low Gravity, Speed Demon, Earthquake, Reverse Controls, Bouncy World, Double Explosions, Rocket Rain, Slow Motion, and Instant Reload. Low Gravity doubles jump height in this stadium; Earthquake is three times as strong. Blackout dims the actual scene lighting, while RPG explosions temporarily light nearby surfaces. Ball piping and scoreboard LEDs remain visible without illuminating the whole field.

## Native visual fixtures

`tools/capture-knockout.ps1 -Build <build-directory>` captures the stadium through the game's renderer on a private inactive desktop. `-Only stadium,ball-close,goal,scoreboard` selects individual views. Blackout comparison fixtures are `blackout-day`, `blackout-dark`, `blackout-blast`, and `blackout-recovered`. Every event also has an `event-<name>` fixture.

The goal fixture moves a ball toward the real goal detector, checks the resulting five-point score, and captures the goal animation. The scoreboard fixture explicitly seeds display values; it is a visual setup, not a scoring test. Captures are not substitutes for interactive playtesting or LAN testing. Build hashes and fixture logs are written alongside each capture so results can be tied to the binary used.

For a smaller review or distribution build, `./build.ps1 -Out build_knockout_review -UsePch -StripDebug` retains runtime exports while omitting debug sections from the engine DLL. The normal build remains unchanged when this optional flag is omitted.

## Validation

Validation performed on Windows on 24 November 2026:

- The review build compiled and linked successfully. Twenty focused native suites passed **1,206 checks**, covering Knockout, ordinary PvP networking, Rocket Riot, Hunt, Castel, Train, Juggernaut, and gadget restrictions.
- The four Knockout suites passed **140 checks**: ball collision and containment, goal and kill scoring, overtime, own-side spawning, the two-second respawn delay, kickoff protection, RPG damage and rocket jumps, all ten events, menu integration, snapshot validation, and rematches.
- A complete five-minute bot match used the real update loop, navigation, rockets, health, and scoring. It ended normally with three goals, 283 credited kills, 1,526 blasts, all ten events, and a finite, contained ball throughout. The longest interval without a blast during active play was 1.55 seconds. Separate real-rocket scenarios verified recovery from behind both goal nets.
- A host and two clients communicated over actual localhost UDP sockets. Tests covered remote rocket hits, player damage and death, authoritative team scores, respawn, event synchronization, late joining, disconnect pause/resume, stale packets, and rematches. This is local multi-instance testing, not testing between independent physical PCs.
- Native rendered captures were inspected for stadium layout, the panelled ball, live scoreboards, goal celebration, and blackout. Low- and Medium-quality blackout reduced sampled stadium brightness to approximately 5–6% of daylight; a blast illuminated actual turf and the ball, and daylight returned after the event. Final fixtures also verified that both teams remained active throughout capture.
- A native stadium rendering benchmark with seven passive player models on Intel UHD Graphics 630 averaged **40 FPS** at Medium/85% render scale and **48 FPS** at Low/75%, at 1920×1080 output. The respective 95th-percentile frame times were 30.72 ms and 25.72 ms. Each isolated run used 90 warmup and 360 measured frames. These are rendering measurements, not active eight-player combat or LAN benchmarks, and they do not establish a 60 FPS guarantee on this GPU.

To repeat the Knockout checks:

```powershell
./tools/run-headless-tests.ps1 -Build ./build_knockout_review -Label knockout `
  -Suites knockout-test,knockout-integration-test,knockout-combat-test,knockout-nettest
```

The repository-wide `--alltests` run is **not green**. It reported 3,504 passes and 72 failures before a legacy menu-test access violation stopped the runner. Standalone failures in menu, settings, reload, PvP, armory, and WWII tests were also reproduced using the unchanged main build; all 533 source fingerprints in that build matched main commit `311af578b7c3bc4b012eb4a716595f789ae0ae1c`. Several expectations still describe removed menu shortcuts, older input bindings, or the former 20-stage Evolution roster. Timing-sensitive failures in the broad run are not claimed to be baseline-confirmed. These unrelated suites need their own maintenance; the focused results above do not imply the full suite passed.

An additional network test run alongside graphics captures encountered a logged connection recovery during shot setup and failed two initial ball assertions. An isolated repeat passed all 35 network checks. The test harness now loads lazy assets before opening sockets, waits for synchronized shot setup, and computes aim after connection recovery; gameplay assertions remain unchanged and shots are never retried to obtain a pass. After rebuilding this test-only change, all 35 network checks passed again.

Human match play and LAN testing between separate PCs remain outstanding. All participating players must rebuild because the network protocol changes from 47 to 48.
