# Evolution

Choose **Deathmatch**, then **PvP Mode: Evolution**. It supports offline practice bots and human LAN matches. Everyone competes individually, regardless of their preferred blue or red team.

Before deploying, the host opens **Match Settings → Match → Guns per Rotation** and selects **10, 20, 30 or 40** (default 20), then applies the setting. Each match contains **two gun rotations followed by one final Katana stage**: 21, 41, 61 or 81 stages in total. The **10-gun short race** is sized for a small LAN group that wants a finish in one sitting instead of a 41-kill marathon. The setting is locked during a live match and retained for a rematch.

One kill with the assigned weapon advances to the next stage. Each rotation draws without replacement from **all 87 non-Katana weapons**, including the arsenal additions, WWII guns and RPG. The draw is **shaped**: slow, situational stages (launchers, shotguns, bolt snipers and the single-shot Flint-Knock) never open a rotation, never sit back to back, and never close one, and a rotation holds at most one launcher per ten guns — so a small group cannot stall on a clustered run of blast/point-blank/scoped stages. The second rotation shuffles afresh; a gun may appear in both rotations, but the rotation boundary never repeats the same gun immediately. Every participant receives the host's same seeded order, and a rematch reshuffles it. The HUD shows rotation, position, current gun and next gun. Katana appears only after both gun rotations.

## Six Evolution firearms

| Weapon | Handling | Magazine | Design |
|---|---|---:|---|
| Kestrel .45 | Fast compact SMG | 30 | Blued receiver, charcoal polymer, telescoping stock |
| Trident 5.56 | Three-shot burst, then a recovery pause | 30 | Olive bullpup, rear magazine, carry handle |
| Atlas 7.62 | Slow, heavy automatic fire | 20 | FDE battle rifle, metal upper, box magazine |
| Frontier .45-70 | Deliberate lever-action precision | 6 | Walnut stock, tube magazine, moving lever |
| Coach 12 | Two close-range blasts | 2 | Side-by-side bores, walnut furniture, hinged barrels |
| Marshal .357 | Heavy six-shot sidearm | 6 | Blued steel, checkered wood grip, fluted swing-out cylinder |

These weapons appear only in Evolution matches. They share their actual 3D geometry between first-person views, remote operators, previews and icons. Each has its own reload, recoil, aiming, inspection and firing sound tuning. The Trident finishes a three-round burst after a trigger tap; holding fire repeats bursts. Switching, reloading or interrupting combat cancels the pending burst.

In Evolution, armed M320 explosions deal **3x** their previous player damage. Shotgun pellets deal **5x within six metres**, with the bonus fading smoothly to normal damage at twelve metres. Pellet spread, ordinary range falloff, walls, blast radius and armor still apply. The host applies these bonuses once after hit validation. Other modes keep their existing damage values.

The **final katana kill wins**. An enemy gun kill keeps the victim's current stage, with the usual two-second respawn delay. Two deaths **demote one stage** instead (never below the first gun): being killed by a **gun-bash** (melee key; the attacker earns no stage, heal or combo for it, and bashing the finalist strips the katana), and **suicide, falls or world deaths** — dying on purpose cannot deny a bounty hunter their promotion, shed the katana mark, or buy a free reposition. A finalist must win with the katana itself and cannot bash. Demotions land on respawn and are announced in the feed. A new match resets everyone to the first gun in the host's newly shuffled rotation. There is no timer-based substitute for the final kill.

Spawn protection lasts the usual two seconds, or **three** when no safe spawn candidate exists (every spawn in enemy sight or inside the danger radius). Dealing direct damage ends your own protection immediately, so it cannot be spent on a free first shot; a launcher blast already in flight is exempt because the launch itself ended protection.

## Momentum, bounties and comebacks

