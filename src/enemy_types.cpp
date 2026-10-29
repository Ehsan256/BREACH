// Enemy soldier types (heavy / sniper / rusher / medic / boss), enemy projectiles, zombie power-ups.
// Everything the types change is decided here: stats (table below), spawn mix, behaviour hook used by game_ai.cpp,
// telegraphed attacks, boss bar and power-up HUD. Models / looks / guns: models.cpp. Zombie specials: zombie.cpp.
#include "game.h"
#include "hud_layout.h"
#include "models.h"
#include "enemy_types.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static inline float flatDistT(const Vec3& a, const Vec3& b) {
    float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}
static inline Vec3 flatNormT(Vec3 v) {
    v.y = 0;
    return length2(v) < 1e-8f ? Vec3(0, 0, 0) : normalize(v);
}

// =====================================================================================================================
// TUNABLES - one row per soldier type. RIFLEMAN is the original soldier: every multiplier 1, original burst / fire timing.
// =====================================================================================================================
static const EnemyTypeDef TYPES[ET_COUNT] = {
    //            hp    spd   dmg   armor | burst min,var,gap | fire min,max | spread | pref min,max | range | shot sound / vol / pitch               | unlock chance maxAlive
    { "RIFLEMAN", 1.0f, 1.0f, 1.0f, 1.0f,   2, 3, 0.10f,       1.0f, 1.9f,    1.0f,    0.0f, 0.0f,    48.0f,  SND_ENEMY_SHOT, 0.62f, 1.00f,        0, 0.00f, 99 },
    // HEAVY: armored (body hits do 75%), 2.2x health, slow, long suppressing bursts of weak bullets from a minigun
    { "HEAVY",    2.2f, 0.68f, 0.55f, 0.75f, 10, 6, 0.085f,     1.5f, 2.6f,    1.9f,   12.0f,20.0f,    44.0f,  SND_ENEMY_SHOT, 0.55f, 0.80f,        3, 0.12f, 3 },
    // SNIPER: fragile, stays far away, 1 s red laser telegraph then one heavy bullet (4.2x), long cooldown
    { "SNIPER",   0.75f,0.85f, 4.2f, 1.0f,   1, 0, 0.10f,       3.2f, 3.2f,    0.20f,  30.0f,48.0f,   120.0f,  SND_RIFLE,       0.85f, 0.78f,        4, 0.09f, 2 },
    // RUSHER: fast knife fighter, no gun (melee numbers are in enemyTypeThink)
    { "RUSHER",   0.60f,1.60f, 1.0f, 1.0f,   0, 0, 0.10f,       9.0f, 9.0f,    1.0f,    0.5f, 0.5f,     3.0f,  SND_ENEMY_SHOT, 0.0f,  1.00f,        2, 0.16f, 5 },
    // MEDIC: SMG, heals wounded allies, avoids the player
    { "MEDIC",    0.80f,1.10f, 0.60f,1.0f,   3, 3, 0.07f,       1.6f, 2.8f,    1.3f,   16.0f,24.0f,    30.0f,  SND_PISTOL,      0.50f, 1.30f,        6, 0.09f, 2 },
    // BOSS: big brute, no body armor (takes damage exactly like a zombie); health is the flat boss base (set in applyEnemyType and scaled per spawn in spawnBoss)
    { "BOSS",     1.0f, 0.60f, 1.0f, 1.0f,   0, 0, 0.10f,       9.0f, 9.0f,    1.0f,   14.0f,20.0f,    70.0f,  SND_RIFLE,       0.95f, 0.60f,       99, 0.00f, 1 },
};

const EnemyTypeDef& enemyTypeDef(int type) {
    if (type < 0 || type >= ET_COUNT) type = 0;
    return TYPES[type];
}

// ---- boss / sniper / rusher tunables
#include "zombie_balance.h"
static const float BOSS_ROCKET_WINDUP = zbal::ROCKET_WINDUP, BOSS_ROCKET_DMG = zbal::ROCKET_DMG, BOSS_ROCKET_SPEED = 17.0f, BOSS_ROCKET_RADIUS = 6.6f;
static const int   BOSS_PELLETS = 9;
static const float BOSS_SHOTGUN_WINDUP = 1.0f, BOSS_PELLET_DMG = zbal::BOSS_HIT_DMG / (float)BOSS_PELLETS;   // a full burst connects for BOSS_HIT_DMG
static const float BOSS_SLAM_WINDUP = zbal::SLAM_WINDUP, BOSS_SLAM_DMG = zbal::SLAM_DMG, BOSS_SLAM_RADIUS = zbal::SLAM_RADIUS;   // new: ground slam when the player is close
static const float BOSS_TIER_MUL = zbal::BOSS_TIER_MUL;       // every boss power (health, damage, speed, fire rate) grows by this per earlier boss
static float bossPower(int tier) { return std::pow(BOSS_TIER_MUL, (float)tier); }
static const float BOSS_CHARGE_WINDUP = zbal::CHARGE_WINDUP, BOSS_CHARGE_TIME = zbal::CHARGE_TIME, BOSS_CHARGE_DMG = zbal::CHARGE_DMG;   // new: telegraphed rush that hits whoever it reaches
static float bossWindup(int kind) { return kind == 1 ? BOSS_ROCKET_WINDUP : (kind == 3 ? BOSS_SLAM_WINDUP : (kind == 4 ? BOSS_CHARGE_WINDUP : BOSS_SHOTGUN_WINDUP)); }
static const float SNIPER_WINDUP = 1.0f;       // seconds of laser before the shot
static const float SNIPER_LOCK = 0.35f;        // the aim point freezes this long before the shot (a moving player escapes it)
static const float RUSHER_DMG = 18.0f, RUSHER_WINDUP = 0.30f, RUSHER_SWING = 0.50f, RUSHER_CD = 0.85f, RUSHER_REACH = 2.05f;
static const float MEDIC_HEAL_PER_S = 16.0f, MEDIC_HEAL_RANGE = 3.4f;

// zombie power-ups
static const float PU_DOUBLE_TIME = 20.0f, PU_INSTA_TIME = 15.0f, PU_DAMAGE_TIME = 60.0f;
static const float PU_DROP_CHANCE = 0.035f;     // per zombie kill
static const int   PU_GUARANTEE_KILLS = 28;     // ... and at least one every N kills
static const float PU_LIFE = 30.0f;

static const char* BOSS_NAMES[5] = { "THE WARDEN", "JUGGERNAUT", "THE BREACHER", "OVERSEER", "THE EXECUTIONER" };

static const char* PU_NAMES[PU_COUNT] = { "DOUBLE POINTS", "NUKE", "MAX AMMO", "INSTA-KILL", "2X DAMAGE" };
static const char* PU_SHORT[PU_COUNT] = { "2X", "NUKE", "AMMO", "KILL", "2XD" };
static const Vec3 PU_COL[PU_COUNT] = { Vec3(1.0f, 0.82f, 0.18f), Vec3(1.0f, 0.38f, 0.10f), Vec3(0.30f, 0.95f, 0.35f), Vec3(0.95f, 0.18f, 0.20f), Vec3(1.0f, 0.45f, 0.10f) };

static float s_puBannerT = 0;
static std::string s_puBannerText;
static int s_killsSincePU = 0;
static bool s_noPUDrop = false;
static float s_healTotal = 0;      // debug: hit points healed by medics so far
float enemyDebugHealTotal() { return s_healTotal; }

// =====================================================================================================================
// spawning
// =====================================================================================================================
static void parseDebugEnv(Game* /*unused*/, int& dbgType, int& dbgMix) {
    static bool done = false;
    if (done) return;
    done = true;
    char b[32] = {0};
    if (GetEnvironmentVariableA("MW4_ETYPE", b, sizeof(b)) > 0) {
        if (!strcmp(b, "mix")) dbgMix = 12;
        else dbgType = atoi(b);
        logLine("MW4_ETYPE=%s -> forced type %d, mix wave %d", b, dbgType, dbgMix);
    }
}

int Game::pickEnemyType() {
    parseDebugEnv(this, dbgEnemyType, dbgMixWave);
    if (dbgEnemyType >= 0 && dbgEnemyType < ET_COUNT) return dbgEnemyType;
    if (gameMode != MODE_SURVIVAL && !dbgMixWave) return ET_RIFLEMAN;      // deathmatch / practice: plain soldiers only
    int w = dbgMixWave ? dbgMixWave : wave;
    int alive[ET_COUNT] = {0};
    for (auto& e : enemies) if (e.alive && !e.zombie && e.type >= 0 && e.type < ET_COUNT) alive[e.type]++;
    // unlock order by wave: rusher 2, heavy 3, sniper 4, medic 6 (boss: every 5th wave via spawnBoss)
    float r = rnd01();
    float acc = 0;
    static const int order[4] = { ET_RUSHER, ET_HEAVY, ET_SNIPER, ET_MEDIC };
    for (int i = 0; i < 4; i++) {
        const EnemyTypeDef& d = TYPES[order[i]];
        if (w < d.unlockWave || alive[order[i]] >= d.maxAlive) continue;
        // chance grows a little with the wave (+1% per wave after unlock, capped at +8%)
        float ch = d.chance + std::min(0.08f, 0.01f * (float)(w - d.unlockWave));
        if (order[i] == ET_HEAVY) ch *= 0.5f;      // survival: the minigun soldier spawns half as often
        else if (order[i] == ET_SNIPER) ch *= 0.7f; // and the sniper 30 % less
        acc += ch;
        if (r < acc) return order[i];
    }
    return ET_RIFLEMAN;
}

void Game::applyEnemyType(Enemy& e, int type) {
    if (type <= 0 || type >= ET_COUNT) { e.type = 0; return; }
    const EnemyTypeDef& d = TYPES[type];
    e.type = type;
    e.scale = enemyScaleFor(type, false, 0);
    e.armorMul = d.armor;
    e.health = e.maxHealth = e.maxHealth * d.hp;
    e.lastHp = e.health;
    e.speed *= d.speed;
    if (d.prefMax > 0.0f) e.pref = rndRange(d.prefMin, d.prefMax);
    e.accuracy = e.accuracy;   // (accuracy per type comes from the spread multiplier)
    switch (type) {
    case ET_HEAVY:  e.role = rnd01() < 0.4f ? 2 : 0; break;     // no flanking: it is too slow to circle
    case ET_SNIPER: e.role = 2; break;
    case ET_RUSHER: e.role = 0; e.pref = 0.5f; e.reaction *= 0.5f; break;
    case ET_MEDIC:  e.role = 2; break;
    case ET_BOSS: {
        e.role = 0;
        e.health = e.maxHealth = zbal::BOSS_BASE_HP;            // spawnBoss scales this by the tier power
        e.lastHp = e.health;
        e.faceId = 19;                                           // "FINAL BOSS"
        e.reaction = 0.3f;
        break;
    }
    default: break;
    }
}

void Game::spawnBoss() {
    int saved = dbgEnemyType;
    dbgEnemyType = ET_BOSS;
    spawnEnemy();
    dbgEnemyType = saved;
    if (enemies.empty()) return;
    Enemy& b = enemies.back();
    if (b.type != ET_BOSS) return;
    bossName = BOSS_NAMES[((std::max(wave, 5) / 5) - 1 + 5) % 5];
    b.bossTier = bossSpawns++;
    const float pw = bossPower(b.bossTier);
    b.health = b.maxHealth = zbal::BOSS_BASE_HP * zbal::enemyHpScale(wave) * difficultyHealth * pw;   // tracks the shared enemy HP curve so the boss cannot fall behind trash as guns scale, +25 % every later spawn on top
    b.lastHp = b.health;
    b.speed *= std::min(pw, 1.8f);
    if (b.bossTier > 0) bossName += " MK" + std::to_string(b.bossTier + 1);
    bossMaxHp = b.maxHealth;
    bossHp = b.health;
    b.alerted = true;
    b.lastSeen = player.pos;
    aiSetState(b, 2);                                            // AI_CHASE: it knows where you are
    audio.play(SND_BOSS_ROAR, 0.9f);
    addFeed(std::string("BOSS INBOUND - ") + bossName, Vec3(1.0f, 0.35f, 0.25f));
    logLine("boss spawned: wave %d hp %.0f at (%.1f,%.1f)", wave, b.health, b.pos.x, b.pos.z);
}

