#include "game.h"
#include "models.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

// Zombie mode: shambling melee hostiles that only ever walk toward the nearest living player,
// claw at them when in reach and soak damage. Round difficulty comes from wave.
// Special zombies (plan 5.3): SPITTER (ranged acid glob), TANK (charges, shrugs body shots), EXPLODER (swells, blows up).
// Unlock schedule (zombie rounds):  runner 3, brute 5 (unchanged) | spitter 4 | exploder 6 | tank 8
float Game::zombieHpBase(int w) const {   // wave 1 = 355 (unchanged), then +20% of the current health every wave
    return 355.0f * std::pow(ZOMBIE_HP_GROWTH, (float)std::min(std::max(w, 1) - 1, 60));
}

Enemy Game::makeZombie(int kind, const Vec3& p) {
    Enemy e;
    e.zombie = true;
    e.netId = nextEnemyNetId++;
    e.targetId = -1;
    e.pos = p;
    e.yaw = std::atan2(-(player.pos.x - p.x), -(player.pos.z - p.z));
    e.heading = Vec3(-std::sin(e.yaw), 0, -std::cos(e.yaw));

    e.zKind = kind;
    e.scale = enemyScaleFor(0, true, kind);

    // kind-specific stats: zombie base health grows +20% per wave (zombieHpBase); the per-kind multipliers sit on top of it
    const float hpBase = zombieHpBase(wave);
    if (kind == ZK_TANK) {
        e.health = e.maxHealth = hpBase * 5.0f * difficultyHealth;
        e.speed = 1.7f * difficultySpeed;
        e.armorMul = 0.22f;                       // bullets to the body barely hurt; headshots do full damage
    } else if (kind == ZK_EXPLODER) {
        e.health = e.maxHealth = hpBase * 0.45f * difficultyHealth;
        e.speed = (3.1f + std::min(wave * 0.04f, 0.5f)) * difficultySpeed;
    } else if (kind == ZK_SPITTER) {
        e.health = e.maxHealth = hpBase * 0.75f * difficultyHealth;
        e.speed = (2.1f + std::min(wave * 0.04f, 0.5f)) * difficultySpeed;
    } else if (kind == ZK_CRAWLER) {
        e.health = e.maxHealth = hpBase * 0.10f * difficultyHealth;
        e.speed = (4.6f + std::min(wave * 0.06f, 0.8f)) * difficultySpeed;
    } else if (kind == ZK_HOST) {
        e.health = e.maxHealth = hpBase * 2.4f * difficultyHealth;
        e.speed = 1.30f * difficultySpeed;
    } else if (kind == ZK_VOLATILE) {
        e.health = e.maxHealth = hpBase * 0.45f * difficultyHealth;
        e.speed = 1.30f * (4.35f + std::min(wave * 0.05f, 0.7f)) * difficultySpeed;   // always faster than a runner
    } else if (kind == ZK_ANCHOR) {
        e.health = e.maxHealth = hpBase * 0.9f * difficultyHealth;
        e.speed = 2.0f * difficultySpeed;
    } else if (kind == ZK_TELEPORTER) {
        e.health = e.maxHealth = hpBase * 0.7f * difficultyHealth;
        e.speed = 2.4f * difficultySpeed;
    } else if (kind == 2) {
        e.health = e.maxHealth = hpBase * 1.6f * difficultyHealth;
        e.speed = 2.7f * difficultySpeed;
    } else if (kind == 1) {
        e.health = e.maxHealth = hpBase * 0.8f * difficultyHealth;
        e.speed = (4.35f + std::min(wave * 0.05f, 0.7f)) * difficultySpeed;
    } else {
        e.health = e.maxHealth = hpBase * difficultyHealth;
        e.speed = (1.55f + std::min(wave * 0.07f, 0.85f)) * difficultySpeed;
    }
    e.lastHp = e.health;
    e.attackT = rndRange(0.3f, 1.0f);
    e.groanT = rndRange(1.0f, 9.0f);

    static const int zombieFaces[6] = { 0, 2, 4, 10, 13, 17 };
    e.faceId = zombieFaces[(int)(rnd01() * 6.0f) % 6];
    e.seed = rnd01() * 10.0f;
    e.passive = demo && !aiDebug;
    e.ai = 2;   // AI_CHASE
    e.repathT = rndRange(0.0f, 0.5f);
    e.stuckRef = e.pos;
    e.lastSeen = player.pos;
    e.aimPos = player.pos + Vec3(0, 1.4f, 0);
    return e;
}

