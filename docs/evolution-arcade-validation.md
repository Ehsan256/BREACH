# Evolution arcade validation

Validated on Windows using the native executable, isolated inactive desktops, and the existing UDP networking stack. Main was `4f049e5` when this branch was created and remained unchanged at the final fetch.

The final build passed all **201 focused checks across eight suites**. Its engine SHA-256 is `654A12C373B3F9F07CF5FF359309C39EF74D9D49AFAACDB8552A821C54FFA2EB`.

## Gameplay and networking

The individual suites exercise actual game functions, including movement, valid damage/kill processing, weapon reloads, decoy deployment and shooting, respawn/life ownership, and replay recording. UDP cases use separate host/client instances and real localhost sockets.

| Check | Result |
| --- | --- |
| Promotion Rush, rivalries, awards and reset behavior | 28 passed |
| Rush/rivalry UDP state and duplicate events | 6 passed |
| Decoy gameplay, geometry and lifecycle | 26 passed |
| Decoy UDP authority, reconnect, loss and duplication | 19 passed |
| All three chaos events, physics, reloads and expiry | 26 passed |
| Chaos host/client state and late join | 19 passed |
| Recorded replay, delivery ordering and impaired UDP | 43 passed |
| Match settings | 34 passed |
| Existing Evolution rules and weapon handling | 118 passed |
| Existing full weapon ladder through actual UDP combat | 139 passed |
| Existing Hunt multiplayer | 75 passed |
| General networking | 79 passed |
| Extraction combat multiplayer | 22 passed |

The real movement test measured ordinary speed at 5.242 m/s and Promotion Rush at 6.293 m/s. Promotion grants a bounded two-second boost; death, respawn, expiry, and repeated kills are checked independently. Rivalry tests cover domination, revenge, stale events, per-round resets, and more than three deaths at one weapon stage.

Decoy checks include one charge per life, preservation across promotion/reconnect, actual shot disruption, no health/kill/stage award, collision routing, and bullets continuing to a real target behind the projection. Impairment tests inject packet loss and duplicate datagrams; they do not simulate network latency.

Replay checks include actual lethal Katana damage, recorded poses and camera playback, local skipping while the host finishes uploading, incomplete footage, duplicate frames, header-last delivery, and start messages arriving before footage or its checksum. A connected Game client also received deliberately reversed dependencies over real UDP with loss and duplicates: all 72 messages arrived, 47 retransmissions occurred, reliable storage did not overflow, and playback never displayed partial footage. Winner, death state, and recorded endpoint remained consistent.

## Rendered checks

Thirteen native scenes were captured and inspected: Rush, domination, revenge, awards, held projector, decoy launch/running/shattering, chaos warning, low gravity, launch pads, Overclock, and the final-kill replay. Inspection identified and corrected overlapping subtitles, small replay captions, and an obstructed decoy test camera. Launch pads were visibly grounded; the copy used an animated operator; the replay showed both recorded actors and map cover.

The replay was captured again on the final binary after the receiver-ordering fix. The other twelve inspected scenes retain their previous build hashes; their presentation code was unchanged by that fix.

The replay fixture records a three-second approach, applies real lethal Katana damage, and captures the actual replay camera at impact. It does not invent a trajectory from the players' final positions. Live particles, projectiles and casings are hidden during playback so they cannot appear before their recorded impact.

## Regression limitation

The full runner completed **49 of 50 suites successfully**, with 4,425 passing checks. The sole failing suite was Zombie T46's worst-update-time threshold: its three map cases recorded 138.245, 125.319, and 68.324 ms, exceeding 25 ms. Corpse bounds and frozen-enemy checks passed. An isolated feature-build repeat passed 182 checks and failed one timing case at 31.778 ms.

This timing sensitivity predates these changes: the earlier main-production validation in `build_hunt_final/headless-hunt-all-alltests.log` recorded the same T46 failures at 33.990 and 42.039 ms. The fresh unchanged-main standalone comparison passed all 183 checks, with worst updates of 13.573, 15.095 and 17.542 ms. These results show variability; they do not establish a clean timing pass for this feature branch. No Zombie timing assertion was relaxed.

Separate physical LAN computers and extended human matches were not tested. Native screenshot fixtures are controlled visual checks, not frame-rate benchmarks. Replay records the winning actors; map geometry stays in its match-end state rather than rewinding destruction.

## Local evidence

The ignored `build_evolution_arcade_review` directory retains the build logs, `headless-release.json`, `headless-replay-order.json`, earlier regression manifests, per-suite logs, thirteen screenshots, and `evolution-after-captures.json`. Manifests contain executable paths, binary SHA-256 values, commands, native exit codes, and actual validation output. See [the feature guide](evolution-arcade.md) for reproduction commands.