void Game::spawnZombieBoss() {
    spawnBoss();
    if (enemies.empty()) return;
    Enemy& b = enemies.back();
    if (b.type != ET_BOSS) return;
    b.health = b.maxHealth = zbal::BOSS_BASE_HP * zbal::enemyHpScale(wave) * difficultyHealth * bossPower(b.bossTier);   // same shared curve as spawnBoss, so the zombie-mode boss stays ahead of trash too
    b.lastHp = b.health;
    bossMaxHp = b.maxHealth;
    bossHp = b.health;
    Vec3 bp = b.pos;
    int n = BOSS_ESCORTS_BASE + BOSS_ESCORTS_PER_5_WAVES * (wave / 5);
    for (int i = 0; i < n; i++) {                   // ordinary mix only: shambler / runner / brute by the usual wave rules
        float r = rnd01();
        int kind = ZK_SHAMBLER;
        if (wave >= 5 && r < 0.14f) kind = ZK_BRUTE;
        else if (wave >= 3 && r < 0.45f) kind = ZK_RUNNER;
        queueZombie(kind, ringPoint(bp, 3.0f, 6.0f), (float)i * 0.15f);
    }
}

// =====================================================================================================================
// damage hooks
// =====================================================================================================================
float Game::enemyIncomingDamage(Enemy& e, float dmg, bool head, bool melee) {
    scoreAtHit = score;
    if (!e.alive) return dmg;
    bool boss = e.type == ET_BOSS && !e.zombie;
    if (!boss && powerupActive(PU_INSTA_KILL)) return e.health + 1.0f;        // insta-kill: one hit of anything
    if (!head && !melee) dmg *= e.armorMul;                                    // armor stops bullets, not a blade
    return dmg;
}

void Game::enemyKilledHook(Enemy& e, bool head) {
    (void)head;
    // double points: award the kill score a second time
    if (powerupActive(PU_DOUBLE_POINTS) && creditKill && score > scoreAtHit) score += score - scoreAtHit;
    if (net.active() && !net.isHost()) return;          // the host owns drops and blasts
    if (e.zombie) {
        if (e.zKind == ZK_EXPLODER && !e.exploded) {
            e.exploded = true;
            enemyExplosion(e.pos + Vec3(0, 1.0f, 0), 6.6f, 44.0f, true);
        }
        if (e.zKind == ZK_VOLATILE && !e.exploded) volatileBlast(e);   // shot from afar: bomb vest goes off
        if (e.zKind == ZK_HOST && !e.burstDead) {       // corpse host death burst: queue only, never push into enemies here [D1]
            e.burstDead = true;
            int n = HOST_BURST_DEATH_N + wave / 10;
            for (int i = 0; i < n; i++) queueZombie(ZK_CRAWLER, ringPoint(e.pos, 1.0f, 2.2f), (float)i * 0.08f);
            audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.2f, 0), cameraPos(), cameraRight(), 0.8f, 0.65f);
        }
        if (!s_noPUDrop) {
            s_killsSincePU++;
            if (rnd01() < PU_DROP_CHANCE || s_killsSincePU >= PU_GUARANTEE_KILLS) {
                s_killsSincePU = 0;
                spawnPowerup(e.pos, (int)(rnd01() * PU_RANDOM_POOL) % PU_RANDOM_POOL);
            }
        }
        return;
    }
    if (e.type == ET_BOSS) {
        bossDeadWave = wave;
        spawnPickup(e.pos + Vec3(0.8f, 0, 0), 3);       // armor vest
        spawnPickup(e.pos + Vec3(-0.8f, 0, 0.4f), 3);
        spawnPickup(e.pos + Vec3(0.2f, 0, -1.2f), 3);
        spawnPickup(e.pos + Vec3(0, 0, 0.9f), 0);       // ammo x2, supplies, medkit
        spawnPickup(e.pos + Vec3(0.5f, 0, -0.8f), 0);
        spawnPickup(e.pos + Vec3(-0.6f, 0, -0.7f), 2);
        spawnPickup(e.pos + Vec3(0.1f, 0, 1.6f), 1);
        if (gameMode == MODE_ZOMBIE) {                  // zombie boss round: 2x damage power-up, stays 60 s
            spawnPowerup(e.pos, PU_DOUBLE_DAMAGE);
            powerupDrops.back().life = 60.0f;
        }
        score += 500 + wave * 50;
        addFeed(std::string(bossName) + " DOWN - ARMOR AND AMMO DROPPED", Vec3(1.0f, 0.8f, 0.3f));
        audio.play(SND_WAVE_CLEAR, 0.7f);
        bossHp = 0;
    }
}

// explode() with a switch for the target: boss rockets and exploders (zombies take part in the blast, soldiers' own shots do not)
void Game::enemyExplosion(const Vec3& pos, float radius, float playerDmg, bool hurtEnemies) {
    explodeHurtEnemies = hurtEnemies;
    // explode() gives the player maxDmg * 58/165 at the centre, so scale to the requested player damage
    float maxDmg = playerDmg * (165.0f / 58.0f);
    explode(pos, radius, maxDmg);
    explodeHurtEnemies = true;
    if (net.active() && net.isHost()) {                 // LAN clients near the blast
        for (auto& np : net.players()) {
            if (np.local || !np.alive) continue;
            float d = length(Vec3(np.x, np.y + 0.9f, np.z) - pos);
            float pr = radius * (7.0f / 8.0f);
            if (d < pr) net.damageClient(np.id, playerDmg * (1.0f - d / pr) * difficultyDamage, pos.x, pos.z);
        }
    }
}

