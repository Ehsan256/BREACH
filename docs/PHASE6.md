# Phase 6 — BLACK BOX, CONVOY AMBUSH, Mutation Draft, dynamic events (#9–#12)

Stacked on Phase 5 (`muse/finish-deferred`, proto 104; `main` still has only
Phase 1 — merge the stack in order, see the PR body). **NET_PROTO 105**: a
`P6` extension on the PV snapshot (case/carrier, truck + escort cars, dynamic
event), `MI MD` mutation-draft requests, four host toggles on `HC1`, and mode
ids 24/25 appended. All players need the same build. Actions/CI untouched
(disabled; verification is local build/playtest).

Four host toggles, **default ON**, synced on `HC1`, persisted in `breach.cfg`:
`mode_black_box`, `mode_convoy`, `mutation_draft`, `dynamic_events`. Pure
rules in `src/phase6.h/.cpp`, glue in `src/phase6_game.cpp`, tests
`--phase6test` / `--alltests` suite `phase6` (95 suites). Both new modes are
in Quick Play by default, have menu briefings + loadout rows, and challenges
(hold seconds, truck claw damage, fun-mode wins).

## #9 BLACK BOX (mode 24, FFA)
One case at the mid-map point. The carrier scores **1 pt/s, first to 120**
(8:00 backstop), is **permanently marked** (beacon + HUD), **slowed to
0.82×** and **pistol-only** — the case rides in the off hand, so two-handed
weapons are sealed host-side in `pvpDamage`; without that a rifle carrier
out-trades every challenger and the mode snowballs. Death drops the case
where the carrier fell (1 s re-pickup grace); untouched for 20 s it returns
to mid. Bots grab the case, hunt the marked carrier, and kite when carrying
(carrier bot switches to a pistol). Rides LOOT RUN maps (points + FFA spawns).

## #10 CONVOY AMBUSH (mode 25, teams)
Team 0 escorts a truck (3200 HP) along escort-home → authored points →
ambusher-home, with normal guns and **two escort cars** (Death Race
`DeathRaceCar` state reused as mobile cover; they flank the truck, can be
clawed down, and are replaced at checkpoints). **Team 1 are Infection
infected, not generic zombies**: Runner / Bileweaver / Ironhide / Screamer /
Harpy / Teleporter / Knightmare / Ceiling Stalker / Mind Controller / Shape
Shifter — real class health/speed/claw damage/cooldown and creature bodies,
claw-only host-enforced (gun kills rejected). The truck rolls at 2.3 m/s only
while an escort is within 10 m and no ambusher contests within 7 m.
Checkpoints at ⅓ and ⅔ repair +500 HP and replace wrecked cars. Escort wins
by delivering the truck; ambushers win by destroying it or running out the
8:00 clock. **Respawn waves**: escort every 8 s, infected every 12 s. Bots
fill both sides (escort ring, ambushers hunt escort/truck and claw it).
**Deferred:** drivable escort cars (seated driving/gunner) and infected
class *abilities* in Convoy (spit/scream/teleport/stalker/mind/shifter
actions stay Infection-only this phase; claws + class stats are live).

## #11 Mutation Draft (Zombie/Gauntlet)
At each wave start every player drafts **1 of 3** upgrades (14 s window,
keys 7/8/9, timeout auto-picks): Heavy Rounds +12% damage, Swift Boots +5%
speed, Second Wind stamina, Thick Skin +25 max HP, Steel Heel +25% dropkick,
Long Line grapple cooldown, Deep Pockets ammo refill, Adrenal Gland regen,
Plated Vest +25 armor, Ripper +30% melee. Offers are deterministic per
seed/wave/player; LAN clients send `MI MD wave mutation`, the host validates
the offer and one-pick-per-wave; bots auto-pick by weighted preference.
Stacks persist for the run. **Deferred:** per-peer damage attribution in
co-op (host-simulated PvE damage uses the host's stacks) and draft card art.

## #12 Dynamic map events
Host-owned, announced 10 s ahead, replicated on PV `P6`, first at 60 s then
every 85 s for 32 s, never the same twice running: **AIRDROP** (crate at a
point, +60 HP/+50 armor, bots race for it), **STORM FRONT** (wind push,
0.88× speed), **BLACKOUT** (dark overlay, bot sight ×0.45), **OVERCLOCK**
(1.15× speed). Sealed in Hunt/Prop/Infection/Christmas/Death Race/Derby/
Skyfall/Evolve!/Convoy/Rocket Riot/Knockout (own clocks/bodies/events);
live in TDM/FFA/Domination/KC/HP/Evolution/WW2/Knives/Juggernaut/HVT/
Loot Run/Black Box. Toggle `dynamic_events` OFF seals them entirely.

## Playtest checklist
1. BLACK BOX solo+LAN: grab case, score ticks, marker/slow/pistol-only,
   death drop, 20 s return, first to 120; bots hunt you.
2. CONVOY solo: escort bots keep truck rolling; ambusher bots are infected
   forms clawing truck/cars; play ambusher — claw only, class speed/HP;
   checkpoints repair; deliver/destroy/clock endings; respawn waves.
3. Zombie/Gauntlet: draft cards each wave (7/8/9), stacks apply, LAN client
   pick validates, timeout auto-picks; toggle OFF = no draft.
4. TDM/Black Box: event warning at 50 s, airdrop/storm/blackout/overclock
   effects + bot reactions; sealed modes stay clean; toggle OFF = none.
5. Same build for everyone (proto 105); toggles default ON, sync, persist.
