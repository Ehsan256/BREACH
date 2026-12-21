# Phase 4 — fun fixes & features (#5, #6, #7, #8, #9, #13, #14, #15, #16)

Stacked on Phase 3 (`muse/new-fun-modes`, PR #96). **NET_PROTO 103**: appended
gadgets `GT_BREACH_CHARGE` (14) / `GT_TROPHY` (15), a `P4` extension on the PV
snapshot (handicaps + superlative counters), a `P4` extension on the PL
postmatch line (queue votes + handicaps), and nine host toggles on `HC1`.
All players need the same build.

Every feature has a host toggle, **default ON**, synced on `HC1`, persisted in
`breach.cfg`, shown in the lobby/match-settings rows generated from the
host-config registry: `bot_abilities`, `evo_assist`, `party_lobby`,
`play_of_match`, `hunt_race_bots`, `new_gadgets`, `wall_run`,
`captions_voice`, `perf_scaling`. Pure rules live in `src/phase4.h/.cpp`
(no `game.h` dependency, Linux-harness tested); Game glue in
`src/phase4_game.cpp` and the choke points named below. Tests:
`--phase4test` / `--alltests` suite `phase4`.

## #5 Infection bot abilities + survivor bot gadgets
With `bot_abilities` ON, infected bots also take Spitter / Screamer /
Teleporter / Shape Shifter forms and use their abilities through the same
host entry points humans use (`infectionLaunchSpit`, `infectionScream`,
`infectionTeleportRequest`, `infectionShapeAction`); replication already
existed, no wire change beyond the proto bump. Bot ids are now accepted by
the scream/spit host checks (spit aims from the bot body). Survivor bots
throw frag/flash/smoke with their own per-life counters (2/1/1) through
`throwSubmit` (bot-round whitelist extended to Infection).
**Deferred:** Stalker flight/grapple bots and Mind Controller bots (claw-only
forms remain for those classes); Harpy/Knightmare/Runner unchanged.

## #6 Evolution assist promotion + bot katana dash
Every 2nd assist promotes one stage, never into or past the katana stage, no
heal, demotion counter reset; stage replicates on PV as before. Bot katana
dash: target 3.5–8 m with LOS, 2.2 s cooldown, impulse toward the target,
swept strike is the existing 85-damage melee branch (`WP_MELEE`).

## #7 Party lobby
Postmatch screen: **[Q]** queue-vote the next mode (winner launches, map
auto-picked to support it), **[S]** host team shuffle (deterministic,
balanced), **[H]** cycle your handicap preset (neutral / weak 0.75×HP,
0.75×DMG, 1.5× respawn / strong 1.5×HP, 1.25×DMG, 0.75× respawn).
Handicaps apply at host choke points (`pvpDamage`, `pvpMaxHealth`, respawn
delay in `PvpMatch::kill`), are capped to 0.75–1.25× in special-health modes
(Juggernaut/Skyfall/Evolve!/Hunt/Prop/Death Race/Derby/Christmas; Infection
excluded), show on the scoreboard as `[HC hp/dmg/respawn]`, and disable
XP/challenge settlement while any is non-neutral (cheats precedent).
**Deferred:** per-field handicap editing UI (presets only in v1); queue is
mode-only (map still voted/auto-picked).

## #8 Play of the Match
Superlative cards on the postmatch screen from existing stats plus new host
counters (dropkick kills, melee kills, longest life, first blood, car
destructions), replicated on the PV `P4` extension. Cards: Play of the
Match, Dropkick Demon, Wrecking Crew, Headhunter, Close Encounters,
Survivor, Team Player, First Blood (max 4 shown).
**Deferred:** replay clip (generalising the Evolution replay was not safe in
this pass); cards only.

## #9 Hunt + Death Race bot fill
Hunt bots fill to 8 (host bot count): survivor bots hide/flee/disguise via
the Prop Panic logic, the hunter bot engages only on a real contact
(undisguised / moving / taunt-revealed / `huntContacts` scan contact) with
LOS — no wallhack. Death Race bots fill the 2v2 seats: pure-pursuit
centreline driver (`deathRaceProject`/`deathRaceTrackAt`, curvature throttle,
stuck reverse recovery, rubber-band capped at +8%), bot gunner reuses the
Derby host-checked fire. Hunt and Death Race are Quick Play eligible and
ticked in fresh configs while `hunt_race_bots` is ON.
**Deferred:** Hunt survivor bots are unarmed hiders in v1 (no class
abilities/traps); race bot does not use grapple/oil/pulse/guard.

## #13 Breach Charge + Trophy System
Appended gadget ids, armory rows (Breach = lethal slot, Trophy = field
upgrade), charges 1/1 refilled per spawn, HUD icons reuse shock/EMP glyphs
until dedicated art lands. Both ride the existing throwable wire as planted
charges (no new packet type). Breach Charge plants on the aimed surface,
1.2 s fuse, blast (90→~32 falloff, 5.5 m) + stun, and damages destructible
cover/structure pieces via `explode()` where present — **there are no
generic doors in BREACH, so door-breaching is explicitly out of scope**.
Trophy deploys for 45 s with 3 charges and intercepts enemy frags, launcher
rounds/rockets inside 9 m with LOS (host-simulated; charge count rides
`airLife`). **Deferred:** thrown-knife intercept (knife projectiles live in a
separate list; rule exists in `p4::trophyIntercepts` kind 2), dedicated icons.

## #14 Wall-run
Airborne side raycast, speed ≥5.5 m/s and stamina gates, slow sink
(1.2 m/s), velocity kept along the wall tangent capped at 9 m/s, camera
roll, jump = wall-kick, 1.5 s cap, no same-wall regrab until grounded,
18 stamina/s. Slide-jump already existed and is untouched.
**Deferred:** grapple-for-all (not safe as a general gadget/mutator in this
pass).

## #15 Recap, captions, voice mute
Postmatch recap line (your kills/assists/longest life, queued mode, party
keys) plus the #8 cards. Directional captions (queue of 3, dedupe/refresh,
arc offset + `<`/`>` markers) for objective captures and screamer screams;
client setting `captions` default ON in `breach.cfg`. Per-player voice mute:
F9 mutes the last speaker and now **persists by name** (`voice_mutes` in
`breach.cfg`, applied on join), scoreboard shows `[MUTED]` / `[VOICE]`
speaking indicator.
**Deferred:** caption hooks for scan/race cues (queue + arcs are in; only
objective/scream events are wired), click-to-mute on scoreboard rows (F9 +
persisted names instead).