// =====================================================================================================================
// behaviour hook (called by enemyThink after perception, before the state machine)
// returns true when the movement for this tick was handled here (the state machine is skipped)
// =====================================================================================================================
bool Game::enemyTypeThink(Enemy& e, float dt, EnemyCtx& c) {
    if (e.type == ET_RIFLEMAN) return false;
    e.atkCd = std::max(0.0f, e.atkCd - dt);
    e.swingT = std::max(0.0f, e.swingT - dt);
    const EnemyTypeDef& td = TYPES[e.type];

    switch (e.type) {
    // ------------------------------------------------------------------------------------------------ SNIPER
    case ET_SNIPER: {
        Vec3 chest = Vec3(c.ppos.x, c.ppos.y + c.chestH, c.ppos.z);
        if (e.atkT > 0.0f) {
            e.atkT -= dt;
            e.tele = clampf(1.0f - e.atkT / SNIPER_WINDUP, 0.0f, 1.0f);
            if (e.atkT > SNIPER_LOCK) e.atkAim = chest;                      // laser follows the player until the lock
            c.lookAtTarget = true;
            if (!c.los && e.atkT > SNIPER_LOCK) { e.atkT = 0; e.tele = 0; e.atkCd = 1.0f; return false; }   // lost him: abort
            if (e.atkT <= 0.0f) {
                e.tele = 0;
                e.spreadMul = 0.08f;
                e.aimPos = e.atkAim;
                if (aiDebug) logLine("SNIPER e%d fires a laser shot at t=%.1f (dist %.1f)", e.netId, gameTime, c.dist);
                enemyShoot(e);                                                // one heavy bullet along the frozen laser line
                e.sinceFire = 0;
                e.atkCd = rndRange(td.fireMin, td.fireMax) * difficultyReaction;
            }
            return true;                                                      // stands still while aiming
        }
        e.tele = 0;
        if (c.canAct && c.dist < td.range && e.atkCd <= 0.0f && e.reaction <= 0.0f) {
            e.atkT = SNIPER_WINDUP;
            e.atkAim = chest;
            e.tele = 0.01f;
            audio.playAt(SND_UI, e.pos + Vec3(0, 1.5f, 0), cameraPos(), cameraRight(), 0.35f, 2.2f);    // laser-on blip
            return true;
        }
        c.allowFire = false;
        return false;
    }
    // ------------------------------------------------------------------------------------------------ RUSHER
    case ET_RUSHER: {
        if (e.ai != AI_CHASE && e.ai != AI_ENGAGE) {
            if (c.canAct) aiSetState(e, AI_CHASE);
            return false;                                                     // patrol / investigate as usual
        }
        if (e.ai == AI_ENGAGE) aiSetState(e, AI_CHASE);
        Vec3 goal = c.los ? c.ppos : e.lastSeen;
        float flat = flatDistT(e.pos, c.ppos);
        bool level = std::fabs(e.pos.y - c.ppos.y) < 1.3f;
        c.lookAtTarget = c.los;
        // knife swing: wind-up, then the hit lands if the target is still close
        if (e.atkT > 0.0f) {
            e.atkT -= dt;
            if (e.atkT <= 0.0f) {
                if (flat < RUSHER_REACH + 0.4f && level && !e.passive) {
                    float dmg = RUSHER_DMG * rndRange(0.85f, 1.15f) * difficultyDamage;
                    if (c.localTarget) damagePlayer(dmg, e.pos);
                    else if (net.active() && net.isHost()) net.damageClient(e.targetId, dmg, e.pos.x, e.pos.z);
                    audio.playAt(SND_KNIFE, e.pos + Vec3(0, 1.3f, 0), cameraPos(), cameraRight(), 0.7f);
                }
                e.atkCd = RUSHER_CD;
            }
            Vec3 d = flatNormT(c.ppos - e.pos);
            aiStep(e, d, e.speed * 0.25f, dt);                                // a small lunge into the cut
            return true;
        }
        if (c.los && flat < RUSHER_REACH && level && e.atkCd <= 0.0f) {
            e.atkT = RUSHER_WINDUP;
            e.swingT = RUSHER_SWING;
            audio.playAt(SND_KNIFE, e.pos + Vec3(0, 1.3f, 0), cameraPos(), cameraRight(), 0.35f, 1.4f);
            return true;
        }
        if (c.los && flat < RUSHER_REACH && level) {          // in knife range (the player's push-out radius keeps it ~1.25 m away): hold, face, wait for the cooldown
            e.stuckT = 0;
            e.stuckRef = e.pos;
            e.stuckRun = 0;
            return true;
        }
        bool arrived = aiMoveTo(e, goal, e.speed * (c.los ? 1.0f : 1.1f), dt, c.los ? 1.1f : 1.0f);
        if (arrived && !c.los) aiSetState(e, AI_INVESTIGATE);
        return true;
    }
    // ------------------------------------------------------------------------------------------------ MEDIC
    case ET_MEDIC: {
        Enemy* tgt = nullptr;
        float bestScore = 1e9f;
        int allies = 0;
        for (auto& o : enemies) {
            if (&o == &e || !o.alive || o.zombie || o.type == ET_MEDIC) continue;
            allies++;
            if (o.type == ET_BOSS) continue;
            float f = o.health / std::max(1.0f, o.maxHealth);
            if (f > 0.97f) continue;
            float d = flatDistT(e.pos, o.pos);
            if (d > 30.0f) continue;
            float sc = f + d * 0.012f;
            if (sc < bestScore) { bestScore = sc; tgt = &o; }
        }
        if (allies == 0) return false;                                       // last one standing: fights like a soldier
        bool threatened = c.los && c.dist < 12.0f;
        c.lookAtTarget = false;
        if (tgt && !(threatened && e.hurtT > 0.0f)) {
            float d = flatDistT(e.pos, tgt->pos);
            bool inRange = d < MEDIC_HEAL_RANGE && std::fabs(tgt->pos.y - e.pos.y) < 1.5f;
            if (!inRange) {
                aiMoveTo(e, tgt->pos, e.speed * 1.15f, dt, 2.6f);
            } else {
                Vec3 dir = flatNormT(tgt->pos - e.pos);
                float want = std::atan2(-dir.x, -dir.z), dd = want - e.yaw;
                while (dd > PI) dd -= 2.0f * PI;
                while (dd < -PI) dd += 2.0f * PI;
                e.yaw += clampf(dd, -dt * 8.0f, dt * 8.0f);
                { float before = tgt->health; tgt->health = std::min(tgt->maxHealth, tgt->health + MEDIC_HEAL_PER_S * dt); s_healTotal += tgt->health - before; }
                tgt->lastHp = std::max(tgt->lastHp, tgt->health);
                e.healCd -= dt;
                if (e.healCd <= 0.0f) {                                       // green plus signs rising from the patient + a thin beam
                    e.healCd = 0.22f;
                    Vec3 a = e.pos + Vec3(0, 1.3f * e.scale, 0), b = tgt->pos + Vec3(0, 1.3f, 0);
                    for (int i = 0; i < 5; i++) {
                        Particle p;
                        float t = (float)i / 4.0f;
                        p.pos = a + (b - a) * t;
                        p.vel = Vec3(rndRange(-0.1f, 0.1f), rndRange(0.2f, 0.5f), rndRange(-0.1f, 0.1f));
                        p.color = Vec3(0.25f, 1.0f, 0.4f);
                        p.life = p.maxLife = rndRange(0.35f, 0.6f);
                        p.size0 = 0.07f; p.size1 = 0.02f; p.alpha = 0.9f; p.additive = 1; p.texKind = 6;
                        fx.ps.push_back(p);
                    }
                    Particle q;
                    q.pos = tgt->pos + Vec3(rndRange(-0.2f, 0.2f), 1.9f, rndRange(-0.2f, 0.2f));
                    q.vel = Vec3(0, 0.8f, 0);
                    q.color = Vec3(0.3f, 1.0f, 0.45f);
                    q.life = q.maxLife = 0.8f; q.size0 = 0.20f; q.size1 = 0.10f; q.alpha = 0.95f; q.additive = 1; q.texKind = 6;
                    fx.ps.push_back(q);
                    if (rnd01() < 0.25f)
                        audio.playAt(SND_PICKUP_HEALTH, tgt->pos + Vec3(0, 1.4f, 0), cameraPos(), cameraRight(), 0.30f, 1.3f);
                }
            }
            return true;
        }
        // nobody to patch up: keep out of the player's sight and stay with the squad
        e.wanderT -= dt;
        if (c.los && c.dist < 19.0f) {
            if (e.wanderT <= 0.0f || e.path.empty()) {
                e.wanderT = rndRange(1.0f, 1.8f);
                Vec3 away = flatNormT(e.pos - c.ppos);
                Vec3 g = e.pos + away * 8.0f + Vec3(away.z, 0, -away.x) * rndRange(-3.0f, 3.0f), snapped;
                if (nav.ready() && nav.nearestFree(g, snapped, 6)) e.flankPos = snapped; else e.flankPos = g;
                e.path.clear();
            }
            aiMoveTo(e, e.flankPos, e.speed * 1.2f, dt, 1.0f);
            c.allowFire = c.canAct && c.dist < td.range;
            c.fireMul = 1.4f;
            c.lookAtTarget = false;
        } else {
            const Enemy* buddy = nullptr;
            float bd = 1e9f;
            for (auto& o : enemies) {
                if (&o == &e || !o.alive || o.zombie || o.type == ET_MEDIC) continue;
                float d = flatDistT(e.pos, o.pos);
                if (d < bd) { bd = d; buddy = &o; }
            }
            if (buddy && bd > 5.0f) aiMoveTo(e, buddy->pos, e.speed, dt, 3.5f);
        }
        return true;
    }
    // ------------------------------------------------------------------------------------------------ BOSS
    case ET_BOSS: {
        bool phase2 = e.health < e.maxHealth * 0.5f;
        const bool enraged = e.health < e.maxHealth * 0.25f;                   // last quarter: attacks come much faster
        const float pw = bossPower(e.bossTier);
        Vec3 chest = Vec3(c.ppos.x, c.ppos.y + c.chestH, c.ppos.z);
        c.allowFire = false;
        if (e.chargeT > 0.0f) {                                               // mid-charge: bulldozes along the locked line, one hit per charge
            e.chargeT -= dt;
            aiStep(e, e.chargeDir, e.speed * 3.4f, dt);
            if (!e.chargeHit && c.dist < 2.6f && std::fabs(c.ppos.y - e.pos.y) < 1.35f) {   // same storey only
                e.chargeHit = true;
                float dmg = BOSS_CHARGE_DMG * pw * difficultyDamage;
                if (c.localTarget) damagePlayer(dmg, e.pos);
                else if (net.active() && net.isHost()) net.damageClient(e.targetId, dmg, e.pos.x, e.pos.z);
                audio.playAt(SND_EXPLODE_TAIL, e.pos, cameraPos(), cameraRight(), 0.7f, 0.9f);
            }
            if (e.chargeT <= 0.0f) e.atkCd = rndRange(1.2f, 2.0f) / pw;
            return true;
        }                                                  // no plain bullets: only telegraphed attacks
        if (e.atkT > 0.0f) {
            float total = bossWindup(e.atkKind);
            e.atkT -= dt;
            e.tele = clampf(1.0f - e.atkT / total, 0.0f, 1.0f);
            if (e.atkT > 0.3f) e.atkAim = chest;
            c.lookAtTarget = true;
            if (e.atkT <= 0.0f) {
                e.tele = 0;
                Vec3 muzzle = enemyMuzzleWorld(e, gameTime);
                Vec3 aimDir = normalize(e.atkAim - muzzle);
                if (aiDebug) logLine("BOSS e%d attack %s at t=%.1f (dist %.1f)", e.netId, e.atkKind == 1 ? "ROCKET" : (e.atkKind == 3 ? "SLAM" : (e.atkKind == 4 ? "CHARGE" : "SHOTGUN BURST")), gameTime, c.dist);
                if (e.atkKind == 4) {
                    Vec3 cd = e.atkAim - e.pos; cd.y = 0;
                    e.chargeDir = length(cd) > 0.01f ? normalize(cd) : Vec3(0, 0, -1);
                    e.chargeT = BOSS_CHARGE_TIME; e.chargeHit = false;
                    audio.playAt(SND_BOSS_ROAR, e.pos + Vec3(0, 2.2f, 0), cameraPos(), cameraRight(), 0.8f, 1.1f);
                } else if (e.atkKind == 3) {
                    // ground slam: shockwave around the boss, hurts whoever is still close
                    float dmg = BOSS_SLAM_DMG * pw * difficultyDamage;
                    if (std::fabs(c.ppos.y - e.pos.y) > 1.6f) dmg = 0.0f;       // shockwave does not climb onto a roof / block
                    if (dmg <= 0.0f) {}
                    else if (c.localTarget && c.dist < BOSS_SLAM_RADIUS) damagePlayer(dmg * (1.0f - 0.6f * c.dist / BOSS_SLAM_RADIUS), e.pos);
                    else if (!c.localTarget && net.active() && net.isHost() && c.dist < BOSS_SLAM_RADIUS) net.damageClient(e.targetId, dmg * (1.0f - 0.6f * c.dist / BOSS_SLAM_RADIUS), e.pos.x, e.pos.z);
                    audio.playAt(SND_EXPLODE_TAIL, e.pos, cameraPos(), cameraRight(), 0.9f, 0.6f);
                    audio.playAt(SND_BOSS_ROAR, e.pos + Vec3(0, 2.2f, 0), cameraPos(), cameraRight(), 0.7f, 0.8f);
                } else if (e.atkKind == 1) {
                    const int salvo = 1 + std::min(e.bossTier, 2) + (phase2 ? 1 : 0);   // later bosses fire a fan of rockets
                    for (int k = 0; k < salvo; k++) {
                        Vec3 aim = e.atkAim + Vec3((float)k * 1.6f - (float)(salvo - 1) * 0.8f, 0, 0);
                        fireEnemyProj(muzzle, aim, 1, BOSS_ROCKET_DMG * pw * difficultyDamage, BOSS_ROCKET_SPEED * std::min(pw, 2.0f));
                    }
                    audio.playAt(SND_RIFLE, muzzle, cameraPos(), cameraRight(), 0.8f, 0.45f);
                    audio.playAt(SND_BOUNCE, muzzle, cameraPos(), cameraRight(), 0.4f, 0.7f);
                } else {
                    // shotgun burst: a cone of pellets along the (frozen) aim line
                    Vec3 r = normalize(cross(aimDir, Vec3(0, 1, 0)));
                    Vec3 u = cross(r, aimDir);
                    int hits = 0;
                    for (int i = 0; i < BOSS_PELLETS; i++) {
                        float a = rnd01() * 2.0f * PI, rad = std::sqrt(rnd01()) * deg2rad(6.5f);
                        Vec3 pd = normalize(aimDir + r * (std::cos(a) * rad) + u * (std::sin(a) * rad));
                        float wt = 0; Vec3 wn;
                        bool wh = rayWorld(muzzle, pd, 60.0f, wt, wn);
                        float maxT = wh ? wt : 60.0f;
                        Vec3 end = muzzle + pd * maxT;
                        if (c.localTarget) {
                            PlayerHit ph = rayPlayer(muzzle, pd, maxT);
                            if (ph.hit) { end = muzzle + pd * ph.t; hits++; }
                        } else if (net.active() && net.isHost()) {
                            Vec3 tp = c.ppos + Vec3(0, 1.0f, 0);
                            Vec3 to2 = tp - muzzle;
                            float along = dot(to2, pd);
                            if (along > 0.0f && along < maxT && length(to2 - pd * along) < 0.6f) hits++;
                        }
                        addTracer(muzzle, end, 0.02f);
                        if (wh && !(c.localTarget && hits)) addImpact(muzzle + pd * wt, wn, false);
                    }
                    if (hits > 0) {
                        float dmg = BOSS_PELLET_DMG * pw * (float)hits * difficultyDamage;
                        if (c.localTarget) damagePlayer(dmg, e.pos);
                        else if (net.active() && net.isHost()) net.damageClient(e.targetId, dmg, e.pos.x, e.pos.z);
                    }
                    addMuzzleFlash(muzzle, aimDir);
                    e.muzzleFlash = 0.12f;
                    audio.playAt(SND_RIFLE, muzzle, cameraPos(), cameraRight(), 1.0f, 0.55f);
                    audio.playAt(SND_EXPLODE_TAIL, muzzle, cameraPos(), cameraRight(), 0.35f, 1.3f);
                }
                e.atkCd = (phase2 ? rndRange(1.6f, 2.6f) : rndRange(2.8f, 4.2f)) / pw * (enraged ? 0.6f : 1.0f);
                if (gameMode == MODE_ZOMBIE && phase2 && e.bossSummonCd <= 0.0f) {   // new: calls an escort of zombies once hurt
                    e.bossSummonCd = 18.0f;
                    int n = 3 + e.bossTier * 2;
                    for (int i = 0; i < n; i++) queueZombie(i % 3 == 2 ? ZK_RUNNER : ZK_SHAMBLER, ringPoint(e.pos, 3.0f, 6.0f), (float)i * 0.2f);
                    addFeed(std::string(bossName) + " SUMMONS REINFORCEMENTS", Vec3(1.0f, 0.35f, 0.25f));
                }
            }
            return true;                                                      // plants its feet while charging an attack
        }
        e.tele = 0;
        e.bossSummonCd -= dt;
        if (c.los && c.canAct && e.atkCd <= 0.0f && c.dist < td.range) {
            e.atkKind = c.dist > 13.0f ? 1 : (c.dist < 4.5f ? 3 : 2);
            if (c.dist > 6.0f && c.dist < 18.0f && (e.bossTier > 0 || phase2) && rnd01() < 0.35f) e.atkKind = 4;   // charge: later bosses rush you
            e.atkT = bossWindup(e.atkKind);
            e.atkAim = chest;
            if (e.atkKind == 1 && rnd01() < 0.5f) audio.playAt(SND_BOSS_ROAR, e.pos + Vec3(0, 2.2f, 0), cameraPos(), cameraRight(), 0.6f, 1.0f + 0.15f * rnd01());
            return true;
        }
        return false;                                                         // otherwise advances / strafes with the normal states
    }
    default:
        return false;
    }
}

void Game::enemyTypeShoot(Enemy& e) { (void)e; }    // (the sniper / boss shots are fired from enemyTypeThink)

