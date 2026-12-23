#include "game.h"
#include "models.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

bool zombieClipVocal(Audio&, bool runner, bool attack, const Vec3&, const Vec3&, const Vec3&, float);   // infection_voice.cpp

// Zombie mode: shambling melee hostiles that only ever walk toward the nearest living player,
// claw at them when in reach and soak damage. Round difficulty comes from wave.
static const float SPITTER_MAX_DY = 8.0f;        // a spitter does not lob acid at a target more than ~8 m above / below it
static const float TANK_CHARGE_MAX_DY = 1.5f;    // a tank charge stops when the target's feet differ by more than this (floor change)

// Special zombies (plan 5.3): SPITTER (ranged acid glob), TANK (charges, shrugs body shots), EXPLODER (swells, blows up).
// Unlock schedule (zombie rounds):  runner 3, brute 5 (unchanged) | spitter 4 | exploder 6 | tank 8
float Game::zombieHpBase(int w) const {   // wave 1 = 200, then zbal::enemyHpScale (x1.15 to wave 15, x1.07 to 50, x1.03 beyond)
    return 200.0f * zbal::enemyHpScale(w) * (w==wave?pveHealthMul():1.f);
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
        e.health = e.maxHealth = hpBase * 3.2f * difficultyHealth;
        e.speed = 1.7f * difficultySpeed;
        e.armorMul = 0.45f;                       // armored body, clearly weaker head; finite magazine cost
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
        e.spawnT = rndRange(3.0f, 5.0f);           // first periodic crawler spawn
    } else if (kind == ZK_VOLATILE) {
        e.health = e.maxHealth = hpBase * 0.45f * difficultyHealth;
        e.speed = 1.30f * (4.35f + std::min(wave * 0.05f, 0.7f)) * difficultySpeed;   // always faster than a runner
    } else if (kind == ZK_ANCHOR) {
        e.health = e.maxHealth = hpBase * 0.9f * difficultyHealth;
        e.speed = 2.0f * difficultySpeed;
    } else if (kind == ZK_TELEPORTER) {
        e.health = e.maxHealth = hpBase * 0.7f * difficultyHealth;
        e.speed = 2.4f * difficultySpeed;
        e.blinkT = rndRange(1.5f, 3.0f);           // first blink
    } else if (kind == 2) {
        e.health = e.maxHealth = hpBase * 1.6f * difficultyHealth;
        e.speed = 2.7f * difficultySpeed;
        e.throwCd = rndRange(3.0f, 6.0f);          // first zombie throw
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
    e.wdPos = e.pos;
    e.lastSeen = player.pos;
    e.speed *= 1.0f + std::min(std::max(wave - 12, 0) * 0.01f, 0.30f);      // the per-kind speed caps are reached by wave ~12: keep the ramp going (+1 %/wave, max +30 %)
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
    // new kinds: their own roll, only when the shambler / runner / brute / special roll did not pick a special
    if (kind <= ZK_BRUTE) {
        int nHost = 0, nVol = 0, nAnchor = 0, nTele = 0;
        for (auto& o : enemies) if (o.alive && o.zombie) {
            nHost += o.zKind == ZK_HOST; nVol += o.zKind == ZK_VOLATILE;
            nAnchor += o.zKind == ZK_ANCHOR; nTele += o.zKind == ZK_TELEPORTER;
        }
        float rn = rnd01();
        if (wave >= 4 && rn < 0.05f && nHost < 2) kind = ZK_HOST;
        else if (wave >= 5 && rn >= 0.05f && rn < 0.11f && nVol < 4) kind = ZK_VOLATILE;
        else if (wave >= 6 && rn >= 0.11f && rn < 0.15f && nAnchor < 2) kind = ZK_ANCHOR;
        else if (wave >= 7 && rn >= 0.15f && rn < 0.20f && nTele < 3) kind = ZK_TELEPORTER;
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
    {
        if(zombieEvent==3&&zombieEventWave==wave&&kind<=ZK_BRUTE)kind=ZK_RUNNER;
        Enemy z = makeZombie(kind, p);
        extern bool zombieMaybeScreamer(Game&, Enemy&);
        zombieMaybeScreamer(*this, z);               // zombie_boss.cpp: wave 4+, ~4.5 % of plain shamblers become screamers
        waveEncounterSpawn(z);
        enemies.push_back(z);
    }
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

    float nearest=localTarget&&player.health<=0?1e9f:length2(tpos-e.pos);
    for(const auto& ally:enemies)if(ally.coopBotId&&ally.alive&&length2(ally.pos-e.pos)<nearest) {
        nearest=length2(ally.pos-e.pos);tpos=ally.pos;e.targetId=-ally.coopBotId;localTarget=false;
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

    // progress watchdog: a chaser that has covered under 3 m net in 8 s (a walker does ~10 m) outside melee reach is jammed (geometry, a horde pile-up or a
    // side-to-side loop that the per-second stuck check never sees): put it on a fresh spawn point. Range-holders (spitter, anchor ...) stand still on purpose.
    extern bool zombieVariantHoldsRange(const Enemy&,float);
    if (!e.passive && !zombieVariantHoldsRange(e,dist) && (e.zKind == ZK_SHAMBLER || e.zKind == ZK_RUNNER || e.zKind == ZK_BRUTE || e.zKind == ZK_TANK || e.zKind == ZK_EXPLODER || e.zKind == ZK_CRAWLER)) {
        // Start the timeout at actual progress, rather than at a periodic poll.
        // An eight-second poll that included old movement could otherwise grant
        // a newly jammed chaser another eight seconds without recovery.
        e.wdT += dt;
        if(length2(Vec3(e.pos.x-e.wdPos.x,0,e.pos.z-e.wdPos.z))>=9.f){e.wdPos=e.pos;e.wdT=0;}
        if (e.wdT >= 8.0f) {
            bool continueWatchdogRetry=false;
            if (dist > 3.5f && !(e.goalLevelMiss && tpos.y - e.pos.y > 1.2f) && e.climbLad < 0 && ((e.pos.x - e.wdPos.x) * (e.pos.x - e.wdPos.x) + (e.pos.z - e.wdPos.z) * (e.pos.z - e.wdPos.z)) < 9.0f && e.atkKind == 0) {
                // A random authored spawn may be the very pocket we are
                // recovering from. Reusing it restarts the same failed route
                // forever, especially when most other spawns are crowded.
                const Vec3 jammed=e.pos;Vec3 replacement=jammed;bool found=false;
                // Prefer a route with a clear approach to the target. Merely
                // choosing a different authored spawn can cycle a chaser between
                // blocked pockets and repeatedly restart the same failed route.
                auto clearBody=[&](const Vec3& candidate) {
                    const float scale=std::max(1.f,e.scale);
                    if(circleBlocked(candidate.x,candidate.z,candidate.y,.34f*scale,1.82f*scale,.5f))return false;
                    for(const auto& other:enemies)if(&other!=&e&&other.alive&&
                        std::fabs(other.pos.y-candidate.y)<1.5f&&
                        length2(Vec3(other.pos.x-candidate.x,0,other.pos.z-candidate.z))<1.4f*1.4f)return false;
                    return true;
                };
                if(nav.ready())for(int attempt=0;attempt<32;attempt++) {
                    Vec3 candidate;
                    if(nav.randomFreeNear(tpos,20.f,candidate)&&
                       length2(Vec3(candidate.x-jammed.x,0,candidate.z-jammed.z))>36.f&&
                       length2(Vec3(candidate.x-tpos.x,0,candidate.z-tpos.z))>144.f&&
                       std::fabs(candidate.y-tpos.y)<1.2f&&clearBody(candidate)&&nav.los(candidate,tpos)) {
                        replacement=candidate;found=true;break;
                    }
                }
                if(!found)for(int attempt=0;attempt<4;attempt++) {
                    Vec3 candidate=aiPickSpawn(16.f);std::vector<Vec3> route;
                    if(length2(Vec3(candidate.x-jammed.x,0,candidate.z-jammed.z))>36.f&&clearBody(candidate)&&
                       (!nav.ready()||(nav.findPath(candidate,tpos,route)&&!nav.lastPathPartial()))) {
                        replacement=candidate;found=true;break;
                    }
                }
                if(getenv("MW4_WATCHDOG_TRACE"))logLine("[zombie-recovery] id=%d found=%d from=%.2f,%.2f,%.2f to=%.2f,%.2f,%.2f target=%.2f,%.2f,%.2f",
                    e.netId,found?1:0,jammed.x,jammed.y,jammed.z,replacement.x,replacement.y,replacement.z,tpos.x,tpos.y,tpos.z);
                if(found) {
                    e.pos=replacement;
                    e.path.clear();e.pathIdx=0;e.repathT=0;e.stuckT=0;e.stuckRef=e.pos;e.goalLevelMiss=false;
                    e.stuckRun = 0; e.vel = Vec3(0, 0, 0);
                    aiSetState(e, AI_CHASE);
                } else {
                    // No valid destination means no progress was recovered. Keep
                    // the ordinary stuck escalation and retry in two seconds.
                    e.wdT=6.f;
                    continueWatchdogRetry=true;
                }
            }
            if(!continueWatchdogRetry){e.wdPos = e.pos; e.wdT = 0.0f;}
        }
    }

    struct RageScope { Enemy& en; float sp; ~RageScope() { en.speed = sp; } } rageScope{e, e.speed};   // scream rage (zombie_boss.cpp): speed x1.35 for this tick only
    if (e.rageT > 0.0f) { e.rageT -= dt; e.speed *= 1.35f; }
    { extern bool zombieVariantThink(Game&, Enemy&, float, const Vec3&, float); if (e.zVariant && zombieVariantThink(*this, e, dt, tpos, dist)) return; }   // screamer

    if (e.zKind >= ZK_SPITTER) {
        zombieSpecialThink(e, dt, tpos, localTarget, dist);
    } else {
        float speed = e.speed;
        if (e.hurtT > 0.0f) speed *= 0.45f;                                  // shots stagger them
        if (e.zKind == 1) speed *= 1.0f + 0.10f * std::sin(gameTime * 7.0f + e.seed);   // runners jitter

        // BRUTE: picks up a nearby small zombie and throws it at you (5e)
        if (e.zKind == ZK_BRUTE) {
            e.throwCd = std::max(0.0f, e.throwCd - dt);
            auto donorNear = [&]() -> Enemy* {                               // nearest living shambler / runner / crawler within 7 m
                Enemy* best = nullptr;
                float bd = 49.0f;
                for (auto& o : enemies) {
                    if (&o == &e || !o.alive || !o.zombie) continue;
                    if (o.zKind != ZK_SHAMBLER && o.zKind != ZK_RUNNER && o.zKind != ZK_CRAWLER) continue;
                    float d2 = length2(o.pos - e.pos);
                    if (d2 < bd) { bd = d2; best = &o; }
                }
                return best;
            };
            if (e.atkKind == 1) {                                            // 0.9 s wind-up: stands still, faces you
                e.atkT -= dt;
                e.tele = clampf(1.0f - e.atkT / 0.9f, 0.0f, 1.0f);
                if (dist > 0.001f) e.yaw = std::atan2(-to.x, -to.z);
                if (e.atkT <= 0.0f) {
                    e.atkKind = 0;
                    e.tele = 0.0f;
                    Enemy* donor = donorNear();
                    if (donor) {
                        donor->alive = false;                                // consumed: no score, no drops [D6]
                        donor->deathTime = 41.0f;                            // erased by the cleanup at the end of this updateEnemies
                        fireEnemyProj(e.pos + Vec3(0, 1.6f * e.scale, 0), tpos + Vec3(0, 1.0f, 0), 2,
                                      14.0f * zombieDmgMul(), 16.0f);
                        audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.8f * e.scale, 0), cameraPos(), cameraRight(), 0.8f, 0.7f);
                        e.throwCd = rndRange(4.5f, 7.0f);
                        e.swingT = 0.4f;
                    } else {
                        e.throwCd = rndRange(1.5f, 2.5f);                    // donor died mid-wind-up: try again later
                    }
                }
                return;
            }
            if (!e.passive && localTarget && e.throwCd <= 0.0f && dist >= 5.0f && dist <= 30.0f &&
                lineOfSight(e.pos + Vec3(0, 1.5f * e.scale, 0), tpos + Vec3(0, 1.3f, 0)) && donorNear()) {
                e.atkKind = 1;
                e.atkT = 0.9f;
                audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.5f * e.scale, 0), cameraPos(), cameraRight(), 0.4f, 1.2f);
                return;
            }
        }

        const float reach = e.zKind == 2 ? 2.35f : 1.85f;
        if (zombieClimbThink(e, dt, tpos)) {
            // on a ladder / walking to one: the target is on a roof the stairs do not reach (zombie_ext.cpp)
        } else if (dist > reach * 0.92f) {
            // gathered at the nearest base point under an unreachable level: spread out around it instead of stacking on one spot
            if (e.goalLevelMiss && tpos.y - e.pos.y > 1.2f && !e.path.empty() && (e.repathT -= dt) > 0.0f && (tpos.x - e.pathGoal.x) * (tpos.x - e.pathGoal.x) + (tpos.z - e.pathGoal.z) * (tpos.z - e.pathGoal.z) < 9.0f && (e.path.back().x - e.pos.x) * (e.path.back().x - e.pos.x) + (e.path.back().z - e.pos.z) * (e.path.back().z - e.pos.z) < 1.6f * 1.6f) zombieSpread(e, dt);
            else aiMoveTo(e, tpos, speed, dt, reach * 0.8f);
            // shamblers drift side to side instead of walking a straight line
            if (e.zKind == 0 && e.curSpd > 0.1f) {
                Vec3 side(-to.z, 0, to.x);
                float sl = length(side);
                if (sl > 0.001f) side = side / sl;
                moveCircle(e.pos, 0.34f, side * (0.6f * std::sin(gameTime * 2.1f + e.seed) * dt), 1.82f);
            }
        } else if (!canMelee(e.pos, e.scale, tpos, reach)) {
            // roof / wall between us: hold at the base instead of clawing through the slab, and groan up at the target
            e.attackT = 0.3f;
            zombieSpread(e, dt);
            if (e.groanT > 2.4f) e.groanT = rndRange(0.5f, 2.4f);
        } else if (e.attackT <= 0.0f) {
            e.attackT = e.zKind == 2 ? 1.5f : (e.zKind == 1 ? 0.95f : 1.15f);
            e.swingT = 0.3f;
            if (!e.passive) {
                float dmg = (e.zKind == 2 ? 40.0f : (e.zKind == 1 ? 9.0f : 15.0f)) * zombieDmgMul();
                zombieTargetDamage(e,localTarget,dmg);
                audio.playAt(SND_KNIFE, e.pos + Vec3(0, 1.3f, 0), cameraPos(), cameraRight(), 0.55f);
                if (e.zKind <= ZK_RUNNER && !e.zVariant)
                    zombieClipVocal(audio, e.zKind == ZK_RUNNER, true, e.pos + Vec3(0, 1.45f, 0), cameraPos(), cameraRight(), gameTime);
            }
        }
    }

    e.groanT -= dt;
    if (e.groanT <= 0.0f) {
        e.groanT = rndRange(3.5f, 8.5f);
        float sc = e.scale > 0.05f ? e.scale : 1.0f;
        if (e.zKind > ZK_RUNNER || e.zVariant ||
            !zombieClipVocal(audio, e.zKind == ZK_RUNNER, false, e.pos + Vec3(0, 1.45f * sc, 0), cameraPos(), cameraRight(), gameTime))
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
        if (!canMelee(e.pos, e.scale, tpos, 2.45f)) return;      // never through a floor / wall (all specials share this)
        dmg *= zombieDmgMul();
        zombieTargetDamage(e,localTarget,dmg);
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
                fireEnemyProj(mouth, aim, 0, 13.0f * zombieDmgMul(), 17.0f);
                audio.playAt(SND_SPITTER, mouth, cameraPos(), cameraRight(), 0.8f, rndRange(0.92f, 1.08f));
                e.atkCd = rndRange(2.6f, 4.0f);
                e.swingT = 0.3f;
            }
            return;
        }
        e.tele = 0;
        // dy limit: a street spitter cannot lob onto a 12 m roof (the arc would land short and the pool is wasted)
        if (los && dist > 6.0f && dist < 26.0f && std::fabs(tpos.y - e.pos.y) < SPITTER_MAX_DY && e.atkCd <= 0.0f && e.hurtT <= 0.25f && !e.passive) {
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
            if (std::fabs(tpos.y - e.pos.y) > TANK_CHARGE_MAX_DY) {         // target changed floor during the roar: cancel
                e.atkKind = 0; e.atkT = 0; e.tele = 0; e.atkCd = rndRange(2.0f, 3.5f);
                return;
            }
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
            if (std::fabs(tpos.y - e.pos.y) > TANK_CHARGE_MAX_DY) {         // target is on another floor now (stairs / roof): stop, do not run into the wall
                e.atkKind = 3; e.atkT = 0.7f; e.tele = 0; e.atkCd = rndRange(3.0f, 5.0f);
                return;
            }
            if (e.healCd <= 0.0f && dist < 2.1f && std::fabs(tpos.y - e.pos.y) < 1.35f) {   // same storey: no slamming through the slab
                e.healCd = 1.0f;
                if (!e.passive) {
                    float dmg = 36.0f * zombieDmgMul();
                    if (localTarget) { damagePlayer(dmg, e.pos); player.vel += ch * 9.0f + Vec3(0, 3.5f, 0); }
                    else zombieTargetDamage(e,false,dmg);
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
        if (los && dist > 7.0f && dist < 24.0f && e.atkCd <= 0.0f && !e.passive && std::fabs(tpos.y - e.pos.y) <= TANK_CHARGE_MAX_DY) {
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
    // ---------------------------------------------------------------- CRAWLER: small, fast melee chaser (only from the Host)
    case ZK_CRAWLER: {
        if (e.hurtT > 0.0f) speed *= 0.45f;
        speed *= 1.0f + 0.10f * std::sin(gameTime * 9.0f + e.seed);
        const float reach = 1.5f;
        if (dist > reach * 0.92f) {
            aiMoveTo(e, tpos, speed, dt, reach * 0.8f);
            if (e.curSpd > 0.1f) {                                     // small lateral jitter, like the runner
                Vec3 side(-to.z, 0, to.x);
                float sl = length(side);
                if (sl > 0.001f) side = side / sl;
                moveCircle(e.pos, 0.22f, side * (0.45f * std::sin(gameTime * 6.0f + e.seed) * dt), 1.2f);
            }
        } else if (e.attackT <= 0.0f) {
            meleeHit(4.0f, 0.9f, 0.25f);
        }
        break;
    }
    // ---------------------------------------------------------------- HOST: bulky corpse pile that keeps releasing crawlers
    case ZK_HOST: {
        const float reach = 2.2f;
        if (!e.passive) {
            auto hostBurst = [&](int n) {
                for (int i = 0; i < n; i++) queueZombie(ZK_CRAWLER, ringPoint(e.pos, 1.0f, 2.2f), (float)i * 0.08f);
                audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.6f, 0), cameraPos(), cameraRight(), 0.7f, 0.7f);
                e.hurtT = 0.5f;
            };
            if (!e.burst66 && e.health <= 0.66f * e.maxHealth) { e.burst66 = true; hostBurst(HOST_BURST_DMG_N); }
            if (!e.burst33 && e.health <= 0.33f * e.maxHealth) { e.burst33 = true; hostBurst(HOST_BURST_DMG_N); }
            if (e.atkT > 0.0f) {                                       // 0.4 s telegraph, then the spawn happens
                e.atkT -= dt;
                e.tele = clampf(1.0f - e.atkT / 0.4f, 0.0f, 1.0f);
                if (e.atkT <= 0.0f) {
                    e.tele = 0.0f;
                    if (e.spawnedCount < HOST_MAX_PERIODIC_SPAWNS && aliveEnemies() < MAX_ZOMBIES_ALIVE) {
                        int n = 1 + (rnd01() < 0.5f ? 1 : 0);
                        n = std::min(n, HOST_MAX_PERIODIC_SPAWNS - e.spawnedCount);
                        for (int i = 0; i < n; i++) {
                            float rr = rnd01();
                            int k = rr < 0.35f ? ZK_SHAMBLER : (rr < 0.60f ? ZK_RUNNER : ZK_CRAWLER);
                            queueZombie(k, ringPoint(e.pos, 1.0f, 2.2f), (float)i * 0.08f);
                        }
                        e.spawnedCount += n;
                    }
                    e.spawnT = rndRange(6.0f, 10.0f);
                }
                return;
            }
            e.spawnT -= dt;
            if (e.spawnT <= 0.0f && e.spawnedCount < HOST_MAX_PERIODIC_SPAWNS && aliveEnemies() < MAX_ZOMBIES_ALIVE) {
                e.atkT = 0.4f;
                return;
            }
        }
        if (dist > reach * 0.92f) aiMoveTo(e, tpos, speed, dt, reach * 0.8f);
        else if (e.attackT <= 0.0f) meleeHit(18.0f, 1.6f, 0.4f);
        break;
    }
    // ---------------------------------------------------------------- VOLATILE: sprints at you and detonates on contact (or when shot)
    case ZK_VOLATILE: {
        float swellTarget = clampf((10.0f - dist) / 10.0f, 0.0f, 1.0f) * 0.5f;
        e.swell += (swellTarget - e.swell) * std::min(1.0f, dt * 3.0f);
        if (e.atkT > 0.0f) {                                           // short impact fuse
            e.atkT -= dt;
            e.swell = 1.0f;
            if (e.atkT <= 0.0f) volatileBlast(e);
            return;
        }
        if (dist < 1.7f && !e.passive && std::fabs(tpos.y - e.pos.y) < 1.35f) {   // no detonation against the roof underside
            e.atkT = 0.12f;
            audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.4f, 0), cameraPos(), cameraRight(), 0.6f, 1.9f);
            return;
        }
        float sp = speed * (e.hurtT > 0.0f ? 0.7f : 1.0f) * (1.0f + 0.12f * std::sin(gameTime * 9.0f + e.seed));
        aiMoveTo(e, tpos, sp, dt, 1.2f);
        break;
    }
    // ---------------------------------------------------------------- ANCHOR: keeps its distance and roots you with a tendril
    case ZK_ANCHOR: {
        if (e.hurtT > 0.0f) speed *= 0.75f;
        bool los = dist < 40.0f && lineOfSight(eye, teye);
        if (e.atkT > 0.0f) {                                           // wind-up: then the tendril flies
            e.atkT -= dt;
            e.tele = clampf(1.0f - e.atkT / 0.8f, 0.0f, 1.0f);
            if (e.atkT <= 0.0f) {
                e.tele = 0.0f;
                Vec3 mouth = e.pos + Vec3(0, 1.5f, 0) + Vec3(dir.x, 0, dir.z) * 0.35f;
                fireEnemyProj(mouth, tpos + Vec3(0, 1.0f, 0), 3, ANCHOR_TENDRIL_DMG * zombieDmgMul(), 30.0f);
                if (!eProjs.empty()) eProjs.back().src = e.netId;
                audio.playAt(SND_ZOMBIE_GROWL, mouth, cameraPos(), cameraRight(), 0.5f, 1.75f);
                e.atkCd = rndRange(ANCHOR_CD_MIN, ANCHOR_CD_MAX);
                e.swingT = 0.3f;
            }
            return;
        }
        e.tele = 0.0f;
        bool canRoot = !localTarget || (player.rootT <= 0.0f && player.rootImmuneT <= 0.0f);
        if (los && dist >= 8.0f && dist <= 30.0f && e.atkCd <= 0.0f && !e.passive && canRoot) {
            if (!localTarget) {                                        // LAN client: damage only, no root (D12)
                zombieTargetDamage(e,false,ANCHOR_TENDRIL_DMG * zombieDmgMul());
                e.atkCd = rndRange(ANCHOR_CD_MIN, ANCHOR_CD_MAX);
                e.swingT = 0.3f;
                audio.playAt(SND_KNIFE, e.pos + Vec3(0, 1.3f, 0), cameraPos(), cameraRight(), 0.55f, 1.3f);
            } else {
                e.atkT = 0.8f;
                audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.5f, 0), cameraPos(), cameraRight(), 0.35f, 1.5f);
            }
            return;
        }
        if (dist < 1.9f) {
            if (e.attackT <= 0.0f) meleeHit(10.0f, 1.4f, 0.3f);
        } else if (!los || dist > 18.0f) {
            aiMoveTo(e, tpos, speed, dt, los ? 11.0f : 1.8f);
        } else if (dist < 7.0f) {
            aiStep(e, -dir, speed * 0.9f, dt);                         // too close: back off, keep the tendril range
        } else {
            Vec3 side(-dir.z, 0, dir.x);
            aiStep(e, side * std::sin(gameTime * 0.9f + e.seed), speed * 0.45f, dt);
        }
        break;
    }
    // ---------------------------------------------------------------- TELEPORTER: blinks around you, then claws
    case ZK_TELEPORTER: {
        auto zap = [&](const Vec3& p) {
            int n = fxCount(14);
            for (int i = 0; i < n; i++) {
                Particle sp;
                sp.pos = p + Vec3(rndRange(-0.4f, 0.4f), rndRange(0.1f, 1.6f), rndRange(-0.4f, 0.4f));
                sp.vel = Vec3(rndRange(-1.5f, 1.5f), rndRange(0.2f, 1.8f), rndRange(-1.5f, 1.5f));
                sp.color = Vec3(0.7f, 0.4f, 1.4f); sp.life = sp.maxLife = rndRange(0.25f, 0.5f);
                sp.size0 = 0.10f; sp.size1 = 0.02f; sp.alpha = 0.9f; sp.additive = 1;
                fx.ps.push_back(sp);
            }
            audio.playAt(SND_ZOMBIE_GROWL, p + Vec3(0, 1.2f, 0), cameraPos(), cameraRight(), 0.4f, 2.0f);
        };
        if (e.atkKind == 2) {                                          // materialising: 0.4 s, no attack
            e.atkT -= dt;
            e.tele = clampf(e.atkT / 0.4f, 0.0f, 1.0f);
            if (e.atkT <= 0.0f) { e.atkKind = 0; e.tele = 0.0f; e.blinkT = rndRange(2.2f, 3.6f); }
            break;
        }
        if (e.atkKind == 1) {                                          // 0.35 s wind-up, then vanish
            e.atkT -= dt;
            e.tele = clampf(1.0f - e.atkT / 0.35f, 0.0f, 1.0f);
            if (e.atkT <= 0.0f) {
                Vec3 dest;
                bool ok = false;
                for (int i = 0; i < 6 && !ok; i++) {
                    dest = ringPoint(tpos, 2.6f, 6.0f);
                    Vec3 fl = dest - tpos;
                    fl.y = 0;
                    float fd = length(fl);
                    if (fd < 1.8f || fd > 8.0f) continue;
                    if (nav.ready() && !nav.walkable(dest)) continue;
                    ok = true;
                }
                if (!ok) {                                             // nowhere good: retry shortly, stay put
                    e.atkKind = 0;
                    e.tele = 0.0f;
                    e.blinkT = 0.5f;
                    break;
                }
                zap(e.pos);                                            // dissolve at the old spot
                e.pos = dest;
                e.path.clear();
                e.pathIdx = 0;
                e.stuckRef = e.pos;
                e.stuckT = 0;
                zap(e.pos);                                            // appear at the new one
                e.atkKind = 2;
                e.atkT = 0.4f;
                e.tele = 1.0f;
            }
            return;
        }
        e.tele = 0.0f;
        if (dist < 1.9f * 0.92f && e.attackT <= 0.0f) {
            meleeHit(5.0f, 5.0f, 0.3f);
            e.blinkT = 0.6f;                                           // hit and vanish
            break;
        }
        e.blinkT -= dt;
        if (e.blinkT <= 0.0f && dist > 2.0f && !e.passive) {
            e.atkKind = 1;
            e.atkT = 0.35f;
            return;
        }
        aiMoveTo(e, tpos, speed, dt, 1.2f);
        break;
    }
    default: break;
    }
}
