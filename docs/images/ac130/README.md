# AC-130 native capture gallery

These are two baseline and fifteen updated native game screenshots, captured on an inactive Windows desktop. Every PNG is a full-size, lossless conversion of the original BMP; RGB pixel hashes were checked after conversion. There is no retouching, compositing, resizing, or generated imagery. [captures.json](captures.json) records image dimensions, engine and image hashes, actual simulation state, trajectory plans, and available GPU query samples.

The updated fixtures use real gunship activation, designation, collision, damage and normal simulation updates on Saint-Martin 1944 (map 24, WWII PvP). Actors are an offline authoritative fixture; these pictures do not establish LAN synchronization. See the separate [validation report](../../ac130-validation.md) for network tests. Captures are muted.

## Baseline

The preserved executable supports only these two original probe views. They are different camera views, not a matched full-sequence comparison.

- [Original aircraft](airstrike-before-aircraft.png)
- [Original sensor impact](airstrike-before-impact.png)

Baseline engine SHA-256: `75C0147512167EED1D69EEFC0D82585DACE52EF1DDF7329BBC79B0B65899FF38`.

## Updated sequence

Age is elapsed simulation time since the designation. The numbered impact mask identifies which actual bomb collisions have happened.

| View | Age | Observed result |
| --- | ---: | --- |
| [Acquired](airstrike-after-acquire.png) | 0.333 s | Amber boundary and three countdowns; target HP 100. |
| [Rack release](airstrike-after-release.png) | 0.883 s | Aircraft and emerging ordnance share the release transform. |
| [Separation](airstrike-after-separate.png) | 1.333 s | Distinct finned bombs separate below the aircraft. |
| [Fall from ground](airstrike-after-fall.png) | 2.667 s | Actual flight path; distant ordnance is small against the aircraft and sky. |
| [Imminent](airstrike-after-imminent.png) | 4.183 s | Urgent boundary; no impacts yet and target HP 100. |
| [First impact](airstrike-after-impact.png) | 4.683 s | Mask 1; target HP 0, one death; following bombs remain airborne. |
| [Peak impact](airstrike-after-peak.png) | 4.933 s | Mask 3; dust, fire and remaining danger boundary. |
| [Aftermath](airstrike-after-aftermath.png) | 8.383 s | Mask 7; warning cleared, smoke/debris remain; roster has normally respawned with one recorded death. |
| [Sensor impact](airstrike-after-sensor-impact.png) | 4.683 s | Actual kill; warning panel clears the control footer. |
| [Roof collision](airstrike-after-roof.png) | 4.600 s | Real roof truncates the trajectory; covered target stays HP 100 with zero deaths. |
| [Two designations](airstrike-after-multi.png) | 5.017 s | Two live strikes; earliest pending impact is 0.1 s in both banner and world label; one target death. |
| [Ultrawide](airstrike-after-ultrawide.png) | 4.183 s | Native 1920×810; warning remains within the screen. |
| [Small display](airstrike-after-small.png) | 0.333 s | Native 1024×768; warning and standard HUD remain separate. |
| [Night imminent](airstrike-after-night.png) | 4.183 s | Boundary visible against dark terrain; target HP 100. |
| [Night impact](airstrike-after-night-impact.png) | 4.683 s | Actual impact and target death under night lighting. |

The night fixtures apply the existing Night Depot environmental lighting preset to the supported Saint-Martin map. The roof view preserves real building occlusion, so its impact is partly hidden by the structure.

![Acquisition boundary](airstrike-after-acquire.png)

![Bomb separation](airstrike-after-separate.png)

![Impact and following ordnance](airstrike-after-peak.png)

![Sensor impact](airstrike-after-sensor-impact.png)

## Build provenance and limits

Fourteen single-designation views use engine SHA-256 `B31E660D939DD369AFA3196451972DBFDEC7F9842C692B2DCB09D7757EC436FE`. The two-designation view was recaptured with `92EF0429CDA9B00BA1734544EF674F0C02C99B82DBF6B43C9757ED1B197434FA` after correcting the main banner's multi-strike selection: actual exposure takes priority, then earliest pending impact. Single-designation rendering was unchanged by that correction.

All included capture processes exited successfully and reached their required actual states. Some earlier 60-second attempts timed out during GPU contention, and one was paused to let network tests run. Those attempts are excluded. The helper now permits 120 seconds without changing graphics settings or simulation.

The fixed-step demo log's `60 fps` text is not measured rendering performance. Available GPU query samples in these successful captures span 4.20–186.69 ms on Intel UHD Graphics 630 with uncontrolled concurrent workload; the final two-designation sample is 7.07 ms. These samples do not establish sustained frame rate. At the captured instants, observed maxima were 90 particles, 15 debris objects and 3 lights; these are observations, not system limits. The gallery verifies specific rendered states, not continuous animation smoothness or audible mix quality.