// =====================================================================================================================
// projectiles, acid pools, power-ups, boss tracking
// =====================================================================================================================
void Game::fireEnemyProj(const Vec3& from, const Vec3& to, int kind, float dmg, float speed) {
    EnemyProj p;
    p.pos = from;
    p.kind = kind;
    p.dmg = dmg;
    p.life = 8.0f;
    Vec3 d = to - from;
    float dist = std::max(0.5f, length(d));
    if (kind == 0 || kind == 2) {            // acid glob / flung zombie: ballistic arc that lands on the target point
        float T = clampf(dist / speed, 0.45f, 1.7f);
        p.vel = d / T + Vec3(0, 0.5f * 14.0f * T, 0);
    } else {                    // rocket / tendril: straight, a touch of drop (none for the tendril)
        p.vel = d / dist * speed;
    }
    if (kind == 3) p.life = 1.5f;     // anchor tendril: short-lived straight shot
    p.id = nextProjId;                // LAN replication id (acid / rockets are mirrored to clients)
    nextProjId = nextProjId >= 60000 ? 1 : nextProjId + 1;
    eProjs.push_back(p);
}

bool Game::powerupActive(int type) const {
    for (auto& a : activePowerups) if (a.type == type && a.t > 0.0f) return true;
    return false;
}

static std::vector<int> s_sentDrops;       // host: drop ids the clients currently know about (diffed to send removals)

void Game::spawnPowerup(const Vec3& pos, int type) {
    if (powerupDrops.size() >= 8) powerupDrops.erase(powerupDrops.begin());      // cap 8 (oldest goes; its removal is diffed to clients)
    PowerupDrop d;
    for (int tries = 0; tries < 256; tries++) {                                    // host-assigned id 1..255, unused
        int cand = nextDropId;
        nextDropId = nextDropId >= 255 ? 1 : nextDropId + 1;
        bool used = false;
        for (auto& o : powerupDrops) if (o.id == cand) used = true;
        if (!used) { d.id = cand; break; }
    }
    d.pos = Vec3(pos.x, pos.y + 0.9f, pos.z);
    d.type = clampInt(type, 0, PU_COUNT - 1);
    d.life = PU_LIFE;
    d.phase = rnd01() * 6.28f;
    powerupDrops.push_back(d);
    if (net.active() && net.isHost()) {
        NetDrop nd; nd.id = d.id; nd.type = d.type; nd.x = d.pos.x; nd.y = d.pos.y; nd.z = d.pos.z; nd.life = (int)(d.life * 10.0f);
        net.sendDrop(nd);
        if (std::find(s_sentDrops.begin(), s_sentDrops.end(), d.id) == s_sentDrops.end()) s_sentDrops.push_back(d.id);
    }
    audio.playAt(SND_POWERUP, pos, cameraPos(), cameraRight(), 0.35f, 1.6f);
}

void Game::updateSpecials(float dt) {
    parseDebugEnv(this, dbgEnemyType, dbgMixWave);
    s_puBannerT = std::max(0.0f, s_puBannerT - dt);
    {   // MW4_UPGRADED=1: start with the weapon upgrade (screenshots)
        static bool envDone = false;
        if (!envDone) { envDone = true; if (gameMode!=MODE_EXTRACTION && getenv("MW4_UPGRADED")) gunsUpgraded = true; }
    }
    if ((gameMode == MODE_ZOMBIE || gameMode == MODE_SURVIVAL) &&
        gunUpgradeTier < GUN_TIER_CAP && score + gunScoreCarry >= zbal::tierScore(gunUpgradeTier + 1, difficultyTierPace)) {   // 4000 * n^1.35 of the run total: +5 % of the base gun damage each tier (capped)
        while (gunUpgradeTier < GUN_TIER_CAP && score + gunScoreCarry >= zbal::tierScore(gunUpgradeTier + 1, difficultyTierPace)) gunUpgradeTier++;
        gunsUpgraded = true;
        const float mul = zbal::tierDamageMul(gunUpgradeTier);
        char ub[96];
        snprintf(ub, sizeof ub, "WEAPONS UPGRADED  +%d%% DAMAGE", (int)std::lround((mul - 1.0f) * 100.0f));
        s_puBannerT = 3.2f; s_puBannerText = ub;
        addFeed(std::string(ub) + " (TIER " + std::to_string(gunUpgradeTier) + ")", Vec3(1.0f, 0.82f, 0.3f));
        audio.play(SND_POWERUP, 0.9f);                                          // chime + gold flash so the upgrade cannot be missed
        { LightFx lf; lf.pos = player.pos + Vec3(0, 2.0f, 0); lf.color = Vec3(1.0f, 0.82f, 0.3f); lf.radius = 18.0f; lf.t = lf.maxT = 0.8f; lightFx.push_back(lf); }
        player.shake = std::min(1.0f, player.shake + 0.35f);
        audio.play(SND_POWERUP, 0.9f);
    }
    if (state == ST_PLAY) spawnShield = std::max(0.0f, spawnShield - dt);
    updatePlayerRoot(dt);                       // anchor root countdown / early break / grace (zombie_ext.cpp)
    const bool authority = !(net.active() && !net.isHost());

    // ---- boss tracking (also on LAN clients: the boss is a replicated enemy of type ET_BOSS)
    {
        const Enemy* boss = nullptr;
        for (auto& e : enemies) if (e.alive && !e.zombie && e.type == ET_BOSS) { boss = &e; break; }
        if (boss) {
            bossHp = std::max(0.0f, boss->health);
            bossMaxHp = std::max(bossMaxHp, boss->maxHealth);
            if (bossName.empty()) bossName = BOSS_NAMES[(boss->netId / 7) % 5];
        } else {
            bossHp = 0;
            bossMaxHp = 0;
        }
    }

    // ---- enemy projectiles (host / offline only: clients do not see them, damage still reaches them through damageClient)
    if (!authority) {                                   // LAN client: integrate the mirrored snapshot (visual only, no damage)
        for (auto& p : eProjs) {
            p.life -= dt;
            if (p.kind == 0) p.vel.y -= 14.0f * dt; else if (p.kind >= 4) p.vel.y -= 15.0f * dt; else p.vel.y -= 1.5f * dt;
            p.pos += p.vel * dt;
            if (p.kind >= 4) {}   // soldier grenade mirror: no trail
            else if (p.kind == 1) {
                Particle sp;
                sp.pos = p.pos; sp.vel = Vec3(rndRange(-0.2f, 0.2f), rndRange(0.0f, 0.3f), rndRange(-0.2f, 0.2f));
                sp.color = Vec3(0.6f, 0.55f, 0.5f); sp.life = sp.maxLife = rndRange(0.4f, 0.8f);
                sp.size0 = 0.12f; sp.size1 = 0.45f; sp.alpha = 0.4f; sp.additive = 0;
                fx.ps.push_back(sp);
            } else if (rnd01() < 0.6f) {
                Particle sp;
                sp.pos = p.pos; sp.vel = Vec3(rndRange(-0.4f, 0.4f), rndRange(-0.2f, 0.4f), rndRange(-0.4f, 0.4f));
                sp.color = Vec3(0.4f, 1.0f, 0.15f); sp.life = sp.maxLife = rndRange(0.25f, 0.5f);
                sp.size0 = 0.07f; sp.size1 = 0.02f; sp.alpha = 0.9f; sp.additive = 1; sp.gravity = 4.0f;
                fx.ps.push_back(sp);
            }
        }
    }
    for (auto& p : eProjs) {
        if (!authority) break;
        Vec3 prev = p.pos;
        p.life -= dt;
        if (p.kind == 0 || p.kind == 2) p.vel.y -= 14.0f * dt;
        else if (p.kind != 3) p.vel.y -= 1.5f * dt;      // the tendril flies dead straight
        p.pos += p.vel * dt;
        Vec3 d = p.pos - prev;
        float len = length(d);
        bool hit = false;
        bool hitPlayer = false;
        Vec3 at = p.pos;
        Vec3 n(0, 1, 0);
        if (len > 1e-5f) {
            float tHit = 0;
            if (rayWorld(prev, d / len, len + 0.05f, tHit, n)) { hit = true; at = prev + (d / len) * std::max(0.0f, tHit - 0.05f); }
        }
        float gy = groundHeightAt(p.pos.x, p.pos.z, 0.1f, p.pos.y + 0.6f, 1.5f);
        if (!hit && p.pos.y < gy + 0.08f) { hit = true; at = Vec3(p.pos.x, gy + 0.05f, p.pos.z); n = Vec3(0, 1, 0); }
        if (!hit && state == ST_PLAY) {                                      // direct hit on the player's body
            Vec3 body = player.pos + Vec3(0, 0.95f * (player.crouched ? 0.7f : 1.0f), 0);
            Vec3 ab = p.pos - prev;
            float t = len > 1e-5f ? clampf(dot(body - prev, ab) / dot(ab, ab), 0.0f, 1.0f) : 0.0f;
            float rad = (p.kind == 1 || p.kind == 3) ? 0.75f : (p.kind == 2 ? 1.2f : 0.60f);
            if (length(prev + ab * t - body) < rad) { hit = true; hitPlayer = true; at = prev + ab * t; }
        }
        if (p.kind == 1) {                                                   // rocket smoke trail
            Particle sp;
            sp.pos = p.pos; sp.vel = Vec3(rndRange(-0.2f, 0.2f), rndRange(0.0f, 0.3f), rndRange(-0.2f, 0.2f));
            sp.color = Vec3(0.6f, 0.55f, 0.5f); sp.life = sp.maxLife = rndRange(0.4f, 0.8f);
            sp.size0 = 0.12f; sp.size1 = 0.45f; sp.alpha = 0.4f; sp.additive = 0;
            fx.ps.push_back(sp);
            Particle fp;
            fp.pos = p.pos; fp.vel = Vec3(0, 0, 0); fp.color = Vec3(1.0f, 0.55f, 0.15f);
            fp.life = fp.maxLife = 0.12f; fp.size0 = 0.22f; fp.size1 = 0.05f; fp.alpha = 0.9f; fp.additive = 1;
            fx.ps.push_back(fp);
        } else if (p.kind == 3) {                                            // tendril: violet wisp
            if (rnd01() < 0.5f) {
                Particle sp;
                sp.pos = p.pos; sp.vel = Vec3(rndRange(-0.3f, 0.3f), rndRange(-0.1f, 0.3f), rndRange(-0.3f, 0.3f));
                sp.color = Vec3(0.7f, 0.35f, 1.3f); sp.life = sp.maxLife = rndRange(0.15f, 0.3f);
                sp.size0 = 0.08f; sp.size1 = 0.01f; sp.alpha = 0.85f; sp.additive = 1;
                fx.ps.push_back(sp);
            }
        } else if (p.kind == 0 && rnd01() < 0.6f) {                          // acid drips
            Particle sp;
            sp.pos = p.pos; sp.vel = Vec3(rndRange(-0.4f, 0.4f), rndRange(-0.2f, 0.4f), rndRange(-0.4f, 0.4f));
            sp.color = Vec3(0.4f, 1.0f, 0.15f); sp.life = sp.maxLife = rndRange(0.25f, 0.5f);
            sp.size0 = 0.07f; sp.size1 = 0.02f; sp.alpha = 0.9f; sp.additive = 1; sp.gravity = 4.0f;
            fx.ps.push_back(sp);
        }
        if (hit || p.life <= 0.0f) {
            p.life = 0;
            if (p.kind == 1) {
                enemyExplosion(at, BOSS_ROCKET_RADIUS, p.dmg, false);
            } else if (p.kind == 3) {
                // tendril: a body hit roots the player (unless already rooted / in the grace period), a world hit only puffs
                if (hitPlayer && state == ST_PLAY) {
                    const Enemy* src = nullptr;
                    for (auto& e : enemies) if (e.alive && e.netId == p.src) { src = &e; break; }
                    if (src && player.rootT <= 0.0f && player.rootImmuneT <= 0.0f) {
                        player.rootT = ANCHOR_ROOT_TIME;
                        player.rootSrc = p.src;
                        player.rootAnchorHp0 = src->health;
                    }
                    damagePlayer(p.dmg, at);        // immune / anchor gone: damage only; a lethal hit clears the root again
                }
                for (int i = 0; i < 8; i++) {
                    Particle sp;
                    sp.pos = at;
                    sp.vel = Vec3(rndRange(-2.0f, 2.0f), rndRange(0.4f, 2.6f), rndRange(-2.0f, 2.0f));
                    sp.color = Vec3(0.6f, 0.15f, 1.2f); sp.life = sp.maxLife = rndRange(0.25f, 0.5f);
                    sp.size0 = 0.08f; sp.size1 = 0.01f; sp.alpha = 0.9f; sp.additive = 1; sp.gravity = 3.0f;
                    fx.ps.push_back(sp);
                }
                audio.playAt(SND_BOUNCE, at, cameraPos(), cameraRight(), 0.35f, 0.55f);
            } else if (p.kind == 2) {
                // flung zombie: a heavy thud, dust, and a small shove if it lands on you
                Vec3 body = player.pos + Vec3(0, 0.95f, 0);
                if (state == ST_PLAY && length(at - body) < 1.2f) {
                    damagePlayer(p.dmg, at);
                    Vec3 shove = p.vel;
                    shove.y = 0;
                    float sl = length(shove);
                    if (sl > 0.001f) player.vel += shove / sl * 5.0f;
                    player.vel.y += 2.0f;
                }
                audio.playAt(SND_BOUNCE, at, cameraPos(), cameraRight(), 0.7f, 0.55f);
                for (int i = 0; i < 12; i++) {
                    Particle sp;
                    sp.pos = at;
                    sp.vel = Vec3(rndRange(-2.5f, 2.5f), rndRange(0.5f, 3.0f), rndRange(-2.5f, 2.5f));
                    sp.color = Vec3(0.42f, 0.38f, 0.30f); sp.life = sp.maxLife = rndRange(0.3f, 0.6f);
                    sp.size0 = 0.10f; sp.size1 = 0.03f; sp.alpha = 0.7f; sp.additive = 0;
                    fx.ps.push_back(sp);
                }
            } else {
                // acid splash: direct damage within 1.6 m + a pool that keeps burning
                float pd = length(Vec3(player.pos.x, player.pos.y + 0.5f, player.pos.z) - at);
                if (pd < 1.7f && state == ST_PLAY) damagePlayer(p.dmg * (1.0f - pd / 2.4f), at);
                if (net.active() && net.isHost())
                    for (auto& np : net.players()) {
                        if (np.local || !np.alive) continue;
                        if (length(Vec3(np.x, np.y + 0.5f, np.z) - at) < 1.7f) net.damageClient(np.id, p.dmg * 0.7f, at.x, at.z);
                    }
                AcidPool ap;
                ap.pos = at;
                ap.life = 4.5f;
                ap.radius = 1.5f;
                acidPools.push_back(ap);
                audio.playAt(SND_BOUNCE, at, cameraPos(), cameraRight(), 0.4f, 0.6f);
                for (int i = 0; i < 14; i++) {
                    Particle sp;
                    sp.pos = at + Vec3(0, 0.1f, 0);
                    sp.vel = Vec3(rndRange(-3, 3), rndRange(1.5f, 4.5f), rndRange(-3, 3));
                    sp.color = Vec3(0.4f, 1.0f, 0.15f); sp.life = sp.maxLife = rndRange(0.3f, 0.7f);
                    sp.size0 = 0.09f; sp.size1 = 0.03f; sp.alpha = 0.9f; sp.additive = 1; sp.gravity = 9.0f;
                    fx.ps.push_back(sp);
                }
            }
        }
    }
    eProjs.erase(std::remove_if(eProjs.begin(), eProjs.end(), [](const EnemyProj& p) { return p.life <= 0.0f; }), eProjs.end());

    // ---- acid pools: damage over time to whoever stands in them (one shared tick, so overlapping pools do not drain it faster)
    acidTickT -= dt;
    bool inPool = false;
    for (auto& a : acidPools) {
        a.life -= dt;
        if (state == ST_PLAY && player.health > 0.0f) {
            float dx = player.pos.x - a.pos.x, dz = player.pos.z - a.pos.z;
            if (dx * dx + dz * dz < a.radius * a.radius && std::fabs(player.pos.y - a.pos.y) < 1.3f) {
                inPool = true;
                if (acidTickT <= 0.0f) { acidTickT = 0.5f; damagePlayer(3.6f * difficultyDamage, a.pos); }
            }
        }
        if (rnd01() < dt * 6.0f) {
            Particle sp;
            sp.pos = a.pos + Vec3(rndRange(-a.radius, a.radius) * 0.7f, 0.05f, rndRange(-a.radius, a.radius) * 0.7f);
            sp.vel = Vec3(0, rndRange(0.3f, 0.8f), 0);
            sp.color = Vec3(0.45f, 1.0f, 0.2f); sp.life = sp.maxLife = rndRange(0.4f, 0.8f);
            sp.size0 = 0.08f; sp.size1 = 0.16f; sp.alpha = 0.45f; sp.additive = 1;
            fx.ps.push_back(sp);
        }
    }
    if (!inPool) acidTickT = 0.0f;
    acidPools.erase(std::remove_if(acidPools.begin(), acidPools.end(), [](const AcidPool& a) { return a.life <= 0.0f; }), acidPools.end());

    // ---- power-ups (zombie mode drops). Host / offline decide pickups; LAN clients only ask ("G") and wait for the host.
    puNetUpdate(dt);
    for (auto& d : powerupDrops) {
        d.life -= dt;
        d.phase += dt * 2.4f;
        d.reqT -= dt;
        if (state == ST_PLAY && player.health > 0.0f && d.life > 0.0f) {
            Vec3 pp = player.pos + Vec3(0, 0.9f, 0);
            if (length(pp - d.pos) < 1.7f) {
                if (authority) puHostPickup(d.id, pp, net.active() ? net.myId() : -1);
                else if (d.reqT <= 0.0f) { d.reqT = 0.4f; net.requestPickup(d.id); }
            }
        }
    }
    powerupDrops.erase(std::remove_if(powerupDrops.begin(), powerupDrops.end(), [](const PowerupDrop& d) { return d.life <= 0.0f; }), powerupDrops.end());
    for (auto& a : activePowerups) a.t -= dt;
    activePowerups.erase(std::remove_if(activePowerups.begin(), activePowerups.end(), [](const ActivePowerup& a) { return a.t <= 0.0f; }), activePowerups.end());
    (void)authority;
}

