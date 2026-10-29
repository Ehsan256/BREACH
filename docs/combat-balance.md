# Combat balance and Blackwater supplies

Shared weapon definitions drive actual hitscan, pellet and projectile damage. Optics no longer multiply damage, zombie heads use the same weapon-specific hit multipliers as other targets, and the launcher has a single 252-damage blast budget instead of a stacked 6,552-damage buff. Knife damage is 55; katana combinations deal 85/113/170. Pellets still require actual hits; crowd splash is small, bounded and blocked by solid cover. Armor and distance falloff remain in the actual damage path.

| Weapon | Damage / projectile | Pellets | RPM | Magazine | Head multiplier |
| --- | ---: | ---: | ---: | ---: | ---: |
| M4A1 CARBINE | 30 | 1 | 720 | 30 | 2.0 |
| G22 SIDEARM | 26 | 1 | 420 | 15 | 2.0 |
| M134 MINIGUN | 18 | 1 | 1200 | 150 | 1.6 |
| M24 SNIPER | 115 | 1 | 60 | 5 | 2.4 |
| KATANA | 0 | 1 | 90 | 0 | 1.0 |
| SPAS-12 | 16 | 9 | 70 | 6 | 1.4 |
| M320 LAUNCHER | 0 | 1 | 40 | 1 | 1.0 |
| MP7 SMG | 21 | 1 | 900 | 40 | 1.8 |
| AK-47 | 37 | 1 | 600 | 30 | 2.0 |
| DEAGLE .50 | 62 | 1 | 220 | 7 | 2.0 |
| SPECTRE .300 | 40 | 1 | 650 | 30 | 2.1 |
| BASTION 7.62 | 32 | 1 | 750 | 80 | 1.8 |
| THUNDER-12 | 15 | 10 | 180 | 12 | 1.4 |
| SANDSTORM .50 | 180 | 1 | 45 | 5 | 2.5 |

The M320's table damage is zero because its projectile owns the 252-point blast. Signature weapons retain advantages in range, output or precision, but no longer bypass encounter durability. PvP uses these base definitions; wave modes add explicit progression. Blackwater uses fixed base stats on every difficulty. Its difficulty changes enemy pressure, never player damage.

## Wave progression

Zombie shamblers start at 200 health. Existing tapered enemy growth remains. Damage calibration occurs at waves 6, 11, 16, and subsequent five-wave milestones; damage is constant between milestones. Survival uses the same schedule after its initial ten-wave soldier ramp. Milestones announce themselves in the feed. Score tiers and the existing U upgrade menu remain bounded, deliberate progression opportunities for damage, magazine size and handling. The base wave boss budget is 2,400, scaled with the encounter. There are no flat sniper/deagle headshot overrides.

Blackwater explicitly rejects shop level tables, ammo purchases, damage/max-ammo powerups, class perk hooks, scavenger and care-package rewards, and wave damage scaling. Its issue loadout removes stat-changing attachments. Optional armories grant finite ammunition and protection, never weapon upgrades.

## Blackwater ammunition

Only the selected primary, sidearm and operator signature receive issue ammunition. A rare primary also gets a standard M4 fallback. Other guns begin empty but can now receive ammunition from normal campaign loot. Reloads transfer reserve rounds into the magazine; they do not change the total. The profile in `extraction_ammo.cpp` defines the starting issue, total carry cap (loaded plus reserve), and maximum pickup quantity for each real weapon.

The five ammunition lockers (three supply caches and two armories) and three boss milestones each award up to three different ammunition types to every living operator. One allocation supports the selected ordinary primary or a suitable ordinary fallback. Two context-weighted bag draws prioritize compatible gun types that the operator has not yet received, then rotate without replacement. With the default table, collecting the finite campaign rewards makes all nine standard-registry firearms and the selected operator's signature usable; the katana consumes no ammunition. Initial issue also counts as availability. Full carry limits, exhausted campaign budgets, or a custom table disabling a gun can reduce the number of allocations. Different players receive their own compatible rolls, never another operator's signature.

`assets/extraction/ammo_loot.cfg` is a host-only table loaded when the campaign starts. Each row is `weapon ID minimum maximum campaignBudget cacheWeight armoryWeight bossWeight supportWeight`; `draws cache|armory|boss 2|3` changes the number of allocations. Weights are relative probabilities within the eligible bag. Lower current ammunition increases selection weight. Rows are validated atomically: quantities must fit the weapon's profile, weights are 0..1000, and budgets cannot exceed twice the rare weapon's carry cap or three times an ordinary weapon's cap. Invalid rows retain built-in defaults. A context weight of zero disables that item in that context. A missing file uses the same built-in table.

| Weapon | Rounds per loot allocation | Maximum additional rounds per campaign | Source contexts |
| --- | ---: | ---: | --- |
| M4A1 | 30-45 | 320 | Supply, armory, boss, emergency |
| G22 | 10-15 | 100 | Supply, armory, boss, emergency |
| M134 minigun | 24-40 | 120 | Supply, armory, boss |
| M24 sniper | 1-2 | 10 | Supply, armory, boss |
| SPAS-12 | 3-6 | 30 | Supply, armory, boss, emergency |
| M320 grenade launcher | 1 | 4 | Supply, armory, boss |
| MP7 | 34-50 | 360 | Supply, armory, boss, emergency |
| AK-47 | 26-40 | 280 | Supply, armory, boss, emergency |
| Deagle | 4-7 | 40 | Supply, armory, boss, emergency |
| Spectre / Ghost | 5-8 | 40 | Supply, armory, boss |
| Bastion / Price | 12-18 | 80 | Supply, armory, boss |
| Thunder / Soap | 2-3 | 12 | Supply, armory, boss |
| Sandstorm / Farah | 1 | 6 | Supply, armory, boss |

