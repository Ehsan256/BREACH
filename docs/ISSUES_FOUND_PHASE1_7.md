# Issues found after Phase 1–7 (December 2026)

This note records the regressions and test/process gaps found while auditing the
Phase 1–7 merges (commits after the mode cleanup/rebase), so later agents do not
reintroduce the same failures.

## 1. Joining clients stuck on "WAITING FOR HOST"

**Symptom:** A LAN client could connect but never received the host session rules,
so the lobby remained on `WAITING FOR HOST`.

**Root cause:** The host-config token appended to the `LCFG` lobby line
(`HC1:key=value,...`) grew beyond the old 255-byte local token buffer / `%255s`
scan width in `src/net.cpp`. The token was truncated or rejected as oversized,
and `hostcfg::decode()` also capped tokens at 512 bytes. The host was sending a
valid config that clients could not parse.

**Fix (`src/net.cpp`, `src/host_config.h/.cpp`):**
- Added shared `hostcfg::WIRE_TOKEN_MAX = 2048`.
- Sized the `LCFG` token buffer and scan width to `WIRE_TOKEN_MAX`.
- Reject trailing unexpected fields (`hcExtra`) instead of silently accepting a
  malformed line.
- `hostcfg::decode()` now accepts tokens up to the shared limit.
- Regression coverage: full-length HC1 round-trip and a loopback `LCFG` sync test
  that verifies the joining client receives the host config.

**Why this was missed earlier:** The host-config framework was added without a
full-size wire-token test, and the old 255-byte magic number existed independently
in several files. As more toggles were appended in later phases, the token crossed
the limit without any single-file change looking suspicious.

**Prevention for other agents:**
- Never hard-code token/buffer limits in networking code; use the shared
  `hostcfg::WIRE_TOKEN_MAX` or a single owner constant.
- Add a boundary test whenever a serialized line format grows.
- Test both the encode/decode functions and the real `LCFG` transport path.

## 2. Main menu flooded with "PRACTICE" shelf entries

**Symptom:** The main menu showed many recent-match rows labelled `PRACTICE`
instead of the actual PvP modes (Death Race, Skyfall, etc.).

**Root cause:** In `Game::deploy()`, recent-match recording happened after
`pvpStart()` rewrote `gameMode` from `MODE_DEATHMATCH` to `MODE_PRACTICE`
(PvP reuses the practice simulation internally). The shelf then recorded
`kind = 0` with mode `MODE_PRACTICE` for every PvP match. `MODE_PRACTICE` is a
valid solo mode, so nothing rejected those entries, and the main menu rendered
each one as `PRACTICE`.

**Fix (`src/game_update.cpp`, `src/settings.cpp`, `src/menu.cpp`):**
- Snapshot the real shelf identity (`pvp` flag and mode id) before `pvpStart()`
  runs, then record the snapshot.
- Do not record solo Practice matches on the shelf.
- Reject `kind == 0 && mode == MODE_PRACTICE` in match validation/encoding.
- Drop legacy mis-recorded Practice rows when loading a config and prune them in
  the menu shelf resolver.
- Regression test: a legacy Practice shelf row is pruned from `PG_MAIN` and is not
  displayed alongside valid favourites/recent matches.

**Why this was missed earlier:** The bug depended on an internal state rewrite
(`gameMode` changing after menu deploy) rather than on a code path named
"practice". Menu tests covered valid favorites/recent matches but never fed a
legacy mis-recorded `0:2:` row through the shelf or covered the order of
`deploy()` state changes.

**Prevention for other agents:**
- Snapshot user-facing identity/mode/map data before functions that repurpose
  internal state fields.
- When one enum value doubles as an internal simulation mode, add explicit
  persistence/display filters and migration cleanup.
- Test legacy persisted data, not just freshly generated data.

## 3. Chaos Playlist fallback branch was unreachable

**Symptom:** Turning Chaos Playlist off could leave a previously rolled mutator
mask active because the cleanup branch was dead code.

**Root cause (`src/menu.cpp`, `RID_QSTART`):** The code assigned
`chaosMatch = matchApplied.chaosPlaylist && matchApplied.mutatorsEnabled;`, then
used `if (chaosMatch) ... else if (chaosMatch) ...`. The second branch could
never execute. The intent was to clear a stale rolled mask when the current
selection has no chaos, while preserving a host-picked manual mask.

**Fix:** Track the previous `staleChaos` value, always run the non-chaos path
(`chaosMatch = false; applyDerived(...)`), and clear the mask only when the
previous match was a rolled Chaos match.