- **Kill momentum:** a credited assigned-weapon kill restores up to 25 health, capped at 100 — only **10** when the killer already leads the runner-up by three or more stages, so a runaway leader cannot keep refilling the health bar it is defending. Kills within ten seconds of each other build a visible combo; dying or letting the timer expire breaks the chain. Combos celebrate the run without skipping weapons or increasing damage.
- **Leader bounty:** a unique first-place player becomes a bounty from stage three onward. Their exact location pulses on the minimap for the last two seconds of each twelve-second cycle, with a warning to that player. Ties, death and spawn protection suspend the mark. Killing that leader restores up to 50 health total instead of 25, even between pulses. The bounty does not create world-space hitboxes; drones retain their existing separate scan behavior.
- **Comeback reload:** three enemy-caused deaths without a promotion shorten reloads by 20% until the next earned promotion — only **two** deaths when the racer is five or more stages behind the front. Deaths from suicide or the environment cannot charge this bonus. It gives no extra health, damage, ammunition or invulnerability. Bots follow the same rules. The Katana has no reload bonus to display.
- **Katana alarm:** reaching the final stage triggers a brief announcement and sound for the race. The winning strike produces a red Final Cut flourish before the normal results and rematch controls. Late joining or repeated snapshots do not replay old rewards and announcements.
- **Katana warning drone:** every living finalist has a hovering quadcopter with spinning rotors and flashing red lamps. Their exact position remains marked **KATANA** on opponents' minimaps, including between bounty pulses, during spawn protection and when several players share the final stage. A spatial warning beep sounds within 48 metres, limited to one nearby source every 1.2 seconds. The finalist's HUD warns that their location is exposed. The drone follows the player, stays beneath ceilings and uses normal world depth; the radar still warns opponents behind cover. Death, disconnect or the end of the round removes the warning; respawning with the Katana brings it back. It consumes no recon charges and does not create additional world hitboxes or change weapon damage.

Damage assists and revenge medals are recognized like free-for-all (20+ confirmed damage inside eight seconds) and shown on the scoreboard; assist bonus points never feed stage progression. Bots follow the same demotion rules, gun-bash at point-blank range, and converge on a marked katana finalist just as humans following the radar mark do.

Health rewards are host controlled and happen once per accepted kill; they never revive a dead attacker. All race, combo, bounty and comeback state resets on a rematch. These rules apply only to Evolution.

The HUD shows the current weapon, stage, next weapon and distance from the front of the race. Promotions equip a fresh weapon with a short draw animation. The M320 launcher has unlimited reserve ammunition in Evolution, shown as **INF** on the HUD. Its four-round capacity, cooldown and timed reload still apply, including the earned comeback reload bonus. Other weapons retain finite ammunition; promotion and respawn replenish the assigned weapon. Number keys, the weapon wheel, classes, upgrades, and weapon pickups cannot replace the assigned weapon. Operator signature stages are available to every character in this mode. Ordinary perks, streak rewards, and frag/flash/smoke equipment remain disabled. The three four-second drones remain available on each life.

The host owns progression and victory. A stale firearm hit or launcher projectile cannot advance a player after they have already moved to the next weapon. Repeated death reports cannot award multiple stages. Launcher damage is resolved by the host projectile simulation; a hitscan report claiming to be a launcher does not count. Katana hits retain the existing range, cover, timing, and life checks.

## Match counters

Starting a new match resets the match roster, local counters, network scoreboard counters, and the network's cached local statistics. Clients perform the same reset when adopting a new host match epoch. Career progression remains separate. Scoreboard packets include the current epoch and life so delayed packets from a previous match cannot restore old statistics.

## Compatibility and checks

Use matching builds on every LAN participant: the shaped weapon order is derived from the shared seed on every peer, and the 10-gun short race uses a rotation-size value older builds reject. The host sends the shared round seed, selected rotation size and bounded reward/comeback state in Evolution snapshots; older builds are refused at the handshake. Once a round is established, a conflicting seed/count cannot replace its loadout, and a stage rollback is only adopted with a newer life (a real demotion), never as stale same-life state. Existing weapon IDs and player profiles remain compatible. The optional original [Pool Day map](pool-day-map.md) must be installed on each participating PC before selecting it.

The rotation update is compiled and delivered without running game tests or native captures, as requested. Earlier Evolution validation reports describe the previous ladder and do not establish validation of this new selection policy.

- `Breach.exe --evolution-test --mute`: shared shuffle, stage snapshots, healing, combos, bounty pulses, measured comeback reload timing, duplicate credit, respawn, counter reset, and gameplay input/loadout checks.
- `Breach.exe --evolution-nettest --mute`: two local game instances complete the real firearm, launcher, and katana ladder through UDP, with a third late-joining observer; then test rematches, bounty healing, comeback respawns and disconnects.
- `Breach.exe --pvptest --mute`: existing PvP regressions, including Evolution checks.

