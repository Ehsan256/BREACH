# Phase 5 — finish the deferred list (#1–#8)

Stacked on Phases 1–4 (`muse/new-fun-modes`, proto 103; `main` still has only
Phase 1, so merge this stack into `main` in order — see the PR body).
**NET_PROTO 104**: a `P5` extension on the PV snapshot (Skyfall safe-ring
radius, Prop Panic decoys, live grapple anchors), `DB 2` on the DRS vehicle
snapshot (N-car derby), `MI GR` / `MI EV` / `MI PD` mode-input requests, an
`MH` multi-hunter roster on the Hunt snapshot, six host toggles on `HC1`,
and Big-Head mutator bit 10. All players need the same build.

Every feature has a host toggle, **default ON**, synced on `HC1`, persisted in
`breach.cfg`, shown in the lobby/match-settings rows generated from the
host-config registry: `skyfall_shrink`, `grapple_all`, `derby_ffa`,
`prop_multi_hunter`, `evolve_abilities`, `potm_replay` (Big-Head rides the
mutator mask instead). Pure rules live in `src/phase5.h/.cpp` (no `game.h`
dependency, Linux-harness tested); Game glue in `src/phase5_game.cpp` and the
choke points named below. Tests: `--phase5test` / `--alltests` suite `phase5`.
Mode briefings (menu help + loadout rows) were updated for Skyfall / Prop
Panic / Derby / Evolve!; the existing Phase 3 challenges (ring-outs, derby
wrecks, prop survive, evolve forms) and Quick Play eligibility already cover
these modes and needed no new kinds.

## #1 Skyfall shrinking platform
Staged shrink over the match: full 14 m deck, then 10.5 / 7.5 / 5.0 / 3.2 m at
45 / 90 / 135 / 180 s, each with a 5 s warning (HUD line + red ring pillars;
amber otherwise) and a 10 s interpolation. The host owns the radius (PV `P5`
extension); outside the ring the deck is gone — 1 s grace, then a credited
ring-out. Skyfall bots take the live safe radius as their rim goal.
Toggle OFF pins the full deck (Phase 3 behaviour).

## #2 Grapple-for-all
`ACT_GRIP` (H): fire at a solid surface within 26 m, winch toward it for up
to 2.2 s (jump releases). 30 stamina per hook, 4 s cooldown, speed capped at
13 m/s so it cannot become flight. LAN: clients send `MI GR epoch life yaw
pitch`; the host raycasts the anchor from the requester's authoritative body
and owns the cooldown (stamina is enforced on the owner's body, as it is not
replicated — the host cooldown is the anti-spam backstop). Granted anchors
replicate in the PV `P5` extension so everyone sees the rope. Sealed in
Death Race/Derby (seated), Hunt/Prop Panic (disguise hunt), Infection
(Knightmare owns the grapple) and Christmas. **Deferred:** grapple bots.

## #3 Big-Head mutator
Mutator bit 10 (`BIG_HEAD`, appended; mask widened to 11 bits everywhere it
is clamped/synced/persisted). 1.9× head hitbox in every head-ray path
(`collision.cpp`, via `Game::p5HeadScale()`) plus a matching head volume +
helmet cap in presentation, so what you see is what you hit. Mode compat
follows the other movement/HUD mutators; Evolve! creature bodies are sealed
(their forms already read at a glance). Chaos Playlist can roll it like any
other mutator.

## #4 Stalker + Mind Controller infected bots
Completes Phase 4 #5. With `bot_abilities` ON, infected bots also take
Stalker and Mind Controller forms. Stalker bots grapple to a surface at
8–28 m with LOS (`BA_STALK`, host `G` action) and pounce from a surface at
3–20 m (`BA_POUNCE`, host `P` action); Mind bots lock a survivor they can
see at 6–30 m (`BA_MIND`). All through the same host entry points humans use
(`infectionStalkerAction` / `infectionMindAction`); decisions are pure in
`phase4.cpp`, tested in `phase5_test.cpp`.

