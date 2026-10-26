# BREACH - Zombie Mode Update: Implementation Plan (executor: DeepSeek 4.1 Flash)

Read this whole file once before touching code. Work phase by phase, in order. Every phase ends with a build + test gate.
Nothing outside zombie mode may change behaviour. If a step below conflicts with what you see in the code, STOP and report
instead of improvising.

---------------------------------------------------------------------------------------------------------------------
## 0. Ground rules (non-negotiable)

1. Language/toolchain: C++17, Win32 + OpenGL, built with `powershell -File build.ps1 -Out mybuild` (w64devkit g++). `build.ps1`
   compiles every `src/*.cpp` automatically (except `host.cpp`), so NEW .cpp files need no build-script change.
2. Work on a new git branch: `git checkout -b zombie-update`. One commit per phase. NEVER push, NEVER force anything.
3. Smallest possible diffs. No reformatting, no renames, no "cleanup" of code you were not told to touch. Match the existing
   style: short one-line comments only, `Game::` methods, floats with `f` suffix, `rnd01()` / `rndRange()` for gameplay randomness.
4. Only ZOMBIE MODE changes (`gameMode == MODE_ZOMBIE`), plus the weapon-table changes in section 4 (those apply to every mode on
   purpose - the user asked for them globally) and the physics fixes in Phase 9. SURVIVAL / DEATHMATCH / PRACTICE logic, the
   soldier AI, LAN protocol, menus and levels must behave exactly as before.
5. Gate after EVERY phase (all must pass, exit code 0). Use absolute paths; the exe lives in your output dir:
   ```
   powershell -File "D:\the game\BREACH\build.ps1" -Out mybuild
   mybuild\Breach.exe --reloadtest     -> mw4.log must end with "[reloadtest] ---- N passed, 0 failed ----"   (baseline: 122 passed)
   mybuild\Breach.exe --coltest        -> "[coltest] ---- done: 25 passed, 0 failed ----"                    (baseline: 25 passed)
   mybuild\Breach.exe --settingstest   -> "[settingstest] 11 passed, 0 failed"                                (baseline: 11 passed)
   mybuild\Breach.exe --zombietest     -> new test suite you create in Phase 4 (must be 0 failed from then on)
   ```
   Tests write to `mw4.log` next to the exe. The only tests you may edit are the ones listed in section 4 (they encode old
   magazine sizes). Any other failing old test = you broke something: fix the code, not the test.
6. All timing uses `dt` (seconds), never frame counts. All placement of enemies uses `nav.nearestFree(...)` when `nav.ready()`
   and `clampToWorld(...)` + `settleOnGround(...)`. Never place anything inside walls or outside the map.
7. Cosmetic-only randomness (particles) must not consume the gameplay RNG sequence where avoidable (the codebase keeps tests
   and LAN deterministic this way - see `fxRnd01` in game_update.cpp). Gameplay decisions use `rnd01()`.
8. Every special attack must be skipped when `e.passive` is true (demo / lineup staging relies on it) exactly like the existing
   zombie specials do.
9. Report at the end of each phase in this format: files touched, constants added, tests added/changed, gate results (pass counts).

---------------------------------------------------------------------------------------------------------------------
## 1. Codebase map (verified by reading the source)

| File | What lives there |
|---|---|
| `src/game.h` | ALL shared structs/enums: `WEAPONS[]` table, `PlayerState`, `Enemy`, `ZombieKind`, `PowerupType`, `EnemyProj`, `Game` class. Changing it recompiles everything. |
| `src/zombie.cpp` | `spawnZombie()` (kind roll + stats), `zombieThink()` (shambler/runner/brute), `zombieSpecialThink()` (spitter/tank/exploder via `switch`). |
| `src/enemy_types.cpp` | Soldier types, **boss** (`spawnBoss`, `ET_BOSS`), `enemyKilledHook`, `enemyExplosion`, enemy projectiles (`fireEnemyProj`, `updateSpecials`), acid pools, **power-ups** (`PU_*`, `spawnPowerup`, `activatePowerupImpl`), `drawSpecialsWorld`, `drawBossBar` (boss bar + power-up HUD). |
| `src/game_update.cpp` | `resetGame`, `deploy`, `startWave`, `update` loop order, `updatePlayer` (movement), `updateWeapons`, `tryFire` (ALL player damage is computed here), `explode`, `damageEnemy`, `damagePlayer`, `updateGrenades`, `updateWaves`. |
| `src/game_ai.cpp` | `updateEnemies` (per-frame loop, separation, cleanup), `enemyThink`, `spawnEnemy`, `aiPickSpawn`, `aliveEnemies`. |
| `src/viewmodel.cpp` | First-person gun: `tuneFor()` (hip/ADS poses per weapon), `updateAds`, `drawAdsOverlay`, `drawViewmodel`. |
| `src/weapon_logic.cpp` | Reload state machine (pure logic). |
| `src/models.cpp` | Enemy meshes/skins: `enemyScaleFor`, `enemyLookForEnemy`, parts per zombie kind. |
| `src/game_render.cpp` | `drawEnemies` (zombie colour table, face tint table `zt[ZK_COUNT]`). |
| `src/hud_fx.cpp` | Kill score (`hudFxKillScore`), kill-feed names (line ~58 `enemyName`), combo. |
| `src/game_net.cpp`, `src/net.cpp` | LAN co-op: host runs all AI, sends bots `B id face x y z yaw hp alive muz zkind type tele`; clients only render. |
| `src/weapon_test.cpp`, `collision_test.cpp`, `settings_test.cpp` | Headless tests (`--reloadtest`, `--coltest`, `--settingstest`). Pattern to copy: `report(name, ok, fmt, ...)`, `resetAll()`, `tick()`. |

Update order each frame (`Game::update`): `updatePlayer -> updateWeapons -> net -> updateEnemies -> updateSpecials -> updateGrenades
-> updateCasings -> updatePickups -> updateFX -> updateWaves -> updateTimers`.

Useful facts:
- `--mode 3` = zombie mode. `--demo --mode 3 --aidebug` runs active zombies headless-ish. `MW4_WAVE=n` starts at wave n.
  `MW4_ZKIND=n|mix` forces zombie kind. `MW4_LINEUP="z7,z8@x:z"` stages zombies for screenshots. `--shot file.png --frames N`
  saves a screenshot (the file is really a BMP with a .png name; convert before viewing). Screenshots must run in a normal (not minimized) window.
- Player damage choke point = `tryFire()` -> `shootRay` lambda (`damageEnemy(enemies[ei], def.damage * mult * falloff(et), mult > 2.0f, end)`).
  Head hit multiplier is `2.6` (from `rayEnemy`, `collision.cpp`; `collision_test` asserts it - DO NOT change it).
- Sniper now: `115 * 2.6 = 299` on a headshot (this is the "299" in the request).
- `difficultyDamage` = 1.0 on REGULAR (0.6 / 1.0 / 1.35 / 1.75). Every enemy attack already multiplies by it.
- Score per kill = `(head?150:100) + wave*5` x combo (`hudFxKillScore`), wave clear bonus `300 + wave*100` in zombie mode.

---------------------------------------------------------------------------------------------------------------------
## 2. Decisions taken where the request was ambiguous (all easy to change - they are constants in section 13)

| # | Request wording | Decision |
|---|---|---|
| D1 | "if one zombie has 10 damage now, next round 12, then 14.4" | The sentence says health, the example says damage. **Health compounds x1.20 per wave. Damage does NOT scale** (the user fixed explicit damages: teleporter 5, volatile 10). Wave 1 health stays identical to today (355 for a shambler). |
| D2 | "big zombie" | = the **Brute** (`ZK_BRUTE`, wave 5+). Tank is untouched. |
| D3 | "without targeting and trying to hit the user" | Brute's main attack becomes **throwing a nearby zombie** at the player (feasible, see Phase 5e). It still melees at close range as fallback, with higher damage. |
| D4 | "2x score" collectible that gives "2x damage for 1 minute" | A NEW power-up `PU_DOUBLE_DAMAGE`, label "2X DAMAGE", 60 s, dropped ONLY by the zombie-mode boss, never from the random drop pool. The existing `PU_DOUBLE_POINTS` (2x points, 20 s) is left alone. |
| D5 | "10000 score -> guns +40%" | One-time permanent upgrade for the rest of the run once `score >= 10000` in zombie mode. Multiplies with the 2x power-up (1.4 x 2 = 2.8). Gold tint on the gun. |
| D6 | "sniper head 299 -> 599" | Headshots with the M24 deal exactly 599 base. Body shots stay 115. |
| D7 | "Volatile ... damage 10 per explosion" | Flat 10 x `difficultyDamage` to the player inside the blast radius (no distance falloff). Exactly 10 on REGULAR. |
| D8 | "Teleporter damage 5, hits every 5 seconds" | 5 x `difficultyDamage`, per-zombie attack cooldown 5.0 s. |
| D9 | "boss every 5 waves ... only one ... slow ... zombies around it" | Reuse the existing soldier boss (`ET_BOSS`, already has model, roar, HUD bar, rockets, drops) in zombie mode on waves 5,10,15..., plus a ring of escort zombies. Slow already (0.6 speed multiplier). |
| D10 | "zombie count +15% per wave" | `toSpawn = round(8 * 1.15^(wave-1))`, old cap of 26 removed. Waves 2-7 are 0-2 zombies smaller than before (old formula was +2 per wave); from wave 9 on they are larger. |
| D11 | "Host must respawn zombies randomly" | While alive the Host spawns 1-2 random zombies (shambler / runner / crawler) at random 6-10 s intervals (lifetime limit per host), plus bursts of crawlers when damaged and when killed. |
| D12 | Anchor in LAN co-op | Root effect only for the local player (host/offline). A LAN client hit by a tendril takes damage only (no new network message). Document as a known limitation. |

