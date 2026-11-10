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

Zombie shamblers start at 200 health. Gun damage now tracks the same health curve
every wave. The extra ammunition cost approaches a bounded 40% instead of
accumulating five-wave calibration cliffs. Survival uses the same continuous
calibration after its initial ten-wave soldier ramp. Purchased weapon damage
grows from +16.8% at level one to +100% at level five, while score tiers and
handling improvements remain bounded. Normal direct body shots retain a
two-hit minimum; headshots, heavy weapons, explosives and bosses retain their
separate rules. Tank health/armor no longer multiply ordinary body-shot cost
more than twentyfold; exposed heads remain the efficient counterplay.

The host freezes a plan at each wave boundary using living connected humans,
friendly bots, previous wave duration, damage taken and downs. Struggling squads
receive gradually reduced count/durability and modest damage support; strong
squads receive at most 12% additional pressure. A solo Zombie wave tops out at
48 ordinary enemies before encounter adjustments, and eight-human waves at 96;
concurrent and summoned populations have separate bounded limits. Enemy health
never changes in the middle of a wave. Purchased upgrades do not make the
director immediately increase enemy stats to cancel the purchase.

Ordinary Zombie damage also approaches a bounded late-wave multiplier rather
than growing indefinitely into unavoidable one-hit attacks.

The base wave boss budget remains 2,400. Later boss tier power and escort counts
are capped to avoid endless exponential durability or summon queues. PvP and
Practice do not use this adaptive plan; Extraction retains its finite supply
ledger and mission encounter rules.

Blackwater explicitly rejects shop level tables, ammo purchases, damage/max-ammo powerups, class perk hooks, scavenger and care-package rewards, and wave damage scaling. Its issue loadout removes stat-changing attachments. Optional armories grant finite ammunition and protection, never weapon upgrades.

## Blackwater ammunition

Only the selected primary, sidearm and operator signature receive issue ammunition. A rare primary also gets a standard M4 fallback. Other guns begin empty but can now receive ammunition from normal campaign loot. Reloads transfer reserve rounds into the magazine; they do not change the total. The profile in `extraction_ammo.cpp` defines the starting issue, total carry cap (loaded plus reserve), and maximum pickup quantity for each real weapon.

The five ammunition lockers (three supply caches and two armories) and three boss milestones each award up to three different ammunition types to every living operator. One allocation supports the selected ordinary primary or a suitable ordinary fallback. Two context-weighted bag draws prioritize compatible gun types that the operator has not yet received, then rotate without replacement. With the default table, collecting the finite campaign rewards makes all nine standard-registry firearms and the selected operator's signature usable; the katana consumes no ammunition. Initial issue also counts as availability. Full carry limits, exhausted campaign budgets, or a custom table disabling a gun can reduce the number of allocations. Different players receive their own compatible rolls, never another operator's signature.

`assets/extraction/ammo_loot.cfg` is a host-only table loaded when the campaign starts. Each row is `weapon ID minimum maximum campaignBudget cacheWeight armoryWeight bossWeight supportWeight`; `draws cache|armory|boss 2|3` changes the number of allocations. Weights are relative probabilities within the eligible bag. Lower current ammunition increases selection weight. Rows are validated atomically: quantities must fit the weapon's profile, weights are 0..1000, and budgets cannot exceed twice the rare weapon's carry cap or three times an ordinary weapon's cap. Invalid rows retain built-in defaults. A context weight of zero disables that item in that context. A missing file uses the same built-in table.

| Weapon | Rounds per loot allocation | Maximum additional rounds per campaign | Source contexts |
| --- | ---: | ---: | --- |
| M4A1 | 30-45 | 360 | Supply, armory, boss, optional support |
| G22 | 10-15 | 135 | Supply, armory, boss, optional support |
| M134 minigun | 24-40 | 120 | Supply, armory, boss |
| M24 sniper | 1-2 | 10 | Supply, armory, boss |
| SPAS-12 | 3-6 | 42 | Supply, armory, boss, optional support |
| M320 grenade launcher | 1 | 4 | Supply, armory, boss |
| MP7 | 34-50 | 420 | Supply, armory, boss, optional support |
| AK-47 | 26-40 | 315 | Supply, armory, boss, optional support |
| Deagle | 4-7 | 56 | Supply, armory, boss, optional support |
| Spectre / Ghost | 5-8 | 40 | Supply, armory, boss |
| Bastion / Price | 12-18 | 80 | Supply, armory, boss |
| Thunder / Soap | 2-3 | 12 | Supply, armory, boss |
| Sandstorm / Farah | 1 | 6 | Supply, armory, boss |

