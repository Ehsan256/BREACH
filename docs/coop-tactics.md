# Companion orders and fieldwork

Hold **P** to open companion orders, choose with the arrow keys, and release P
to issue the order. The command key is configurable in Controls. Existing custom
P bindings are preserved during migration; contextual ping and hold-for-ammo
remain on their existing binding.

| Order | Behavior |
| --- | --- |
| Regroup | Follow the player who issued the order. |
| Defend point | Move to the aimed location and defend it. |
| Focus target | Prioritize the living hostile under the crosshair. |
| Cover revive | Guard the nearest downed teammate while a human revives them. |

Orders last 30 seconds. The host checks the sender's life, destination range,
line of sight, target identity, and request sequence before accepting them.

At the team support station, use left/right to switch between **Team Support**
and **Fieldwork**, up/down to select, and Enter to confirm. Fieldwork offers a
350-point barricade, a 500-point arc trap, a 150-point repair, and free removal
of the nearest friendly defense. Placement is in front of the buyer; the host
chooses the actual position and rejects obstructed or occupied ground. Repairs
do not extend the 90-second lifetime.

Barricades block movement, shots, sight and zombie navigation on every map,
including imported Dust II. Hostiles can break them; explosives also damage
field defenses. Arc traps damage and slow nearby hostiles while consuming their
own durability. Free removal provides a way to reopen a blocked route.

Zombie bosses now have three related counterplay stages. Breaking their plates
removes modest body protection; headshots bypass the plates. Once exposed,
sufficient head damage during a telegraphed windup interrupts the attack. In the
second half of the fight, an orange summon source replaces automatic escort
spawns. Shooting the source stops its crawler pulses and staggers the boss.
These stages preserve the existing boss health and adaptive scaling.

Commands, build durability, expiry, plate progress, and summon-source state are
included in the authenticated `XCT` snapshot. Checkpoint and host-handoff code
can use `coopTacticsEncode()` and atomic `coopTacticsDecode(line, true)`; after
changing authority, assign a fresh epoch and clear request histories before
accepting new client actions.