**Balance warning to include in your final report (do not "fix" it, the user asked for it):** with x1.2 per wave a shambler has
~736 HP on wave 5, ~1832 on wave 10, ~4570 on wave 15 (an M4 bullet does 27). Keep `ZOMBIE_HP_GROWTH` as one named constant.

---------------------------------------------------------------------------------------------------------------------
## 3. DANGER LIST - bugs/traps found in the existing code that your changes would trigger

Read each item; the phases refer to them as [Dn].

- **[D1] CRASH: never `push_back` into `enemies` while iterating it.** `updateEnemies` uses range-for over `enemies`; `explode()` loops
  `for (auto& e : enemies)` and calls `damageEnemy -> enemyKilledHook`; the NUKE loop keeps `Enemy& e = enemies[i]` across `damageEnemy`.
  A Host death-burst or a volatile chain spawning zombies inside these = vector reallocation = dangling references = crash.
  **Fix: a `pendingSpawns` queue** (Phase 4). Everything that creates an enemy from gameplay code (host bursts, escorts) only pushes a
  request to the queue; the queue is flushed at the TOP of `updateEnemies`, before any loop.
- **[D2]** `game_render.cpp:431` `static const Vec3 zt[ZK_COUNT] = {6 entries}` - if `ZK_COUNT` grows and you do not add entries, new kinds
  get a zero (black) face tint. Add one entry per new kind.
- **[D3]** `enemy_types.cpp:64-66` `PU_NAMES / PU_SHORT / PU_COL` are sized `PU_COUNT`. Adding a power-up without adding a row = garbage text.
- **[D4]** `enemyKilledHook` picks a random power-up with `(int)(rnd01() * PU_COUNT) % PU_COUNT`. If `PU_DOUBLE_DAMAGE` is added before `PU_COUNT`
  it would drop randomly from every zombie. Change that line to a fixed `PU_RANDOM_POOL = 4` (the four classic ones).
- **[D5]** `explode()` sets the kill-feed label with `radius < 6.5f ? "M320" : "FRAG"`. Making the launcher radius 7.2 would relabel launcher
  kills as FRAG. Replace the radius test by an explicit `bool explodeIsLauncher` member set only by the launcher detonation.
- **[D6]** `explode()` derives the PLAYER's self damage from the same `maxDmg` as the enemy damage. If you multiply grenade damage (+40%, +2x
  power-up) the player's self-damage would scale too. Add an optional 4th parameter `playerMaxDmg = -1` (negative = old formula) and pass the
  un-boosted base for the launcher / frag.
- **[D7]** `startWave()` zombie branch `return`s before the line that resets `bossPending = false`, and `updateWaves` zombie branch has no
  `bossPending` handling. Without a guard a wave would CLEAR (`aliveEnemies()==0 && toSpawn==0`) before the boss walks in.
- **[D8]** `zombieSpecialThink` has `default: break;` - any new `ZombieKind >= ZK_SPITTER` routed there that lacks its own `case` will stand
  still and never attack. EVERY new kind needs a `case`.
- **[D9]** `aliveEnemies()` counts every living enemy. Crawlers/escorts count toward the alive cap and toward wave clear (good for clear, bad for
  the cap). Use the hard cap `MAX_ZOMBIES_ALIVE` for extra spawns and keep the normal-spawn cap check as is.
- **[D10]** Score farming: an endless Host would farm kills. Hard per-host lifetime spawn limit (`HOST_MAX_PERIODIC_SPAWNS`).
- **[D11]** `netHandleEvents` does `score -= 100; kills--` for kills made by LAN clients, but real kill score is `(100|150 + wave*5) * combo`.
  Existing flaw: it can drift `score` (and would trip the 10000 upgrade wrongly). Fix in Phase 9 (use `score = scoreAtHit-style bookkeeping`
  or skip the subtraction) - see P10.
- **[D12]** `resetGame()` resets `player = PlayerState()` (new PlayerState fields reset automatically), but `respawnPlayer()` (LAN respawn) does NOT.
  Clear `rootT`, `rootImmuneT` manually there and in `killPlayer()`.
- **[D13]** Static counters survive restarts: `s_killsSincePU` in enemy_types.cpp is never reset (new run starts with leftover count). Reset it in `resetGame()` (Phase 9, P8).
- **[D14]** Enemy hit volumes scale with `e.scale` (`rayEnemy`). A scale below ~0.6 becomes almost unhittable. Crawler scale = 0.62 minimum.
- **[D15]** `updateEnemies` calls `settleOnGround(e.pos, ...)` every frame. Do NOT try to make a real `Enemy` fly (thrown zombie): it would be snapped to
  the ground every frame. The thrown zombie is a PROJECTILE (Phase 5e).
- **[D16]** Enemies that are `!alive` stay in `enemies` for 40 s (corpses). With bigger waves the vector and the O(n^2) separation loop grow - Phase 9 caps corpses.

---------------------------------------------------------------------------------------------------------------------
## 4. PHASE 1 - Weapon table changes (sniper, launcher)   [applies to all modes - requested]

### 1a. M24 sniper: 3 rounds per magazine, headshot 599
- `src/game.h`, `WEAPONS[3]`: change `magSize` 5 -> 3. Leave `startReserve` 30 and `maxReserve` 60 untouched. Do not touch `damage` (115).
- `src/game_update.cpp`, `tryFire()` -> `shootRay`, enemy branch. Replace
  `damageEnemy(enemies[ei], def.damage * mult * falloff(et), mult > 2.0f, end);` by:
  ```cpp
  float hitDmg = def.damage * mult * falloff(et);
  if (curWeapon == 3 && mult > 2.0f) hitDmg = SNIPER_HEAD_DAMAGE * falloff(et);   // 599 instead of 299
  damageEnemy(enemies[ei], hitDmg, mult > 2.0f, end);
  ```
  Add `static const float SNIPER_HEAD_DAMAGE = 599.0f;` near the top of the file. (Phase 7 will multiply this by the damage multiplier.)
  Do NOT change `rayEnemy` / the 2.6 multiplier. LAN clients send the already computed damage through `net.hitBot`, so it propagates.

### 1b. M320 launcher: 6 rounds per magazine, +40% damage, bigger radius
- `src/game.h`, `WEAPONS[6]`: `magSize` 1 -> 6. Leave `startReserve` 9, `maxReserve` 15. Keep the reload profile (`PROF_M320`) unchanged.
- `tryFire()` launcher block (`g.radius = 5.5f; g.dmg = 150.0f;`): set `g.dmg = 210.0f` (+40%) and `g.radius = 7.2f`.
  Add named constants `LAUNCHER_DMG = 210.0f, LAUNCHER_RADIUS = 7.2f, LAUNCHER_SELF_BASE = 150.0f` next to `SNIPER_HEAD_DAMAGE`.
- Fix [D5]: add member `bool explodeIsLauncher = false;` (game.h). In `updateGrenades` launcher branch (`g.impact`), set it true right before the
  `explode(...)` call and false right after. In `explode()` use `hfx.srcTag = explodeIsLauncher ? "M320" : "FRAG";`.
- Fix [D6]: add to `Grenade` struct `float selfDmg = -1.0f;` (negative = old behaviour). Change `explode` signature to
  `void explode(const Vec3& pos, float radius = 8.0f, float dmg = 165.0f, float playerMaxDmg = -1.0f);` In the player block use
  `float pm = playerMaxDmg >= 0 ? playerMaxDmg : maxDmg * (58.0f / 165.0f);` -> `damagePlayer(pm * (1.0f - pd / pr), pos)`.
  Launcher grenade sets `g.selfDmg = LAUNCHER_SELF_BASE * (58.0f / 165.0f);` (the self-damage the old launcher did at the centre, un-boosted), and both
  `updateGrenades` call sites pass `g.selfDmg`. Every other `explode()` caller keeps the 3-argument form = unchanged.

