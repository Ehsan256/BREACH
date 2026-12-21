# Flint-Knock

A single-shot flintlock pistol whose black-powder kick is the point: every
shot throws the **shooter** opposite their aim, Fortnite-style, so the gun
doubles as a movement tool. Aim at your feet to launch, aim level for a
backward hop, aim up mid-air to slam back down. Rules and numbers live in
`src/flint_knock.h` (pure, unit-tested), Game glue in `src/flint_knock.cpp`,
tests in `src/flint_knock_test.cpp` (`--alltests --suites flintknock`).

Weapon id **87**, appended after the arsenal batches so every saved/wired id
stays valid. It is deliberately *not* an arsenal weapon
(`isArsenalWeapon` now ends at `ARSENAL_END`): it has its own procedural
model (`buildFlintKnock` in `models_weapons.cpp` — long faceted barrel, wood
fore-stock and saw-handle grip, brass furniture, cock/flint/frizzen/pan) and
its Armory icon renders from that model like every other gun.

## Stats vs the other hand cannons

| | Flint-Knock | DEAGLE .50 | MARSHAL .357 | RV-03 Kingsnake |
|---|---|---|---|---|
| Damage | 68 | 75 | 68 | 96 |
| Magazine | **1** | 7 | 6 | 6 |
| Cycle | 36 rpm (the reload) | 180 rpm | 200 rpm | 135 rpm |
| Reload | 1.65 s (every shot) | 1.95 s | 2.85 s | 3.65 s |
| Recoil | 3.00 | 2.15 | 1.80 | 2.30 |
| Falloff | 12→45 m, ×0.38 (68→~26) | 18→75 m, ×0.60 | 30→110 m, ×0.75 | 25→110 m, ×0.70 |
| Headshot | ×2.0 (136, one-tap close) | ×2.0 | ×2.0 | ×2.0 |
| Reserve | 12 start / 24 max | 21 / 42 | 24 / 48 | 24 / 48 |

Close damage sits with the hand cannons; the hard falloff and one-ball
magazine make the DPS poor on purpose. The launch is what the gun is for.

## Self-knockback

Tuned against shipped movement (gravity 20 m/s², jump 6.55 m/s ≈ 1.1 m
apex, walk 5.3, sprint 6.3+, 11.5 m/s horizontal air cap):

- **Impulse 11 m/s opposite the aim, added to velocity** — momentum is
  preserved, a sprinting shot carries. Straight down ≈ 3.0 m apex, ~1.1 s
  of air. 45° down splits 7.8 back / 7.8 up. Level is an 11 m/s backward
  dash (the air cap then holds it).
- **Grounded minimum pop 4.5 m/s up** when not aiming steeply up, so a
  level shot hops (~0.5 m) instead of skidding through ground friction.
  A steep-up grounded shot gets no pop, just the backward shove.
- **Total-speed cap 16 m/s** after the impulse; the 1.65 s reload is the
  anti-spam, the cap stops chained air shots accelerating forever.
- **Fall protection:** for 3 s after firing, landings up to 18 m/s impact
  (≈8 m drop; the launch apex is ~3 m) deal no fall damage. The ceiling
  keeps it from becoming general fall immunity off a roof.
- Plain velocity, not the RPG launch state: full air control, no tumble,
  no landing recovery. Death Race seats own their motion, so the kick does
  not apply there.

## Enemy knockback

A hit shoves the victim **8 m/s flat-forward + 4.5 up** (gentler than the
dropkick's 11/6.5 — the bullet already did the damage), full inside 10 m
easing to 40% at 40 m, 35% for brutes/tanks/hosts. No knockdown; that is
the dropkick's signature.

## Where it is available

- **Armory/loadout:** standard pistol — owned by default, equips as the
  secondary without Overkill, assignable to a number key, wheel/quick-menu
  like other standard guns. Attachments: ammunition and barrel only (no
  magazine, optic, suppressor or muzzle device on a flintlock; attachments
  can never grow the one-ball magazine). Old profiles are granted it on
  load ("added since that save" in `progression.cpp`).
- **Evolution:** in the rotation pool (87 non-Katana guns), classified
  **hard/trick** by hand in `pvpEvolutionHardStage`, so shaped rotations
  never open, cluster or close on it and the hard cap counts it
  (28 hard guns in the pool; caps unchanged).
- **Other modes** follow existing rules: open-arsenal modes (Juggernaut,
  Christmas, Death Race rows) include it; mode-assigned kits (WWII,
  Infection, Hunt, Rocket Riot) do not. There is no weapon drop/pickup
  system in BREACH, so none was added.
- **Bots** use it generically (Evolution stage, open arsenals) with the
  self-impulse capped to **40%** (`flint::BOT_SCALE`) so the kick reads
  without throwing their pathing off ledges. Bot hits shove victims the
  same as player hits.

## LAN / authority

**NET_PROTO 98 → 99** (weapon id 87; older builds reject it). All players
need the same build.

- The shooter simulates their own body, so the self-knockback is applied
  locally in `tryFire`; other players see the flight through ordinary
  position/loco replication. The impulse is a fixed weapon constant, never
  a reported value, so there is nothing extra to forge. The host validates
  the shot itself (damage ceiling, aim plausibility, armory build) exactly
  like any other firearm.
- Victim shoves are authority-launched: the host sends one reliable `RK`
  impulse (the RPG blast path) to a remote victim, launches its own body
  directly, and shoves AI/bot bodies it owns (`game_net.cpp` HB path,
  `pvp.cpp` hit gate, `pvp_bots.cpp`). Direction/distance come from the
  host's replicated bodies, never from the hit report.

## Presentation

Procedural viewmodel (above), biggest pistol muzzle flash (×1.9) plus a
black-powder smoke cloud, deep boom layered from existing sounds (shotgun
body pitched to 0.62 + pistol crack + low thump + pan click; remote/bot
shots use the pistol report). Reload is a COACH-style profile retimed as
prime → powder/ball → ram → cock, with a powder-horn-and-ball prop in the
support hand. No ejected case (there is none).

## Deferred / known limits

- The cock/hammer does not animate as a moving action part; it is modelled
  at full cock and the reload hand pose implies the cocking.
- Bot self-knock outside Evolution is mostly horizontal (their grounded
  movement snaps to the floor); in Evolution they visibly hop.
- Fall-kill credit for a shoved victim is not tracked (unlike the
  dropkick); the shove is weak enough that this is rare.