**Why this was missed earlier:** The `else if` condition looked plausible in
review, and `mutators` tests covered pure mask rules instead of the menu's
state transition.

**Prevention for other agents:**
- Avoid repeated-condition `else if` branches after mutating the condition; if a
  branch seems needed, write a test that would reach it.
- Cover menu state transitions between consecutive Quick Play launches.

## 4. Ambush Pass end gantry post inside the truck corridor

**Symptom:** `phase6` route-clearance check reported a collider only `2.03 m`
from the centreline (the test requires `> 4.2 m` for the truck/escort cars).

**Root cause (`src/level_convoy.cpp`):** Checkpoint gantries used the route
tangent, but the start/finish gantries were placed with hand-picked offsets and
tangents. One end gantry post ended up near the curved route, inside the truck
corridor. The geometry was never derived from the actual route at that point.

**Fix:** Place both start and finish gantries on the route endpoint with
`tangentAt(route, index)` so the posts remain the same 5.9 m lateral offset as
checkpoint gantries. `phase6` clearance now passes.

**Why this was missed earlier:** The dedicated Convoy map was authored/merged
after the clearance test existed, but the hand-placed gate positions were not
checked against the smoothed spline at the endpoints.

**Prevention for other agents:**
- Derive all roadside/gate geometry from the smoothed route and its tangent;
  never hand-type a tangent for a curved road.
- Re-run map clearance/geometry suites after any route or prop placement edit.

## 5. LOOT RUN snatch had no reciprocal cooldown

**Symptom:** The `newmodes` test "snatch has a cooldown" failed: after player B
snatched loot from player A, player A could immediately snatch it back.

**Root cause (`src/new_modes.cpp`, `PvpMatch::nmSnatch`):** Only the attacker's
`snatchReadyAt` was set. The victim had no cooldown, allowing instant
snatch-back ping-pong despite the intended cooldown check.

**Fix:** Set `snatchReadyAt = t + 1.5f` on both attacker and victim after a
successful snatch.

**Why this was missed earlier:** The test was present but the Phase 5 loot
contest/extraction changes had already left related assertions failing, so the
cooldown failure was buried in a cluster of stale tests and was easy to dismiss
as test drift.

**Prevention for other agents:**
- When adding a reciprocal interaction, check both sides' cooldown/state rules.
- Keep gameplay code and its tests updated in the same change set; do not let a
  failing suite become background noise.

## 6. Stale tests and fixtures after mode/key-phase changes

These were not runtime bugs by themselves, but they hid real regressions and
made suites fail:

- `src/host_config_test.cpp` still expected the old mode count (19) and old
  default-off list including `mode_convoy`, which now defaults ON with its owned
  map.
- `src/settings_test.cpp` used removed `PVP_SND` (id 3) in recent/favourite
  shelf tests and stale default bindings (`U` now belongs to the Phase 7 emote
  key; `VK_OEM_6` is now the map-editor key).
- `src/settings_test.cpp` still looked up the pause-menu row as
  `"RETURN TO MAIN MENU"`; the row is now `"LEAVE MATCH"`.
- `src/phase6_test.cpp` expected the Convoy ambusher bot goal to be exactly the
  truck centre; Phase 6 intentionally returns a staggered ring point around the
  truck.
- `src/new_modes_test.cpp` did not account for Phase 5 extraction contest rules
  (a bystander remaining in the zone pauses extraction) or for loot points
  overlapping the rotating extraction point, and did not reset progress accrued
  while picking up.

**Prevention for other agents:**
- When tombstoning a mode, removing a mode, or appending a bound action, grep all
  test fixtures for hard-coded mode ids, mode counts, key values, and UI labels.
- Prefer shared constants/enums over magic numbers in tests.
- Run affected suites immediately after merging phase branches; a merge that
  compiles can still leave stale assertions masking new bugs.
- Before dismissing a test failure as stale, verify whether the test's intent is
  still valid under the new rules, and either fix the code or update the test
  with a comment explaining the rule change.

## Verification run

- Build: `.\build.ps1 -SkipOptionalMaps` succeeded.
- Suites passing:
  `hostconfig`, `menutest`, `settingstest`, `mutators`, `newmodes`,
  `phase4`, `phase5`, `phase6`, `phase7`, `matchsettings`.
- `Breach.exe --nettest --mute`: full host-config loopback `LCFG` sync test
  passes; one pre-existing host-load model assertion still fails.