void enemyResetStatics() {     // new run: the power-up drop counter and the nuke guard must not carry over
    s_killsSincePU = 0;
    s_noPUDrop = false;
}

float Game::powerupDamageMul() const { return gameMode!=MODE_EXTRACTION && powerupActive(PU_DOUBLE_DAMAGE) ? 2.0f : 1.0f; }
float Game::zombieDmgMul() const {
    const float ramp = std::pow(1.05f, (float)std::min(std::max(0, wave - 1), 24)) * (1.0f + 0.01f * (float)std::max(0, wave - 25));   // +5 % a wave to wave 25 (~3.2x), then +1 % a wave
    return difficultyDamage * (gameMode == MODE_ZOMBIE && waveScaling ? ramp : 1.0f);
}
float Game::gunDamageMul() const {
    if(gameMode==MODE_EXTRACTION) return 1.0f;
    const bool waveMode = gameMode == MODE_ZOMBIE || gameMode == MODE_SURVIVAL;
    const float scoreMul = waveMode ? zbal::tierDamageMul(gunUpgradeTier) : 1.0f;                // +5 % of base per score tier, capped
    const int scaleWave = gameMode == MODE_SURVIVAL ? std::max(wave - 10, 0) + 1 : wave;          // survival soldiers only start scaling after wave 10 (game_ai.cpp)
    const float waveMul = waveMode && waveScaling ? zbal::gunWaveScale(scaleWave) : 1.0f;          // S(w) / D(w): tracks the enemy health curve
    return scoreMul * waveMul * difficultyGun * powerupDamageMul() * upgDamageMul(curWeapon);
}

bool Game::puHostPickup(int dropId, const Vec3& pickerPos, int pickerId) {
    for (auto& d : powerupDrops) {
        if (d.id != dropId || d.life <= 0.0f) continue;
        if (length(pickerPos - d.pos) > 2.2f) return false;              // validated against the picker's (replicated) position
        d.life = 0;
        int type = d.type;
        if (net.active() && net.isHost()) {
            NetDrop nd; nd.id = d.id; nd.type = type; nd.x = d.pos.x; nd.y = d.pos.y; nd.z = d.pos.z; nd.life = NET_DROP_PICKED; nd.picker = pickerId;
            net.sendDrop(nd);
            s_sentDrops.erase(std::remove(s_sentDrops.begin(), s_sentDrops.end(), d.id), s_sentDrops.end());
        }
        activatePowerupImpl(type, pickerId, false);                      // timers (whole team), max ammo, nuke: host only
        puSendT = 0.0f;                                                  // push the new active list right now (activate -> damage ordering)
        return true;
    }
    return false;
}

void Game::puNetUpdate(float dt) {
    if (!net.active()) { s_sentDrops.clear(); return; }
    if (net.isHost()) {
        // pickup requests from clients
        for (auto& rq : net.evPickups) {
            NetPlayer* np = net.findById(rq.player);
            if (!np || !np->alive) continue;
            puHostPickup(rq.drop, Vec3(np->x, np->y + 0.9f, np->z), rq.player);
        }
        net.evPickups.clear();
        // drop removals (expired, evicted, run reset) + a periodic refresh of the live list (UDP loss / late joiners)
        for (size_t i = 0; i < s_sentDrops.size();) {
            bool alive = false;
            for (auto& d : powerupDrops) if (d.id == s_sentDrops[i] && d.life > 0.0f) alive = true;
            if (!alive) {
                NetDrop nd; nd.id = s_sentDrops[i]; nd.life = 0;
                net.sendDrop(nd);
                s_sentDrops.erase(s_sentDrops.begin() + i);
            } else i++;
        }
        puDropT -= dt;
        if (puDropT <= 0.0f) {
            puDropT = 1.0f;
            for (auto& d : powerupDrops) {
                if (d.life <= 0.0f) continue;
                NetDrop nd; nd.id = d.id; nd.type = d.type; nd.x = d.pos.x; nd.y = d.pos.y; nd.z = d.pos.z; nd.life = std::max(1, (int)(d.life * 10.0f));
                net.sendDrop(nd);
                if (std::find(s_sentDrops.begin(), s_sentDrops.end(), d.id) == s_sentDrops.end()) s_sentDrops.push_back(d.id);
            }
        }
        // active list: on change (puSendT forced to 0) and every 0.5 s
        puSendT -= dt;
        if (puSendT <= 0.0f) {
            puSendT = 0.5f;
            net.sendPowerups(puBuildList());
        }
        // acid globs / rockets, 10 Hz (and one empty snapshot when the last one lands)
        projSendT -= dt;
        if (projSendT <= 0.0f) {
            projSendT = 0.1f;
            static bool lastNonEmpty = false;
            std::vector<NetProj> v;
            for (auto& p : eProjs) {
                if ((p.kind != 0 && p.kind != 1) || p.life <= 0.0f || (int)v.size() >= NET_MAX_PROJ) continue;
                NetProj q; q.id = p.id; q.kind = p.kind; q.x = p.pos.x; q.y = p.pos.y; q.z = p.pos.z; q.vx = p.vel.x; q.vy = p.vel.y; q.vz = p.vel.z;
                v.push_back(q);
            }
            { extern int enemyGrenadeSnapshot(const Game&, std::vector<NetProj>&, int); enemyGrenadeSnapshot(*this, v, NET_MAX_PROJ); }   // soldier grenades (kind 4 + type)
            // the empty "last one landed" snapshot is repeated 3x: if it were the one packet lost, the client kept a phantom projectile
            static int emptyLeft = 0;
            if (!v.empty()) emptyLeft = 3;
            if (!v.empty() || emptyLeft > 0) { net.sendProjs(v); if (v.empty()) emptyLeft--; }
            lastNonEmpty = !v.empty();
        }
        return;
    }
    // ---- client
    static std::vector<std::pair<int, float>> s_goneDrops;      // (drop id, gameTime it was removed): a late / reordered refresh must not bring it back
    for (size_t i = 0; i < s_goneDrops.size();) { if (gameTime - s_goneDrops[i].second > 4.0f || gameTime < s_goneDrops[i].second) s_goneDrops.erase(s_goneDrops.begin() + i); else i++; }
    for (auto& nd : net.evDrops) {
        if (nd.life > 0 && nd.life != NET_DROP_PICKED) {
            bool gone = false;
            for (auto& g : s_goneDrops) if (g.first == nd.id) gone = true;
            if (gone) continue;
        } else {
            s_goneDrops.emplace_back(nd.id, gameTime);
        }
        size_t idx = powerupDrops.size();
        for (size_t i = 0; i < powerupDrops.size(); i++) if (powerupDrops[i].id == nd.id) { idx = i; break; }
        if (nd.life == NET_DROP_PICKED) {
            if (idx < powerupDrops.size()) powerupDrops[idx].life = 0;
            activatePowerupImpl(clampInt(nd.type, 0, PU_COUNT - 1), nd.picker, true);
        } else if (nd.life <= 0) {
            if (idx < powerupDrops.size()) powerupDrops[idx].life = 0;
        } else {
            if (idx == powerupDrops.size()) {
                if (powerupDrops.size() >= 8) powerupDrops.erase(powerupDrops.begin());
                PowerupDrop d; d.id = nd.id; d.phase = rnd01() * 6.28f;
                powerupDrops.push_back(d);
                idx = powerupDrops.size() - 1;
                audio.playAt(SND_POWERUP, Vec3(nd.x, nd.y, nd.z), cameraPos(), cameraRight(), 0.35f, 1.6f);
            }
            PowerupDrop& d = powerupDrops[idx];
            d.type = clampInt(nd.type, 0, PU_COUNT - 1);
            d.pos = Vec3(nd.x, nd.y, nd.z);
            d.life = (float)nd.life / 10.0f;
        }
    }
    net.evDrops.clear();
    if (net.repPUFresh) {                                       // the host's list is the truth for timers
        net.repPUFresh = false;
        puApplyList(net.repPU);
    }
    if (net.repProjsFresh) { net.repProjsFresh = false; projNetApply(); }
}

