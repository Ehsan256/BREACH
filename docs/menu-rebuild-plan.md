# Menu rebuild and host-controlled multiplayer

Status: audited on 2026-11-10. Implementation is in progress; see the repository
changes and build logs for the implemented scope and verification results.

## Design direction

Reading this as a native tactical shooter menu overhaul for players who want to
start and manage matches quickly, with a clean military presentation inspired
by modern Call of Duty menus and grounded in BREACH's existing identity.

Keep Bahnschrift, charcoal surfaces, square controls and amber selection from
`DESIGN.md`. Use actual battlefield images, clear visual hierarchy and short
descriptions. Design variance 4/10, motion 3/10, density 4/10. This remains a
native C++/OpenGL interface; web frameworks and marketing layouts do not apply.

## Audit findings

Inspected `menu.cpp`, `menu_draw.cpp`, `menu_layout.h`, `lobby.cpp`, `net.cpp`,
`net.h`, `mapdef.h`, `pvp.h`, `pvp.cpp`, `pvp_bots.cpp`, and the match-settings
logic/UI. Captured the existing host setup and mode browser at 1280x720 using
the existing executable in `build`.

1. Setup is a long row list. Match rules, personal equipment, network type and
   lobby details compete for the same space. The right panel mostly repeats
   text. The mode browser already scrolls at 720p.
2. Players choose MODE and then a separate PVP MODE. Competitive choices are
   cycled through the current map's support list in `menuAdjust(RID_PVPMODE)`.
   Some special modes instead use separate home/browser entries.
3. Map restrictions are repeated in list construction, cycling, activation and
   special-mode handlers. Several selections also move the map implicitly.
4. The host is opened while configuring. The rehost helper calls `Net::host`,
   which calls `leave()` and clears peers. Editing setup is therefore coupled
   to destroying the session.
5. `updateMenu` deploys the host when `peerCount() > 1`. Joining clients also
   auto-deploy when connected. There is no reliable pre-match waiting experience
   controlled by the host.
6. `msSettingsEditable`, `msBotsAvailable`, and map/mode/restart actions reject
   every active network session, including the host. Rule overrides also bypass
   LAN. The message saying the host owns settings does not mean the host can edit.
7. PvP bot creation and update explicitly refuse LAN. Human count is hardcoded
   to one. PvP removes participants without a corresponding `NetPlayer`, which
   would remove newly enabled LAN bots. Existing enemy replication alone does
   not supply a complete PvP bot identity, team, equipment and combat lifecycle.
8. Map metadata has `thumbKey`, blurb and tags, but there is no map/mode thumbnail
   collection or menu thumbnail renderer in the inspected paths.
9. Capacity limits differ: network humans 8, PvP participants 16, offline bot
   presets 7. The new interface must display and enforce the correct limits.

Baseline checks on the existing binary:

- `--menu-test --mute`: 37 passed, 1 failed: selecting Hunt on the same map
  replaces an incompatible co-op host.
- `--matchsettingstest --mute`: 1 failure: round duration override reaches the
  match clock.
- These are audit baselines, not validation of new code. Reproduce from a fresh
  build before implementation and fix the underlying behavior during the work.
- Captures: `build/menu-audit-host.bmp`, `build/menu-audit-modes.bmp`.
- Logs: `build/menu-audit-baseline.log`, `build/menu-audit-match-settings.log`.

## Proposed navigation and screen behavior

Home has Play, Multiplayer, Armory, Profile, Settings and Exit. Existing special
experiences remain available through the mode browser, with optional shortcuts.

Solo: Play -> choose mode -> choose compatible map -> setup -> Start Match.

Multiplayer: Multiplayer -> Create Match or Find Match. Create opens a lobby
with useful defaults and editable Mode, Map, Rules and Bots. Find Match retains
LAN discovery and direct IP entry, with explicit errors and compatibility info.
Joining enters the lobby and waits for the host. Only the host starts a match.

Mode selection uses named image cards grouped into Competitive, Co-op and
Special experiences. Show Team Deathmatch, Free-for-All, Domination, Search &
Destroy, Kill Confirmed, Hardpoint, Evolution, Knives, WWII, Castel, Hunt and
The Train directly where playable. Show Survival, Zombie and Extraction where
supported; Practice belongs to solo. Remove the need to understand the internal
MODE_DEATHMATCH/PVP mode split or a separate LAN co-op/PvP toggle.

Choose mode first. The map browser shows supported maps as image cards with
name, short description and selected state. A fixed-map mode explains its map.
When changing mode, retain a compatible current map; otherwise show the proposed
replacement before committing. Browsing cards does not alter the live session
or rebuild the world. Confirming commits the validated setup together.

Proposed multiplayer lobby layout:

```text
BREACH    PLAY / MULTIPLAYER / ARMORY / PROFILE / SETTINGS

PRIVATE LAN MATCH                              HOST: player
+-------------------------+-----------------------------+
| SELECTED MAP IMAGE      | PLAYERS / TEAMS              |
| Map name                | Host                        |
|                         | Friend                      |
+-------------------------+ BOT / skill / team          |
| MODE IMAGE + MODE NAME  | Open slots                  |
+-------------------------+-----------------------------+
| Change Mode  Change Map | Rules    Bots               |
+-------------------------+-----------------------------+
| Your Operator / Loadout | START MATCH                 |
+-------------------------+-----------------------------+
Back                              Input hints / LAN status
```

