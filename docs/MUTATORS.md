# Mutators + Chaos Playlist

Phase 2. Host-selected match mutators and a Chaos Playlist that rolls them.
Pure rules: `src/mutators.h` / `src/mutators.cpp`; Game glue:
`src/mutators_game.cpp`; tests: `src/mutators_test.cpp` (`--mutatorstest`,
alltests suite `mutators`).

## Host-config rules

- **Master toggle** `MUTATORS` (host-config key `mutators`, **default ON**) and
  **Chaos Playlist** toggle (key `chaos_playlist`, **default ON**) are ordinary
  host-config registry rows: host-set, synced on the LCFG `HC1` token,
  persisted as `hostcfg_mutators` / `hostcfg_chaos_playlist`, lobby-visible.
- The selected set is a bitmask (`matchset::Config::mutatorMask`) riding the
  same token as `mutator_mask=<int>`; the host's selection persists as
  `hostcfg_mutator_mask` in `breach.cfg`. Clients always take the host value.
- Mutator rows appear in Custom Match / LAN lobby setup and in
  Match Settings > Match. Only the host (or an offline player) can change
  them; blocked combinations show the reason and refuse.
- **Locked after deploy**, like Evolution Chaos: applying match settings
  mid-match never changes the live mask or master toggle.
- NET_PROTO **101** (HC1 gained `mutators`, `chaos_playlist`, `mutator_mask`;
  the host one-hit-melee hit ceiling reads the mask). All players need the
  same build.

## The mutators

| Mutator | Effect | Enforcement |
| --- | --- | --- |
| LOW GRAVITY | 0.35x gravity, 1.35x jump, terminal velocity -12 | player physics (`game_update.cpp`), bots jump/fly/fall with the same scale (`pvp_bots.cpp`) |
| SPEED 1.5X | 1.5x move speed | `moveScale` + air-speed cap, bot speed, peer motion cap raised 1.5x (`game_net.cpp`) |
| PISTOLS ONLY | sidearm-category firearms only (Flint-Knock counts), knife stays | weapon gate, forced kit per life, host loadout validation, armory gate, host damage rejection, bots carry the Deagle; gadgets/streaks zeroed |
| FLINT-KNOCK ONLY | everyone carries only the Flint-Knock | same layers as Pistols Only; bots carry the Flint-Knock |
| RANDOM LOADOUTS | fresh random legal kit every life (filtered by a weapon mutator if combined) | rerolled in `loadoutIssue`; host validates legality, not equality, so peers roll independently; bots reroll per life |
| VAMPIRE | +35 health on a credited kill | host `pvpHandleKill`, capped at 100 (the Juggernaut role never heals past 100) |
| ONE-HIT MELEE | knife/gun-bash melee deals 200 | `meleeStrike` base damage; host hit ceilings in `net.cpp` read the mutator (55 normally). Dropkick is unchanged |
| NO HUD | no HUD; scoreboard, pause, damage flash/arcs and post-match stay | `drawHUD` early branch |
| INFINITE AMMO | forces the existing infinite-ammo match rule on | derived into `Config::infiniteAmmo` before deploy/sync |
| HEAVY DROPKICK | dropkick rule forced HEAVY, stamina capped at 50% | derived into `Config::dropkick`/`stamina` before deploy/sync, so every existing dropkick/stamina rule applies |

Weapon mutators are mutually exclusive. Under either, gadget charges, drone
charges, throwing knives and scorestreak choices are zeroed, and a firearm
outside the pool deals no host damage whatever a client claims to carry.

## Mode compatibility

Blocked mutators are inert even if a hostile/corrupt mask carries them
(`mutators::sanitizeMask` / `mutators::on` gate every enforcement site):

- **Death Race, Infection, Hunt, Christmas, Prop Panic, Demolition Derby**: no mutators (own rulesets).
- **Evolution**: Low Gravity, Speed, No HUD, Heavy Dropkick only (the ladder
  owns weapons, ammo and kill credit).
- **Rocket Riot, Knockout**: Low Gravity, Speed, No HUD only.
- **Knives**: no weapon/random/infinite-ammo mutators.
- **WW2**: no weapon/random mutators (faction arsenal is fixed).
- **Skyfall, Evolve!**: Low Gravity, Speed, No HUD, Heavy Dropkick only (fixed kits).
- **TDM, FFA, Domination, Kill Confirmed, Hardpoint, Juggernaut, HVT, Loot Run**: all.
- Removed modes (S&D/Castel/Train) allow nothing and are never rolled.

## Chaos Playlist

- Quick Play has a `CHAOS PLAYLIST` toggle (**default ON**). Starting rolls
  mode + map from the ticked pool as before, plus **1-3 compatible,
  non-conflicting mutators** for the rolled mode. The rolled set is announced
  in the feed banner and shown on the post-match card.
- A chaos rematch re-rolls: offline Quick Play also re-rolls mode + map from
  the ticked pool; on LAN the voted map/mode stand and the host re-rolls only
  the mutators, synced to clients (`configureSession`) before the rematch
  launch, so clients see them before spawn.
- In a LAN lobby the host can press `ROLL CHAOS MUTATORS` to roll for the
  chosen mode, or pick mutators by hand. Clients see the rows read-only.
- Sealed modes roll an empty mask; removed modes are never in the pool.

## Deferred / limits

- **Big-head mode is deferred**: it needs replicated head-scale presentation
  plus hitbox changes, which is its own phase.
- Bots respect weapon, speed and gravity mutators and reroll random kits;
  they do not use dropkick/vampire tactics (vampire healing still applies to
  a bot that scores a credited kill, through the same host path).
- Shop/care-package grants are zeroed only through the streak/gadget gates
  above; a picked-up world weapon outside the pool can be held but deals no
  host damage under a weapon mutator.
- No HUD still shows damage direction arcs and the kill feed (feedback, not
  HUD furniture); the scoreboard and pause menu are untouched.