std::vector<NetPU> Game::puBuildList() const {
    std::vector<NetPU> v;
    for (auto& a : activePowerups) if (a.t > 0.0f) { NetPU u; u.type = a.type; u.t = (int)std::ceil(a.t * 10.0f); u.max = (int)std::ceil(a.maxT * 10.0f); v.push_back(u); }
    return v;
}

void Game::puApplyList(const std::vector<NetPU>& v) {
    activePowerups.clear();
    for (auto& u : v) {
        if (u.type < 0 || u.type >= PU_COUNT || u.t <= 0) continue;
        ActivePowerup a; a.type = u.type; a.t = (float)u.t / 10.0f; a.maxT = std::max(a.t, (float)u.max / 10.0f);
        activePowerups.push_back(a);
    }
}

void Game::projNetApply() {
    auto& snap = net.repProjs;
    for (auto& q : snap) {
        EnemyProj* p = nullptr;
        for (auto& e : eProjs) if (e.id == q.id) { p = &e; break; }
        if (!p) {
            EnemyProj e; e.id = q.id; e.kind = q.kind; e.life = 2.0f;
            eProjs.push_back(e);
            p = &eProjs.back();
        }
        p->pos = Vec3(q.x, q.y, q.z);
        p->vel = Vec3(q.vx, q.vy, q.vz);
        p->life = 2.0f;                              // refreshed at 10 Hz: silence for 2 s means it is gone (no phantom globs)
    }
    for (auto& e : eProjs) {                         // gone from the snapshot = it landed on the host
        if (e.life <= 0.0f) continue;
        bool in = false;
        for (auto& q : snap) if (q.id == e.id) { in = true; break; }
        if (!in) { projImpactFx(e); e.life = 0.0f; }
    }
}

void Game::projImpactFx(const EnemyProj& p) {
    Vec3 at = p.pos;
    if (p.kind >= 4) { extern void enemyGrenadeImpactFx(Game&, const EnemyProj&); enemyGrenadeImpactFx(*this, p); return; }   // soldier grenade went off on the host
    if (p.kind == 1) {
        audio.playAt(SND_EXPLOSION, at, cameraPos(), cameraRight(), 0.8f, 1.0f);
        for (int i = 0; i < 24; i++) {
            Particle sp;
            sp.pos = at + Vec3(rndRange(-0.5f, 0.5f), rndRange(0.0f, 0.8f), rndRange(-0.5f, 0.5f));
            sp.vel = Vec3(rndRange(-3, 3), rndRange(0, 4), rndRange(-3, 3));
            sp.color = Vec3(1.0f, 0.6f, 0.2f); sp.life = sp.maxLife = rndRange(0.4f, 0.9f);
            sp.size0 = rndRange(0.3f, 0.7f); sp.size1 = sp.size0 * 2.0f; sp.alpha = 0.7f; sp.additive = 1;
            fx.ps.push_back(sp);
        }
        LightFx lf; lf.pos = at + Vec3(0, 1, 0); lf.color = Vec3(1.0f, 0.7f, 0.35f); lf.radius = 14.0f; lf.t = lf.maxT = 0.35f;
        lightFx.push_back(lf);
        return;
    }
    AcidPool ap; ap.pos = at; ap.life = 4.5f; ap.radius = 1.5f;      // the host damages clients in the splash itself; the pool burns whoever stands in it
    acidPools.push_back(ap);
    audio.playAt(SND_BOUNCE, at, cameraPos(), cameraRight(), 0.4f, 0.6f);
    for (int i = 0; i < 14; i++) {
        Particle sp;
        sp.pos = at + Vec3(0, 0.1f, 0);
        sp.vel = Vec3(rndRange(-3, 3), rndRange(1.5f, 4.5f), rndRange(-3, 3));
        sp.color = Vec3(0.4f, 1.0f, 0.15f); sp.life = sp.maxLife = rndRange(0.3f, 0.7f);
        sp.size0 = 0.09f; sp.size1 = 0.03f; sp.alpha = 0.9f; sp.additive = 1; sp.gravity = 9.0f;
        fx.ps.push_back(sp);
    }
}

void Game::activatePowerupImpl(int type, int picker, bool remote) {
    if(gameMode==MODE_EXTRACTION) return;
    if (net.active() && !net.isHost()) remote = true;                    // only the host mutates the world / owns timers
    s_puBannerT = 2.8f;
    s_puBannerText = PU_NAMES[type];
    audio.play(SND_POWERUP, 0.9f);
    if (net.active()) {
        NetPlayer* np = picker >= 0 ? net.findById(picker) : nullptr;
        addFeed((np ? np->name : std::string("TEAM")) + " picked up " + PU_NAMES[type], PU_COL[type]);
    } else {
        addFeed(std::string("POWER-UP - ") + PU_NAMES[type], PU_COL[type]);
    }
    switch (type) {
    case PU_DOUBLE_POINTS:
    case PU_INSTA_KILL:
    case PU_DOUBLE_DAMAGE: {
        if (remote) break;                                               // timers arrive in the host's "Q" list
        float T = type == PU_DOUBLE_POINTS ? PU_DOUBLE_TIME : (type == PU_INSTA_KILL ? PU_INSTA_TIME : PU_DAMAGE_TIME);
        for (auto& a : activePowerups) if (a.type == type) { a.t = a.maxT = T; return; }
        ActivePowerup a; a.type = type; a.t = a.maxT = T;
        activePowerups.push_back(a);
        break;
    }
    case PU_MAX_AMMO:
        for (int i = 0; i < WEAPON_COUNT; i++) {
            weapons[i].reserve = upgMaxReserve(i);
            if (WEAPONS[i].magSize > 0 && !weapons[i].reloading) weapons[i].mag = upgMagSize(i);
        }
        grenades = std::max(grenades, 5);
        break;
    case PU_NUKE: {
        audio.play(SND_EXPLOSION, 1.0f);
        player.shake = std::min(1.2f, player.shake + 0.9f);
        s_noPUDrop = true;
        for (size_t i = 0; i < enemies.size() && !remote; i++) {          // enemies are host-simulated: clients only get the blast FX
            Enemy& e = enemies[i];
            if (!e.alive) continue;
            if (e.type == ET_BOSS && !e.zombie) {                              // a boss only loses a quarter
                damageEnemy(e, e.maxHealth * 0.25f, false, e.pos + Vec3(0, 1.4f, 0));
                continue;
            }
            e.exploded = e.exploded || (e.zombie && (e.zKind == ZK_EXPLODER || e.zKind == ZK_VOLATILE));   // no chain blasts from a nuke
            e.burstDead = e.burstDead || (e.zombie && e.zKind == ZK_HOST);      // a nuke leaves no crawlers behind
            e.armorMul = 1.0f;                                                  // body armor (tank 0.22) would shrug the lethal hit and leave it alive
            damageEnemy(e, e.health + 1.0f, false, e.pos + Vec3(0, 1.2f, 0));
        }
        s_noPUDrop = false;
        for (int i = 0; i < 40; i++) {                                          // white flash + shock
            Particle p;
            p.pos = player.pos + Vec3(rndRange(-6, 6), rndRange(0.5f, 5.0f), rndRange(-6, 6));
            p.vel = Vec3(rndRange(-2, 2), rndRange(0, 3), rndRange(-2, 2));
            p.color = Vec3(1.0f, 0.75f, 0.35f); p.life = p.maxLife = rndRange(0.5f, 1.2f);
            p.size0 = rndRange(1.0f, 2.0f); p.size1 = p.size0 * 2.2f; p.alpha = 0.7f; p.additive = 1;
            fx.ps.push_back(p);
        }
        LightFx lf; lf.pos = player.pos + Vec3(0, 3, 0); lf.color = Vec3(1.0f, 0.9f, 0.6f); lf.radius = 40.0f; lf.t = lf.maxT = 0.9f;
        lightFx.push_back(lf);
        break;
    }
    default: break;
    }
}

// =====================================================================================================================
// world drawing: lasers, projectiles, pools, power-up pickups
// =====================================================================================================================
static Mat4 alongDir(const Vec3& from, const Vec3& to, float thick, float lenScale = 1.0f) {
    Vec3 d = to - from;
    float len = length(d);
    if (len < 1e-4f) return Mat4::translation(from) * Mat4::scaling(Vec3(thick, thick, 0.01f));
    d = d / len;
    float yaw = std::atan2(-d.x, -d.z), pitch = std::asin(clampf(d.y, -1.0f, 1.0f));
    Vec3 mid = from + d * (len * 0.5f);
    return Mat4::translation(mid) * Mat4::rotationY(yaw) * Mat4::rotationX(pitch) * Mat4::scaling(Vec3(thick, thick, len * lenScale));
}

