# Dropkick

A Dying Light style both-feet kick: sprint, jump, and kick someone across
the room. It is built to be a commitment, not a spam button — every kick
costs half your stamina and ends with you on the ground, weapon lowered.

## How to do it

**Sprint (Shift) → jump (Space) → melee (V) while airborne.**

- The melee binding is the normal rebindable one (Settings > Controls >
  MELEE / DROPKICK, default **V**); the controller melee button works too.
- You must be **airborne** with real **forward momentum** (at least
  5.6 m/s along your facing — a sprint jump, not a walk jump, never
  backward or standing).
- You need at least **50% stamina** in the tank.
- Anything less and the same press is just the ordinary knife / gun-bash /
  katana swing, so the input never feels dead.

## Anti-spam rules

Stamina is a 0–1 pool: sprinting drains 0.115/s, regen is 0.16/s after a
1 s delay, a slide costs 0.12.

| Rule | Number |
|---|---|
| Stamina cost (paid on trigger, **whiff included**) | 45% of the pool (~3.9 s of sprint) |
| Minimum stamina to start | 50% |
| Exhaustion | ending under 25% means the next kick needs 60% |
| Per airborne period | 1 kick |
| Cooldown floor from trigger | 1.6 s |
| Landing recovery (no fire, no sprint, weapon lowered) | 0.75 s |

Two kicks back to back are impossible: 45% + the 50% minimum means a full
regen cycle (about 3.8 s) sits between kicks even with perfect play.

## Effect

Frontal cone, 3.1 m reach, 50° half-angle, nearest victim only.

| Target | Damage | Launch |
|---|---|---|
| Player / PvP bot | 35 (knife/bash is 55, katana 85 — the launch is the weapon) | 11 m/s forward + 6.5 m/s up |
| Zombie / AI | 90 | ×1.25 launch, knocked down (flight + recovery stagger) |
| Brute / tank / host / boss | 90 | ×0.35 launch, they shrug it off |

The launch replaces the victim's momentum, so the flight is readable.
Landing on flat ground stays under fall-damage speed; kicking someone off
a roof or into a kill volume credits the kill to the kicker (6 s window).
In Evolution a dropkick kill demotes the victim one stage and never
advances the attacker, exactly like a gun-bash; a finalist must still win
with the katana. Infected players keep their claw lunge instead — survivors
can dropkick infected. Hunt and Christmas keep their own combat rules and
have no dropkick.

## LAN

Host-authoritative. A client reports the kick as weapon **-6** through the
existing melee hit paths (`HP` for players, `HB` for bots/zombies); the
host validates the replicated kick pose (`WP_DROPKICK`), an airborne loco
state with forward momentum, a per-player 1.6 s cooldown, the cone/cover
capsule check, and the 35 damage ceiling before applying damage. The
victim is launched with one reliable `RK` impulse (the RPG blast path) and
integrates their own body. Stamina itself is owner-simulated, like sprint.

This is a wire change: **NET_PROTO 96 → 97. All players need the same
build**; mixed builds refuse each other at join with the usual version
message.

## Presentation

First person: the gun drops away, both boots thrust into the lower frame
(peak at the contact frame), FOV kick + camera dip, whoosh/thud from the
existing bash sounds, small shake on connect, weapon lowered through the
landing recovery. Third person: both feet driven forward, pelvis dropped,
torso thrown back (`WP_DROPKICK` in `body_graph.cpp`), replicated through
the normal presentation flags. There are no first-person legs in BREACH;
the boots are procedural boxes in the viewmodel pass, no new assets.

## Tuning

All numbers live in `src/dropkick.h` and are unit tested in
`src/dropkick_test.cpp` (`--alltests --suites dropkick`).