These are ceilings, not promised full refills. Grants may be smaller when only a few rounds fit the carry cap or remain in the campaign budget. The M320 is the existing grenade launcher; there is no separate RPG entry. The M134 and Price's Bastion retain their own ammunition and fire rates rather than receiving rifle-sized generic refills. Spending ammunition never renews a campaign budget.

The original optional support director remains an exploration reward: up to eight hidden ordinary-ammunition pickups share the normal campaign budgets. It rolls every 20-40 seconds after meaningful consumption and combat progress, with a 90-second cooldown and at most one allocation per stage. This optional system is separate from emergency relief, so its kill requirements, exhausted budget or an unchanged objective cannot strand an empty operator.

Emergency relief evaluates the host's authoritative loaded-plus-reserve totals for **every compatible firearm**, including an available signature, sniper or launcher. An empty magazine with reserve rounds, or a useful alternative gun, is not an empty inventory. The director estimates a conservative body-damage budget from these rounds and compares it with nearby living enemy health and armor, remaining objectives, team size and teammate resources. The threshold is bounded to a small engagement, rather than trying to fund every remaining enemy at once. Remote consumption reports older than two seconds cannot trigger a new allocation; the equipped weapon comes from the existing replicated player state.

A sustained shortage can produce one visible emergency crate 3.5-7 metres away, preferring the operator's forward view. Candidate points must be inside the map, on the unlocked side of the current gate, visible, free of solid collision and reachable along the navigation surface. Candidates within 2.5 metres of a living enemy or inside an active or telegraphed hazard's radius plus a margin of 0.8 metres are rejected. A recent pickup delays another allocation; reachable unopened usable loot initially gets a collection opportunity, but cannot indefinitely veto assistance. No kill, ordinary-loot, or stage-transition requirement applies to this path. Supplies remain physical pickups collected with E, rather than silently replenishing inventory.

The current ordinary weapon is preferred. A rare or unsuitable equipped weapon falls back to the issued ordinary primary or the M4. Portions are deliberately modest: M4 30, G22 15, SPAS-12 4, MP7 40, AK-47 30, or Deagle 7 rounds, additionally constrained by the loaded-plus-reserve carry ceiling. Emergency relief never grants sniper, minigun, launcher or signature ammunition. The normal finite per-weapon budget is not renewed; emergency rounds have a separate ledger.

Default limits are eight successful emergency claims per operator and a shared campaign allocation ceiling of `min(24, 12 + 2 Ã— (peak participating operators - 1))`. The allowance does not shrink when a teammate dies or disconnects. There is one outstanding emergency crate for the whole team and an 18-second cooldown after a successful collection. Creating a crate reserves one shared allocation; reconnecting, changing weapons, emptying a magazine or spending the granted rounds does not restore it. Selection prioritizes completely empty players and breaks equal shortages in favor of fewer previous claims. A crate is reserved for its intended operator. If that operator disconnects, is eliminated, moves more than 45 metres away or regains substantial ammunition, the host transfers it to a reachable eligible teammate, or retires it; the shared allocation remains spent. These limits prevent an infinite refill loop, so deliberately exhausting the entire emergency allowance can still exhaust all resources.

Hosts may tune the bounded policy with `emergency perPlayerClaims teamBaseClaims extraClaimsPerTeammate cooldownSeconds pickupGraceSeconds shortageDwellSeconds` in the existing loot configuration. Defaults are `8 12 2 18 8 3`. Invalid rows are rejected atomically; the shared maximum remains 24, personal claims are limited to 1-12, and the cooldown cannot be reduced below ten seconds. Ordinary finite budgets increased modestly for the denser encounters; all rare-weapon budgets and drop quantities remain unchanged.

The host owns cache availability, loot rolls, both supply ledgers and grants. Claimed cache bits and boss milestones only advance; replaying an event cannot reroll its loot. A supply is consumed only after a successful compatible grant, and simultaneous claims are resolved once by the host. Sequenced consumption reports can only decrease a player's totals. Cumulative grant snapshots are idempotent and retransmitted until acknowledged, so a dropped grant cannot permanently block later grants. Client grant application enforces loaded-plus-reserve carry caps and signature ownership. Old epochs, duplicate reports, manufactured rounds and stale grants are rejected. Supply tombstones cannot be resurrected by delayed packets. Extended `XC` snapshots include ground height, emergency status and intended claimant; all peers must use the same current build. Consumption remains locally predicted using the existing combat architecture; this is a bounded supply ledger, not a replacement anti-cheat system.