## #16 Perf
Re-measured from code/docs: shadow cascades 1/2/3/4 by quality
(`shadowAtlasLayout`), PERF.md best-of-N draws ~397–576 after Phase 0.
Shipped safe cuts behind `perf_scaling`: depth prepass skipped on
LOW/MEDIUM, AO forced off when the tier says so (LOW). **Not shipped:**
chunk culling (measured worse previously) and enemy rigid-group merging
(deferred — needs before/after draw counts on Windows; no visual-regression
claim is made). Verify with `Breach.exe --bench --quality 1` vs
`--quality 2` and compare `bench:` lines in `mw4.log` (see PERF.md).

## Playtest checklist
1. Infection with bots: Spitter/Screamer/Teleporter/Shifter bots use
   abilities; survivor bots throw gadgets; toggle OFF restores claw-only.
2. Evolution: 2 assists promote (not into katana); katana bot dashes.
3. Postmatch Q/S/H: queue launches voted mode, shuffle balances, handicap
   presets apply next match and show on scoreboard; XP disabled.
4. Postmatch cards appear; counters match the match.
5. Hunt/Death Race solo Quick Play fills bots; hunter bot doesn't wallhack;
   race bot completes laps and recovers when wedged.
6. Breach Charge plants/blasts/stuns; Trophy intercepts enemy frags/rockets.
7. Wall-run along a wall, wall-kick off, no same-wall regrab.
8. Captions show for captures/screams with direction; F9 mute persists
   across sessions; scoreboard voice tags.
9. `--bench` LOW/MEDIUM vs HIGH; no visual regression beyond prepass/AO.
