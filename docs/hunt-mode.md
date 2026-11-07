# Hunt

Hunt is a LAN PvP mode for two to eight players. One Hunter faces the Survivor (escaper) team. The host rotates the Hunter fairly between rematches. New players joining a running round spawn immediately as escapers with 100 health and finite class equipment; the existing Hunter and round timer stay unchanged. Preparation arrivals can choose a class, while arrivals after preparation receive the Scout kit. The host chooses an authored Survivor spawn away from occupied positions and prefers cover from the Hunter. A finished round keeps new arrivals waiting for the next round. Joining updates never restore an already eliminated participant.

The round lasts ten minutes: 60 seconds of preparation, five minutes of hunting, three minutes of escalation, and one minute of extraction. Escalation refreshes the Hunter's scanner once. Survivors win by killing the Hunter or completing extraction. The Hunter wins by eliminating the Survivors or preventing extraction until time expires.

The Hunter starts with 2,000 health, 300 armor, a Bastion and a Deagle, and moves at 75% of normal speed. Survivors have 100 health and class-specific equipment. Ammunition is finite. Shared supply containers can be collected once. The first lethal hit downs a Survivor; a teammate can revive them once. A later lethal hit permanently eliminates them. Holding a valid rescue pauses bleeding; leaving range, losing line of sight, or releasing the rescue interrupts it.

## Controls

During preparation, choose a Survivor class once with F1–F6: Scout, Engineer, Medic, Technician, Assault, Recon. Equipment use locks the selection. Lobby class selection is also available.

| Input | Hunter | Survivor |
| --- | --- | --- |
| T | Toggle unlimited thermal vision | Toggle unlimited thermal vision |
| Q | Motion scanner | Class equipment |
| Z | EMP | — |
| X | Disorienting shockwave | — |
| C | Temporary overdrive | Normal movement controls |
| H | — | Medic treatment; aim at a nearby teammate to treat them |
| F, held | — | Revive a nearby downed teammate |
| E | Use an authored fixture | Use a supply, door, generator, or alarm |

Keys 1 and 2, or the mouse wheel, select the two weapons in the assigned kit. Overdrive briefly increases movement speed and reload handling by 30% and 20%, respectively, while suppressing thermal vision. A selected thermal view resumes when Overdrive or an EMP ends; it has no charge limit, expiry or recharge. Technician jamming, the configured Hunt thermal radius and ordinary cover still restrict heat visibility. The thermal view does not add radar contacts or expose hidden opponent poses. Both T and push-to-talk (now K) can be rebound in Settings.

The HUD shows ability charges, cooldowns, role, round phase, and extraction progress. Accepted equipment activations and timed effects have distinct sound cues; EMP and shockwave acknowledgements show their radius. Music responds to the phase, health, the last Survivor, and an already-visible nearby Hunter. Hidden enemy positions never drive this proximity cue. Tracking is limited by range, duration, movement, line of sight, and interference. Ordinary enemy radar, combat perks, killstreaks, air strikes, C130s, and anti-air equipment are unavailable in Hunt.

The mode uses Hunt scenarios in Foundry Crossing, Saint-Martin, Breach Tower, and the Blackwater laboratory sector. These reuse existing maps with separate supplies, lights, power controls, alarms, doors, glass, and extraction points. Blackwater campaign progress does not drive the Hunt scenario.

## Hosting and balance

All peers should use the same current game build (network protocol 30). Host settings are loaded from `assets/hunt/rules.cfg`, validated, and synchronized with participants. The host owns damage, ammunition, reload completion, roles, revives, equipment charges, objectives, and the result. Clients send input requests; ordinary client-reported damage is disabled for Hunt. Portable thermal is a local view over already-visible geometry; the legacy timed scanner fields remain in the protocol for compatibility and do not limit the T toggle.

Opponent poses are sent only when visible. Historical tracking contacts use approximate areas. Hunter trap updates are limited by line of sight. Dead players have a restricted teammate view, and the built-in voice relay blocks dead-to-living communication. The listen host necessarily owns the complete simulation; these restrictions cannot control external voice applications or a modified host.

## First-person handling

All twenty weapon profiles share the revised hand rig and a fixed-size arm solver. Grip contacts account for foregrips, magazines, pump and bolt actions. Weapon changes lower the previous weapon before raising the next. Reload cancellation blends back to the grip without changing the existing ammunition commit rules. Glove detail and normal textures are generated from original procedural assets.

Regression entry points: `--hunt-test`, `--hunt-world-test`, `--hunt-nettest`, and `--hands-test`. The regular offline regression runner also includes the new core, world, and hands suites.

## Results and presentation

The round opens with a role introduction. A 5.5-second animated battlefield scene presents the winning Hunter or Survivor team, followed by personal statistics and rematch voting. Ready and leave remain available during the scene. Display positions are authored independently of actual player coordinates. The summary distinguishes victory, defeat, and interrupted matches, names successful extractors, and shows damage, survival, revives, eliminations, reconnaissance, and tracking accuracy.

Hunter scan accuracy counts successful motion scans divided by accepted scans. Finding several targets counts as one successful scan; misses count, while rejected and replayed requests do not. These statistics remain private to their owner and reset each round.

There is no recorded announcer or gameplay replay. Environmental interactions apply to the authored Hunt fixtures, not every original door or baked map light.