### 1c. Update the tests that encode the old magazine sizes (ONLY these two)
- `src/weapon_test.cpp` ~line 276 (M24 huge-dt reload, started with `setAmmo(3, 1, 20)`): expected result becomes `mag == 3 && reserve == 18`.
- `src/weapon_test.cpp` ~line 691 (M320 auto reload after the shot, started with `setAmmo(6, 1, 9)`): expected result becomes
  `st == 1 && W(6).mag == 6 && W(6).reserve == 3`.
- Run `--reloadtest`. If any OTHER test fails, read its failure: it is either a test with a hard-coded old size (report it, then fix the expectation with
  a comment) or a real bug (fix code). The generic tests use `WEAPONS[i].magSize` and should pass untouched.

### Phase 1 gate
Build + 3 old tests. Manual: start `--demo --weapon 3`, shoot an enemy head (staged with `MW4_LINEUP`) -> damage number 599; M24 shows 3/30.
`--demo --weapon 6`: fires 6 grenades before reloading; kill-feed label for launcher kills still "M320".

---------------------------------------------------------------------------------------------------------------------
## 5. PHASE 2 - Minigun (M134) aim-down-sights fix

**Verified diagnosis (screenshot taken with `MW4_ADS=1 Breach.exe --demo --weapon 2 --shot x.png --frames 60`):** the ADS pose
`tuneFor(2).ads = (-0.0306, -0.1030, 0.142)` puts the gun origin behind the camera, so the huge receiver fills the lower ~45% of the screen and the
tall front-sight block stands at the centre-left. FOV only goes 80 -> 68. The player sees the gun, not the world.

