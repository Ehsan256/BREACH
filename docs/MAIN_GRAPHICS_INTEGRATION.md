# Main / graphics integration — 2026-11-17

The graphics branch integrates `origin/main` at `2504a7d`, fetched in
`D:\Game\BREACH`. The separate `D:\Game\BREACH-main` working folder is untouched.
Incoming features include Juggernaut Relay, Rocket Riot / Blast Foundry,
Desert Eagle model/handling/balance changes and the optional local classic AK
loader. The 50 additional weapons, profile version 13, graphics pipelines,
Fullscreen/Windowed and Very Low options remain present.

Both branches changed the network contract independently. Combined protocol 45
rejects previous main protocol 43 and arsenal protocol 44, while retaining the
roster-count handshake and authenticated launcher source. All 59 suites are
registered: eight incoming suites plus the graphics suite, with neither branch's
coverage overwritten by its conflicting suite indices.

Merge resolution combines depth/physical material handling with the new weapon
finishes and animation branches. Rocket Riot cover participates in the existing
level build/shadow path; original arsenal launch profiles, source identity,
cadence, recoil, reload and procedural fallbacks remain intact. Menu action IDs
preserve Display Mode and append the two new modes.

The old graphics capture range stopped at 26, omitting Pool Day (27). The range
now includes Blast Foundry (28). The earlier 27-view settings sweep covers IDs
0–26; it did not establish coverage of every registered map.

Main's optional builder imported the local classic AK into ignored runtime
files. Its game geometry/maps are separate from the original/CC0 overhaul asset
library. Those source/runtime game files remain local and are not added to Git.
Importer synthetic checks pass 12 tests, with three optional source-audit tests
skipped when no source is explicitly supplied.

The combined build compiles, copies/verifies 1,001 runtime asset files and passes
all 59 suites / 5,686 checks. Focused incoming checks pass: 18 Desert Eagle,
26 classic AK, 20 AK parser/installed-asset, 63 Rocket Riot rules, 27 Riot game,
30 arena, 66 Juggernaut rules and 24 Juggernaut game assertions. Standalone
results are 80 network, 201 zombie, 37 Riot network, 28 Juggernaut network,
20 Desert Eagle network, 81 Hunt network, 139 Evolution network and 27 RPG checks.

The standalone air-support invocation initially fails one stale fixture that
expects automatic respawn in ordinary PvP. The corrected fixture verifies that
the spent marker stays spent after cooldown, then simulates Space and requires
exactly one new authoritative life/marker. All 27 checks pass. Only
`air_support_test.cpp` recompiles; production behavior is unchanged. The original
failed result is preserved. The 59-suite pass precedes this test-only correction.

The initial engine is `07D650A5BF5D65BCD0FA2310C2DD9FB0A4271FF14AD1DFE3053A5B4EF2F26282`.
The fixture-corrected engine is
`CDA082C9A1BFB8106AD92AC4BC1CE6ED7675D9B58FB8BAE5C88C82B9E110C69A`.
The unchanged Desert/Asterion baseline and post-profile-cycle image both match
the pre-merge image exactly. At the user's explicit request, further testing and
captures stopped before the remaining native review and saved-mode checks.
Completed captures/logs are retained; unreviewed captures are not accepted as
finished visual validation. No GPU benchmark acceptance is claimed.

The current implementation is delivered to `D:\Game\BREACH\build\Breach.exe`.
The previous playable binaries, assets and configuration are copied intact to
`C:\Users\CNE\.cache\BREACH-review-runtimes\delivery-backup-20261117-1329`.
Player configuration is preserved. This delivery does not mark the complete
graphics plan finished; see [remaining work](GRAPHICS_REMAINING.md).