The UDP fixture uses port 25975 and a real authored arena. It exercises game instances with real sockets in one local process; it is not a substitute for playtesting on separate physical computers.

## Validation performed

On 2026-11-01, the integrated Windows build passed `--evolution-test` (22 core/lifecycle checks), with the final `--alltests` run also passing its 18 nested gameplay checks. `--evolution-nettest` passed 49 checks with exit code 0. The network fixture completed all fourteen stages using actual firearm attacks, three armed launcher impacts, and two final katana swings against a healthy opponent. Both peers agreed on the winner and returned to zero kills and the starting weapon on rematch. Separate physical LAN computers were not used.


### Unlimited launcher reserve — 2026-11-03

The review build passes 46 Evolution gameplay/lifecycle checks, 51 real loopback UDP checks and 295 weapon/reload checks. Both launcher fixtures fire and reload six times, exceeding the old four-round budget. The network fixture confirms host acceptance of all six projectiles before completing the remaining ladder. Chamber consumption, cooldown, timed reloads, arming distance and finite ammunition in other stages/modes remain covered. Separate physical LAN computers were not used.

### Remix, momentum and bounties — 2026-11-04

The Windows build passed all 35 suites in `--alltests` (3,610 logged PASS lines, zero FAIL, exit 0). The focused Evolution suite passed 82 checks. Real loopback UDP passed 62 Evolution checks, 71 network checks, 46 ordinary PvP checks, 24 Castel checks and 36 Train checks. The Evolution run completed every weapon stage, including actual launcher projectiles and Katana attacks, with a late-joining observer. Peers agreed on the shuffled order, bounty health, comeback respawns, final winner and clean rematch. Actual reload completion took 20% less simulation time with comeback active; duplicate attacks could not repeat rewards.

Earlier verification runs reproduced two existing Zombie test instabilities: T46 wall-clock performance and T44's map-two frozen-horde case. The unchanged pre-tunnel baseline logs contain both failures. The final full run passed both without changing Zombie code or relaxing test thresholds. Separate physical LAN machines and human balance playtesting were not available.

Six native 1280×720 Foundry captures were visually inspected: momentum, comeback, bounty radar, bounty recovery, finalist alarm and victory. The fixture uses authoritative damage and promotion paths; it showed 95 health after three 25-health rewards and 80 health after a 50-health bounty reward. Promotion and victory text spacing was corrected after the first visual inspection. Reproduce with `tools/capture-evolution.ps1 -Build <isolated-build-folder>`; it renders on a private inactive desktop and records initialization checks, screenshots and the engine hash in `evolution-after-captures.json`. These scripted captures are visual checks, not frame-rate benchmarks or human match playtests.

### Katana warning drone — 2026-11-04

The Windows review build passed all 35 suites in `--alltests` (3,685 logged PASS lines, zero FAIL, exit 0). The focused Evolution suite passed 97 checks. Real loopback UDP passed 69 Evolution checks, 46 ordinary PvP checks and 36 recon-drone checks. The Evolution scenario earned the final stage through the full weapon ladder and verified the mark on the host, challenger and observer. It also covered tied protected finalists, joining after the final stage, victory, rematch and disconnect removal after the normal roster snapshot interval. Backward match-clock corrections and moving out of alarm range cannot replay an already emitted warning beat.

Three final-build 1280×720 captures were visually inspected: `katana-beacon`, `katana-thermal` and `katana-roof`. They show a living modeled Katana opponent with an overhead drone and red minimap marker outside the bounty pulse, with no transient announcement obscuring the actor. The covered scene uses an authored 3.4-metre bridge roof; it does not stress the tightest possible clearance. Red drone lamps remain visible in thermal view. Reproduce with `tools/capture-evolution.ps1 -Build <isolated-build-folder> -Only katana-beacon,katana-thermal,katana-roof`. The manifest records engine SHA256 `4B74D08184AA7ACE9DFBB26234F817A6514FB8640C87A5D0FCCB8A494B12A4E5` for all three captures.

The previous Zombie timing/navigation instabilities did not occur in this final full run; their thresholds and implementation are unchanged. Separate-PC LAN playtesting, audible speaker checks and human balance testing were not performed.