Fix (only `weapon 2`; other weapons' poses must stay byte-identical):
1. `src/viewmodel.cpp` `tuneFor(2)`: replace the ADS position with a low, pulled-back "braced" pose, e.g. start from
   `Vec3(0.10f, -0.215f, -0.36f)` and tune in 0.01 steps with screenshots until: (a) the 150x150 px area around the screen centre contains NO gun
   pixels, (b) at most the top ~25% of the gun body is visible in the lower/right part of the screen, (c) barrels/handle never cross the centre.
   Keep `hip`, `scale`, `rotX/Y/Z` unless a screenshot proves a rotation is needed.
2. `src/game.h` `WEAPONS[2].adsFov`: 68 -> 52 (a real, modest zoom ~1.6x). `sensScale()` already follows FOV, nothing else needed.
3. The ADS crosshair: check how `game_render.cpp` hides/fades the crosshair while `adsT` rises. For weapon 2 the irons no longer line up with the aim point, so the
   centre dot / crosshair must stay visible during ADS for weapon 2 only (look for `drawCrosshair` callers and the `adsT`-based alpha).
4. Do not add any scope overlay for the M134 (it has `optic = 0`, `style = 0` in `updateAds` - that stays).
5. Regression screenshots: take `MW4_ADS=1 --demo --weapon N --shot` for N = 0,1,3,5,6,7,8,9 BEFORE editing and AFTER. Outside the HUD they should be
   visually identical (use a pixel diff with a small tolerance; clouds/particles may differ slightly). N=2 must show the clear view.
6. `--reloadtest` includes ADS timing/sensitivity checks - must stay green.

---------------------------------------------------------------------------------------------------------------------
## 6. PHASE 3 - Wave scaling (health x1.2 per wave, count x1.15 per wave, brute rebalance)

All in zombie mode only.

### 3a. Health
- `game.h`: declare `float zombieHpBase(int wave) const;` implement in `zombie.cpp`:
  ```cpp
  float Game::zombieHpBase(int w) const {   // wave 1 = 355 (unchanged), then +20% of the current health every wave
      return 355.0f * std::pow(ZOMBIE_HP_GROWTH, (float)std::min(std::max(w, 1) - 1, 60));
  }
  ```
  with `static const float ZOMBIE_HP_GROWTH = 1.20f;` (file-level constant block, section 13).
- `spawnZombie()`: replace `const float hpBase = (62.0f + std::min(wave * 9.0f, 240.0f)) * ZOMBIE_HP_MULT;` by `const float hpBase = zombieHpBase(wave);`
  (remove the now-unused `ZOMBIE_HP_MULT` local). Per-kind multipliers (`* 5.0f`, `* 0.45f`, ...) and `difficultyHealth` stay as they are.
  Check: wave 1 shambler = 355 x difficultyHealth (same as before).

### 3b. Count and caps
- `startWave()` zombie branch: `toSpawn = std::min(6 + wave * 2, 26);` ->
  `toSpawn = std::max(8, (int)std::lround(8.0 * std::pow(1.15, (double)std::min(wave - 1, 60))));` and clamp to 600.
- `updateWaves()` zombie branch: alive cap `std::min(9 + wave * 2, 26)` -> `std::min(9 + wave * 2, 40)`.
- Add `static const int MAX_ZOMBIES_ALIVE = 70;` - used in Phase 5/6 for every extra (non-wave) spawn.

### 3c. Brute rebalance (numbers only here; the throw ability is Phase 5e)
- `spawnZombie()` brute branch (`kind == 2`): health multiplier `3.4f` -> `1.6f`; speed `1.45f * difficultySpeed` -> `2.7f * difficultySpeed`.
- `zombieThink()` brute melee damage `30.0f` -> `40.0f`; reach / cooldown unchanged.
- Sanity check against the other speeds: runner = 4.35+, spitter 2.1+, shambler 1.55+; brute 2.7 is slower than the runner.

### Phase 3 gate
Old tests green. Add to the new test file (Phase 4) the checks T1 (health table), T2 (toSpawn table) and T5 (brute), see section 14.

---------------------------------------------------------------------------------------------------------------------
## 7. PHASE 4 - Shared infrastructure (do this BEFORE any new zombie)

### 4a. New enums / fields (`game.h`)
```cpp
enum ZombieKind { ZK_SHAMBLER = 0, ZK_RUNNER, ZK_BRUTE, ZK_SPITTER, ZK_TANK, ZK_EXPLODER,
                  ZK_CRAWLER, ZK_HOST, ZK_VOLATILE, ZK_ANCHOR, ZK_TELEPORTER, ZK_COUNT };   // append only, never reorder
enum PowerupType { PU_DOUBLE_POINTS = 0, PU_NUKE, PU_MAX_AMMO, PU_INSTA_KILL, PU_DOUBLE_DAMAGE, PU_COUNT };
static const int PU_RANDOM_POOL = 4;    // random zombie drops use only the first four (see [D4])
```
`Enemy` new fields (all default 0): `float blinkT = 0, spawnT = 0, throwCd = 0; int spawnedCount = 0; bool burst66 = false, burst33 = false, burstDead = false;`
`PlayerState` new fields: `float rootT = 0, rootImmuneT = 0, rootAnchorHp0 = 0; int rootSrc = 0;`
`Game` new members: `bool gunsUpgraded = false; bool explodeHurtPlayer = true; bool explodeIsLauncher = false;` and the pending queue:
```cpp
struct PendingZombie { int kind; Vec3 pos; float delay; bool fromHost; };
std::vector<PendingZombie> pendingSpawns;
void queueZombie(int kind, const Vec3& pos, float delay = 0.0f);   // safe at any time
void flushPendingSpawns(float dt);                                  // top of updateEnemies only
Enemy makeZombie(int kind, const Vec3& pos);                        // stats + fields for a zombie of this kind at pos
float gunDamageMul() const;  float powerupDamageMul() const;        // Phase 7
```
Clear `pendingSpawns`, `gunsUpgraded = false` in `resetGame()`.

### 4b. Refactor `spawnZombie()` into `makeZombie()` (no behaviour change)
Create `src/zombie_ext.cpp` (`#include "game.h" "models.h"`) for all NEW zombie code (flush, think functions, blasts, tests hooks).
Inside `zombie.cpp`, move the "build the Enemy" half of `spawnZombie()` into `Enemy Game::makeZombie(int kind, const Vec3& p)`:
everything from `Enemy e; e.zombie = true; ... enemies.push_back(e)` except the kind roll and the final push. `spawnZombie()` becomes:
pick position (`aiPickSpawn(16.0f)`), roll `kind` (existing code, untouched), `enemies.push_back(makeZombie(kind, p));`.
**Verification of the refactor:** BEFORE editing capture (in a scratch test) for kinds 0..5 at waves 1, 5, 12 and difficulty 1: `health, speed, scale, armorMul`;
AFTER the refactor (with Phase-3 HP formula neutralised for the comparison) they must match. Then re-enable Phase 3. Add a `makeZombie` comment: "kind-specific stats".

Add the stat branches for the new kinds inside the same `if/else` chain (numbers from section 8). New kinds are NEVER chosen by the existing `rs` roll.

### 4c. Pending queue
```cpp
void Game::queueZombie(int kind, const Vec3& pos, float delay) {
    if (net.active() && !net.isHost()) return;
    pendingSpawns.push_back(PendingZombie{kind, pos, delay, false});
}
void Game::flushPendingSpawns(float dt) {
    // called at the top of updateEnemies, host/offline only; keeps enemies stable while loops run [D1]
    int alive = aliveEnemies();
    for (size_t i = 0; i < pendingSpawns.size();) {
        PendingZombie& p = pendingSpawns[i];
        p.delay -= dt;
        if (p.delay > 0.0f) { i++; continue; }
        if (alive < MAX_ZOMBIES_ALIVE) {
            Vec3 pos = p.pos;
            if (nav.ready()) { Vec3 s; if (nav.nearestFree(pos, s, 4)) pos = s; }
            clampToWorld(pos);
            enemies.push_back(makeZombie(p.kind, pos));      // makeZombie assigns the netId
            alive++;
        }
        pendingSpawns.erase(pendingSpawns.begin() + i);
    }
}
```
`updateEnemies` (`game_ai.cpp`): first statement after the client early-return block: `flushPendingSpawns(dt);`. Must NOT run on LAN clients.

### 4d. Render/name tables for new kinds
- `game_render.cpp:431` face tint `zt[ZK_COUNT]`: append 5 entries: crawler `(0.78f,0.84f,0.62f)`, host `(0.70f,0.78f,0.55f)`, volatile `(1.00f,0.70f,0.40f)`, anchor `(0.55f,0.50f,0.70f)`, teleporter `(0.70f,0.55f,1.00f)`. [D2]
- `models.cpp` `enemyScaleFor`: crawler 0.62, host 1.38, volatile 1.05, anchor 1.05, teleporter 1.0.
- `models.cpp` `enemyLookForEnemy`: add `case`s with accent colours: crawler (dark skin, accent `(0.9,0.3,0.1)`), host (pale swollen skin `(0.55,0.5,0.35)`, accent `(1.6,0.9,0.2)`, `bulk = 1.1`),
  volatile (skin `(0.55,0.35,0.15)`, accent `(2.2,0.35,0.05)` - redder than the old exploder), anchor (dark violet `SL_UNI (0.12,0.10,0.16)`, accent `(0.8,0.2,1.6)`), teleporter (skin `(0.45,0.40,0.62)`, accent `(1.2,0.5,2.2)`).
- `models.cpp:502` swell scaling `e.zKind == ZK_EXPLODER` -> also `|| e.zKind == ZK_VOLATILE`; `models.cpp:763` torso extra `P_ZEXPL` for `ZK_EXPLODER` -> also `ZK_VOLATILE` (reuses the canister/vest mesh, no new geometry).
- `hud_fx.cpp:58` kill-feed name: replace the 3-way ternary by a small switch returning `SHAMBLER, RUNNER, BRUTE, SPITTER, TANK, EXPLODER, CRAWLER, HOST, VOLATILE, ANCHOR, TELEPORTER` (existing flaw: specials were shown as SHAMBLER).
- `zombie.cpp` debug env `MW4_ZKIND` and `enemyDebugLineup` already clamp with `ZK_COUNT`: they automatically accept 6..10.

### 4e. Networking (no protocol change)
`NetBot.zkind` is an int printed with `%d`; clients clamp with `clampInt(b.zkind, 0, ZK_COUNT - 1)` and `enemyScaleFor` -> new kinds render correctly on clients. Update the comment in `net.h` (zkind list). Do not add fields.

### 4f. New test suite scaffold
- `src/zombie_test.cpp`: `int Game::runZombieTests()` copying the structure of `weapon_test.cpp` (own `report`, log prefix `[zombietest]`, helpers `resetAll`, `tickWorld(n, dt)` which calls
  `updateEnemies(dt); updateSpecials(dt); updateGrenades(dt); updateWaves(dt); updateTimers(dt);` with `state = ST_PLAY`, `gameMode = MODE_ZOMBIE`, `net` inactive).
- Declare `int runZombieTests();` in `game.h` next to `runReloadTests`; in `game_setup.cpp` next to `--reloadtest` (line ~612) add the same block for `--zombietest`.
- Tests are added phase by phase (section 14 lists them). Use passive enemies for pure-stat checks and non-passive ones (set `e.passive = false`) for behaviour.

### Phase 4 gate
Build, all old tests, `--zombietest` runs (0 tests may already pass). Manual: `--demo --mode 3`, `MW4_ZKIND=mix` shows all 11 kinds without crash (until Phase 5 the new kinds simply stand idle: `zombieSpecialThink` has no case for them yet, that is expected here).

---------------------------------------------------------------------------------------------------------------------
## 8. PHASE 5 - The new zombies (do them in this order; each ends with tests + gate)

Spawn mix (add inside `spawnZombie()` AFTER the existing special roll, only if the kind is still `<= ZK_BRUTE`, so existing probabilities are unchanged):
```cpp
if (kind <= ZK_BRUTE) {
    int nH=0, nV=0, nA=0, nT=0;  // count living of each new kind
    float rn = rnd01();
    if      (wave >= 4 && rn < 0.05f && nH < 2) kind = ZK_HOST;
    else if (wave >= 5 && rn >= 0.05f && rn < 0.11f && nV < 4) kind = ZK_VOLATILE;
    else if (wave >= 6 && rn >= 0.11f && rn < 0.15f && nA < 2) kind = ZK_ANCHOR;
    else if (wave >= 7 && rn >= 0.15f && rn < 0.20f && nT < 3) kind = ZK_TELEPORTER;
}
```
(`ZK_CRAWLER` is never rolled; only the Host creates it.) Keep the `MW4_ZKIND` override block AFTER this so testing can force any kind.
All new kinds are routed by the existing `if (e.zKind >= ZK_SPITTER) zombieSpecialThink(...)` - add a `case` for each in `zombieSpecialThink` (new functions may live in `zombie_ext.cpp`; the `case` just calls them) [D8].

Stats table (`makeZombie`; `hpBase = zombieHpBase(wave)`, `ds = difficultySpeed`, `dh = difficultyHealth`):

| Kind | health | speed | scale | melee | notes |
|---|---|---|---|---|---|
| Crawler | `hpBase*0.10*dh` | `(4.6 + min(wave*0.06, 0.8))*ds` | 0.62 | 4 dmg, cd 0.9, reach 1.5 | low HP, fast, only from the Host |
| Host | `hpBase*2.4*dh` | `1.30*ds` | 1.38 | 18 dmg, cd 1.6, reach 2.2 | slow, bulky |
| Volatile | `hpBase*0.45*dh` | `1.30 * (4.35 + min(wave*0.05, 0.7)) * ds` (= 1.3x runner) | 1.05 | explosion only | faster than every other zombie incl. runner, always |
| Anchor | `hpBase*0.9*dh` | `2.0*ds` | 1.05 | 10 dmg, cd 1.4, reach 1.9 | ranged root |
| Teleporter | `hpBase*0.7*dh` | `2.4*ds` | 1.0 | 5 dmg, cd 5.0, reach 1.9 | blinks |

Shared helper in `zombie_ext.cpp` (use everywhere): `static Vec3 ringPoint(const Game&, Vec3 center, float rMin, float rMax)` returning a
random point on a ring, snapped with `nav.nearestFree` when `nav.ready()`, else clamped. Use `fxRnd`-style cosmetic randomness only for particles.

### 5a. Crawler + Corpse Host
**Crawler (`ZK_CRAWLER`)** in `zombieSpecialThink`: plain melee chaser - copy the shambler/runner movement/attack block (`aiMoveTo(e, tpos, speed, dt, reach*0.8f)`, hurt stagger x0.45,
attack when `dist <= reach*0.92f && attackT <= 0`) with the numbers above and `meleeHit(4.0f, 0.9f, 0.25f)`. Add small lateral jitter like the runner. Respect `e.passive`.

**Corpse Host (`ZK_HOST`)**:
- Movement: plain chase like the brute (`aiMoveTo`), melee `meleeHit(18.0f, 1.6f, 0.4f)` at `dist < 2.2f*0.92f`.
- Periodic spawn: `e.spawnT` counts down (first value `rndRange(3, 5)`); when it hits 0 and `e.spawnedCount < HOST_MAX_PERIODIC_SPAWNS (10)` and `!e.passive`:
  `e.tele` pulse 0.4 s before (set `e.atkT = 0.4`, `e.tele` ramps; the accent glow in `drawEnemies` already reacts to `tele`), then queue 1-2 zombies via `queueZombie(kind, ringPoint(host, 1.0, 2.2))` where
  kind is random: 35% `ZK_SHAMBLER`, 25% `ZK_RUNNER`, 40% `ZK_CRAWLER`; `e.spawnedCount += n`; `e.spawnT = rndRange(6, 10)`. Never spawn more when `aliveEnemies() >= MAX_ZOMBIES_ALIVE`. [D9][D10]
- Damage bursts ("when damaged"): in `zombieSpecialThink` each tick: `if (!e.burst66 && e.health <= 0.66f*e.maxHealth) { e.burst66 = true; burst(4); }` and the same for 33% (`burst33`, 4 crawlers). `burst(n)` = `n` x `queueZombie(ZK_CRAWLER, ringPoint(...), i*0.08f)` + particles + a growl sound
  (reuse `SND_ZOMBIE_GROWL` low pitch) + `e.hurtT = 0.5f`.
- Death burst ("when killed"): in `enemyKilledHook` (enemy_types.cpp), in the `if (e.zombie)` block next to the exploder code: `if (e.zKind == ZK_HOST && !e.burstDead) { e.burstDead = true; burst 7 + wave/10 crawlers }`.
  This runs inside `explode()`/`damageEnemy` loops - it must ONLY call `queueZombie` [D1].
  It must run on the host/offline authority only (the hook already returns early for LAN clients).
- Nuke / insta-kill: the nuke damages every enemy with `health + 1` inside a loop; the Host death burst still queues crawlers AFTER the nuke - set `s_noPUDrop` is irrelevant here, but also set `e.burstDead = true` before the nuke damage in `activatePowerupImpl` for `ZK_HOST` (the same way `e.exploded` is pre-set for exploders) so a nuke leaves no crawlers.
- Crawler kills give normal score (accepted); the lifetime limit protects farming.

### 5b. Volatile / Bomb-Vest
- `ZK_VOLATILE` think (`zombieSpecialThink` case, new function `volatileThink`): sprint straight at the target with `aiMoveTo(e, tpos, speed*(hurt?0.7:1)*(1+0.12*sin(gameTime*9+seed)), dt, 1.2f)`; `e.swell` rises to 0.5 within 10 m like the exploder (cosmetic).
  **Impact detonation:** when `dist < 1.7f && !e.passive` -> set `e.atkT = 0.12f` (short fuse), then detonate when it expires.
- `void Game::volatileBlast(Enemy& e)` (zombie_ext.cpp), guard with `if (e.exploded) return; e.exploded = true;` FIRST (prevents chains double-firing):
  ```
  pos = e.pos + (0,1,0);  R = VOLATILE_RADIUS (5.0);  PR = VOLATILE_PLAYER_RADIUS (4.4)
  explodeHurtEnemies = false; explodeHurtPlayer = false;
  explode(pos, R, 0.0f);                    // ONLY fx, sound, light, shake, alert: no 0-damage hit reactions on anyone
  explodeHurtEnemies = true; explodeHurtPlayer = true;   // restore the defaults immediately
  hfx.srcTag = "FRAG"; ...collateral loop below... hfx.srcTag = nullptr;
  for each other alive enemy o in R:        // collateral: chain damage to zombies (and soldiers), scales with their health
      d = |o.pos - pos|; damageEnemy(o, 0.30f * o.maxHealth * (1 - d/R), false, o.pos + (0,1,0));
  player: if flat distance (player.pos, e.pos) < PR && |dy| < 2.2 && state == ST_PLAY -> damagePlayer(VOLATILE_PLAYER_DMG(10.0f) * difficultyDamage, pos)   // flat, no falloff
  LAN: for each remote net player in range -> net.damageClient(id, 10.0f * difficultyDamage, pos.x, pos.z)
  ```
  Then (for the contact case) `creditKill = false; damageEnemy(e, 1.0e9f, false, pos); creditKill = true;` exactly like the existing exploder (`zombie.cpp:282-288`).
  `explode()` must honour `explodeHurtPlayer` (add `&& explodeHurtPlayer` to the player block - a one-condition change; default true keeps every other caller identical).
  Note: the player must NOT take `explode()`'s own damage (that is why `explodeHurtPlayer=false`), so the total is exactly 10.
- On death by shooting: `enemyKilledHook`: `if (e.zKind == ZK_VOLATILE && !e.exploded) volatileBlast(e);` (this is the "blow them up from afar" play). The blast must not credit the kill twice and must not re-enter the same kill (guarded by `exploded`).
- Nuke: pre-set `e.exploded = true` for `ZK_VOLATILE` like exploders ("no chain blasts from a nuke").
- Unlock wave 5, max 4 alive. Damage to enemies is the only "collateral"; LAN teammates are covered by the loop above.

### 5c. Anchor / Trapper
Player root state (Phase-4 fields): `rootT` (seconds left), `rootImmuneT` (1.5 s grace after a root ends), `rootSrc` (anchor `netId`), `rootAnchorHp0`.
- **Anchor think** (`anchorThink`): `los = dist < 40 && lineOfSight(eye, teye)`.
  - Keep range like the spitter: approach with `aiMoveTo(..., los ? 11.0f : 1.8f)` when `!los || dist > 18`; strafe/hold at 9-18 m; back off if `< 7`.
  - Fire sequence (only when `localTarget`, `los`, `dist 8..30`, `e.atkCd <= 0`, `rootT <= 0 && rootImmuneT <= 0`, `!e.passive`): wind-up `e.atkT = 0.8f` with `e.tele` ramp, then fire a tendril:
    `fireEnemyProj(mouth, aim, 3, 4.0f * difficultyDamage, 30.0f)` (kind 3 = tendril) and set `e.atkCd = rndRange(6, 9)`.
  - Melee fallback `meleeHit(10.0f, 1.4f, 0.3f)` when `dist < 1.9`.
  - Non-local targets (LAN client): instead of a tendril, `net.damageClient(e.targetId, 4.0f*difficultyDamage, ...)` and no root (decision D12).
- **Tendril projectile** (`enemy_types.cpp`, in the `updateSpecials` projectile loop, new branch for `p.kind == 3`): straight flight (no gravity: `p.vel.y -= 0` for kind 3 - the current code applies `1.5f` drop to non-acid kinds, skip it for kind 3), `life 1.5`, world ray hit stops it, player body hit radius `0.75`. On player hit: if `rootT <= 0 && rootImmuneT <= 0` -> `damagePlayer(p.dmg, at)`, `player.rootT = ANCHOR_ROOT_TIME (2.5f)`, `player.rootSrc = <anchor netId>`, `player.rootAnchorHp0 = <anchor health>`.
  `EnemyProj` needs `int src = 0;` (anchor netId, set by `fireEnemyProj` callers through a new optional parameter or by setting `eProjs.back().src` right after the call).
  On world hit: a few violet particles, no root.
- **Root effect** (`updatePlayer`, after the input block that fills `ix/iz`, before `wish` is built): 
  ```cpp
  if (player.rootT > 0.0f) { ix = iz = 0; player.vel.x = player.vel.z = 0; }   // can still look and shoot
  ```
  and make the jump condition `actDown(ACT_JUMP) && player.onGround && player.rootT <= 0.0f`; force `player.sprinting = false` while rooted.
- **Root timing/breaking** (`updateSpecials`, each frame, local player): decrement `rootT`/`rootImmuneT` by `dt`. Break the root early (`rootT = 0`, play `SND_UI` pitched, feed "BROKE FREE") when (a) the anchor with `netId == rootSrc` is dead or missing, or (b) `rootAnchorHp0 - anchor.health >= 0.20f * anchor.maxHealth`.
  When `rootT` reaches 0 by either way set `rootImmuneT = ANCHOR_IMMUNE_TIME (1.5f)` [prevents perma-lock].
- Clear `rootT/rootImmuneT` in `killPlayer()` and `respawnPlayer()` [D12], and `resetGame()` does it via `PlayerState()`.
- **Visuals**: in `drawSpecialsWorld()` (a) draw the tendril projectile as an elongated dark-violet sphere (like the rocket branch: scale `(0.12,0.12,0.5)`, colour `(0.6,0.15,1.2)`), (b) while `player.rootT > 0` draw a chain from the anchor's chest to `player.pos + (0,1.2,0)` with `alongDir(...)` + `cubeMesh` (thickness 0.05, colour `(0.5,0.1,1.0)*(0.7+0.3*sin(gameTime*14))`). Make sure the "any" early-return at the top of `drawSpecialsWorld` also counts `player.rootT > 0`.
  (c) HUD in `drawBossBar()` (or next to the power-up block): while rooted draw a centred banner "ROOTED - SHOOT THE ANCHOR" and a shrinking bar for `rootT / ANCHOR_ROOT_TIME` using `hud.centered / hud.rect` (same style as the power-up banner).
- Unlock wave 6, max 2 alive.

### 5d. Teleporter
`teleporterThink` (case `ZK_TELEPORTER`):
- State via `e.blinkT` (time to next blink), `e.atkT` (blink wind-up/materialize), `e.attackT` (melee cooldown, 5.0 s).
- Movement between blinks: `aiMoveTo(e, tpos, e.speed, dt, 1.2f)`.
- Blink: when `e.blinkT <= 0 && dist > 2.0f && !e.passive`: wind-up 0.35 s (`e.tele` ramps 0..1, dissolve particles at the old position), then choose a destination
  `dest = ringPoint(target, 2.6f, 6.0f)` (retry up to 6 times; require `flat dist(dest, tpos)` in `[1.8, 8.0]` and a valid nav cell; if none valid, `e.blinkT = 0.5f` and skip). Teleport: `e.pos = dest; e.path.clear(); e.stuckRef = e.pos; e.stuckT = 0;` then materialize pause 0.4 s (no attack, `e.tele` back to 0), particles + sound at both ends, `e.blinkT = rndRange(2.2f, 3.6f)`.
  Use particles with `additive = 1`, violet `(0.7, 0.4, 1.4)`, ~14 per end (scale count with `fxCount(n)`), and `audio.playAt(SND_ZOMBIE_GROWL, ..., 0.4f, 2.0f)` as the "zap" (no new sounds).
- Melee: `dist < 1.9f*0.92f`, `e.attackT <= 0`, not materializing -> `meleeHit(5.0f, 5.0f, 0.3f)` (damage x `difficultyDamage` is inside `meleeHit`; cooldown 5.0 s is the 2nd argument). After a hit set `e.blinkT = 0.6f` (hit-and-vanish). It keeps blinking around the player while the cooldown runs - harmless until `attackT <= 0` again.
- Unlock wave 7, max 3 alive. Never teleport when `e.hurtT` just triggered? No restriction (it is the point).

### 5e. Brute rework (throw a zombie)
- In `zombieThink` brute path (`e.zKind == ZK_BRUTE`, currently shares the generic melee block): add before the movement block:
  - `e.throwCd` counts down (initial `rndRange(3, 6)`, then `rndRange(4.5, 7.0)`).
  - Conditions: `!e.passive`, `localTarget`, `throwCd <= 0`, `dist` in `[5, 30]`, `lineOfSight`, and a **donor**: nearest alive zombie within 7 m of the brute whose kind is `ZK_SHAMBLER`, `ZK_RUNNER` or `ZK_CRAWLER` (never brutes, tanks, specials, boss).
  - Wind-up 0.9 s (`e.atkT`, `e.tele`, the brute stands still, faces the target). At the end, re-check the donor is still alive; consume it WITHOUT score/drops: `donor.alive = false; donor.deathTime = 41.0f;` (it is erased by the existing 40 s cleanup at the end of that same `updateEnemies` call; `kills`/score untouched). Then fire a "flung zombie" projectile: `fireEnemyProj(brute chest, target chest, 2, 14.0f * difficultyDamage, 16.0f)` (kind 2, ballistic arc like the acid glob: add `kind == 2` to the `kind == 0` arc branch in `fireEnemyProj`, gravity 14 in `updateSpecials`).
  - Impact (`updateSpecials`): direct hit radius `1.2`: `damagePlayer(p.dmg, at)` + `player.vel += dir*5 + (0,2,0)` (small shove), thud sound `SND_BOUNCE` low pitch + dust particles. No pool.
  - Draw (`drawSpecialsWorld`): a dark sack-shaped body: `sphereMesh` scale `(0.35,0.28,0.55)` oriented along velocity, colour `(0.25,0.30,0.20)`, plus a smaller sphere "head".
  - If no donor is available or the player is within melee reach, the brute simply charges and melees as before (now 40 dmg).
- LAN: projectile is host-only (clients see the donor disappear and take damage through `damagePlayer`/`damageClient` path; same limitation as acid globs). For a non-local target skip the throw (fall back to melee/`damageClient` as today).

### Phase 5 gate
Old tests + zombie tests T6..T11 (section 14). Manual: `--demo --mode 3 --aidebug` with `MW4_ZKIND=<7..10>` per kind: each behaves; `MW4_ZKIND=mix` for 3 minutes without crash; shoot a Host next to a Volatile; blow up a Volatile next to the player at 1.5 m (health drops by exactly 10 on REGULAR).

---------------------------------------------------------------------------------------------------------------------
## 9. PHASE 6 - Boss every 5th zombie wave (+ 2x damage drop)

### 6a. Wave flow (`game_update.cpp`)
- `startWave()` zombie branch (before its `return`): `bossPending = false;` then
  ```cpp
  if (hostilesEnabled && wave % 5 == 0) {      // boss round: one slow boss with an escort ring, 60% of the normal zombies
      bossPending = true;
      toSpawn = std::max(2, toSpawn * 6 / 10);
      spawnTimer = 2.5f;
      bannerTimer = 4.8f;
      addFeed("BOSS ROUND - STAY ALIVE", Vec3(1.0f, 0.35f, 0.25f));
  }
  ```
- `updateWaves()` zombie branch: at the top (after `if (wave <= 0) return;`):
  ```cpp
  if (bossPending) {
      spawnTimer -= dt;
      if (spawnTimer <= 0.0f) { spawnZombieBoss(); bossPending = false; spawnTimer = 1.0f; }
      return;                                   // the wave cannot clear and no normal zombie spawns before the boss is out [D7]
  }
  ```
  The existing wave-clear block (`aliveEnemies() == 0`) then naturally waits for the boss and escorts to die. The survival path stays untouched.
- Declare `void spawnZombieBoss();`, `void volatileBlast(Enemy& e);` and the think helpers in `game.h`.
- `void Game::spawnZombieBoss()` (enemy_types.cpp next to `spawnBoss`): `spawnBoss();` (existing: spawns the `ET_BOSS` soldier boss, roar, feed, boss bar). Then override health for zombie scale:
  `Enemy& b = enemies.back(); b.health = b.maxHealth = zombieHpBase(wave) * ZOMBIE_BOSS_HP_X (12.0f) * difficultyHealth; b.lastHp = b.health; bossMaxHp = b.maxHealth; bossHp = b.health;`
  (guard: only if `b.type == ET_BOSS`). Speed stays `0.6 x` soldier speed = slow. Then queue escorts: `n = 6 + 2*(wave/5)` zombies at `ringPoint(boss.pos, 3.0f, 6.0f)` with kinds from the normal ordinary mix (shambler/runner/brute by the same wave rules; no specials), staggered `i*0.15f` delay, via `queueZombie`.
- The boss soldier AI/attacks (rocket 40 dmg, shotgun burst, phase 2 under 50% HP) are unchanged and count as "strong".
- Nuke only removes 25% of the boss, insta-kill ignores it (existing code, untouched).

### 6b. 2x damage drop (see Phase 7 for the power-up itself)
`enemyKilledHook` boss branch (the `if (e.type == ET_BOSS)` block) add: `if (gameMode == MODE_ZOMBIE) spawnPowerup(e.pos + Vec3(0,0,0), PU_DOUBLE_DAMAGE);` and make that drop last 60 s (`powerupDrops.back().life = 60.0f`).
Survival boss kills are NOT changed.

### Phase 6 gate
Zombie tests T13..T15. Manual: `MW4_WAVE=5 --mode 3 --demo --aidebug`: exactly one boss, escorts around it, bar shown, wave doesn't clear until all dead, drop appears.

---------------------------------------------------------------------------------------------------------------------
## 10. PHASE 7 - Damage multiplier + the 2x damage power-up

### 7a. Damage multipliers for everything the PLAYER deals
```cpp
float Game::powerupDamageMul() const { return powerupActive(PU_DOUBLE_DAMAGE) ? 2.0f : 1.0f; }
float Game::gunDamageMul() const {
    return (gameMode == MODE_ZOMBIE && gunsUpgraded ? GUN_UPGRADE_MUL : 1.0f) * powerupDamageMul();   // 1.4 x 2.0 = 2.8 together
}
```
Apply them (and ONLY there) at the player's damage sources:
- `tryFire()` `shootRay`, enemy branch: `damageEnemy(enemies[ei], hitDmg * gunDamageMul(), ...)` (this includes the sniper 599 line from Phase 1). The player-vs-player branch (LAN team deathmatch) is NOT multiplied.
- Launcher grenade: `g.dmg = LAUNCHER_DMG * gunDamageMul();` (self-damage stays on `g.selfDmg`, un-boosted [D6]).
- Hand grenade (`throwGrenade`): after creating `g`: `g.dmg *= powerupDamageMul(); g.selfDmg = 58.0f;` (58 = the old 165 * 58/165 self damage). Only the 2x power-up applies (the +40% upgrade is for guns).
- Melee (`melee()`): `katana ? 200.0f : 220.0f` multiplied by `powerupDamageMul()` only.
- Define two small functions instead of the single `playerDamageMul()` sketched in 4a: `float gunDamageMul() const` = (zombie mode && `gunsUpgraded` ? `GUN_UPGRADE_MUL` : 1) x `powerupDamageMul()`, and
  `float powerupDamageMul() const` = `powerupActive(PU_DOUBLE_DAMAGE) ? 2.0f : 1.0f`. Use `gunDamageMul()` in `tryFire` (all `kind 0/2` weapons) and `powerupDamageMul()` for hand grenade + melee. Declare both in `game.h`
  (replace the `playerDamageMul` declaration in 4a). Tests T16/T17 use these names.
- Do not multiply enemy explosions, acid, nuke, boss etc.

### 7b. Power-up `PU_DOUBLE_DAMAGE` (`enemy_types.cpp`)
- Constants: `PU_DAMAGE_TIME = 60.0f`.
- Tables [D3]: `PU_NAMES` add `"2X DAMAGE"`, `PU_SHORT` add `"2XD"`, `PU_COL` add `Vec3(1.0f, 0.45f, 0.10f)` (orange-red, distinct from the gold 2X POINTS).
- `activatePowerupImpl`: add `case PU_DOUBLE_DAMAGE:` next to `PU_DOUBLE_POINTS`/`PU_INSTA_KILL` (timed, refresh if already active, `T = PU_DAMAGE_TIME`).
- Random drop fix [D4]: `spawnPowerup(e.pos, (int)(rnd01() * PU_RANDOM_POOL) % PU_RANDOM_POOL)`.
- `drawSpecialsWorld` power-up pickup `switch (d.type)`: add `case PU_DOUBLE_DAMAGE:` drawing two crossed boxes (e.g. `cubeMesh` scale `(0.38,0.12,0.12)` and `(0.12,0.38,0.12)`, spinning) in `c`; the existing `default:` branch must stay for the others. The light shaft is generic.
- HUD: `drawBossBar` already draws one row per active power-up using the tables - 5 entries must fit (it stacks downward from `H*0.46`; verify at 720p that 5 rows do not overlap the ammo/vitals; if they do, start `py` higher only when `activePowerups.size() > 3`).
- `MW4_PUDROP="4"` stages it; `MW4_PUACT="4"` activates it (both clamp to `PU_COUNT`).
- Lifetime of the drop is set in Phase 6b (60 s on the ground).

### Phase 7 gate
Tests T16/T17. Manual: pick up -> bar counts 60 s down, damage numbers double.

---------------------------------------------------------------------------------------------------------------------
## 11. PHASE 8 - 10,000 score weapon upgrade (+40%, gold tint)

- Trigger (`updateSpecials`, which already runs every playing frame; keep it host-or-offline-or-client agnostic - score is local):
  ```cpp
  if (gameMode == MODE_ZOMBIE && !gunsUpgraded && score >= GUN_UPGRADE_SCORE /*10000*/) {
      gunsUpgraded = true;
      s_puBannerT = 3.2f; s_puBannerText = "WEAPONS UPGRADED  +40% DAMAGE";
      addFeed("WEAPONS UPGRADED - +40% DAMAGE", Vec3(1.0f, 0.82f, 0.3f));
      audio.play(SND_POWERUP, 0.9f);
  }
  ```
  `gunsUpgraded` is cleared in `resetGame()` (Phase 4). It never re-triggers in the same run. Debug: env `MW4_UPGRADED=1` sets it at start (for screenshots).
- Damage effect = `gunDamageMul()` (Phase 7). Before Phase 7 exists, Phase 8 must not be started.
- Colour change (`viewmodel.cpp` `drawViewmodel`): `vmShader.set3f("uBaseColor", Vec3(1,1,1))` is set once and stays for hands/mag/extras. Replace by
  `Vec3 gunTint = gunsUpgraded ? Vec3(1.18f, 0.92f, 0.52f) : Vec3(1,1,1);` set before the gun-mesh loop, and **reset to `(1,1,1)` right before drawing the hands (`if (vm.drawHand...)`)** so gloves/sleeves keep their colour; set `gunTint` again before the mag/extra parts (`drawPart(vmMag...)`, slide/pump/bolt/barrels). Verify in a screenshot (`MW4_UPGRADED=1 --demo --weapon 0 --shot`) that metal looks warm gold, hands unchanged. Cosmetic only; no change when not upgraded (the same `(1,1,1)`).
- Optional small touch: muzzle flash colour is untouched.

### Phase 8 gate
Test T18 (score 9999 -> not upgraded, 10000 -> upgraded, reset on `resetGame`, multiplier 1.4, stacks to 2.8 with the power-up). Survival at 10000 score: NOT upgraded.

---------------------------------------------------------------------------------------------------------------------
## 12. PHASE 9 - Physics improvements and flaw fixes (do each as its own commit; each has its own test)

P1. **Launcher projectile tunnelling**: `updateGrenades` launcher branch tests enemies only at the grenade's end point with a fixed `0.55 m x 1.95 m` cylinder - at 58 m/s and low frame rates it skips through zombies, and ignores `e.scale`.
    Replace by a swept test: closest point of segment `prev -> g.pos` to the enemy axis (`e.pos .. e.pos + (0,1.9*sc,0)`), radius `0.55 * sc`. Keep world hits as is.
P2. **Hand-grenade floor**: replace the constant `g.pos.y < 0.12f` floor with `groundHeightAt(g.pos.x, g.pos.z, 0.12f, g.pos.y + 0.3f, 0.6f) + 0.12f` (same helper casings already use) so grenades land on stairs/upper floors/ramps. Bounce constants unchanged.
P3. **Separation by size**: in `updateEnemies` the push-apart distance is a fixed `0.95` and `0.34` radius. Use `minDist = 0.95f * 0.5f * (a.scale + b.scale)` (clamped to `0.45 .. 1.8`) so crawlers don't spread like brutes and hosts/boss aren't shoved into others. Skip the pair loop entirely for dead enemies (already) and build a coarse grid when `alive > 40` (cell 2 m) to avoid O(n^2) with the bigger waves.
P4. **Blast stagger + shove** (feel): in `explode()`, enemies hit but still alive get `e.hurtT = max(e.hurtT, 0.5f)` (existing 45% speed stagger); the local player inside `pr` gets `player.vel += away * (6.0f * (1 - pd/pr))` horizontally plus `+2.0f * (1 - pd/pr)` vertically, only when `pd > 0.5`. Cap resulting speed to 9 m/s. Not applied for `explodeHurtPlayer == false` blasts (volatile has its own flat damage but may also use the same shove: allowed, same formula with `PR`).
P5. **Corpse cap**: in `updateEnemies` cleanup, besides the 40 s rule, if dead corpses `> 40` erase the oldest (`deathTime` largest) so big waves don't grow the vector/loops.
P6. **Explosion through walls (optional, do last, only if all else is green)**: in `explode()` for enemies and the player, if `!lineOfSight(pos + (0,0.3,0), target chest)` multiply damage by `0.35`. Re-run `--reloadtest` (M320 wall test must still pass: the blast is on the player's side of the wall).
P7. **Acid pool tick**: `updateSpecials` uses a function-level `static float tick` shared by all pools - overlapping pools drain it faster. Move to a `float acidTickT` Game member reset when the player is not in any pool.
P8. **Power-up kill counter**: reset `s_killsSincePU` and `s_noPUDrop` in `resetGame()` through a small `enemyResetStatics()` function declared in game.h / defined in enemy_types.cpp. [D13]
P9. **Kill-feed names**: done in Phase 4d (listed here for completeness).
P10. **LAN kill score drift** [D11]: in `netHandleEvents`, the `score -= 100` line assumes 100 points per client kill. Replace with: record `int before = score` before `damageEnemy(...)` and, if `!mine`, restore `score = before` after the call (the kill was not the local player's) - the existing `kills--`/headshots lines stay.
P11. **Unreachable teleport/escort placement**: all placements already use `nav.nearestFree`; add a unit check in tests that no spawned enemy ends inside a collider (use `circleBlocked`).

### Phase 9 gate
All old tests, all zombie tests (T19..T24 below), plus a 3-minute soak with `MW4_WAVE=12 --demo --mode 3 --aidebug` watching `mw4.log` for errors and FPS.

---------------------------------------------------------------------------------------------------------------------
## 13. Constants block (put ONE named block at the top of `zombie_ext.cpp`, extern what is needed; `game.h` only for what other files need)

```
ZOMBIE_HP_GROWTH 1.20   ZOMBIE_COUNT_GROWTH 1.15   MAX_ZOMBIES_ALIVE 70   ZOMBIE_ALIVE_CAP_MAX 40
ZOMBIE_BOSS_HP_X 12.0   BOSS_ESCORTS_BASE 6   BOSS_ESCORTS_PER_5_WAVES 2
HOST_HP_X 2.4  HOST_SPEED 1.30  HOST_MAX_PERIODIC_SPAWNS 10  HOST_SPAWN_MIN 6  HOST_SPAWN_MAX 10  HOST_BURST_DMG_N 4  HOST_BURST_DEATH_N 7
CRAWLER_HP_X 0.10  CRAWLER_SPEED 4.6  CRAWLER_SCALE 0.62  CRAWLER_DMG 4
VOLATILE_HP_X 0.45  VOLATILE_SPEED_X_RUNNER 1.30  VOLATILE_RADIUS 5.0  VOLATILE_PLAYER_RADIUS 4.4  VOLATILE_PLAYER_DMG 10  VOLATILE_ENEMY_FRAC 0.30
ANCHOR_HP_X 0.9  ANCHOR_SPEED 2.0  ANCHOR_ROOT_TIME 2.5  ANCHOR_IMMUNE_TIME 1.5  ANCHOR_BREAK_FRAC 0.20  ANCHOR_CD_MIN 6  ANCHOR_CD_MAX 9  ANCHOR_TENDRIL_DMG 4
TELEPORTER_HP_X 0.7  TELEPORTER_SPEED 2.4  TELEPORT_DMG 5  TELEPORT_HIT_CD 5.0  BLINK_MIN 2.2  BLINK_MAX 3.6  BLINK_WINDUP 0.35  BLINK_MATERIALIZE 0.4
BRUTE_HP_X 1.6  BRUTE_SPEED 2.7  BRUTE_MELEE 40  BRUTE_THROW_DMG 14  BRUTE_THROW_CD 4.5..7.0  BRUTE_THROW_WINDUP 0.9
GUN_UPGRADE_SCORE 10000  GUN_UPGRADE_MUL 1.4  PU_DAMAGE_TIME 60  SNIPER_HEAD_DAMAGE 599  LAUNCHER_DMG 210  LAUNCHER_RADIUS 7.2
unlock waves: host 4, volatile 5, anchor 6, teleporter 7 (brute 5, spitter 4, exploder 6, tank 8 unchanged)
```

---------------------------------------------------------------------------------------------------------------------
## 14. Test matrix for `--zombietest` (write them as you go; every one must PASS at the end)

| ID | Phase | Check |
|---|---|---|
| T1 | 3 | `zombieHpBase`: wave 1 = 355, wave 2 = 426, wave 3 = 511.2, wave 5 = 736.1 (+-0.5). Spawned shambler (passive, diff REGULAR) health matches; difficulty scaling still multiplies. |
| T2 | 3 | `startWave()` in zombie mode over waves 1..12 gives `toSpawn = round(8*1.15^(w-1))` (8,9,11,12,14,16,19,21,24,28,32,37). |
| T3 | 1 | `WEAPONS[3].magSize==3`, M24 headshot on a 5000-HP passive enemy removes 599 (+-1); body shot removes 115; `rayEnemy` mult still 2.6 (collision test green). |
| T4 | 1 | `WEAPONS[6].magSize==6`; launcher grenade has `dmg==210`, `radius==7.2`; kill feed tag is "M320"; self damage at 3 m equals the OLD value for the same distance within 1% (compute old formula in the test). |
| T5 | 3 | Brute: health mult 1.6, speed 2.7*ds, melee 40; runner speed > brute speed at waves 5..30 on all 4 difficulties. |
| T6 | 5b | Volatile speed > runner speed (waves 1..40, all difficulties); contact detonation damages the player by exactly 10 (REGULAR) when within 4.4 m, 0 when at 6 m, 13.5 on VETERAN (x1.35); exactly ONE explosion per volatile (even when shot and fuse-expired in the same frame); chain: two volatiles 3 m apart both explode, each only once. |
| T7 | 5d | Teleporter: within 8 s it changes position by > 2 m at least once (non-passive, target 12 m away); lands on a walkable cell; deals 5 then not again before 5.0 s (+-0.1); never moves into a collider (`circleBlocked`). |
| T8 | 5c | Anchor tendril hit: `player.rootT` = 2.5, player horizontal speed stays 0 for 2.5 s while keys are pressed, jump blocked, mouse/weapon still works; ends at 2.5+-0.05; second tendril during `rootImmuneT` does damage but no root; killing the anchor breaks the root immediately; 20% damage breaks it; respawn/death clears it. |
| T9 | 5a | Host: at 66% and 33% health exactly 4 crawlers each (queued then flushed), death burst exactly 7 (wave<10), periodic spawn never exceeds 10 lifetime and never exceeds `MAX_ZOMBIES_ALIVE`; kills in an `explode()` loop (host adjacent to a volatile) do NOT crash (run 200 randomised iterations). |
| T10 | 4 | Queue: `queueZombie` inside a loop over `enemies` never invalidates (simulate by calling it from `enemyKilledHook` through a kill inside `explode`); flush places on free cells; LAN-client mode ignores the queue. |
| T11 | 5e | Brute throw: with a donor in range and LOS, after wind-up the donor is gone (not credited: `kills`/`score` unchanged), a kind-2 projectile exists, and it damages the player by 14 on a hit; with no donor the brute melees 40. |
| T12 | 4 | All 11 kinds spawn through `makeZombie` with sane hp>0, scale>0, speed>0; `ZK_COUNT==11`; `zt[]` has `ZK_COUNT` entries (static assert via sizeof if possible). |
| T13 | 6 | Wave 5 in zombie mode: `bossPending` set, wave cannot clear before the boss spawns (aliveEnemies()==0 && toSpawn==0 stays "not cleared"), exactly one `ET_BOSS` alive, escorts = 8 within 3..6 m, boss HP = `zombieHpBase(5)*12`. |
| T14 | 6 | Wave 10, 15 also bosses; waves 1-4, 6-9 none; survival mode boss behaviour identical to before (still every 5th wave, no escort ring, no 2x drop). |
| T15 | 6 | Boss death in zombie mode drops exactly one `PU_DOUBLE_DAMAGE` (life 60) plus the existing pickups; wave then clears normally. |
| T16 | 7 | `PU_DOUBLE_DAMAGE`: activate -> `powerupActive`, duration 60 +-0.1 s, refresh does not stack timers; damage dealt x2 (gun, melee, hand grenade, launcher); self damage not doubled; random zombie drops over 20000 rolls never produce type 4. |
| T17 | 7 | Multiplier math: base 27 M4 shot = 27 / 37.8 (upgrade) / 54 (power-up) / 75.6 (both). |
| T18 | 8 | `gunsUpgraded` false at 9999, true at 10000 (zombie mode only), stays true until `resetGame`, banner/feed fired once. |
| T19 | 9 | P1: a 58 m/s launcher grenade at 20 fps (dt=0.05) still detonates on a zombie standing in its path (and on a 1.6-scale boss). |
| T20 | 9 | P2: hand grenade dropped on a raised surface (use a collider/ramp from `collision_test` helpers) rests at that height, not at y=0.12. |
| T21 | 9 | P3/P5: 80 alive zombies: `updateEnemies` completes in < 4 ms average over 200 ticks; corpse count capped at 40. |
| T22 | 9 | P10: simulated LAN client kill does not change host `score`. |
| T23 | 9 | P7: standing in two overlapping pools deals 3.6 per 0.5 s, not double. |
| T24 | 9 | Full soak: 5 simulated minutes at wave 12 with `MW4_ZKIND`-style mixed kinds, random damage, no NaN positions, no enemy outside the map, no exception. |

Existing tests must stay at 122 / 25 / 11 passed (the two edited expectations in Phase 1c count as "still passing").

---------------------------------------------------------------------------------------------------------------------
## 15. PHASE 10 - Final regression (everything, once)

1. Clean build: `powershell -File build.ps1 -Out mybuild` (delete `mybuild\obj` first) - zero errors.
2. `--reloadtest`, `--coltest`, `--settingstest`, `--zombietest`: 0 failed each; paste the pass counts.
3. Manual play-through checklist (note result for each in the report):
   - Survival: boss wave 5 still comes with its escorts, no zombie code involved; deathmatch + practice start/finish.
   - Zombie waves 1-12 (`MW4_WAVE` to jump): kinds appear at their unlock waves; counts/health scale; boss on 5 and 10 with escorts; 2x damage drop; upgrade banner at 10000 (use `MW4_UPGRADED=1` or a debug score env if you add one - do not leave debug code that changes normal play).
   - Each new zombie behaves as specified in section 8 (checklist per kind).
   - Weapons: M24 3 rounds + 599 head, M320 6 rounds + bigger blast + "M320" kill-feed tag, M134 ADS clear, every other gun ADS unchanged.
   - Power-up HUD with all 5 power-ups active at once at 1280x720 and 1600x900.
   - LAN smoke test (host + join on the same machine with `--net host` / `--net join --ip 127.0.0.1`): clients see all new kinds with correct look, no crash, host sees specials; known limitation D12 verified harmless.
   - 10 minutes continuous at wave 15+ (`MW4_WAVE=15`): no crash, no runaway memory, FPS acceptable (`mw4.log` governor lines).
4. `git status` clean except intended files; `git log` = one commit per phase. Do not push.
5. Final report: per-phase summary, every deviation from this plan with the reason, the balance warning from section 2, and the list of known limitations (D12, LAN projectiles host-only).

---------------------------------------------------------------------------------------------------------------------
## 16. If something is unclear

Do not guess on gameplay numbers: they are in sections 8 and 13. Do not touch anything not named in this file. If a function signature or line moved, search by the quoted code. If a test fails and you cannot explain why in two attempts,
revert that phase's commit, write what you found in the report, and stop.