void Game::spawnZombie() {
    Vec3 p = aiPickSpawn(16.0f);

    // runners start showing up at round 3, brutes at round 5
    float r = rnd01();
    int kind = 0;
    if (wave >= 5 && r < 0.14f) kind = 2;
    else if (wave >= 3 && r < 0.45f) kind = 1;

    // special zombies: their own roll, so the shambler / runner / brute mix above stays as it was
    {
        int nTank = 0, nSpit = 0, nExpl = 0;
        for (auto& o : enemies) if (o.alive && o.zombie) { nTank += o.zKind == ZK_TANK; nSpit += o.zKind == ZK_SPITTER; nExpl += o.zKind == ZK_EXPLODER; }
        float rs = rnd01();
        if (wave >= 8 && rs < 0.05f && nTank < 2) kind = ZK_TANK;
        else if (wave >= 6 && rs >= 0.05f && rs < 0.15f && nExpl < 3) kind = ZK_EXPLODER;
        else if (wave >= 4 && rs >= 0.15f && rs < 0.27f && nSpit < 3) kind = ZK_SPITTER;
    }
    {   // MW4_ZKIND=n forces the kind of every zombie, "mix" cycles through all kinds (testing the specials without waiting for the unlock wave)
        static int forced = -3, cycle = 0;
        if (forced == -3) {
            char b[16] = {0};
            forced = GetEnvironmentVariableA("MW4_ZKIND", b, sizeof(b)) > 0 ? (strcmp(b, "mix") == 0 ? -1 : atoi(b)) : -2;
        }
        if (forced >= 0) kind = clampInt(forced, 0, ZK_COUNT - 1);
        else if (forced == -1) kind = cycle++ % ZK_COUNT;
    }
    enemies.push_back(makeZombie(kind, p));
}

