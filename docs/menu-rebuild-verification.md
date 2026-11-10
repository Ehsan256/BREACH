# Menu rebuild verification, 2026-11-10

Implemented native image cards for mode/map selection, direct competitive mode
choices, compatible map filtering, persistent host configuration, explicit host
start, shared host rules, host-simulated LAN PvP bots, manual Space respawn and
an illustrated gadget picker. Added 27 renderer-captured battlefield thumbnails.
The gadget picker uses native equipment silhouettes, keyboard selection and an
explicit Save action; saving does not respawn the player. Y opens it while dead.

Built `build/mw4_engine.dll` successfully with `build.ps1`. Network protocol is 32;
all players must update. The executable host itself was unchanged.

Runtime results:

| Check | Result |
| --- | --- |
| Menu | 43 passed, 0 failed |
| Match settings | Passed, 0 failures |
| Player experience, including LAN bot replica checks | Passed, 0 failures |
| Real UDP PvP | 48 passed, 0 failed |
| Broad PvP | 84 passed, 3 failed groups |

Broad PvP failing groups cover packet validation, existing gadget cycling/HUD
expectations and Evolution launcher behavior. These remain unresolved; the broad
suite is not green. This work did not establish a pre-change baseline for that
suite. Menu and match-settings failures observed during the initial audit were
resolved (the timer fixture now accounts for its own 50 ms simulation tick).

The first UDP attempt was stopped at 35 seconds by the harness; a subsequent run
with enough time completed all 48 checks successfully. Logs are under
`build/menu-rebuild-*.log`; `mw4.log` appends across invocations, so some earlier
copied logs also contain historical results. The final UDP log was cleared first.

Rendered checks passed for the mode browser and setup at 1280x720, and the mode
browser at 1024x768. Captures are in `build_menu_preview`: `modes-final.bmp`,
`host-final.bmp`, `modes-1024-final.bmp`. The host screenshot uses the menu capture
hook without opening a live socket. Some mode cards share a compatible-map image.
Physical controller, two-machine LAN, 1920x1080 and gadget picker visual checks
remain unverified.

Implementation and verification exceeded the requested ten-minute window.

## Follow-up: multiplayer Space respawn

Reproduced a stuck corpse with one keyboard tap while the host's cooldown trailed
the client's display. The old fixture repeatedly pressed Space and masked the
problem. Before the correction, the focused real-UDP probe finished with 40 pass,
2 fail: the client stayed dead without a grant.

The host now queues valid same-life requests until its cooldown expires. Clients
remember the tap and retry at 4 Hz until granted, using the applied life rather
than a possibly newer snapshot life. A granted life closes a late-opened gadget
picker and restores the owner immediately; the picker cannot hold a player on
the death screen while peers consider that player alive. The HUD shows pending
requests. No packet format or protocol version changed.

Updated regression coverage uses real keyboard input down/up, a deliberate host
cooldown offset, a third peer's live actor, single-tap repeated deaths under UDP
loss, and a gadget picker opened after submitting a request. Final checks:

- `--pvp-nettest --mute`: 50 pass, 0 fail.
- `--menu-test --mute`: 43 pass, 0 fail.
- `--matchsettingstest --mute`: all passed, 0 failures.
- `--experience-test --mute`: 0 failures.
- Successful incremental build and `git diff --check`.

Logs: `build/respawn-single-tap-before.log`,
`build/respawn-single-tap-after.log`, `build/respawn-fix-*.log`.
This is real loopback UDP validation; physical two-machine testing is separate.

Additional review candidates identified during the respawn correction (all six
were implemented in the subsequent pass described below):

1. Restore a green broad PvP suite, including packet validation, gadget-cycle/HUD
   expectations and Evolution launcher reload regressions.
2. Map controller A to respawn while dead; the non-playing controller path sends
   Enter, while respawn requires Space.
3. Make LAN team-switch behavior match the displayed Allow Team Switching setting.
   The current action and roster controls reject network player team changes.
4. Reserve combined human/bot slots and replace bots when humans join. Human
   admission and bot capacity currently use separate limits/checks.
5. Persist gadget kits with loadouts; match reset currently restores the initial
   three gadget slots.
6. Give modes distinct artwork and make the large preview match the highlighted
   card. Several competitive cards currently select the first compatible map.