void Game::drawSpecialsWorld() {
    bool any = !eProjs.empty() || !acidPools.empty() || !powerupDrops.empty() || player.rootT > 0.0f;
    for (auto& e : enemies) if (e.alive && e.tele > 0.0f && (e.type == ET_SNIPER || e.type == ET_BOSS) && !e.zombie) { any = true; break; }
    if (!any) return;
    sceneShader.use();
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1i("uUseRough", 0);
    sceneShader.set1f("uDetail", 0.0f);

    // laser lines of telegraphed shots: thin red line from the barrel to the locked aim point (sniper), orange for the boss wind-up
    for (auto& e : enemies) {
        if (!e.alive || e.zombie || e.tele <= 0.0f || (e.type != ET_SNIPER && e.type != ET_BOSS)) continue;
        Vec3 muzzle = enemyMuzzleWorld(e, gameTime);
        Vec3 tgt = e.atkAim;
        if (net.active() && !net.isHost()) tgt = player.pos + Vec3(0, 1.3f, 0);     // clients do not know the aim point: line to yourself
        if (length2(tgt - muzzle) < 0.01f) continue;
        Vec3 dir = normalize(tgt - muzzle);
        float maxL = e.type == ET_SNIPER ? 130.0f : 70.0f, wt = 0;
        Vec3 wn;
        float L = rayWorld(muzzle, dir, maxL, wt, wn) ? wt : maxL;
        Vec3 end = muzzle + dir * L;
        float k = 0.35f + 0.65f * e.tele;
        Vec3 col = e.type == ET_SNIPER ? Vec3(4.0f, 0.12f, 0.08f) : Vec3(3.0f, 0.55f, 0.08f);
        float thick = e.type == ET_SNIPER ? 0.010f + 0.008f * e.tele : 0.025f + 0.035f * e.tele;
        sceneShader.setMat4("uModel", alongDir(muzzle, end, thick));
        sceneShader.set3f("uBaseColor", col * k);
        cubeMesh.draw();
        sceneShader.setMat4("uModel", Mat4::translation(end) * Mat4::scaling(Vec3(0.09f + 0.05f * e.tele)));    // dot where it lands
        sceneShader.set3f("uBaseColor", col * (0.7f + 0.8f * e.tele));
        sphereMesh.draw();
    }
    // boss floor telegraphs: GROUND SLAM = circle on the floor (outline at the full radius, a second ring fills outwards as the wind-up runs), CHARGE = a lane
    for (auto& e : enemies) {
        if (!e.alive || e.zombie || e.type != ET_BOSS || e.tele <= 0.0f || (e.atkKind != 3 && e.atkKind != 4)) continue;
        const float fy = e.pos.y + 0.07f;
        const float pulse = 0.75f + 0.25f * std::sin(gameTime * 18.0f);
        if (e.atkKind == 3) {
            const int N = 40;
            for (int ring = 0; ring < 2; ring++) {
                float R = ring == 0 ? BOSS_SLAM_RADIUS : BOSS_SLAM_RADIUS * e.tele;
                Vec3 col = ring == 0 ? Vec3(2.4f, 0.35f, 0.06f) * (0.45f + 0.5f * e.tele) : Vec3(3.4f, 0.9f, 0.1f) * pulse;
                for (int i = 0; i < N; i++) {
                    float a0 = (float)i / N * 2.0f * PI, a1 = (float)(i + 1) / N * 2.0f * PI;
                    Vec3 p0 = e.pos + Vec3(std::cos(a0) * R, 0, std::sin(a0) * R), p1 = e.pos + Vec3(std::cos(a1) * R, 0, std::sin(a1) * R);
                    p0.y = p1.y = fy;
                    sceneShader.setMat4("uModel", alongDir(p0, p1, ring == 0 ? 0.10f : 0.07f));
                    sceneShader.set3f("uBaseColor", col);
                    cubeMesh.draw();
                }
            }
        } else {
            Vec3 aim = (net.active() && !net.isHost()) ? player.pos : e.atkAim;
            Vec3 d = aim - e.pos; d.y = 0;
            if (length2(d) < 0.01f) continue;
            d = normalize(d);
            Vec3 side(-d.z, 0, d.x);
            const float laneL = 12.0f, hw = zbal::CHARGE_LANE_W * 0.5f;
            Vec3 col = Vec3(3.2f, 0.2f, 0.08f) * (0.35f + 0.6f * e.tele) * pulse;
            for (int s = -1; s <= 1; s += 2) {
                Vec3 a = e.pos + side * (hw * s), b = a + d * laneL; a.y = b.y = fy;
                sceneShader.setMat4("uModel", alongDir(a, b, 0.08f));
                sceneShader.set3f("uBaseColor", col);
                cubeMesh.draw();
            }
            Vec3 a = e.pos + d * (laneL * e.tele) - side * hw, b = a + side * (hw * 2.0f); a.y = b.y = fy;     // crossbar sweeping down the lane
            sceneShader.setMat4("uModel", alongDir(a, b, 0.08f));
            sceneShader.set3f("uBaseColor", col);
            cubeMesh.draw();
        }
    }
    for (auto& p : eProjs) {
        if (p.kind >= 4) {                                  // mirrored soldier grenade: frag olive, flash white, smoke grey
            sceneShader.setMat4("uModel", Mat4::translation(p.pos) * Mat4::scaling(Vec3(0.08f, 0.10f, 0.08f)));
            sceneShader.set3f("uBaseColor", p.kind == 4 ? Vec3(0.30f, 0.38f, 0.18f) : (p.kind == 5 ? Vec3(1.6f, 1.6f, 1.5f) : Vec3(0.55f, 0.57f, 0.58f)));
            sphereMesh.draw();
            continue;
        }
        Vec3 d = length2(p.vel) > 1e-6f ? normalize(p.vel) : Vec3(0, 0, -1);
        float yaw = std::atan2(-d.x, -d.z), pitch = std::asin(clampf(d.y, -1.0f, 1.0f));
        if (p.kind == 0) {
            sceneShader.setMat4("uModel", Mat4::translation(p.pos) * Mat4::rotationY(yaw) * Mat4::rotationX(pitch) * Mat4::scaling(Vec3(0.17f, 0.17f, 0.26f)));
            sceneShader.set3f("uBaseColor", Vec3(0.55f, 2.2f, 0.18f));
        } else if (p.kind == 3) {                       // anchor tendril: dark violet streak
            sceneShader.setMat4("uModel", Mat4::translation(p.pos) * Mat4::rotationY(yaw) * Mat4::rotationX(pitch) * Mat4::scaling(Vec3(0.12f, 0.12f, 0.5f)));
            sceneShader.set3f("uBaseColor", Vec3(0.6f, 0.15f, 1.2f));
        } else if (p.kind == 2) {                       // flung zombie: sack-shaped body + a small head
            Mat4 rot = Mat4::translation(p.pos) * Mat4::rotationY(yaw) * Mat4::rotationX(pitch);
            sceneShader.setMat4("uModel", rot * Mat4::scaling(Vec3(0.35f, 0.28f, 0.55f)));
            sceneShader.set3f("uBaseColor", Vec3(0.25f, 0.30f, 0.20f));
            sphereMesh.draw();
            sceneShader.setMat4("uModel", rot * Mat4::translation(Vec3(0, 0.10f, -0.28f)) * Mat4::scaling(Vec3(0.18f)));
            sceneShader.set3f("uBaseColor", Vec3(0.34f, 0.38f, 0.26f));
            sphereMesh.draw();
        } else {
            sceneShader.setMat4("uModel", Mat4::translation(p.pos) * Mat4::rotationY(yaw) * Mat4::rotationX(pitch) * Mat4::scaling(Vec3(0.16f, 0.16f, 0.55f)));
            sceneShader.set3f("uBaseColor", Vec3(2.6f, 1.2f, 0.35f));
        }
        sphereMesh.draw();
    }
    if (player.rootT > 0.0f) {                       // chain from the anchor's chest to the rooted player
        for (auto& e : enemies) {
            if (!e.alive || e.netId != player.rootSrc) continue;
            Vec3 a = e.pos + Vec3(0, 1.5f * e.scale, 0);
            Vec3 b = player.pos + Vec3(0, 1.2f, 0);
            if (length2(b - a) < 0.01f) break;
            sceneShader.setMat4("uModel", alongDir(a, b, 0.05f));
            sceneShader.set3f("uBaseColor", Vec3(0.5f, 0.1f, 1.0f) * (0.7f + 0.3f * std::sin(gameTime * 14.0f)));
            cubeMesh.draw();
            break;
        }
    }
    for (auto& a : acidPools) {
        float k = clampf(a.life / 1.2f, 0.0f, 1.0f);
        float pulse = 0.8f + 0.2f * std::sin(gameTime * 7.0f + a.pos.x);
        sceneShader.setMat4("uModel", Mat4::translation(a.pos + Vec3(0, 0.02f, 0)) * Mat4::scaling(Vec3(a.radius * 2.0f * (0.7f + 0.3f * k), 0.03f, a.radius * 2.0f * (0.7f + 0.3f * k))));
        sceneShader.set3f("uBaseColor", Vec3(0.30f, 1.25f, 0.10f) * (pulse * (0.4f + 0.6f * k)));
        cylMesh.draw();
    }
    for (auto& d : powerupDrops) {
        float fade = d.life < 6.0f ? (0.5f + 0.5f * std::sin(gameTime * 14.0f)) : 1.0f;     // blinks before it vanishes
        float bob = std::sin(d.phase) * 0.12f;
        Vec3 c = PU_COL[d.type] * (1.8f * fade);
        Vec3 p = d.pos + Vec3(0, bob, 0);
        Mat4 spin = Mat4::rotationY(d.phase * 0.8f);
        switch (d.type) {
        case PU_DOUBLE_POINTS:
            sceneShader.setMat4("uModel", Mat4::translation(p) * spin * Mat4::scaling(Vec3(0.34f, 0.34f, 0.12f)));
            sceneShader.set3f("uBaseColor", c); cubeMesh.draw();
            sceneShader.setMat4("uModel", Mat4::translation(p) * spin * Mat4::scaling(Vec3(0.16f, 0.10f, 0.16f)));
            sceneShader.set3f("uBaseColor", Vec3(0.05f, 0.04f, 0.0f)); cubeMesh.draw();
            break;
        case PU_NUKE:
            sceneShader.setMat4("uModel", Mat4::translation(p) * Mat4::scaling(Vec3(0.40f)));
            sceneShader.set3f("uBaseColor", c); sphereMesh.draw();
            sceneShader.setMat4("uModel", Mat4::translation(p) * spin * Mat4::scaling(Vec3(0.44f, 0.07f, 0.44f)));
            sceneShader.set3f("uBaseColor", Vec3(0.04f, 0.04f, 0.04f)); cubeMesh.draw();
            break;
        case PU_MAX_AMMO:
            sceneShader.setMat4("uModel", Mat4::translation(p) * spin * Mat4::scaling(Vec3(0.40f, 0.28f, 0.28f)));
            sceneShader.set3f("uBaseColor", c); cubeMesh.draw();
            sceneShader.setMat4("uModel", Mat4::translation(p) * spin * Mat4::scaling(Vec3(0.12f, 0.30f, 0.30f)));
            sceneShader.set3f("uBaseColor", Vec3(1.8f, 1.5f, 0.3f) * fade); cubeMesh.draw();
            break;
        case PU_DOUBLE_DAMAGE:
            sceneShader.setMat4("uModel", Mat4::translation(p) * spin * Mat4::scaling(Vec3(0.38f, 0.12f, 0.12f)));
            sceneShader.set3f("uBaseColor", c); cubeMesh.draw();
            sceneShader.setMat4("uModel", Mat4::translation(p) * spin * Mat4::scaling(Vec3(0.12f, 0.38f, 0.12f)));
            sceneShader.set3f("uBaseColor", c); cubeMesh.draw();
            break;
        default:
            sceneShader.setMat4("uModel", Mat4::translation(p) * spin * Mat4::scaling(Vec3(0.34f, 0.40f, 0.34f)));
            sceneShader.set3f("uBaseColor", c); sphereMesh.draw();
            sceneShader.setMat4("uModel", Mat4::translation(p + Vec3(0, 0.0f, 0)) * spin * Mat4::scaling(Vec3(0.40f, 0.05f, 0.05f)));
            sceneShader.set3f("uBaseColor", Vec3(0.05f, 0.02f, 0.02f)); cubeMesh.draw();
            break;
        }
        // light shaft so the drop can be seen across the map
        sceneShader.setMat4("uModel", Mat4::translation(d.pos + Vec3(0, 1.4f, 0)) * Mat4::scaling(Vec3(0.05f, 3.2f, 0.05f)));
        sceneShader.set3f("uBaseColor", PU_COL[d.type] * (1.1f * fade));
        cubeMesh.draw();
    }
}