void Game::zombieThink(Enemy& e, float dt) {
    Vec3 tpos = player.pos;
    bool localTarget = true;
    e.targetId = -1;
    if (net.active() && net.isHost()) {
        float best = (player.health > 0.0f) ? length2(player.pos - e.pos) : 1.0e9f;
        for (auto& np : net.players()) {
            if (np.local || !np.alive) continue;
            float d2 = length2(Vec3(np.x, 0, np.z) - e.pos);
            if (d2 < best) {
                best = d2;
                e.targetId = np.id;
                tpos = Vec3(np.x, np.y, np.z);
                localTarget = false;
            }
        }
    }

    Vec3 to = tpos - e.pos;
    to.y = 0;
    float dist = length(to);
    if (dist > 0.001f) e.yaw = std::atan2(-to.x, -to.z);

    e.hurtT = std::max(0.0f, e.hurtT - dt);
    e.attackT -= dt;
    e.swingT = std::max(0.0f, e.swingT - dt);
    e.curSpd = 0;
    e.aiT += dt;

    if (e.zKind >= ZK_SPITTER) {
        zombieSpecialThink(e, dt, tpos, localTarget, dist);
    } else {
        float speed = e.speed;
        if (e.hurtT > 0.0f) speed *= 0.45f;                                  // shots stagger them
        if (e.zKind == 1) speed *= 1.0f + 0.10f * std::sin(gameTime * 7.0f + e.seed);   // runners jitter

        const float reach = e.zKind == 2 ? 2.35f : 1.85f;
        if (dist > reach * 0.92f) {
            aiMoveTo(e, tpos, speed, dt, reach * 0.8f);
            // shamblers drift side to side instead of walking a straight line
            if (e.zKind == 0 && e.curSpd > 0.1f) {
                Vec3 side(-to.z, 0, to.x);
                float sl = length(side);
                if (sl > 0.001f) side = side / sl;
                moveCircle(e.pos, 0.34f, side * (0.6f * std::sin(gameTime * 2.1f + e.seed) * dt), 1.82f);
            }
        } else if (e.attackT <= 0.0f) {
            e.attackT = e.zKind == 2 ? 1.5f : (e.zKind == 1 ? 0.95f : 1.15f);
            e.swingT = 0.3f;
            if (!e.passive) {
                float dmg = (e.zKind == 2 ? 40.0f : (e.zKind == 1 ? 9.0f : 15.0f)) * difficultyDamage;
                if (localTarget) {
                    damagePlayer(dmg, e.pos);
                } else if (net.active() && net.isHost()) {
                    net.damageClient(e.targetId, dmg, e.pos.x, e.pos.z);
                }
                audio.playAt(SND_KNIFE, e.pos + Vec3(0, 1.3f, 0), cameraPos(), cameraRight(), 0.55f);
            }
        }
    }

    e.groanT -= dt;
    if (e.groanT <= 0.0f) {
        e.groanT = rndRange(3.5f, 8.5f);
        float sc = e.scale > 0.05f ? e.scale : 1.0f;
        audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.5f * sc, 0), cameraPos(), cameraRight(), 0.34f, rndRange(0.88f, 1.12f) / std::sqrt(sc));
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Special zombies. e.atkKind / e.atkT / e.atkCd / e.tele are the telegraph state (see Enemy), e.tele is replicated to LAN clients.
// ---------------------------------------------------------------------------------------------------------------------
void Game::zombieSpecialThink(Enemy& e, float dt, Vec3 tpos, bool localTarget, float dist) {
    Vec3 to = tpos - e.pos;
    to.y = 0;
    Vec3 dir = dist > 0.001f ? to / dist : Vec3(0, 0, -1);
    float speed = e.speed;
    e.atkCd = std::max(0.0f, e.atkCd - dt);
    Vec3 eye = e.pos + Vec3(0, 1.5f * e.scale, 0), teye = tpos + Vec3(0, 1.3f, 0);

    auto meleeHit = [&](float dmg, float cd, float swing) {
        e.attackT = cd;
        e.swingT = swing;
        if (e.passive) return;
        dmg *= difficultyDamage;
        if (localTarget) damagePlayer(dmg, e.pos);
        else if (net.active() && net.isHost()) net.damageClient(e.targetId, dmg, e.pos.x, e.pos.z);
        audio.playAt(SND_KNIFE, e.pos + Vec3(0, 1.3f, 0), cameraPos(), cameraRight(), 0.6f, 0.85f);
    };

    switch (e.zKind) {
    // ---------------------------------------------------------------- SPITTER: keeps its distance and lobs acid
    case ZK_SPITTER: {
        if (e.hurtT > 0.0f) speed *= 0.6f;
        bool los = dist < 40.0f && lineOfSight(eye, teye);
        if (e.atkT > 0.0f) {                                              // wind-up: bloats up, stands still, then spits
            e.atkT -= dt;
            e.tele = clampf(1.0f - e.atkT / 0.75f, 0.0f, 1.0f);
            if (e.atkT <= 0.0f) {
                e.tele = 0;
                Vec3 mouth = e.pos + Vec3(0, 1.55f, 0) + Vec3(dir.x, 0, dir.z) * 0.35f;
                Vec3 aim = tpos + Vec3(0, 0.8f, 0);
                fireEnemyProj(mouth, aim, 0, 13.0f * difficultyDamage, 17.0f);
                audio.playAt(SND_SPITTER, mouth, cameraPos(), cameraRight(), 0.8f, rndRange(0.92f, 1.08f));
                e.atkCd = rndRange(2.6f, 4.0f);
                e.swingT = 0.3f;
            }
            return;
        }
        e.tele = 0;
        if (los && dist > 6.0f && dist < 26.0f && e.atkCd <= 0.0f && e.hurtT <= 0.25f && !e.passive) {
            e.atkT = 0.75f;
            audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.5f, 0), cameraPos(), cameraRight(), 0.35f, 1.5f);
            return;
        }
        if (dist < 1.9f) {
            if (e.attackT <= 0.0f) meleeHit(10.0f, 1.2f, 0.3f);
        } else if (!los || dist > 14.0f) {
            aiMoveTo(e, tpos, speed, dt, los ? 11.0f : 1.8f);
        } else if (dist < 7.5f) {
            aiStep(e, -dir, speed * 0.9f, dt);                            // too close: back away, keep spitting range
        } else {
            Vec3 side(-dir.z, 0, dir.x);
            aiStep(e, side * std::sin(gameTime * 0.9f + e.seed), speed * 0.45f, dt);
        }
        break;
    }
    // ---------------------------------------------------------------- TANK: slow brute, roars, then charges in a straight line
    case ZK_TANK: {
        const float WINDUP = 0.95f, CHARGE_MAX = 2.2f, CHARGE_SPEED = 7.2f;
        if (e.atkKind == 1) {                                             // roar wind-up: aim locks in the last 0.3 s
            e.atkT -= dt;
            e.tele = clampf(1.0f - e.atkT / WINDUP, 0.0f, 1.0f);
            if (e.atkT > 0.3f) e.atkAim = tpos;
            Vec3 lk = e.atkAim - e.pos; lk.y = 0;
            if (length2(lk) > 0.01f) e.yaw = std::atan2(-lk.x, -lk.z);
            if (e.atkT <= 0.0f) {
                e.atkKind = 2; e.atkT = CHARGE_MAX; e.healCd = 0; e.tele = 1.0f;
                e.heading = length2(lk) > 0.01f ? normalize(lk) : Vec3(dir.x, 0, dir.z);     // the charge runs along this line
            }
            return;
        }
        if (e.atkKind == 2) {                                             // charge
            e.atkT -= dt;
            Vec3 ch = e.heading;
            e.yaw = std::atan2(-ch.x, -ch.z);
            aiAccelerate(e, ch * CHARGE_SPEED * difficultySpeed, dt);
            e.stepped = true;
            e.curSpd = CHARGE_SPEED;
            if (e.healCd <= 0.0f && dist < 2.1f) {                         // slams into the target
                e.healCd = 1.0f;
                if (!e.passive) {
                    float dmg = 36.0f * difficultyDamage;
                    if (localTarget) { damagePlayer(dmg, e.pos); player.vel += ch * 9.0f + Vec3(0, 3.5f, 0); }
                    else if (net.active() && net.isHost()) net.damageClient(e.targetId, dmg, e.pos.x, e.pos.z);
                    audio.playAt(SND_KNIFE, e.pos + Vec3(0, 1.3f, 0), cameraPos(), cameraRight(), 0.8f, 0.6f);
                    player.shake = std::min(1.2f, player.shake + 0.5f);
                }
                e.atkKind = 3; e.atkT = 0.9f; e.tele = 0; e.atkCd = rndRange(5.0f, 8.0f);
                return;
            }
            if (e.atkT <= 0.0f || (e.atkT < CHARGE_MAX - 0.4f && length(e.vel) < 2.2f)) {    // ran out of steam / hit a wall: stunned for a moment
                e.atkKind = 3; e.atkT = 1.1f; e.tele = 0; e.atkCd = rndRange(5.0f, 8.0f);
                player.shake = std::min(1.2f, player.shake + clampf(1.0f - dist / 25.0f, 0.0f, 1.0f) * 0.35f);
            }
            return;
        }
        if (e.atkKind == 3) {                                             // stunned / recovering
            e.atkT -= dt;
            e.tele = 0;
            if (e.atkT <= 0.0f) e.atkKind = 0;
            return;
        }
        // walking
        bool los = dist < 40.0f && lineOfSight(eye, teye);
        if (los && dist > 7.0f && dist < 24.0f && e.atkCd <= 0.0f && !e.passive) {
            e.atkKind = 1; e.atkT = WINDUP; e.atkAim = tpos;
            audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 2.0f, 0), cameraPos(), cameraRight(), 1.0f, 0.55f);
            return;
        }
        const float reach = 2.45f;
        if (dist > reach * 0.92f) aiMoveTo(e, tpos, speed, dt, reach * 0.8f);
        else if (e.attackT <= 0.0f) meleeHit(28.0f, 1.6f, 0.4f);
        break;
    }
    // ---------------------------------------------------------------- EXPLODER: runs at you, swells, blows up next to you (or when shot)
    case ZK_EXPLODER: {
        float swellTarget = clampf((10.0f - dist) / 10.0f, 0.0f, 1.0f) * 0.5f;
        if (e.atkT > 0.0f) {                                              // fuse lit
            e.atkT -= dt;
            swellTarget = 1.0f;
            e.swell += (swellTarget - e.swell) * std::min(1.0f, dt * 8.0f);
            if (e.atkT <= 0.0f && !e.exploded) {
                e.exploded = true;
                creditKill = false;
                enemyExplosion(e.pos + Vec3(0, 1.0f, 0), 6.6f, 44.0f, true);
                damageEnemy(e, 1.0e9f, false, e.pos + Vec3(0, 1.0f, 0));
                creditKill = true;
            }
            return;
        }
        e.swell += (swellTarget - e.swell) * std::min(1.0f, dt * 3.0f);
        if (dist < 2.3f && !e.passive) {
            e.atkT = 0.7f;
            audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.4f, 0), cameraPos(), cameraRight(), 0.6f, 1.9f);
            return;
        }
        float sp = speed * (e.hurtT > 0.0f ? 0.6f : 1.0f) * (1.0f + 0.12f * std::sin(gameTime * 9.0f + e.seed));
        aiMoveTo(e, tpos, sp, dt, 1.2f);
        break;
    }
    default: break;
    }
}