These are ceilings, not promised full refills. Grants may be smaller when only a few rounds fit the carry cap or remain in the campaign budget. The M320 is the existing grenade launcher; there is no separate RPG entry. The M134 and Price's Bastion retain their own ammunition and fire rates rather than receiving rifle-sized generic refills. Spending ammunition never renews a campaign budget.

The emergency support director evaluates total ordinary ammunition, not the selected gun. It requires consumed ammunition, at least two kills, and mission progress. It rolls every 20-40 seconds with a 40% chance, rising to 65% during a live boss encounter. Low-ammo thresholds rise for later stages. It places only one outstanding cache, at most one per stage and eight per campaign, with a 90-second cooldown and two additional kills between opportunities. Candidate positions are beside abandoned lockers in accessible optional rooms, 12-55 metres from the operator, outside every living player's line of sight. Its weighted ordinary-only allocation shares the same campaign budgets. Rare ammunition is available from finite mission rewards, never an emergency farming loop. Spawning and loot rolls use a separate random stream so they cannot perturb combat randomness. No guaranteed refill occurs on an empty magazine.

The host owns cache availability, loot rolls, grants and the campaign budget. Claimed cache bits and boss milestones only advance; replaying an event cannot reroll its loot. A support cache is consumed only after a successful compatible grant, and simultaneous claims are resolved once by the host. Full, incompatible or budget-exhausted operators leave it available to teammates. Sequenced consumption reports can only decrease a player's totals. Cumulative grant snapshots are idempotent and retransmitted until acknowledged, so a dropped grant cannot permanently block later grants. Client grant application enforces loaded-plus-reserve carry caps and signature ownership. Old epochs, duplicate reports, manufactured rounds and stale grants are rejected. Support-cache tombstones cannot be resurrected by delayed packets. `XC` uses the same packet layout and can represent any valid firearm's ammunition with weapon-specific quantity bounds; ordinary emergency generation remains a gameplay rule. Protocol 10 is unchanged and all peers should use this build. Consumption remains locally predicted using the existing combat architecture; this is a finite supply ledger, not a replacement anti-cheat system.

## First-person arms

The original 0.62/0.60 metre IK segments and rigid half-metre sleeve are replaced with glove-scaled 0.32/0.30 metre upper arms and forearms. Each sleeve is one continuous CPU-skinned mesh with wrist, forearm and upper-arm influence regions, dense elbow topology, shaped cuff, forearm muscle volume and cloth folds. The shoulder can protract to meet existing weapon sockets without stretching the arm segments. Wrist seams remain attached to the glove. Existing articulated finger bones now blend between contact poses independently of the exact aiming anchor.

Idle, walk, sprint, ADS, recoil, reload, switching, knife and throwable tracks continue to drive weapon sockets and the new arm rig. Only the local viewmodel uses these meshes. Remote operator models, world collisions and replicated movement remain separate.

Asset research: [FPS Arms (rigged only), para / OpenGameArt](https://opengameart.org/content/fps-arms-rigged-only) is published under CC0. The downloaded archive contains two Blender files, two binary FBX files and `new_diff.png`. It supplies a rig and crude test animation rather than the game's weapon-specific animation set; this engine has no FBX skeletal animation importer. [Low-poly Arms, DevMops](https://opengameart.org/content/low-poly-arms-rigged) was also reviewed but its low-poly presentation did not match the requested direction. No third-party arm asset is redistributed. The engine-native skinned implementation retains its existing weapon animation and socket compatibility.

## Validation

Validation runs use the native MinGW C++17 build and actual game code. The Extraction suite exercises fixed-stat isolation, every reloadable weapon with scarce ammunition, positive support-cache placement in the campaign map, finite budgets, duplicate claims and anatomical IK lengths. The UDP integration suite also checks reserve correction, simultaneous pickup claims and cumulative grant replay under packet loss. Native OpenGL captures cover all 14 weapons and representative ADS, sprint, reload, fire, knife and throw poses.

Campaign completion tests use assisted combat and validate state progression, not human difficulty tuning. Physical multi-PC LAN testing and extended human balance playtesting remain outstanding. The external arm rig was researched but was not imported; the shipped arms are the engine-native skinned implementation.

Executed on 2026-10-29:

| Check | Result |
| --- | --- |
| Native C++17 engine build | Passed |
| Complete regression runner | 1,315 checks passed across all 16 suites |
| Extraction solo suite (included above) | 117 passed |
| Extraction real UDP integration | 25 passed |
| LAN movement and throwable integration | 57 passed |
| Transport and network extras | 34 + 37 passed |
| Native OpenGL visual captures | All 14 weapons; ADS, sprint, reload, fire, knife, throw and Blackwater ready poses |

The final Blackwater native capture confirms the M4 issue loadout displays 30 loaded rounds and 60 reserve rounds. Validation logs and captures accompany the local review build.
The subsequent [rescue update](blackwater-rescue.md) adds host-owned health and permanent elimination; latest full regression count is 1,326, with 128 Extraction solo and 48 Extraction UDP checks.
