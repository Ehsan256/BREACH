#include "game.h"

#include <algorithm>
#include <cmath>

// Zombie mode: shambling melee hostiles that only ever walk toward the nearest living player,
// claw at them when in reach and soak damage. Round difficulty comes from wave.
void Game::spawnZombie() {
    Vec3 p = aiPickSpawn(16.0f);

    Enemy e;
    e.zombie = true;
    e.netId = nextEnemyNetId++;
    e.targetId = -1;
    e.pos = p;
    e.yaw = std::atan2(-(player.pos.x - p.x), -(player.pos.z - p.z));
    e.heading = Vec3(-std::sin(e.yaw), 0, -std::cos(e.yaw));

    // runners start showing up at round 3, brutes at round 5
    float r = rnd01();
    int kind = 0;
    if (wave >= 5 && r < 0.14f) kind = 2;
    else if (wave >= 3 && r < 0.45f) kind = 1;
    e.zKind = kind;

    // zombies are 5x tougher than the base values below
    const float ZOMBIE_HP_MULT = 5.0f;
    const float hpBase = (62.0f + std::min(wave * 9.0f, 240.0f)) * ZOMBIE_HP_MULT;
    if (kind == 2) {
        e.health = e.maxHealth = hpBase * 3.4f * difficultyHealth;
        e.speed = 1.45f * difficultySpeed;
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
    enemies.push_back(e);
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
            float dmg = (e.zKind == 2 ? 30.0f : (e.zKind == 1 ? 9.0f : 15.0f)) * difficultyDamage;
            if (localTarget) {
                damagePlayer(dmg, e.pos);
            } else if (net.active() && net.isHost()) {
                net.damageClient(e.targetId, dmg, e.pos.x, e.pos.z);
            }
            audio.playAt(SND_KNIFE, e.pos + Vec3(0, 1.3f, 0), cameraPos(), cameraRight(), 0.55f);
        }
    }

    e.groanT -= dt;
    if (e.groanT <= 0.0f) {
        e.groanT = rndRange(3.5f, 8.5f);
        audio.playAt(SND_HURT, e.pos + Vec3(0, 1.5f, 0), cameraPos(), cameraRight(), 0.20f);
    }
}
