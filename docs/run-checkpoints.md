# Run checkpoints and wave recaps

## Saving a run

Checkpoints support **Zombie** and **Survival**. The offline player or current
co-op host can save their local run state after clearing a wave. A joining player
cannot save the host's replicated state as their own authoritative checkpoint.

The save point requires a living local player, no remaining hostiles or queued
spawns, no flying grenades or enemy projectiles, and the local player must not
be operating a gunship.
Saving is available during play or pause at that intermission. Mid-wave saves,
Extraction campaign saves, and competitive PvP saves are outside this feature.

The game automatically attempts one checkpoint at each safe cleared-wave
intermission. **Pause → Save Run Checkpoint** also saves explicitly and can retry
after an automatic write failure. Screenshot and read-only progression sessions
do not automatically write checkpoints.

## Resuming

**Resume Saved Run** appears on the main menu when a compatible checkpoint or
backup is available. Leave an existing multiplayer session before loading. Resume
starts an offline run at the saved intermission; it does not resume a live
network connection, restore hosting credentials, or migrate a host in combat.

The checkpoint preserves:

- Map, mode, difficulty, cleared wave, run time, points, local kills and headshots.
- The local player's health, armor, facing, selected weapon, and saved position.
- Every weapon's magazine, reserve ammunition, upgrade level, and Armory build.
- The equipped gadget kit and remaining local gadget charges.
- Adaptive wave state and the configured companion roster.
- Paid sentry durability, remaining rounds and lifetime, plus saved Fieldwork state.
- A deployed DShK's finite belt, durability, heat and remaining duration. It resumes
  dismounted. Invalid placement against the rebuilt map disables that emplacement
  and reports the obstruction.

Loading does not refill saved ammunition or replay previously granted team ammo.
Weapon ammunition is capped to the restored build's legal capacity. A saved player
position inside solid geometry falls back to the map's deployment position.
Companion roster entries return through the next round's normal spawn process;
individual companion bodies and health are not checkpointed.

This is the offline player's or host's **local checkpoint**, not a snapshot of
every connected human's inventory, health, position or progression. It does not
persist an active enemy wave, network players, flying explosives, or an Extraction
campaign. Loading recreates the map and resumes between waves.

## Files and recovery

The default file is `run-checkpoint.dat` beside `Breach.exe`. It is separate from
the player's progression profile. The text format includes a version and checksum;
decoding validates complete records before changing the live run.

A save writes and flushes `run-checkpoint.dat.tmp`, keeps the preceding primary
file as `run-checkpoint.dat.bak`, then replaces the primary with a Windows atomic
rename. A missing or corrupt primary can recover from the compatible backup.
Files larger than one MiB are rejected before allocating their contents. An
unsupported primary format is protected: saving does not overwrite it, and
loading does not silently substitute an older backup.

## What the recap measures

The normal end-of-wave card gains these cooperative statistics:

| Statistic | Meaning |
| --- | --- |
| Team damage | Enemy health actually removed on the authority, capped to remaining health after armor and boss protection. Includes humans, companion fire and automated defenses. |
| Downs / rescues | Observed living-to-dead health transitions and completed authoritative revives during the wave. This is not a count of every hit or failed revive attempt. |
| Team shots | Local trigger pulls plus reported shot-counter deltas from connected human teammates tracked at wave start. Companion and automated-sentry shots are excluded. |
| Damage taken | Accumulated decreases in sampled human health during the wave; armor absorption is excluded. |
| Next pressure | Current adaptive pressure and the next-wave plan calculated from that wave's recorded squad performance. |

The existing kills, headshots and point-change rows retain their local summary
meaning; point change includes spending during the wave. The host publishes its
recap to clients. Players who join late or disconnect before the recap can make
reported shot totals incomplete. These match statistics do not rewrite account
progression or restore another human player's inventory.

`--run-progress-test --mute` exercises strict codecs, temporary-file save/load,
resource preservation, future-format protection and unsafe-save restrictions.
The tests use unique temporary paths and never replace the real checkpoint.