## #5 Demolition Derby N-car FFA
`DeathRaceState` generalised from 2 cars to `carCount` (2 = Death Race /
legacy derby, 4–8 = derby FFA): roster (each driver owns a car, sticky
slots, no gunner), pairwise capsule contacts, credited-destruction scoring,
ring spawns facing centre, winner = first to 5 credited destructions or most
at timeout (tie = draw). Bots fill the grid to 4 cars and drive/shoot at the
nearest rival; 8 car colours; glass/effects/render loops are car-count aware.
Wire: `DB 2` carries car count, FFA flag, scores and compact state for cars
past the legacy two (snapshot cap raised to 2600 in `death_race.cpp`, `net.cpp` and
`net_throwable.cpp`, receive buffer 4096 — an 8-car snapshot is ~2 KB, so
LAN IP fragmentation is accepted for DRS; watch for it in playtest). Toggle OFF restores the
legacy 2v2 team derby exactly. Death Race itself is unchanged (2 cars).

## #6 Evolve! class abilities
One ability per form on `ACT_GRENADE` (G), host-validated cooldowns
(`MI EV`): Runner dash (5 s), Harpy leap (6 s), Knightmare lunge (7 s) —
movement predicted on the owner's body like the grapple — Screamer scream
(12 s, 14 m knockback + 3 s reveal) and Ironhide slam (10 s, 6 m, 45 damage
falloff + knock), the last two host-applied AoE with LOS checks. HUD shows
the current form's ability and cooldown. Bots use their form ability in
range through the same host entry point.

## #7 Prop Panic multi-hunter + change-once + decoys
6+ players get a second hunter (9+ a third in the pure rule; the Hunt roster
caps at 8, so two in practice). The hunter health pool splits between
hunters (min 100 HP each), scans stay a shared pool, wrong-shot penalties
track each hunter separately, and the round ends only when every hunter is
dead/gone (`MH` roster on the Hunt snapshot). Disguise changes are free
while hiding, then exactly one change in the hunt (was 3 total). One decoy
per prop per round (`ACT_GRENADE_TYPE`, Y; `MI PD`): a static copy of your
current disguise, replicated in the PV `P5` extension and drawn with the
real prop geometry. Prop bots drop a decoy and relocate while hiding.
Toggle OFF restores the single scaled hunter (change-once + decoys stay).

## #8 Killcam / Play-of-the-Match replay (feasible subset)
The host scores every credited kill as a replay moment (headshot / melee /
dropkick / ring-out / car wreck / final form / combo / victim stage) and
keeps the best one's killer-camera samples from the existing killcam rings
(offline bot matches record rings locally too). At match end the ghost
replay plays before the summary — host locally, clients via the existing
CAM line with victim sentinel `-7` — skippable with Space/Enter/Esc/click.
**Deferred (explicit):** full multi-actor replay (every player's body, props,
cars, projectiles) — generalising the Evolution replay to all modes was not
safe in this pass; this is a killer-camera ghost replay only. Toggle
`potm_replay` OFF (or Phase 4 `play_of_match` OFF) disables it.

## Playtest checklist
1. Skyfall: ring shrinks at 45/90/135/180 s with warnings; standing outside
   ring-outs you after ~1 s with credit to your last knocker; bots stay in.
2. Grapple (H) in TDM/FFA: hook a wall/roof, winch, jump-release; stamina
   and cooldown gates; a LAN client grapples and the host + others see the
   rope; sealed in Derby/Prop/Infection; toggle OFF refuses.
3. Big Head mutator on: giant heads visible, headshots land on the big
   volume; mask syncs to LAN clients and persists.
4. Infection with bots: Stalker bots grapple/pounce, Mind bots lock
   survivors; toggle `bot_abilities` OFF restores claw-only forms.
5. Derby solo: 4 cars on the grid (you + 3 bots), FFA scoring to 5, ring
   spawns, nitro pads work for every car; LAN with 5–8 humans; toggle OFF
   is the old 2v2. Death Race still 2v2 circuit.
6. Evolve!: G ability per form (dash/leap/lunge/scream/slam), cooldown HUD,
   bots use theirs; LAN client scream/slam damage is host-applied.
7. Prop Panic 6+ players: two hunters, split HP, round continues if one
   hunter dies; free hide changes, one hunt change, Y decoy looks like you;
   prop bots decoy + relocate.
8. Finish a match with a fancy kill (dropkick/headshot/ring-out): Play of
   the Match ghost replay plays before the summary on host and LAN clients,
   Space skips; toggle OFF goes straight to summary.
9. All players on the same build (proto 104); host toggles default ON in a
   fresh config, sync to clients, persist across sessions.