## Completed improvements and final results

Implemented all six follow-up improvements:

- Current knife IDs, four-round M320 balance, equipped gadget kits and manual
  respawn behavior now have meaningful regression fixtures. The production
  equipment catalog includes Sentry and DShK. Hunt browsing uses its authored
  scenario registry, so all four scenarios are selectable. Knife-only matches
  reject direct support authorization as well as hiding equipment selectors.
- Controller death-screen routing supports A respawn/select, X save, Y gadget
  picker and B/Start cancel, with matching HUD hints.
- LAN team changes use authenticated same-life requests validated by the host.
  New team, life, spawn and peer roster synchronize together without counting a
  death. Locked switching, stale requests, Hunt and live S&D rounds are rejected.
- Joining humans displace bots before the match roster admits the new player.
  Combined capacity stays bounded; a full human roster refuses extra joins.
  Human IDs skip the reserved bot range during session churn.
- Gadget kits persist per Armory loadout, with a separate Arsenal fallback.
  Profile version 3 reads existing versions 1/2, retains backup protections and
  protects future versions. Restricted-mode fallback preserves saved preferences.
- Mode cards use varied original battlefield captures and distinct objective
  emblems. A shared resolver makes the highlighted card and large preview match.

Final verification on the rebuilt DLL:

| Check | Result |
| --- | --- |
| `--alltests --mute` | All 36 suites passed |
| Broad PvP | 87 pass, 0 fail |
| Menu | 46 pass, 0 fail |
| Controller routing/math | 17 pass, 0 fail |
| Progression | 80 pass, 0 fail |
| Armory catalog/persistence | 55 pass, 0 fail; integration checks also pass |
| General real UDP PvP | 59 pass, 0 fail |
| WWII real UDP | 21 pass, 0 fail |
| Train real UDP | 36 pass, 0 fail |
| Air-support standalone | 63 pass, 0 fail |

Authoritative final suite log: `build/improvements-verified-alltests.log`.
Network logs: `build/improvements-pvp-nettest.log`,
`build/improvements-final-ww2-nettest.log`,
`build/improvements-final-train-nettest.log`. Earlier failed runs remain as
diagnostic history and are superseded by these results. `git diff --check` passes.

Rendered Practice, Domination and Evolution previews passed inspection at
1280x720; captures are in `build_improvements_preview`. Physical controller and
two-machine LAN playtesting remain separate from automated routing/loopback checks.

## Gameplay follow-up

- Dust II movement recovers shallow BSP hull overlaps locally and validates
  ground snapping below overhangs. Repeated wall slides and ramp movement are
  sampled against the imported standing hull, in addition to authored routes.
- Extraction rescue clears dead operator, launch, root, mantle, weapon action,
  camera and modal state together while preserving ammunition. Its authoritative
  recovery timer reaches zero; stale life snapshots cannot reapply an older death.
- RPG close-wall launches stay on the shooter's side of collision, including
  exact-face/embedded impact cases. The held weapon uses dedicated RPG geometry,
  wood/steel surfaces and a front-loaded rocket animation.
- Armory number-key assignments swap and persist. RPG starts on 0, the wheel
  follows the saved order, and saving a primary/secondary activates that loadout
  for the next deployment. Held magazines/actions also use the saved finish.
- The killfeed carries the actual gun/action, a gun thumbnail or action glyph,
  and a headshot mark. Standing human torso hitboxes no longer swallow face hits.
- Zombie hosts can add friendly armed companions. Human admission retains
  priority, clients cannot manage the roster, and dead companions return next
  wave with a new replicated body identity.
- Optional relay, supply and runner-surge trials share progress and bounded
  rewards in solo/co-op. Boss rounds retain their own encounter. Legacy solo
  contracts remain in Survival so Zombie has one objective system. Jam recovery
  also avoids choosing the same failed spawn pocket repeatedly.

