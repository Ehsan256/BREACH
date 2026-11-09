# RPG-7 launcher

Weapon id 20 (`W_RPG`), appended after the WWII arsenals so saved/wired ids stay valid. Equip with the **RPG LAUNCHER** key
(default `\`, rebindable) or the X menu path; the mouse wheel loop is unchanged.

* `src/rpg.h/.cpp` - pure maths + tuning table (`rpg.cfg` next to the exe, created with defaults on first run, every value clamped).
* `src/rpg_game.cpp` - rocket flight (swept world/enemy/player contact), trail, blast fx, damage, knockback, launched-body physics, `RK` impulses.
* `src/rpg_test.cpp` - `Breach.exe --rpg-test --mute`.

Knockback is a velocity impulse (distance falloff, horizontal + vertical, speed-capped) fed into the normal movement controller:
substepped flight, wall bounce, one hard-landing bounce, reduced air control, recovery ramp after landing, non-lethal landing damage,
camera roll/pitch tumble. Walls/floors are never tunnelled (moveCircle every substep).

Multiplayer (NET_PROTO 31): rockets are host-owned throwables (`impact=2`). The host rebuilds radius/damage from its own `rpg.cfg`,
rate-limits per owner, runs the blast once (`throwDead` dedup), and sends each remote victim one reliable `RK` impulse (deduped by rocket id).
Observers play the tumble from the `WP_LAUNCHED` presentation flag.

Known limits: the RPG currently reuses the M320 model/animations (aliased); not offered in Hunt / WWII / Evolution / Extraction ammo tables;
AI tumble is not replicated to LAN clients (their positions are).
