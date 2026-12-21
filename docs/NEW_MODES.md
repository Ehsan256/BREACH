# New fun modes (Phase 3)

Five modes appended to the PvP enum (ids 19–23, `PVP_COUNT` 24; the three
Phase 1 tombstones keep their ids). NET_PROTO 102: the PV snapshot gains an
`NM` extension, the Death Race `DRS` wire gains a `DB` derby flag, and the
host-config `HC1` token gains five mode toggles. All players need the same
build.

Every mode has a host toggle, **default ON** (Host Config → `mode_skyfall`,
`mode_prop_panic`, `mode_derby`, `mode_loot_run`, `mode_evolve`). Turning one
OFF removes the mode from selection, Quick Play and match start on host and
clients (the value rides `HC1` on `LCFG`). All five bot-fill and are ticked
in fresh Quick Play configs.

## SKYFALL (19)

Free-for-all ring-out on the new Skyfall Platform map (appended map id 36): a
28×28 railless deck at y=14 over a kill fog, four low cover blocks, twelve
spawn points. Flint-Knock + dropkick only (dropkick is forced on even if the
host rule is OFF); gun damage is a token 1 HP against a 300 HP pool, so the
shove is the weapon. The host checks `pos.y < platformY - 4` and credits the
last knock (Flint-Knock or dropkick) inside 6 s; no recent knock is a suicide
(−1 point, floored at 0). First to 10 ring-outs or best score at 5:00.
Respawn protection 2 s. Bots are edge-aware and shove at close range.
Mutators: Low Gravity / Speed / No HUD / Heavy Dropkick only.
**Deferred:** shrinking platform (the deck is static in v1).

## PROP PANIC (20)

A Hunt preset on the four Hunt maps, reusing HuntState, the 24 disguises and
the prop rendering. 30 s hide, 3 min hunt. One Hunter (health
`100 + 25 × props`, scans `2 + props/2`, speed 0.92) against unarmed props.
Props get 3 disguise charges, taunt-reveal every 20 s for 3 s, and are
eliminated outright (no downed/revive, no classes/abilities/extraction).
Wrong shots cost the Hunter 10 HP each. Props win by surviving the clock or
eliminating the Hunter; the Hunter wins by eliminating every prop. Markers,
compass and minimap stay suppressed exactly as in Hunt. Bots fill both sides:
prop bots hide and disguise, a hunter bot does a dumb line-of-sight search
(it only engages undisguised, moving or taunt-revealed props). Mutators:
sealed. **Deferred:** multiple hunters (HuntState has a single `hunterId`;
the one hunter scales instead).

## DEMOLITION DERBY (21)

2v2 team derby in the Knockout stadium, reusing the Death Race car simulation
with a `derby` flag that bypasses track projection, gates, laps, pickups,
Hot Potato and arcade windows. Arena spawns at (±18, 0, 0) facing centre,
radius clamp 38, flat ground. First team to 5 destructions or most at 4:00
(tie is a draw). Weapons unlock 2 s in; 2 launchers per car, refilled on
wreck respawn; wreck respawn protection 3 s; four nitro pads in the corners
respawn after 15 s. Seat swap still works; grapple/oil/pulse/guard do not.
Bot drivers pursue with steering/throttle/reverse-when-wedged/nitro and bot
gunners fire host-checked shots, so empty seats fill. Mutators: sealed.
**Deferred:** N-car free-for-all (`DeathRaceState` is `array<Car, 2>`; 2v2 is
the v1 shape).

## LOOT RUN (22)

Free-for-all on maps with ≥3 authored points and ≥8 FFA spawns (compact maps
included; fixed-arena maps excluded). Gold loot spawns at rotating points
every 12 s (max 4 live, 45 s expiry). Carry up to 3, each slowing you 7%.
Death drops everything carried; a melee bash snatches one piece from a
carrier. Hold the rotating extraction zone for 4 s to bank everything
carried; banking rotates the zone. Carriers are revealed every 10 s for 3 s.
First to bank 8 or best at 6:00. Normal loadouts, streaks and drones stay on;
all mutators allowed. Bots run loot → extract goals and snatch at close range.

## EVOLVE! (23)

Free-for-all form ladder on Evolution maps: Runner → Harpy → Knightmare →
Screamer (stats only) → Ironhide, reusing the Infection class stats with the
final form scaled for claw-vs-claw (320 HP, 130 claw damage). Claw kill
promotes (healing to at least half the new form), dropkick kill demotes the
victim without promoting the attacker, suicide/world death demotes. A kill in
the final form wins; otherwise highest form at 8:00 (tie is a draw). Creature
bodies render through the narrow `infectedFormOn()` helper — Infection
abilities (spit, teleport, mind control, ceiling stalker, shape shifter) are
**deferred** and never leak in; `infectionOn()` gating is untouched. Bots claw
in their current form. Mutators: Low Gravity / Speed / No HUD / Heavy
Dropkick only.

## Challenges

Slot 2 gains append-only kinds (ring-outs, loot banked, evolve forms, prop
survival, derby wrecks) plus `CH_FUN_WIN` params 2–6 for the five modes.
Slots 0/1 never reshuffle; one fun roll in three becomes a new-mode challenge.
Settlement happens once at match end from the local player's final line.

## Tests

`--newmodestest` (alltests suite `newmodes`): registration/tombstones,
all-bits map trap, host-toggle HC1 round-trip, mutator compatibility, loot
spawn/pickup/snatch/extract/drop, skyfall knock credit/suicide/score, evolve
promote/demote/final-kill/gun rejection, prop preset phases/timeout winner/
scaling, derby spawns/weapons/first-to-5/bot driver/wire flag, Death Race
non-derby regression, NM snapshot round-trip and strict rejection, challenge
text/rolls. A Linux headless harness over the pure modules
(new_modes/mutators/death_race/host_config) also passes; the Windows build
and LAN playtest still need a real machine.