Use one clear primary action, a persistent roster, visible host label and concise
restrictions. Clients see synchronized match details and "Waiting for host";
they can change their own operator/loadout and permitted team choice. The host
can edit match controls. Do not hide the roster behind a settings tab.

Settings keep their six sections; Armory/Profile keep their specialized screens
while adopting consistent navigation, focus and Back behavior. Pause separates
personal Settings from Match Controls. Preserve explicit quit/leave confirmation.

## Host authority and application rules

Create a shared session configuration with a revision and match epoch. It owns
mode/map selection, applicable rule values, capacity and bot roster. Keep personal
preferences separate. A host-side validator checks compatibility, ranges, mode
restrictions and capacity before committing. Client-originated attempts to mutate
host settings must be rejected in the network/game layer as well as disabled in UI.

| Change | Intended behavior |
| --- | --- |
| Map or mode in lobby | Host commits validated setup; peers remain connected |
| Start match | Explicit host action; peers load the same configuration/epoch |
| Friendly fire, supported ammo rules | Host applies to shared simulation and publishes new revision |
| Round duration/freeze | In lobby applies at start; during play queues for next round/restart with an explicit label |
| Add/remove bot, bot skill/team | Host action; safe spawn/removal and authoritative roster update |
| Player capacity | Count humans plus bots; never evict a human implicitly; trim bots explicitly if needed |
| Map/mode during play | Host confirms restart/change; shared loading transition retains the session |
| Joining a running match | Receive full current configuration, epoch and roster before spawning |

Hunt remains human-only. Preserve Extraction's campaign restrictions and authored
constraints for Train/Castel/WWII. Co-op wave enemies remain separate from PvP
team bots. List unsupported settings with a useful reason. Keep cheat/god-mode
options offline initially; network practice modifiers need shared enforcement.

## Implementation sequence

1. **Baseline and compatibility model.** Fresh build, reproduce failures, create
   one mode catalog and compatibility API used by menu, lobby, launch and in-match
   actions. Handle legacy LAN spawn fallbacks explicitly. Verify every registered
   map/mode pair; do not rely solely on incomplete metadata bits or current-map
   selection. Identify whether rule registration currently requires world building.
2. **Menu foundation and visual preview.** Extend the native layout/control model
   for image cards, tabs and roster panels. Share geometry between draw, hit testing
   and keyboard/controller focus. Rebuild home, mode browser, map browser and setup.
   Validate these representative screens visually before extending the shell to
   remaining menus. Preserve working Armory/Profile behavior.
3. **Thumbnail assets.** Capture actual maps at authored camera positions and use
   recognizable gameplay scenes for mode cards. Store a stable asset manifest using
   map keys and mode IDs; cache textures, provide missing-image fallback and include
   assets in release packaging. Thumbnails must not require rebuilding maps while
   browsing. Do not use official COD artwork or imply official COD affiliation.
4. **Persistent lobby and start flow.** Separate connection readiness from match
   start. Remove peer-count auto-deployment. Replace `Net::host` configuration
   resets with host-owned updates that preserve sockets/peers. Add configuration
   synchronization, roster, host start, loading state and late-join state transfer.
   Reuse existing lobby ready/countdown primitives where appropriate.
5. **Network match controls.** Route editable settings through shared authority
   and validation. Publish reliable committed changes with revision/epoch guards;
   reject stale updates and client mutations. Apply supported rules consistently
   across host and clients. Wire host in-match map/mode transitions through the
   existing rematch lifecycle rather than dropping into offline deployment.
6. **Host-controlled PvP bots.** Run AI only on host. Extend roster, snapshots and
   combat routing for bot identity, team, equipment, health/life, movement, deaths,
   respawns, objectives and scoreboard. Audit assumptions that every combatant is
   a connected human, including disconnect cleanup, damage, projectiles, killcam
   and team balancing. Handle join/full capacity and bot removal while carrying
   objectives. Retain human-only/fixed-mode restrictions.
7. **Integration and verification.** Finish pause/settings navigation and browser
   states, package images, update docs and network protocol compatibility. Source
   currently declares `NET_PROTO=31`; README's protocol 30 is stale. Bump from the
   source value if wire formats change and document matched-build requirements.

## Acceptance and verification

- Select a desired competitive mode without first selecting a supporting map.
- Mode/map browsing has images, clear names and no silent session mutation.
- Host can configure a lobby, let friends join, then start explicitly. Editing
  setup keeps joined players connected. Clients cannot start or change rules/bots.
- Host can add/remove supported PvP bots and change permitted match rules before
  and during play. All players see consistent teams, combat, scores and settings.
- Test late joins, full lobbies, bot capacity, host loss, invalid packets, stale
  configuration updates, map changes and round transitions over real loopback UDP.
- Test LAN bots on both host and client for damage in both directions, friendly
  fire, respawns, objective ownership and cleanup, not just roster serialization.
- Run focused menu, match-settings, lobby, PvP lifecycle and network tests, then
  relevant full regression suites. Resolve the two baseline failures.
- Capture home, mode/map browsers, host/client lobby, rules/bots, server browser
  and pause at 1280x720, 1920x1080 and 1024x768. Inspect text clipping, readable
  contrast, scrolling, controller focus, hit targets, missing images and errors.
- Physical controller and two-machine LAN playtesting remain separate acceptance
  checks; automated input and loopback tests cannot establish those results.

The menu rebuild and multiplayer authority work should be reviewed as separate
milestones, but both are required to fulfill the requested behavior.
