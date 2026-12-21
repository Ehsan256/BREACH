# Host config + mode cleanup (Phase 1)

## Removed modes

Three PvP modes were removed from every player-facing surface (mode picker, Quick Play,
lobby browser, Match Settings mode switch, briefings/help, docs and mode counts):

| Mode | Id | Why |
|---|---|---|
| Search & Destroy (`PVP_SND`) | 3 | Bomb plant/defuse mode (`src/modes.cpp`: carrier, plant at A/B, defuse, fuse). |
| Castel (`PVP_CASTEL`) | 8 | Single-map-locked: only the Wooden Palace map (`castleAuthored`, menu forced `woodenPalaceMapId()`). |
| The Train (`PVP_TRAIN`) | 10 | Single-map-locked: only the Train map (`trainAuthored`, menu forced `trainMapId()`). |

Kept, including fixed-arena/fun modes: Team Deathmatch, Free-for-All, Domination,
Kill Confirmed, Hardpoint, Evolution, World War 2, Hunt, Throwing Knives,
Juggernaut Relay, Rocket Riot, Shotgun Knockout, Christmas Nightmare, Infection,
Death Race, High Value Target (16 PvP modes), plus Survival / Practice / Zombie /
Extraction / Gauntlet. World War 2 (two maps), Hunt (its hunt maps) and the fixed
arenas (Death Race / Christmas / Rocket Riot / Knockout) were kept deliberately.

Tombstone rules:

- Enum/wire ids, names and dormant simulation code stay (`PVP_COUNT` was 19 then; Phase 3 appended five modes → 24) so
  old saves, favourites, recents, Quick Play ticks, configs and net lines decode safely.
- `pvpModeRemoved(mode)` in `src/pvp.h` is the single gate: `PvpRules::supports()`
  refuses removed modes on every map, rule registration strips their mask bits,
  `Game::pvpStart()` refuses them, menu activation refuses them, Quick Play excludes
  them (`menuQuickMode`), and net session sync sanitizes them to Team Deathmatch
  (`pvpSanitizeMode`, host and client).
- Old references migrate instead of crashing: settings load clears removed Quick Play
  ticks and drops removed recent/favourite shelf entries; `deploy()` sanitizes a stale
  selection to Team Deathmatch.
- The Wooden Palace and Train **maps** remain playable in surviving modes
  (TDM/FFA/Infection/Practice etc.).
- Deleting the dormant S&D/Castel/Train simulation, assets and their suites is deferred;
  nothing player-facing can reach them.

`NET_PROTO` is **100**: the `LCFG` lobby line gained the host-config token below and
removed modes can no longer be hosted, so older builds are refused at the handshake.

## Host-config framework (`src/host_config.h`)

Reusable host-owned feature toggles. One registry entry drives defaults, UI, sync,
persistence and enforcement, generalizing the old hand-wired dropkick host setting.

Toggles (all default ON):

| Key | Label | Values | Field |
|---|---|---|---|
| `dropkick` | DROPKICK | OFF / NORMAL (35 dmg + knockdown) / HEAVY (55 dmg + knockdown) | `matchset::Config::dropkick` |
| `team_switch` | ALLOW TEAM SWITCHING | OFF / ON (team modes only) | `matchset::Config::allowTeamSwitch` |
| `mutators` | MUTATORS | OFF / ON (master switch, Phase 2) | `matchset::Config::mutatorsEnabled` |
| `chaos_playlist` | CHAOS PLAYLIST | OFF / ON (Phase 2) | `matchset::Config::chaosPlaylist` |
| `mode_skyfall` | MODE: SKYFALL | OFF / ON (Phase 3) | `matchset::Config::skyfallEnabled` |
| `mode_prop_panic` | MODE: PROP PANIC | OFF / ON (Phase 3) | `matchset::Config::propPanicEnabled` |
| `mode_derby` | MODE: DEMOLITION DERBY | OFF / ON (Phase 3) | `matchset::Config::derbyEnabled` |
| `mode_loot_run` | MODE: LOOT RUN | OFF / ON (Phase 3) | `matchset::Config::lootRunEnabled` |
| `mode_evolve` | MODE: EVOLVE! | OFF / ON (Phase 3) | `matchset::Config::evolveEnabled` |

Phase 3 mode toggles: OFF removes that mode from selection, Quick Play and
match start on host and clients. `NET_PROTO` is **102** (PV `NM` extension,
Death Race `DB` flag, these toggles). See [NEW_MODES.md](NEW_MODES.md).

Phase 2 also rides the selected mutator bitmask on the same token as
`mutator_mask=<int>` (persisted as `hostcfg_mutator_mask`); it is not a toggle
row — its per-bit rows live in the menus. See [MUTATORS.md](MUTATORS.md).
`NET_PROTO` was **101** for that addition (102 since Phase 3).

How it works:

- **Default ON** — `ToggleDef::defaultValue` is non-zero for feature toggles;
  `hostcfg::applyDefaults()` and a fresh `matchset::Config` agree.
- **Host-set, shown in lobby/match settings** — rows are generated from the registry
  in the setup and multiplayer/lobby pages (`RID_HOSTCFG0 + i` in `menu.cpp`) and in
  Match Settings > Match under "HOST FEATURES (DEFAULT ON)" (`M_HOSTCFG0 + i` in
  `match_settings_ui.cpp`). Only the host (or an offline player) can change them;
  clients see the host's values disabled.
- **Synced** — `Net::configureSession` appends `hostcfg::encode()` —
  `HC1:dropkick=1,team_switch=1` — to the `LCFG` line. Clients validate the token
  before mutating session state and `hostcfg::decode()` it over `sessionRules`, so the
  host value always wins. Unknown keys are ignored (newer host), values clamp,
  malformed tokens reject the whole `LCFG`. The legacy dropkick/team-switch flag bits
  are still written for log readability; the token is authoritative.
- **Persisted host preference** — choices save as `hostcfg_<key>=<value>` in
  `breach.cfg` (`Settings::hostTogglePrefs`, settings.cpp) and are re-applied by
  `Game::msScopeReset()`; unknown keys are dropped on load, values clamp on apply.
- **Host-enforced** — enforcement reads `matchApplied` on the host (e.g. the dropkick
  gate/damage cap in `game_net.cpp`/`net.cpp`, team-switch checks in
  `match_settings_game.cpp`). A client cannot re-enable a disabled feature: its
  `matchApplied` is overwritten by the host sync.

### Adding a toggle in a later phase

1. Add an `int` or `bool` field to `matchset::Config` (`src/match_settings.h`) with an
   ON default, and include it in `Config::operator==`/`clamp()` if needed.
2. Append one row to `TOGGLES` in `src/host_config.cpp`: stable `key`
   (`[a-z0-9_]`, never rename/reuse), `label`, `help`, `defaultValue` (non-zero),
   `valueCount`, `valueNames`, the field pointer, `teamModesOnly`.
3. Read the field where the feature is enforced, on the host.

No menu, lobby, save-file or wire-format edits are needed. Bump `NET_PROTO` only if
the new toggle changes gameplay semantics older peers must not join (the token itself
is forward-compatible: older builds ignore unknown keys, but the handshake still
requires equal protocol numbers).

Tests: `--alltests --suites hostconfig` (mode enumeration, removed-mode migration,
registry defaults, HC1 sync encode/decode, preference round-trip), plus updated
`menutest`, `matchsettings`, `modetest`, `castel` and `train-game` suites.