Research: the official [Black Ops 6 Zombies guide](https://www.callofduty.com/guides/blackops6/zombies/call-of-duty-guides-black-ops-6-round-based-zombies-terminus)
describes optional timed trials and rewards. The implementation uses original
relay/supply/surge rules and the game's existing assets.

LAN peers must all use protocol 33 for companion and trial snapshots.

Follow-up verification on the final gameplay build:

| Check | Result |
| --- | --- |
| `--alltests --mute` | All 36 suites passed |
| Dust II collision/routes | 31 pass, 0 fail |
| Zombie suite | 125 pass, 0 fail; companion/trial UDP checks also passed |
| RPG | 26 pass, 0 fail |
| Armory catalog / deployment / UI / network / preview | 62 / 67 / 190 / 33 / 150 checks passed |
| Extraction gameplay | 206 pass, 0 fail |
| Extraction real UDP | 72 pass, 0 fail; revived remote operator moves and fires |
| Extraction combat loss/duplication | 22 pass, 0 fail |
| General real UDP PvP, including actual chest/head rifle shots | 62 pass, 0 fail |

Logs: `build/game-fixes-final-alltests.log`,
`build/game-fixes-verified-sirocco-test.log`,
`build/game-fixes-verified-rpg-test.log`,
`build/game-fixes-verified-armory-test.log`, and
`build/game-fixes-final-extraction-nettest.log`.
The final PvP network result is in `build/game-fixes-final-pvp-nettest.log`:
an actual chest shot deals 29.6 damage and a face shot deals 59.2 with the
headshot flag. The fixture checks real map bounds and ballistic clearance so
world clamping cannot collapse the two operators onto one spot.
The final alltests run supersedes the diagnostic Zombie runs, including the
corrected escort-delay fixture and unchanged five-minute no-freeze soak checks.

Rendered 1280x720 captures inspected: `build/review-rpg-held.bmp`,
`build/review-killfeed-headshot.bmp`, `build/review-cosmetic-held.bmp`.
The latter two use a real UDP opponent and confirmed headshot; the cosmetic
capture visibly includes the configured finish, charm, optic and attachments.

## Squad, reconnect and adaptive PvE follow-up

Implemented squad pings and critical teammate status, directional combat cues,
same-process authenticated transport recovery, host-approved nearby unstuck,
seeded Zombie encounters and shared support purchases. Zombie/Survival weapon
calibration now advances every wave, purchased maximum damage doubles base,
and host-frozen plans account for connected living humans, companions, clear
duration, damage and downs. Ordinary and summoned populations, late-wave damage
and boss power have bounded ceilings. Extraction retains finite supplies and
its campaign rules while gaining transport recovery and squad support.

Native UI review:

| Before | After | Why |
| --- | --- | --- |
| Squad names/status and world labels were too small at1280x720 | Larger measured text, taller rows, full-width health bars and fitted names | Read teammate needs during combat |
| Encounter warnings were drawn before the status panel | Separate anchored objective/encounter regions drawn after the main HUD | Keep warnings visible |
| Support purchase options used tiny compact text | Larger centered menu with readable costs, sentry status and cooldown | Make shared purchases reviewable |
| Dead companion bodies could produce duplicate squad rows | One row per companion identity, preferring its living body | Preserve a stable roster |

Reviewed captures in `build_squad_review`: final context ping, downed-status and
support-menu images, plus baseline ammo,1024x768 squad and fog/station images.
The help visual deliberately stages downed status in a TDM fixture; its marker
still travels through actual client input and host validation. Real co-op rescue
behavior is covered separately by the Extraction UDP suite.

Automated script and physical-machine checklist:
`tools/validate-multiplayer.ps1`, `docs/multiplayer-validation.md`.
The latter explicitly distinguishes local socket/fault-injection results from
physical two-PC playtesting. The client must remain running for transport
recovery; explicit Leave, expiry and application restart use normal join rules.

Final verification for this follow-up:

| Check | Result |
| --- | --- |
| Unified regression runner | All 40 suites passed |
| Reconnect fault injection | 14 pass, 0 fail |
| Squad support | 28 pass, 0 fail |
| Shared Zombie support | 24 pass, 0 fail |
| Adaptive PvE | 16 pass, 0 fail, including waves1–1000 |
| Nearby player recovery | 8 pass, 0 fail |
| Real UDP Extraction | 75 pass, 0 fail |
| Real UDP PvP | 62 pass, 0 fail |
| Network codec / extensions | 36 / 37 pass, 0 fail |

Authoritative logs: `build/squad-pve-final-alltests.log`,
`build/squad-pve-final-extraction-nettest.log`,
`build/squad-pve-final-pvp-nettest.log`,
`build/squad-pve-verified-nettest.log`.
The final aggregate run supersedes the earlier summary-tag mismatch; each new
suite now counts its actual PASS/FAIL log tag.

Final enlarged UI captures:
`build_squad_review/squad-final-squad-context.bmp`,
`build_squad_review/squad-final-squad-help.bmp`,
`build_squad_review/squad-final-support-menu.bmp`.
That revision used LAN protocol34. Physical two-PC and headphone listening tests remain
separate from the automated local UDP and native image reviews.


## Emplacements and cooperative run expansion

The follow-up adds original detailed sentry/DShK geometry, articulated aiming,
finite ammunition and authoritative destruction. Sentries use a clipped aiming
laser; the DShK uses 600 RPM, total 180-degree traverse, belt/heat limits and
remounting without resource resets. See `docs/dshk-overhaul.md`.

Companion orders, physical barricades/traps, repairs and boss plate/windup/source
counterplay are documented in `docs/coop-tactics.md`. Checkpoint safety,
resource preservation, file recovery and recap statistic definitions are in
`docs/run-checkpoints.md`.

| Before | After | Why |
| --- | --- | --- |
| Box-like defense with unclear direction | Articulated twin rotary sentry, tripod, material detail and clipped laser | Read its target direction and durability |
| Awkward mounted gun and unclear limits | Detailed DShK with operator orbit, sights, belt, heat and health | Make deployment and firing readable |
| Repetitive boss health reduction | Breakable plates, windup interrupts and destructible summon source | Reward positioning and aimed counterplay |
| Wave results show limited combat context | Team damage, downs/rescues, shots, damage taken and next-wave pressure | Explain performance and adaptive difficulty |

Final expansion validation (protocol35):

| Check | Result |
| --- | --- |
| Unified native runner | All45 suites passed |
| Sentry model / authoritative damage | 29 pass, 0 fail |
| DShK gameplay / real UDP | 39 pass, 0 fail |
| Companion orders / builds / bosses | 31 pass, 0 fail |
| Checkpoint / recap / depleted DShK restore | 36 pass, 0 fail |
| Authenticated explicit host transfer | 24 pass, 0 fail |
| PvP real UDP regression | 62 pass, 0 fail |
| Extraction real UDP regression | 75 pass, 0 fail |
| Network / extension codecs and fault injection | 36 /37 pass, 0 fail |

The final horde audit passed on all five maps with its original movement
assertions. Recovery now validates clear, reachable positions separated from
other actors. Pause-menu cancellation/settings/Armory return checks resolve
rows by action ID; the added checkpoint/host rows no longer break focus.

Authoritative native logs: `build_final_stage/build/expansion-alltests.log`,
`expansion-pvp-nettest.log`, `expansion-extraction-nettest.log`, and
`expansion-nettest.log` in the same directory. The final source/header snapshot
was compared byte-for-byte against the working source tree. Changed snapshot
sources were rebuilt explicitly before the final native run.

Inspected final visuals: `build_final_review/sentry-front.bmp`,
`review-dshk-view.bmp`, `coop-expansion-boss.bmp` and
`coop-expansion-recap.bmp`. Earlier inspected side/overheat, articulated sentry,
Fieldwork and command wheel captures are under `build_expansion_review` and
`build_coop_expansion_review`; their capture manifests record engine/image hashes.
The paid sentry uses a flat marked base so its tripod is visible. Boss status and
wave recap content no longer overlap support prompts or encounter strips.

One initial concurrent capture returned `std::bad_alloc` during startup.
A debugger run and subsequent sequential native captures did not reproduce it;
resource pressure is a possible explanation, not a confirmed diagnosis. Physical
two-PC playtesting and listening checks remain separate from these local tests.

Host transfer is explicit and restricted to cleared Zombie/Survival intermissions
or unstarted lobbies. It preserves projectile IDs, resource/shop ledgers and
private participant inventory without deployment/refills; it does not recover
an abruptly crashed host. See `docs/host-transfer.md` for failure bounds and the
promoted socket's explicit IPv4:port join behavior. Checkpoint files preserve
the local operator and run state, not the whole party's private inventory.
