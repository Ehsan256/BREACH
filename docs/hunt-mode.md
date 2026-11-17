# Hunt

Hunt is a LAN PvP mode for two to eight players. One Hunter faces the Survivor (escaper) team. The host rotates the Hunter fairly between rematches. New players joining a running round spawn immediately as escapers with 100 health and finite class equipment; the existing Hunter and round timer stay unchanged. Preparation arrivals can choose a class, while arrivals after preparation receive the Scout kit. The host chooses an authored Survivor spawn away from occupied positions and prefers cover from the Hunter. A finished round keeps new arrivals waiting for the next round. Joining updates never restore an already eliminated participant.

The round lasts ten minutes: 60 seconds of preparation, five minutes of hunting, three minutes of escalation, and one minute of extraction. Escalation does not refill the Hunter's six scans. Survivors win by killing the Hunter or completing extraction. The Hunter wins by eliminating the Survivors or preventing extraction until time expires.

The Hunter starts with 2,000 health, 300 armor, a Bastion and a Deagle, and moves at 75% of normal speed. Survivors have 100 health and class-specific equipment. Ammunition is finite. Shared supply containers can be collected once. The first lethal hit downs a Survivor; a teammate can revive them once. A later lethal hit permanently eliminates them. Holding a valid rescue pauses bleeding; leaving range, losing line of sight, or releasing the rescue interrupts it.

## Controls

During preparation, choose a Survivor class once with F1---F6: Scout, Engineer, Medic, Technician, Assault, Recon. Equipment use locks the selection. Lobby class selection is also available.

| Input | Hunter | Survivor |
| --- | --- | --- |
| E | Area scan: six uses per match | Use a supply, door, generator, or alarm while human |
| X | - | Toggle between human and a random local prop |
| RMB + horizontal mouse movement | Aim | Rotate the disguise through 360 degrees; aim while human |
| Q | - | Class equipment while human |
| H | - | Medic treatment while human; aim at a nearby teammate |
| F, held | - | Revive a nearby downed teammate while human |
| T | Unavailable in Hunt | Unavailable in Hunt |

Each Hunter scan captures the approximate 24-metre map area occupied by every living escaper, including stationary disguised players. The HUD shows shaded areas for six seconds, without exact dots, altitude, names, distance labels or following updates. A second scan cannot spend another charge while the previous snapshot is active. Charges never recharge during the round, including escalation and extraction. Gunfire, sprinting and devices do not create additional Hunter map contacts. Normal world sound remains audible.

Each Hunt map has **24 disguise forms**: ammunition case, medical case, generator, pressure cylinder, wooden crate, steel drum, bin, jerrycan, fire extinguisher, tool chest, toolbox, cartons, pallet stack, cable reel, tire stack, sandbags, chair, stool, cabinet, filing cabinet, radiator, ventilation unit, cement bags and paint cans. Matching objects are placed in the scenario and use the same meshes as disguised players, so each form has genuine scenery counterparts.

Press X to return to human, then X again for a different random prop. The host chooses the form and validates clearance; transformations have a 0.8-second cooldown and require supported feet with standing headroom. Props can move at reduced speed. Hold RMB and move the mouse horizontally to rotate the object continuously through 360 degrees, then release RMB to keep the chosen angle. Ordinary mouse look leaves the disguise still. The HUD shows its current angle in degrees. Turning does not change the form or reset its transformation cooldown. Props cannot shoot, reload, melee, throw equipment, use fixtures, heal or revive. Returning to human briefly raises the weapon before firing is allowed. Transforming cancels unfinished reloads and queued attacks without replenishing ammunition or health. Death, revive and rematch clear the disguise.

Keys 1 and 2, or the mouse wheel, select the two weapons in a human player's assigned kit. The Hunter has normal firearm and melee combat plus the E scan; thermal, EMP, shockwave and overdrive are unavailable. The Hunter can shoot through destructible Hunt doors and glass rather than spending E on fixture interaction. Other modes retain their existing thermal controls.

The HUD shows disguise state, scan charges, role, round phase and extraction progress. Form changes and accepted scans have sound feedback. Music responds to the phase, health, the last Survivor and an already-visible nearby Hunter. Hidden enemy positions do not drive this proximity cue. Ordinary enemy radar, combat perks, killstreaks, air strikes, C130s and anti-air equipment remain unavailable in Hunt.

The mode uses Hunt scenarios in Foundry Crossing, Saint-Martin, Breach Tower, and the Blackwater laboratory sector. These reuse existing maps with separate supplies, lights, power controls, alarms, doors, glass, and extraction points. Blackwater campaign progress does not drive the Hunt scenario.

## Hosting and balance

All peers should use the same current game build (network protocol 45). Host settings are loaded from `assets/hunt/rules.cfg`, validated, and synchronized with participants. The host owns damage, ammunition, reload completion, roles, revives, equipment charges, objectives, and the result. Clients send input requests; ordinary client-reported damage is disabled for Hunt. The host also chooses disguises, accepts object-rotation requests and captures fixed scan areas. Obsolete hunter ability requests are rejected. The Hunt snapshot is versioned with the network protocol; all peers need the updated build.

Opponent poses are sent only when visible. Hunter scan contacts use fixed approximate areas for six seconds. Hunter trap updates are limited by line of sight. Dead players have a restricted teammate view, and the built-in voice relay blocks dead-to-living communication. The listen host necessarily owns the complete simulation; these restrictions cannot control external voice applications or a modified host.

## First-person handling

Weapon profiles share the revised hand rig and a fixed-size arm solver. Grip contacts account for foregrips, magazines, pump and bolt actions. Weapon changes lower the previous weapon before raising the next. Reload cancellation blends back to the grip without changing the existing ammunition commit rules. Glove detail and normal textures are generated from original procedural assets.

Regression entry points: `--hunt-test`, `--hunt-world-test`, `--hunt-nettest`, and `--hands-test`. The regular offline regression runner also includes the new core, world, and hands suites.

## Results and presentation

The round opens with a role introduction. A 5.5-second animated battlefield scene presents the winning Hunter or Survivor team, followed by personal statistics and rematch voting. Ready and leave remain available during the scene. Display positions are authored independently of actual player coordinates. The summary distinguishes victory, defeat, and interrupted matches, names successful extractors, and shows damage, survival, revives, eliminations, reconnaissance, and tracking accuracy.

Hunter scan accuracy counts scans that found at least one living escaper divided by accepted scans. Finding several targets counts as one successful scan; misses count, while rejected and replayed requests do not. These statistics remain private to their owner and reset each round.

There is no recorded announcer or gameplay replay. Environmental interactions apply to the authored Hunt fixtures, not every original door or baked map light.

The prop refactor and movement correction are described in [hunt-prop-refactor.md](hunt-prop-refactor.md). Current disguise additions and their validation are in [hunt-prop-variety.md](hunt-prop-variety.md).