// =====================================================================================================================
// HUD: boss bar (top centre) + power-up icons and timers (left). The HUD agent may replace either through bossHp / activePowerups.
// =====================================================================================================================
void Game::drawBossBar() {
    if (state != ST_PLAY && state != ST_DEAD) return;
    float W = (float)width, H = (float)height;
    const HudLayout HL = hudLayout(W, H);
    const float ui = HL.ui;
    if (bossMaxHp > 0.0f && bossHp > 0.0f) {
        const HudRect& BZ = HL[HE_BOSS];                // top-centre stack: below compass / status / objective
        float bw = BZ.w - 10.0f * ui, bh = 16.0f * ui;
        float x = BZ.x + 5.0f * ui, y = BZ.y + 28.0f * ui;
        float f = clampf(bossHp / bossMaxHp, 0.0f, 1.0f);
        hud.rect(BZ.x, BZ.y, BZ.w, BZ.h, Vec4(0.02f, 0.02f, 0.02f, 0.62f));
        hud.rect(BZ.x, BZ.y, BZ.w, 2 * ui, Vec4(0.95f, 0.22f, 0.12f, 0.9f));
        hud.centered(fontSmall, W * 0.5f, y - 25 * ui, 0.55f * ui, Vec4(1.0f, 0.78f, 0.62f, 1.0f), bossName.empty() ? std::string("BOSS") : bossName);
        hud.rect(x, y, bw, bh, Vec4(0.10f, 0.02f, 0.02f, 0.95f));
        float flash = 0.0f;
        for (auto& e : enemies) if (e.alive && !e.zombie && e.type == ET_BOSS) { flash = e.hitFlash > 0.0f ? 0.35f : 0.0f; break; }
        hud.rect(x, y, bw * f, bh, Vec4(0.80f + flash, 0.12f + flash, 0.08f + flash, 1.0f));
        hud.rect(x, y, bw * f, 4 * ui, Vec4(1.0f, 0.5f, 0.35f, 0.55f));
        hud.rect(x + bw * 0.5f - 1, y, 2, bh, Vec4(0, 0, 0, 0.6f));          // half-health marker (phase 2: faster attacks)
        char b[48];
        snprintf(b, sizeof(b), "%d", (int)std::ceil(bossHp));
        hud.centered(fontSmall, W * 0.5f, y + 1 * ui, 0.40f * ui, Vec4(1, 1, 1, 0.9f), b);
    }
    // active power-ups: icon, name and a shrinking timer bar
    // bottom-left zone above the vitals: rows stack upward from the vitals, newest at the top (max 5 rows)
    const HudRect& PZ = HL[HE_POWERUPS];
    int nPu = std::min(5, (int)activePowerups.size());
    float px = PZ.x, py = PZ.b() - 46.0f * ui * nPu + 6.0f * ui;
    if (wpnMenuOpen) nPu = 0;
    int puRow = 0;
    for (auto& a : activePowerups) {
        if (puRow++ >= nPu) break;
        Vec3 c = PU_COL[a.type];
        float f = clampf(a.t / std::max(0.01f, a.maxT), 0.0f, 1.0f);
        bool blink = a.t < 4.0f && std::fmod(gameTime * 6.0f, 1.0f) < 0.5f;
        hud.rect(px, py, 190 * ui, 40 * ui, Vec4(0.03f, 0.04f, 0.04f, 0.62f));
        hud.rect(px, py, 40 * ui, 40 * ui, Vec4(c.x, c.y, c.z, blink ? 0.35f : 0.9f));
        hud.centered(fontSmall, px + 20 * ui, py + 12 * ui, 0.50f * ui, Vec4(0.05f, 0.05f, 0.05f, 1), PU_SHORT[a.type]);
        hud.text(fontSmall, px + 48 * ui, py + 3 * ui, 0.46f * ui, Vec4(0.95f, 0.95f, 0.92f, 1), PU_NAMES[a.type]);
        if (net.active()) hud.text(fontSmall, px + 150 * ui, py + 4 * ui, 0.34f * ui, Vec4(1.0f, 0.82f, 0.30f, 0.95f), "TEAM");     // shared by the whole LAN team
        hud.rect(px + 48 * ui, py + 26 * ui, 134 * ui, 6 * ui, Vec4(0, 0, 0, 0.6f));
        hud.rect(px + 48 * ui, py + 26 * ui, 134 * ui * f, 6 * ui, Vec4(c.x, c.y, c.z, 0.95f));
        py += 46.0f * ui;
    }
    if (s_puBannerT > 0.0f) {
        float k = clampf(s_puBannerT / 0.5f, 0.0f, 1.0f);
        hud.centered(fontBig, W * 0.5f, HL[HE_BANNER].y + 2.0f * ui, 0.62f * ui, Vec4(1.0f, 0.88f, 0.35f, k), s_puBannerText);     // banner zone
    }
    if (player.rootT > 0.0f) {                       // anchor root: banner + shrinking timer bar (zombie_ext.cpp)
        float f = clampf(player.rootT / ANCHOR_ROOT_TIME, 0.0f, 1.0f);
        float bw = 300.0f * ui, bh = 8.0f * ui, bx = W * 0.5f - bw * 0.5f, by = HL[HE_PROMPT].y + 16.0f * ui;     // prompt zone under the crosshair
        hud.centered(fontSmall, W * 0.5f, HL[HE_PROMPT].y, 0.5f * ui, Vec4(0.80f, 0.55f, 1.0f, 1.0f), "ROOTED - SHOOT THE ANCHOR");
        hud.rect(bx - 2, by - 1, bw + 4, bh + 2, Vec4(0.03f, 0.02f, 0.05f, 0.65f));
        hud.rect(bx, by, bw * f, bh, Vec4(0.62f, 0.22f, 1.0f, 0.95f));
    }
    reviveDrawPrompt(W, HL[HE_PROMPT].y, ui);          // co-op revive prompt (revive.cpp)
    { extern void shopDrawPrompt(Game&, float, float, float); shopDrawPrompt(*this, W, HL[HE_PROMPT].y, ui); }   // zombie shop prompt (shop.cpp)
}

// =====================================================================================================================
// staging for screenshots: MW4_LINEUP="0,1,2,3,4,5,z3,z4,z5" puts one passive enemy per entry in a row in front of the camera
// (freecam) - soldier types by number, zombie kinds with a z prefix.
// =====================================================================================================================
void Game::enemyDebugLineup() {
    char buf[256] = {0};
    if (GetEnvironmentVariableA("MW4_GROUNDTEST", buf, sizeof(buf)) > 0) enemyPoseGroundTest();
    if (GetEnvironmentVariableA("MW4_LINEUP", buf, sizeof(buf)) == 0) return;
    // tokens: "3" soldier type 3, "z4" zombie kind 4; optional "@x:z[:yawDeg]" explicit position, trailing "k" = kill it right away (corpse test)
    struct Item { bool zombie = false; int op = -1; int kind = 0; bool at = false; float x = 0, z = 0, yaw = 0; bool kill = false, tele = false; int proj = -1; };
    std::vector<Item> items;
    for (char* tok = strtok(buf, ","); tok; tok = strtok(nullptr, ",")) {
        Item it;
        char* p = tok;
        if (*p == 'z' || *p == 'Z') { it.zombie = true; p++; }
        if (*p == 'o') { it.op = clampInt(atoi(p + 1), 0, SKIN_COUNT - 1); p++; }
        it.kind = atoi(p);
        char* a = strchr(p, '@');
        if (a) {
            it.at = true;
            float yawDeg = 0;
            int n = sscanf(a + 1, "%f:%f:%f", &it.x, &it.z, &yawDeg);
            if (n >= 3) it.yaw = deg2rad(yawDeg);
        }
        if (tok[strlen(tok) - 1] == 'k') it.kill = true;
        if (tok[strlen(tok) - 1] == 'a') it.proj = 0;           // fires a slow acid glob / rocket toward the camera (screenshots of the projectiles in flight)
        if (tok[strlen(tok) - 1] == 'r') it.proj = 1;
        if (tok[strlen(tok) - 1] == 't') it.tele = true;       // telegraph on (sniper laser / boss wind-up / zombie special glow) pointing at the camera
        items.push_back(it);
    }
    if (items.empty()) return;
    enemies.clear();
    demoStatic = true;
    mouseDown[0] = false;
    float cy = freecam ? freecamYaw : player.yaw;
    Vec3 f(-std::sin(cy), 0, -std::cos(cy));
    Vec3 r(std::cos(cy), 0, -std::sin(cy));
    float lineD = 5.5f, lineSp = 1.5f + (items.size() > 4 ? 0.0f : 0.5f);
    { char b2[32] = {0}; if (GetEnvironmentVariableA("MW4_LINEUPD", b2, sizeof(b2)) > 0) lineD = (float)atof(b2); }       // distance from the camera
    { char b2[32] = {0}; if (GetEnvironmentVariableA("MW4_LINEUPS", b2, sizeof(b2)) > 0) lineSp = (float)atof(b2); }      // spacing
    Vec3 base = (freecam ? freecamPos : player.pos) + f * lineD;
    float yawOff = 0;
    { char b2[32] = {0}; if (GetEnvironmentVariableA("MW4_LINEUPYAW", b2, sizeof(b2)) > 0) yawOff = (float)atof(b2); }      // turn them (profile / back views)
    float yaw0 = std::atan2(f.x, f.z) + yawOff;                // default: face the camera
    for (size_t i = 0; i < items.size(); i++) {
        Enemy e;
        float off = ((float)i - (float)(items.size() - 1) * 0.5f) * lineSp;
        e.pos = base + r * off;
        e.yaw = yaw0;
        if (items[i].at) {
            e.pos = Vec3(items[i].x, 0, items[i].z);
            e.yaw = items[i].yaw;
            e.pos.y = groundHeightAt(e.pos.x, e.pos.z, 0.34f, 30.0f, 40.0f);     // top surface at that spot
        } else {
            e.pos.y = groundHeightAt(e.pos.x, e.pos.z, 0.34f, base.y + 1.0f, 2.0f);
        }
        e.passive = true;
        e.targetId = -2;
        e.alive = true;
        e.seed = 1.3f + (float)i * 2.1f;
        e.faceId = 0;
        e.health = e.maxHealth = 100;
        e.netId = (int)i + 1;
        if (items[i].zombie) {
            e.zombie = true;
            e.zKind = clampInt(items[i].kind, 0, ZK_COUNT - 1);
            e.scale = enemyScaleFor(0, true, e.zKind);
            static const int zf[6] = { 0, 2, 4, 10, 13, 17 };
            e.faceId = zf[i % 6];
            if (e.zKind == ZK_TANK) e.armorMul = 0.22f;
        } else {
            applyEnemyType(e, clampInt(items[i].kind, 0, ET_COUNT - 1));
            static const int lf[6] = { 0, 1, 2, 3, 4, 5 };
            e.faceId = e.type == ET_BOSS ? 19 : lf[i % 6];
        }
        if (items[i].op >= 0) { e.operatorId = items[i].op; e.type = 0; }
        if (items[i].tele) { e.tele = 0.85f; e.atkAim = (freecam ? freecamPos : player.pos) + Vec3(0.3f, -0.2f, 0); e.swell = items[i].zombie ? 0.8f : 0.0f; }
        enemies.push_back(e);
    }
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].proj >= 0) fireEnemyProj(enemies[i].pos + Vec3(0, 1.6f * enemies[i].scale, 0), (freecam ? freecamPos : player.pos) + Vec3(0.6f, -0.2f, 0), items[i].proj, 5.0f, items[i].proj ? 5.0f : 6.0f);
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].kill) damageEnemy(enemies[i], 1.0e6f, false, enemies[i].pos + Vec3(0, 1.2f, 0));
    logLine("lineup: %d enemies", (int)enemies.size());
}

// MW4_PUDROP="0,1,2,3": power-up pickups in a row in front of the camera; MW4_PUACT="0,3": activate those power-ups (HUD icons / timers) - screenshots
void Game::enemyDebugPowerups() {
    char buf[64] = {0};
    if (GetEnvironmentVariableA("MW4_PUDROP", buf, sizeof(buf)) > 0) {
        float cy = freecam ? freecamYaw : player.yaw;
        Vec3 f(-std::sin(cy), 0, -std::cos(cy)), r(std::cos(cy), 0, -std::sin(cy));
        Vec3 base = (freecam ? freecamPos : player.pos) + f * 3.0f;
        int n = 0;
        for (char* tok = strtok(buf, ","); tok; tok = strtok(nullptr, ",")) {
            Vec3 p = base + r * (0.9f * (float)(n++) - 1.3f);
            p.y = groundHeightAt(p.x, p.z, 0.3f, base.y + 1.0f, 2.0f);
            spawnPowerup(p, atoi(tok));
        }
    }
    char b2[64] = {0};
    if (GetEnvironmentVariableA("MW4_PUACT", b2, sizeof(b2)) > 0)
        for (char* tok = strtok(b2, ","); tok; tok = strtok(nullptr, ",")) activatePowerupImpl(clampInt(atoi(tok), 0, PU_COUNT - 1));
}
