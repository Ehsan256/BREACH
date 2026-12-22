# Combat balance and Blackwater supplies

Shared weapon definitions drive actual hitscan, pellet and projectile damage. Optics no longer multiply damage, zombie heads use the same weapon-specific hit multipliers as other targets, and the launcher has a single 378-damage blast budget instead of a stacked 6,552-damage buff. Knife damage is 55; katana combinations deal 85/113/170. Pellets still require actual hits; crowd splash is small, bounded and blocked by solid cover. Armor and distance falloff remain in the actual damage path.

Current per-weapon numbers are in the table under [Balance pass](#balance-pass-december-2026). Signature weapons retain advantages in range, output or precision, but no longer bypass encounter durability. PvP uses these base definitions (one exception, the SPAS-12, below); wave modes add explicit progression. Blackwater uses fixed base stats on every difficulty. Its difficulty changes enemy pressure, never player damage.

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

## Balance pass (December 2026)

A numbers-only pass: outliers, dominated options and missing values. Nothing here
has been play-tested.

### Changes

| What | Before | After | Reason |
| --- | --- | --- | --- |
| Sprint-out, AR-01..10 | 0 s | .12 s x class scale = .19 s (AR-08 .18) | Missing from the table, so they fired the instant a sprint ended. M4 / AK are .19 s. |
| Sprint-out, SMG-01..08 | 0 s | .08 s x 1.5 = .12 s | Same omission; MP7 value. |
| Sprint-out, SG-01..06 | 0 s | .14 s x 1.3 = .18 s | Same omission; SPAS value. |
| ADS, SMG-01..08 | .22 s (rifle default) | .17 s | Same omission; MP7 value. Without it they kill slower than rifles and aim no faster. |
| SPAS-12 pellet, versus players and PvP bots only | 45 (405; 3 of 9 kill) | 30 (270; 4 of 9 kill) | At least 2.1x the full-blast damage of every other shotgun. Wave modes, Blackwater, Hunt, Infection and Evolution keep 45. The armory still shows 45. |
| SG-03 RIPTIDE pellet | 13 (104; all 8 to kill) | 15 (120; 7 of 8) | SG-04 beat it on damage, range, spread and reload. |
| AR-07 NOMAD RPM / reload | 700 / 2.45 s | 730 / 2.20 s | AR-10 matched or beat it everywhere that changes a shot count. Now ties on kill time and reloads faster. |
| SMG-07 BADGER RPM | 730 | 790 | SMG-02 beat it on rate, reload, recoil and spread. Now ties on rate and keeps the larger magazine. |
| SP-04 ASTERION RPM | 360 (2 shots, .17 s at any range) | 300 (.20 s) | Two-hit kill that was faster than every rifle, out to 100 m. |

The AR-07, SMG-07, SG-03 and SP-04 changes are to the shared weapon definitions,
so they also apply in wave modes.

### Weapons a class can pick

Against 100 health, no armor, body shots, no attachments. Range columns are
shots to kill / seconds from first to last shot; shotguns assume half the pellets
(4 of 9, 4 of 8, 5 of 10) hit. Sprint-out includes the movement-class scale;
tactical sprint multiplies it by 1.4. Launchers kill on a hit.

| Weapon | Class | Damage | RPM | Mag | 5 m | 20 m | 50 m | 100 m | ADS | Sprint-out | Reload tac / empty |
| --- | --- | ---: | ---: | ---: | --- | --- | --- | --- | ---: | ---: | --- |
| M4A1 CARBINE | ar | 30 | 720 | 30 | 4 / 0.25 | 4 / 0.25 | 4 / 0.25 | 5 / 0.33 | 0.22 | 0.19 | 2.10 / 2.48 |
| M134 MINIGUN | lmg | 18 | 1200 | 150 | 6 / 0.25 | 6 / 0.25 | 6 / 0.25 | 6 / 0.25 | 0.28 | 0.21 | 5.50 / 5.50 |
| M24 SNIPER | sniper | 115 | 60 | 5 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 0.28 | 0.33 | 3.48 / 3.48 |
| SPAS-12 | shotgun | 45 x9 (30 vs players) | 70 | 6 | 1 / 0.00 | 9 / 6.86 | 9 / 6.86 | 9 / 6.86 | 0.26 | 0.18 | 3.55 / 3.90 |
| M320 LAUNCHER | sniper | blast | 40 | 4 | one hit | one hit | one hit | one hit | 0.30 | 0.17 | 2.00 / 2.00 |
| MP7 SMG | smg | 21 | 900 | 40 | 6 / 0.33 | 7 / 0.40 | 9 / 0.53 | 9 / 0.53 | 0.17 | 0.12 | 1.67 / 1.93 |
| AK-47 | ar | 37 | 600 | 30 | 3 / 0.20 | 3 / 0.20 | 4 / 0.30 | 4 / 0.30 | 0.22 | 0.19 | 2.35 / 2.75 |
| DEAGLE .50 | pistol | 75 | 180 | 7 | 2 / 0.33 | 2 / 0.33 | 2 / 0.33 | 3 / 0.67 | 0.19 | 0.15 | 1.95 / 2.29 |
| SPECTRE .300 | ar | 40 | 650 | 35 | 3 / 0.18 | 3 / 0.18 | 3 / 0.18 | 3 / 0.18 | 0.20 | 0.16 | 2.55 / 2.87 |
| BASTION 7.62 | lmg | 32 | 750 | 90 | 4 / 0.24 | 4 / 0.24 | 4 / 0.24 | 4 / 0.24 | 0.32 | 0.34 | 5.20 / 5.20 |
| THUNDER-12 | shotgun | 15 x10 | 180 | 12 | 2 / 0.33 | 2 / 0.33 | 8 / 2.33 | 8 / 2.33 | 0.25 | 0.21 | 3.65 / 4.07 |
| SANDSTORM .50 | sniper | 180 | 45 | 5 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 0.35 | 0.35 | 4.10 / 4.58 |
| RPG-7 | sniper | blast | 40 | 1 | one hit | one hit | one hit | one hit | 0.30 | 0.17 | 3.40 / 3.40 |
| AR-01 VANGUARD | ar | 30 | 720 | 30 | 4 / 0.25 | 4 / 0.25 | 4 / 0.25 | 5 / 0.33 | 0.22 | 0.19 | 2.18 / 2.56 |
| AR-02 MORROW | ar | 28 | 790 | 28 | 4 / 0.23 | 4 / 0.23 | 4 / 0.23 | 6 / 0.38 | 0.22 | 0.19 | 2.00 / 2.38 |
| AR-03 BASTION | ar | 36 | 600 | 25 | 3 / 0.20 | 3 / 0.20 | 3 / 0.20 | 4 / 0.30 | 0.22 | 0.19 | 2.68 / 3.06 |
| AR-04 KESTREL | ar | 30 | 760 | 30 | 4 / 0.24 | 4 / 0.24 | 4 / 0.24 | 5 / 0.32 | 0.22 | 0.19 | 2.58 / 2.96 |
| AR-05 SABLE | ar | 28 | 810 | 32 | 4 / 0.22 | 4 / 0.22 | 4 / 0.22 | 5 / 0.30 | 0.22 | 0.19 | 2.22 / 2.60 |
| AR-06 REDWOOD | ar | 35 | 620 | 30 | 3 / 0.19 | 3 / 0.19 | 3 / 0.19 | 4 / 0.29 | 0.22 | 0.19 | 2.60 / 2.98 |
| AR-07 NOMAD | ar | 32 | 730 | 30 | 4 / 0.25 | 4 / 0.25 | 4 / 0.25 | 5 / 0.33 | 0.22 | 0.19 | 2.20 / 2.58 |
| AR-08 HALCYON | br | 38 | 590 | 20 | 3 / 0.20 | 3 / 0.20 | 3 / 0.20 | 3 / 0.20 | 0.22 | 0.18 | 2.65 / 3.03 |
| AR-09 CINDER | ar | 29 | 830 | 25 | 4 / 0.22 | 4 / 0.22 | 4 / 0.22 | 6 / 0.36 | 0.22 | 0.19 | 2.10 / 2.48 |
| AR-10 AEGIS | ar | 31 | 740 | 30 | 4 / 0.24 | 4 / 0.24 | 4 / 0.24 | 5 / 0.32 | 0.22 | 0.19 | 2.32 / 2.70 |
| SMG-01 PIPER | smg | 22 | 850 | 32 | 5 / 0.28 | 5 / 0.28 | 9 / 0.56 | 10 / 0.64 | 0.17 | 0.12 | 1.74 / 2.00 |
| SMG-02 MANTIS | smg | 24 | 790 | 30 | 5 / 0.30 | 5 / 0.30 | 7 / 0.46 | 8 / 0.53 | 0.17 | 0.12 | 1.94 / 2.20 |
| SMG-03 SWITCHBACK | smg | 20 | 940 | 42 | 5 / 0.26 | 6 / 0.32 | 11 / 0.64 | 11 / 0.64 | 0.17 | 0.12 | 2.25 / 2.51 |
| SMG-04 VESPER | smg | 23 | 820 | 28 | 5 / 0.29 | 5 / 0.29 | 8 / 0.51 | 9 / 0.59 | 0.17 | 0.12 | 1.81 / 2.07 |
| SMG-05 ROOK | smg | 29 | 620 | 30 | 4 / 0.29 | 4 / 0.29 | 5 / 0.39 | 7 / 0.58 | 0.17 | 0.12 | 2.23 / 2.49 |
| SMG-06 LUMEN | smg | 26 | 700 | 24 | 4 / 0.26 | 4 / 0.26 | 7 / 0.51 | 8 / 0.60 | 0.17 | 0.12 | 1.67 / 1.93 |
| SMG-07 BADGER | smg | 24 | 790 | 36 | 5 / 0.30 | 5 / 0.30 | 7 / 0.46 | 8 / 0.53 | 0.17 | 0.12 | 2.25 / 2.51 |
| SMG-08 WISP | smg | 21 | 960 | 20 | 5 / 0.25 | 6 / 0.31 | 11 / 0.62 | 11 / 0.62 | 0.17 | 0.12 | 1.52 / 1.78 |
| SG-01 MASTIFF | shotgun | 18 x9 | 80 | 6 | 2 / 0.75 | 4 / 2.25 | 10 / 6.75 | 10 / 6.75 | 0.22 | 0.18 | 3.55 / 3.90 |
| SG-02 BREACH | shotgun | 16 x9 | 100 | 5 | 2 / 0.60 | 9 / 4.80 | 14 / 7.80 | 14 / 7.80 | 0.22 | 0.18 | 3.05 / 3.40 |
| SG-03 RIPTIDE | shotgun | 15 x8 | 210 | 8 | 2 / 0.29 | 14 / 3.71 | 14 / 3.71 | 14 / 3.71 | 0.22 | 0.18 | 4.55 / 4.85 |
| SG-04 IRONCLAD | shotgun | 15 x9 | 180 | 8 | 2 / 0.33 | 5 / 1.33 | 12 / 3.67 | 12 / 3.67 | 0.22 | 0.18 | 2.95 / 3.33 |
| SG-05 UNDERTOW | shotgun | 16 x9 | 95 | 7 | 2 / 0.63 | 4 / 1.89 | 11 / 6.32 | 11 / 6.32 | 0.22 | 0.18 | 4.05 / 4.40 |
| SG-06 THUNDERHEAD | shotgun | 19 x10 | 70 | 5 | 2 / 0.86 | 3 / 1.71 | 8 / 6.00 | 8 / 6.00 | 0.22 | 0.18 | 3.05 / 3.40 |
| SR-01 LONGVIEW | sniper | 108 | 48 | 5 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 0.29 | 0.28 | 3.15 / 3.15 |
| SR-02 GLACIER | sniper | 103 | 55 | 8 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 0.31 | 0.31 | 3.35 / 3.35 |
| SR-03 MONARCH | sniper | 112 | 45 | 5 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 0.30 | 0.29 | 3.20 / 3.20 |
| SR-04 NIGHTJAR | br | 76 | 150 | 10 | 2 / 0.40 | 2 / 0.40 | 2 / 0.40 | 2 / 0.40 | 0.24 | 0.30 | 2.70 / 3.08 |
| SR-05 PEREGRINE | br | 61 | 240 | 20 | 2 / 0.25 | 2 / 0.25 | 2 / 0.25 | 2 / 0.25 | 0.23 | 0.27 | 2.55 / 2.93 |
| SR-06 COLOSSUS | sniper | 155 | 42 | 5 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 1 / 0.00 | 0.38 | 0.40 | 4.20 / 4.58 |
| LMG-01 ATLAS | lmg | 33 | 680 | 90 | 4 / 0.26 | 4 / 0.26 | 4 / 0.26 | 4 / 0.26 | 0.31 | 0.25 | 5.40 / 5.95 |
| LMG-02 GOLIATH | lmg | 36 | 560 | 120 | 3 / 0.21 | 3 / 0.21 | 3 / 0.21 | 4 / 0.32 | 0.37 | 0.32 | 6.50 / 7.05 |
| LMG-03 DRUMLINE | lmg | 29 | 820 | 75 | 4 / 0.22 | 4 / 0.22 | 4 / 0.22 | 5 / 0.29 | 0.27 | 0.22 | 4.80 / 5.35 |
| LMG-04 FORGE | lmg | 35 | 650 | 100 | 3 / 0.18 | 3 / 0.18 | 3 / 0.18 | 4 / 0.28 | 0.34 | 0.28 | 5.80 / 6.35 |
| LMG-05 TEMPEST | lmg | 30 | 760 | 60 | 4 / 0.24 | 4 / 0.24 | 4 / 0.24 | 4 / 0.24 | 0.26 | 0.20 | 4.00 / 4.55 |
| LMG-06 BULWARK | lmg | 35 | 600 | 150 | 3 / 0.20 | 3 / 0.20 | 3 / 0.20 | 4 / 0.30 | 0.40 | 0.35 | 6.80 / 7.35 |
| RV-03 KINGSNAKE | pistol | 96 | 135 | 6 | 2 / 0.44 | 2 / 0.44 | 2 / 0.44 | 2 / 0.44 | 0.29 | 0.17 | 3.65 / 3.65 |
| SP-01 JAVELIN | sniper | blast | 30 | 1 | one hit | one hit | one hit | one hit | 0.38 | 0.33 | 3.80 / 3.80 |
| SP-02 CYCLONE | lmg | 24 | 1100 | 160 | 5 / 0.22 | 5 / 0.22 | 5 / 0.22 | 7 / 0.33 | 0.42 | 0.39 | 6.40 / 6.95 |
| SP-04 ASTERION | br | 54 | 300 | 30 | 2 / 0.20 | 2 / 0.20 | 2 / 0.20 | 2 / 0.20 | 0.29 | 0.29 | 3.20 / 3.58 |

### Movement (m/s), unchanged

| Class | Walk | Sprint | Tactical sprint | ADS | Crouch | Tactical sprint time | Sprint-out scale |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Pistol / melee | 5.9 | 6.8 | 8.3 | 3.6 | 2.9 | 5.0 s | 1.1 |
| SMG | 5.7 | 6.6 | 8.1 | 3.3 | 2.8 | 4.5 s | 1.5 |
| Shotgun | 5.5 | 6.4 | 7.8 | 3.0 | 2.7 | 4.0 s | 1.3 |
| AR | 5.3 | 6.3 | 7.6 | 2.8 | 2.6 | 4.0 s | 1.6 |
| Battle / marksman | 5.1 | 6.1 | 7.3 | 2.6 | 2.5 | 3.5 s | 1.5 |
| LMG (M134) | 4.8 (4.5) | 5.8 (5.5) | 6.9 (6.5) | 2.3 (2.0) | 2.3 | 2.5 s | 1.4 |
| Sniper / launcher | 4.9 | 5.9 | 7.0 | 2.2 | 2.4 | 3.0 s | 1.1 |

The order is consistent, so `assets/tuning/movement.json` is untouched.

### Scorestreaks and perks, unchanged

| Streak | UAV | Counter-UAV | Care package | Sentry | Air support | C130 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Score (100 per kill) | 300 | 400 | 500 | 700 | 800 | 1100 |

Field upgrade recharge: drone 40 s, anti-air 60 s, sentry 75 s, DShK 90 s.
Perks (reload x0.7, sprint x1.12, regen x2, footsteps x0.2, half a magazine per
kill, flash x0.4, second primary, UAV immunity, enemy tracks) are all wired and
none is strictly worse than another in its tier.

### Noticed, left alone (needs play-testing or a decision)

- M24 limb damage is 103.5, so it kills with any hit. SR-01 and SR-03 do not
  (about 80 on a limb) and also cycle slower, which leaves little reason to take them.
- Battle Hardened only shortens flashes. Weakest of its tier on paper.
- RV-03 KINGSNAKE is behind the Deagle in most numbers. Its one niche: with Soft
  Point ammunition (101.8) it kills with one body shot at close range.
- The M320 holds 4 rounds with a 756 blast; this page used to say 1 and 252. A
  test pins the 4 rounds.
- SMGs kill slower than rifles at every range. Their edge is movement and handling.
- Arsenal shotguns use the .22 s rifle ADS time (SPAS .26 s).
- WWII weapons also have no sprint-out delay. Both factions are equal, so unchanged.
- Evolution weapons were not reviewed.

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