## First-person arms

The original 0.62/0.60 metre IK segments and rigid half-metre sleeve are replaced with glove-scaled 0.32/0.30 metre upper arms and forearms. Each sleeve is one continuous CPU-skinned mesh with wrist, forearm and upper-arm influence regions, dense elbow topology, shaped cuff, forearm muscle volume and cloth folds. The shoulder can protract to meet existing weapon sockets without stretching the arm segments. Wrist seams remain attached to the glove. Existing articulated finger bones now blend between contact poses independently of the exact aiming anchor.

Idle, walk, sprint, ADS, recoil, reload, switching, knife and throwable tracks continue to drive weapon sockets and the new arm rig. Only the local viewmodel uses these meshes. Remote operator models, world collisions and replicated movement remain separate.

Asset research: [FPS Arms (rigged only), para / OpenGameArt](https://opengameart.org/content/fps-arms-rigged-only) is published under CC0. The downloaded archive contains two Blender files, two binary FBX files and `new_diff.png`. It supplies a rig and crude test animation rather than the game's weapon-specific animation set; this engine has no FBX skeletal animation importer. [Low-poly Arms, DevMops](https://opengameart.org/content/low-poly-arms-rigged) was also reviewed but its low-poly presentation did not match the requested direction. No third-party arm asset is redistributed. The engine-native skinned implementation retains its existing weapon animation and socket compatibility.

## Validation

The current ammunition and encounter fixtures execute actual game code in the native MinGW C++17 build. Results on 2026-10-29:

| Check | Result |
| --- | --- |
| Context-aware supply regressions | 39 passed; actual map placement, hazard avoidance, quarter-turn camera direction, exhausted ordinary loot, reserve/reload/fire, eight-claim exhaustion, stage relocation and peak-team allowance |
| Supply integration over real UDP | 10 passed; remote equipped-weapon choice, physical pickup replication, reserved simultaneous claims, cumulative totals and tombstones under packet loss and duplication |
| Encounter director regressions | 90 passed; eight seeds across eight sectors, actual navigation and collision, sustained four/eight positioned-participant populations, partial-clear reinforcement, finite Siren summons and living-player caps |

The four/eight-participant director scenarios use positioned participants and actual AI/navigation on the campaign map. They reach caps of 20/24 for four participants and 28/28 for eight, holding those populations for 143.5-180.3 simulated seconds without exceeding the limits. They are not eight-client LAN tests. The two-peer supply test uses actual loopback UDP with 12%/10% outgoing loss and 30% duplication during simultaneous claims; only the reserved operator receives the 40 MP7 rounds, and a real reload/fire reduces the authoritative total to 39.

The broader Extraction suite retains the existing fixed-stat, all-weapon reload/fire, finite-loot, rescue, campaign and imported-asset coverage. See [Extraction mode validation](extraction-mode.md) for integrated build and suite results. Campaign completion fixtures use assisted combat and establish state progression rather than human difficulty tuning. Physical multi-PC LAN testing and extended human balance playtesting remain outstanding.


## Native mode and map quality pass

The OpenGL improvement branch starts from main without the Unity migration.
Deployment on a PvP-capable map used to start a competitive match regardless of the
chosen mode. PvP setup is now restricted to Deathmatch, preserving Survival waves,
Zombie rounds and free-roam Practice. PvP retains finite ammunition even though its
internal game state uses MODE_PRACTICE. Practice replenishes reserve only, so reload
training remains useful. Survival clear rewards now include SPAS, M320, MP7, AK47,
Deagle and compatible signature ammunition rather than only weapon slots 0..3;
existing reserve caps and one-award-per-wave rules remain in force.

Blackwater keeps its finite ammunition/supply rules and creature artwork. Its HUD
shows distance to the current mission objective; two metadata spawn positions were
moved clear of side bulkheads. Co-op insertion spawns intentionally remain together;
the competitive opposing-team sightline requirement applies only to maps advertising
Deathmatch support.

All 20 supplied portrait cards have explicit face crops, including registration of
rotated portraits. Humanoid heads reuse the existing CC0 anatomical mesh, with the
photo mapped to its facial surface. Helmets/hat brims leave eyes and mouths visible,
and passive targets retain their chosen expression. The neutral underlying head
surface and exposed skin tone avoid a blank spherical head surrounding a tiny face.
This is a texture/geometry fix using the supplied artwork, not newly generated faces.

## Player experience and held-weapon pass

Katana power attack uses the Aim binding (right click by default). It consumes 20%
stamina, dashes up to 3.5 m over .22 s and deals 220 base damage to every eligible
enemy in a forward 140-degree cleave, once per target/life. It has a five-second
cooldown and a finisher animation. The dash stops at collision, unsupported ledges
and deep water. Blade reach uses rendered cover rather than walking envelopes.
Wave-mode weapon upgrades and active powerups scale AI damage; Extraction retains
fixed 220 power damage. Remote human targets use fixed PvP damage. The host validates
the area, cover, attack window, victim deduplication and cooldown for client reports.

Sniper and firearm obstruction now uses a CPU BVH of visible static map triangles.
The broad walking hull remains separate, so railings and rotated/rounded prop
envelopes no longer fill their visible openings with bullet walls. The grid ray
fallback now respects CF_NO_BULLET; chainlink colliders carry their authored bullet
and vision policies. Shoot-through glass/wires are filtered at hit points, and
horizontal water visuals are excluded without making nearby vertical walls porous.

Movement sweeps are subdivided for thin obstacles, and round hulls follow prop
corners without the old square expansion. Large humanoid/zombie path searches now
check their scaled physical hull on A* edges and smoothed shortcuts, choosing a
wider route when one exists. Recovery/separation also respect body scale.

Offline competitive setup offers 0–7 bots. They participate in the normal match
roster, use finite magazines and reloads, receive managed respawns, and use the
same armor, health, friendly-fire and protection rules as players. Domination bots
spread priorities across points; Hardpoint bots capture/rotate; Kill Confirmed bots
collect/deny tags; S&D bots retrieve, plant, defend and defuse. Human LAN rosters
remain separate. Spawn selection avoids stacking teammates when another candidate
in the selected safety tier is available. Bot aim/balance needs human playtesting.

Practice offers clear-lane targets at five distances, optional lateral movement,
body armor and a resettable hit-rate/peak-recoil report. Targets respawn and award
no progression or loot. Solo Survival/Zombie can offer an optional 12-second hold
at a reachable point on waves 2, 5, 8, etc.; nearby enemies contest progress. A
completed hold awards +150, 15 health and quarter-reserve ammunition, within caps,
once per wave. Events are currently solo only and never gate the main wave timer.

Presentation adds a binding-aware F2 field guide, cover-aware grenade warnings,
visible nearby enemy windup labels, Domination/Hardpoint labels and rotation cues,
nearest tag confirmation/denial labels, and distance/cover-attenuated bomb beeps.
Blackwater marks the current objective, downed teammates and nearby supply ownership;
co-op nameplates show regroup distance. High ping/loss and lost-host status are
visible without opening diagnostics. Shared vehicle fittings add handles, seams and
grille detail without introducing new blocking colliders.

Further art/design priorities still require separate work and human evaluation:

| Mode | Next improvements | How to evaluate |
| --- | --- | --- |
| Survival | Additional escort encounters and authored reinforcement/cover routes; LAN support for optional hold events | Completion rate and ammo spent per weapon/difficulty; ensure multiple viable routes |
| Deathmatch / TDM / FFA | Human spawn-exposure review and contested power-position balance | Spawn-kill frequency, time to first contact, team side advantage |
| Domination / Hardpoint | Tune bot roles and physical route balance through playtests | Capture participation, rotation timing, side balance |
| Search & Destroy / Kill Confirmed | Tune bot route/interaction decisions and spectator presentation | Objective completion, round stalls, information fairness |
| Practice | Authored range lanes and visual spread/recoil plots beyond the numerical report | Reproducible drills and readable statistics |
| Zombie | New special-enemy designs and authored encounter pacing | Wave completion, stuck actors, readable attacks and finite resource pressure |
| Extraction | Route/landmark lighting redesign and additional optional rescue missions | Co-op regroup time, missed interactions and mission completion |

Map art follow-up should be done route by route: examine surface scale and seams,
paint versus bare metal, wear around doors/stairs, roof-edge support and hazard
readability. Add detail without closing lanes or changing cover unintentionally.
The audit checks physical/data consistency; it does not claim every prop has exact
mesh collision or that every area has received a full art redesign.
