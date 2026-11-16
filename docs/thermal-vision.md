# Thermal vision

Press **T** during play to toggle thermal vision in Survival, Practice, Zombie, Black Water Extraction, and PvP modes including Evolution, WWII, Castel and The Train. It has no battery, charge limit, duration or cooldown. Living characters appear hot against a cool environment; normal walls, roofs and cover still occlude them. Weapons remain readable in their normal first-person materials.

The selected view survives ordinary respawns and pauses, but is inactive while dead, downed, spectating, in menus or on a result screen. A new match starts with it off. Aircraft thermal remains independent: C130 keeps its own sensor while the portable toggle is unavailable inside the aircraft view. Returning to the player restores the selected portable view.

Hunt disables portable thermal for both roles so it cannot reveal prop disguises. Its Hunter instead has three approximate area scans on E. See [the Hunt refactor](hunt-prop-refactor.md) for current behavior and validation; the dated results below describe the earlier thermal implementation.

**K** is now the default push-to-talk key, so T never also opens the microphone. Both actions are rebindable under Settings / Controls. Existing configurations gain the new defaults; conflicting legacy T/K actions move to their free original key or another unused key without resetting unrelated controls. Explicit saved thermal and voice bindings are retained.

## Validation — 2026-11-04

The Windows build passed 66 settings checks and 176 Hunt checks, including 52 thermal checks. Coverage includes every game/PvP mode, two-press toggling, held-key repeat, ten hours of simulated elapsed time without expiry, menus, death/downed/spectator states, new-round reset, aircraft independence, both Hunt roles, cover, jamming and temporary EMP/Overdrive interference. The real loopback Hunt UDP suite passed all 37 checks, including recipient visibility filtering and an eight-player round. Separate physical LAN computers and microphone audio capture were not tested.

The full regression run passed 34 of 35 suites (3,669 logged PASS lines). Its only failing check was Zombie T46's wall-clock timing limit. An isolated rerun passed T46 on every map but reproduced the existing T44 map-two frozen-horde failure. The unchanged pre-tunnel baseline logs already contain both failures; no Zombie code or test thresholds were changed for thermal vision. These remain documented test limitations rather than a claim of a completely green full suite.

Five native 1280×720 captures were visually inspected on the final build: PvP ON, PvP OFF, Zombie, Extraction and an active Hunt Survivor view. They show warm character meshes, cold environments, a readable toggle badge, normal rendering restored after the second press, and the PvP barricade occluding the covered actor's lower body. Extraction uses its actual imported Brute model. First-pass Hunt/Extraction fixture setup and framing were corrected before the final captures were accepted; the 176 Hunt checks still passed after that fixture-only rebuild. Reproduce with `tools/capture-thermal.ps1 -Build <isolated-build-folder>`; the helper uses a private inactive desktop and records the engine hash, input/visibility/phase checks and images in `thermal-after-captures.json`. Scripted captures are not performance benchmarks or separate-PC playtests.
