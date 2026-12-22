// RPG launcher: game integration (rocket flight, blast, knockback, launched bodies, LAN impulses, rendering).
// Pure maths and the tuning table live in rpg.h / rpg.cpp. See docs/rpg.md for the authority model.
#include "game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
// Effects-only random stream: particles never consume the gameplay RNG (keeps tests and LAN deterministic).
unsigned g_rpgFx = 0x51ED270Bu;
float fr01() { g_rpgFx ^= g_rpgFx << 13; g_rpgFx ^= g_rpgFx >> 17; g_rpgFx ^= g_rpgFx << 5; return (g_rpgFx & 0xFFFFFFu) / 16777216.0f; }
float frr(float a, float b) { return a + (b - a) * fr01(); }
Particle mk(const Vec3& pos, const Vec3& vel, const Vec3& col, float life, float s0, float s1, float alpha, int additive, int tex) {
    Particle p;
    p.pos = pos; p.vel = vel; p.color = col;
    p.life = p.maxLife = life;
    p.size0 = s0; p.size1 = s1; p.alpha = alpha;
    p.additive = additive; p.texKind = tex;
    return p;
}
// squared distance between segments p1-q1 and p2-q2 (swept capsule test)
float segDist2(const Vec3& p1, const Vec3& q1, const Vec3& p2, const Vec3& q2) {
    Vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r), s, t;
    if (a <= 1e-8f && e <= 1e-8f) return dot(r, r);
    if (a <= 1e-8f) { s = 0; t = clampf(f / e, 0, 1); }
    else {
        float c = dot(d1, r);
        if (e <= 1e-8f) { t = 0; s = clampf(-c / a, 0, 1); }
        else {
            float b = dot(d1, d2), den = a * e - b * b;
            s = den > 1e-8f ? clampf((b * f - c * e) / den, 0, 1) : 0;
            t = (b * s + f) / e;
            if (t < 0) { t = 0; s = clampf(-c / a, 0, 1); }
            else if (t > 1) { t = 1; s = clampf((b - c) / a, 0, 1); }
        }
    }
    return length2((p1 + d1 * s) - (p2 + d2 * t));
}
// blast config for one rocket: the live table with the rocket's own (authority chosen) radius and damage budgets
rpg::Config rocketConfig(const Grenade& g) {
    rpg::Config c = rpg::config();
    if (g.radius > 0) c.radius = g.radius;
    if (g.selfDmg >= 0) c.damage = g.selfDmg;
    if (g.dmg > 0) c.enemyDamage = g.dmg;
    return c;
}
} // namespace

float Game::rpgNextSeed() {
    rpgs.seed = rpgs.seed * 1664525u + 1013904223u;
    return (rpgs.seed >> 8) / 16777216.0f;
}

// ---------------------------------------------------------------------------------------------- firing
void Game::rpgFire(const Vec3& muzzle, const Vec3& aimDir, const Vec3& eye) {
    const rpg::Config c = rocketArenaOn()?rocketRiotRocketConfig():rpg::config();
    // The viewmodel muzzle may extend through a close wall. Spawn on the
    // shooter's side of that wall, so the first sweep can actually hit it.
    Vec3 launch = muzzle;
    const Vec3 eyeToMuzzle = muzzle - eye;
    const float muzzleDistance = length(eyeToMuzzle);
    float obstruction = 0; Vec3 obstructionNormal;
    if (muzzleDistance > 1e-5f && rayWorld(eye, eyeToMuzzle / muzzleDistance, muzzleDistance + .06f, obstruction, obstructionNormal))
        launch = eye + eyeToMuzzle / muzzleDistance * std::max(0.f, obstruction - .08f);
    // aim at the point under the crosshair, with the small drop of the boosted flight compensated
    float tHit = 0; Vec3 n;
    float dist = rayBallistic(eye, aimDir, 120.0f, tHit, n) ? tHit : 90.0f;
    float et = 0, mult = 1; int ei = -1;
    if (rayEnemy(eye, aimDir, dist, et, ei, mult)) dist = et;
    float carDistance=0;
    if(deathRaceRayCar(eye,aimDir,dist,carDistance,race.teamOf(pvpLocalId()),true)>=0)dist=carDistance;
    Vec3 ballAim;
    if (knockoutOn() && knockoutBallHit(eye, eye + aimDir * dist, ballAim)) dist = length(ballAim - eye);
    dist = std::max(dist, 2.0f);
    const float tFlight = dist / std::max(1.0f, 0.5f * (c.launchSpeed + c.speed));
    Vec3 target = eye + aimDir * dist + Vec3(0, 0.5f * c.gravity * tFlight * tFlight, 0);
    Vec3 dir = normalize(target - launch);
    if (dot(dir, aimDir) < 0.5f) dir = aimDir;      // muzzle inside a wall: fly straight

    rpg::Flight f;
    rpg::flightLaunch(f, launch, dir, player.vel, c);
    Grenade g;
    g.pos = launch; g.vel = f.vel; g.origin = launch;
    g.rocket = true; g.impact = true; g.type = GT_FRAG;
    g.fuse = std::min(4.0f, c.lifetime);            // the wire format bounds the fuse; the rocket uses rocketAge / lifetime
    g.radius = c.radius;
    if(rocketArenaOn())g.radius=rocketRiotBlastRadius();
    g.dmg = c.enemyDamage * gunDamageMul();
    g.selfDmg = c.damage;
    g.armDist = c.armDistance;
    g.heading = dir;
    if(rocketArenaOn()) {
        g.dmg=RIOT_ENEMY_DAMAGE;g.selfDmg=RIOT_SELF_DAMAGE;
        if(const auto* me=pvpm.find(pvpLocalId()))g.airLife=me->life;
        hfx.stats.shotsFired++;
        if(!net.active()||net.isHost())pvpm.noteFire(pvpLocalId(),false,false);
    }
    throwSubmit(g);
    grenadesList.push_back(g);

    // launch feedback: backblast cone behind the tube, muzzle fire and a big smoke puff
    Vec3 back = -aimDir;
    float tb = 0; Vec3 nb;
    bool wallBehind = rayWorld(eye, back, 3.0f, tb, nb);
    int nd = fxCount(wallBehind ? 22 : 15);
    for (int i = 0; i < nd; i++) {
        Particle p = mk(eye + back * 0.45f + Vec3(0, -0.1f, 0), back * frr(3.0f, 9.0f) + Vec3(frr(-1.6f, 1.6f), frr(-0.3f, 1.3f), frr(-1.6f, 1.6f)),
                        Vec3(0.70f, 0.66f, 0.58f), frr(0.6f, 1.3f) * c.particleDuration, 0.18f, frr(0.8f, 1.4f), 0.45f, 0, 3);
        p.drag = 2.4f; p.rot = fr01() * 6.28f;
        fx.ps.push_back(p);
    }
    for (int i = 0; i < 5; i++) {
        Particle p = mk(eye + back * 0.5f, back * frr(4, 10) + Vec3(frr(-1, 1), frr(-0.5f, 0.5f), frr(-1, 1)), Vec3(1.0f, 0.62f, 0.22f),
                        frr(0.08f, 0.16f), 0.3f, 0.9f, 0.9f, 1, 5);
        fx.ps.push_back(p);
    }
    for (int i = 0; i < 6; i++) {
        Particle p = mk(muzzle, dir * frr(1, 4) + Vec3(frr(-0.5f, 0.5f), frr(0, 0.8f), frr(-0.5f, 0.5f)), Vec3(0.62f, 0.62f, 0.62f),
                        frr(0.6f, 1.2f), 0.14f, 0.7f, 0.42f, 0, 3);
        fx.ps.push_back(p);
    }
    addWeaponFlash(muzzle, dir, W_RPG);
    audio.play(SND_EXPLOSION, 0.42f, 0.0f, 1.65f);       // sharp launch crack
    audio.play(SND_AIR_RELEASE, 0.55f, 0.0f, 1.25f);     // motor whoosh
    player.shake = std::min(1.4f, player.shake + 0.22f * c.shakeIntensity);
}

// ---------------------------------------------------------------------------------------------- flight
bool Game::rpgStepRocket(Grenade& g, float dt, bool authority) {
    const rpg::Config c = rocketArenaOn()?rocketRiotRocketConfig():rpg::config();
    (void)authority;
    if (g.restT >= 0.0f) {                       // detonation delay: rests on the impact point, fizzing
        g.restT -= dt; g.pos = g.restAt; g.vel = Vec3();
        if (fxRoom(30) && fr01() < dt * 40) fx.ps.push_back(mk(g.pos, Vec3(frr(-1, 1), frr(1, 3), frr(-1, 1)), Vec3(1, 0.8f, 0.4f), 0.2f, 0.05f, 0.02f, 1, 1, 0));
        return g.restT <= 0.0f;
    }
    rpg::Flight f; f.pos = g.pos; f.vel = g.vel; f.age = g.rocketAge;
    const Vec3 prev = g.pos;
    rpg::flightStep(f, dt, c);
    g.rocketAge = f.age; g.vel = f.vel;
    Vec3 d = f.pos - prev;
    float len = length(d);
    if (len > 1e-6f) g.heading = d / len;
    bool boom = false;
    Vec3 at = f.pos;
    if (len > 1e-6f) {
        float tHit = 0; Vec3 n, ballContact;
        const bool worldContact = deathRaceOn()?rayBallistic(prev,d/len,len+.06f,tHit,n):rayWorld(prev, d / len, len + 0.06f, tHit, n);
        const bool ballContacted = knockoutOn() && knockoutBallHit(prev, f.pos, ballContact);
        if (ballContacted && (!worldContact || length2(ballContact - prev) < tHit * tHit)) {
            // Sweep the actual ball surface, then stop on the incoming side.
            // Comparing first contacts prevents a ball behind cover absorbing a rocket.
            boom = true; at = ballContact - d / len * .04f;
        } else if (worldContact) {
            boom = true;
            at = prev + (d / len) * std::max(0.0f, tHit - 0.05f) + n * 0.25f;   // blast centre just in front of the surface
        }
        // Hitscan intentionally ignores entry distances <= .001. Rockets
        // cannot: a clipped muzzle or a contact exactly on a face must end
        // the flight rather than letting it travel through the solid.
        if (!boom) for (const auto& box : colliders) {
            if (box.flags & CF_NO_BULLET) continue;
            float enter = 0, leave = 0;
            if (rayAABB(prev, d / len, box, enter, leave) && enter <= .001f && leave > .001f) {
                boom = true; at = prev - d / len * .08f; break;
            }
        }
    }
    if(deathRaceOn()&&len>.001f){float hit;const float limit=boom?std::min(len,length(at-prev)):len;
        if(deathRaceRayCar(prev,d/len,limit,hit,race.teamOf(g.throwOwner))>=0){boom=true;at=prev+d/len*std::max(0.f,hit-.08f);}
        float trapT;if(deathRaceRayTrap(prev,d/len,boom?std::min(len,length(at-prev)):len,trapT)>=0){boom=true;at=prev+d/len*std::max(0.f,trapT-.08f);}
    }
    if(evoDogsOn()&&len>.001f){
        float limit=boom?std::min(len,length(at-prev)):len;
        for(const auto& pair:evoDogs.owners)if(pair.first!=g.throwOwner)for(const auto& dog:pair.second.dogs){float hit;if(evoDogRay(dog,prev,d/len,limit,hit)){limit=hit;boom=true;at=prev+d/len*std::max(0.f,hit-.04f);}}
    }
    if (!boom) {                                  // ground (terrain, ramps, upper floors)
        float gy = groundHeightAt(f.pos.x, f.pos.z, 0.05f, prev.y + 0.3f, 0.6f);
        if (f.pos.y <= gy + 0.05f) { boom = true; at = Vec3(f.pos.x, gy + 0.25f, f.pos.z); }
    }
    if (!boom) {
        Vec3 clamped = f.pos; clampToWorld(clamped);
        if (length2(clamped - f.pos) > 1e-6f) { boom = true; at = clamped; }
    }
    if (!boom) for (auto& e : enemies) {
        if (!e.alive || e.coopBotId) continue;
        if (e.pvpBotId && e.pvpBotId == g.throwOwner) continue;
        float sc = e.scale > 0.0f ? e.scale : 1.0f, rr = 0.55f * sc;
        if (segDist2(prev, f.pos, e.pos, e.pos + Vec3(0, 1.9f * sc, 0)) < rr * rr) { boom = true; at = f.pos; break; }
    }
    if (!boom && pvpOn() && !net.active() && g.throwOwner != pvpLocalId() && player.health > 0)
        if (segDist2(prev, f.pos, player.pos, player.pos + Vec3(0, actorTop(pvpLocalId()), 0)) < 0.3f) { boom = true; at = f.pos; }
    if (!boom && net.active()) for (auto& p : net.players()) if (p.alive && p.id != g.throwOwner && net.blastEligible(g.throwOwner, p.id, g.throwTeam)) {
        Vec3 base = p.local ? player.pos : Vec3(p.x, p.y, p.z);
        if(rocketArenaOn()&&!p.local) {
            const auto* life=pvpm.find(p.id);
            if(!life||!life->present||!life->alive)continue;
            base=life->pos;
        }
        if (segDist2(prev, f.pos, base, base + Vec3(0, actorTop(p.id), 0)) < 0.3f) { boom = true; at = f.pos; break; }
    }
    const bool expired = g.rocketAge >= c.lifetime;
    if (!boom && !expired) { g.pos = f.pos; return false; }
    g.pos = boom ? at : f.pos;
    if (boom && c.detonationDelay > 0.0f && !expired) { g.restT = c.detonationDelay; g.restAt = g.pos; g.vel = Vec3(); return false; }
    return true;
}

void Game::rpgTrail(const Grenade& g, float dt) {
    const rpg::Config& c = rpg::config();
    Vec3 h = length2(g.heading) > 0.01f ? g.heading : normalize(g.vel + Vec3(0, 1e-4f, 0));
    Vec3 nozzle = g.pos - h * 0.45f;
    // motor flame: one bright, very short blob per frame at the nozzle
    Particle fl = mk(nozzle, -h * 3.0f, Vec3(1.0f, 0.78f, 0.38f), 0.05f, 0.28f, 0.12f, 1.0f, 1, 5);
    fx.ps.push_back(fl);
    // smoke trail density follows distance travelled, not frame rate
    Grenade& gm = const_cast<Grenade&>(g);
    gm.trailT += length(g.vel) * dt;
    int spawned = 0;
    while (gm.trailT > 0.55f && spawned < 6) {
        gm.trailT -= 0.55f; spawned++;
        float back = gm.trailT;
        Vec3 p0 = nozzle - h * back;
        Particle s = mk(p0, Vec3(frr(-0.3f, 0.3f), frr(0.1f, 0.6f), frr(-0.3f, 0.3f)), Vec3(0.72f, 0.72f, 0.70f) * frr(0.85f, 1.0f),
                        frr(1.6f, 2.6f) * c.particleDuration, 0.16f, frr(0.9f, 1.4f), 0.46f, 0, 3);
        s.drag = 1.4f; s.gravity = -0.15f; s.rot = fr01() * 6.28f; s.rotVel = frr(-0.8f, 0.8f);
        fx.ps.push_back(s);
        if (fxRoom(40)) {
            Particle e = mk(p0, -h * frr(1, 3) + Vec3(frr(-0.4f, 0.4f), frr(-0.4f, 0.4f), frr(-0.4f, 0.4f)), Vec3(1.0f, frr(0.5f, 0.7f), 0.2f),
                            frr(0.10f, 0.22f), 0.20f, 0.05f, 0.9f, 1, 5);
            fx.ps.push_back(e);
        }
    }
    if (gm.trailT > 0.55f) gm.trailT = 0;
}

// ---------------------------------------------------------------------------------------------- blast
void Game::rpgBlastFx(const Vec3& at, float radius, const Vec3& heading, bool local) {
    const rpg::Config& c = rpg::config();
    const float pd = c.particleDuration;
    (void)heading;
    explodeFx(at, radius);                    // fireball, smoke column, debris, sparks, ground rings, scorch decals
    float sc = clampf(radius / 6.0f, 0.6f, 2.2f);
    // white-hot core flash
    fx.ps.push_back(mk(at, Vec3(), Vec3(1.0f, 0.97f, 0.9f), 0.09f, 2.5f * sc, 9.0f * sc, 1.0f, 1, 2));
    // spherical shockwave (camera facing rings) expanding past the blast radius
    Particle s1 = mk(at, Vec3(), Vec3(1.0f, 0.92f, 0.8f), 0.32f, 0.5f, radius * 2.4f, 0.55f, 1, 4); s1.rot = fr01() * 6.28f;
    Particle s2 = mk(at, Vec3(), Vec3(0.85f, 0.85f, 0.85f), 0.55f, 0.5f, radius * 3.2f, 0.30f, 0, 4); s2.rot = fr01() * 6.28f;
    fx.ps.push_back(s1); fx.ps.push_back(s2);
    // extra fire tongues
    int nf = fxCount(10);
    for (int i = 0; i < nf; i++) {
        Vec3 d = normalize(Vec3(frr(-1, 1), frr(0.0f, 1.2f), frr(-1, 1)));
        Particle p = mk(at + d * frr(0.2f, 1.0f) * sc, d * frr(3, 8), Vec3(1.0f, frr(0.38f, 0.62f), 0.1f), frr(0.5f, 0.9f) * pd, 0.9f * sc, frr(2.4f, 3.6f) * sc, 0.85f, 1, 5);
        p.drag = 3.2f; p.delay = frr(0, 0.08f); p.rot = fr01() * 6.28f; p.rotVel = frr(-2, 2);
        fx.ps.push_back(p);
    }
    // lingering smoke cloud that hangs and drifts
    int ns = fxCount(10);
    for (int i = 0; i < ns; i++) {
        float gr = frr(0.16f, 0.26f);
        Particle p = mk(at + Vec3(frr(-1.4f, 1.4f), frr(0.0f, 1.6f), frr(-1.4f, 1.4f)) * sc, Vec3(frr(-0.6f, 0.6f), frr(0.3f, 1.1f), frr(-0.6f, 0.6f)),
                        Vec3(gr, gr, gr * 0.97f), frr(5.0f, 8.0f) * pd, 1.6f * sc, frr(4.5f, 6.0f) * sc, 0.55f, 0, 3);
        p.drag = 1.1f; p.gravity = -0.08f; p.delay = frr(0.2f, 0.7f); p.rot = fr01() * 6.28f; p.rotVel = frr(-0.3f, 0.3f);
        fx.ps.push_back(p);
    }
    // glowing embers drifting down
    int ne = fxCount(12);
    for (int i = 0; i < ne; i++) {
        Vec3 d = normalize(Vec3(frr(-1, 1), frr(0.3f, 1.4f), frr(-1, 1)));
        Particle p = mk(at, d * frr(4, 11), Vec3(1.0f, frr(0.45f, 0.7f), 0.15f), frr(0.9f, 1.8f) * pd, 0.05f, 0.02f, 1.0f, 1, 0);
        p.gravity = 6.0f; p.drag = 1.0f; p.streak = 0.18f;
        fx.ps.push_back(p);
    }
    LightFx lf; lf.pos = at + Vec3(0, 0.8f, 0); lf.color = Vec3(1.0f, 0.55f, 0.2f); lf.radius = 22.0f + radius; lf.t = lf.maxT = 0.75f * pd;
    lightFx.push_back(lf);

    audio.playAt(SND_EXPLOSION, at, cameraPos(), cameraRight(), 1.0f, 0.82f);
    audio.playAt(SND_AIR_IMPACT, at, cameraPos(), cameraRight(), 0.8f);
    audio.playAt(SND_EXPLODE_TAIL, at, cameraPos(), cameraRight(), 0.7f, 0.8f);
    if (local) alertEnemies(at, 70.0f);

    if (state == ST_PLAY) {
        float dist = length(cameraPos() - at);
        float sk = rpg::shakeAmount(dist, c);
        player.shake = std::min(1.8f, player.shake + sk);
        if (dist < radius * 0.6f) {
            rpgs.flash = std::max(rpgs.flash, clampf(1.0f - dist / (radius * 0.6f), 0.0f, 1.0f) * 0.75f);
            audio.playTinnitus(1.2f + 2.5f * (1.0f - dist / (radius * 0.6f)));
            rpgs.ringing = std::max(rpgs.ringing, 2.0f);
        }
    }
}

void Game::rpgBlast(Grenade& g, const Vec3& at) {
    const rpg::Config c = rocketConfig(g);
    rpgs.blasts++; rpgs.lastBlast = at;
    g.alive = false;
    const Vec3 heading = length2(g.heading) > 0.01f ? normalize(g.heading) : Vec3();
    rpgBlastFx(at, c.radius, heading, true);
    const float R = c.radius;
    auto exposed = [&](const Vec3& base, int id) {   // any of legs / torso / head (as posed) visible from the blast centre
        if (length(base + Vec3(0, 0.9f, 0) - at) < 0.9f) return true;
        return lineOfSight(at, actorPoint(id, base, AP_CENTRE)) || lineOfSight(at, actorPoint(id, base, AP_HEAD)) || lineOfSight(at, actorPoint(id, base, AP_LEGS));
    };
    auto distTo = [&](const Vec3& base) { return length(base + Vec3(0, 0.9f, 0) - at); };
    const bool lan = net.active();
    const int owner = g.throwOwner ? g.throwOwner : (pvpOn() ? pvpLocalId() : (lan ? net.myId() : 1));
    deathRaceBlast(at,R,rpg::enemyDamage(0,c),owner);

    // ---- AI soldiers / zombies / PvP bots
    if (!g.owner) {
        bool savedCredit = creditKill;
        creditKill = !lan || g.throwOwner == net.myId() || g.throwOwner == 0;
        NetPlayer* shooter = lan ? net.findById(g.throwOwner) : nullptr;
        hfx.shooter = shooter ? shooter->name : std::string(); hfx.shooterWeapon = shooter ? shooter->weapon : -1; hfx.srcTag = "RPG";
        for (auto& e : enemies) {
            if (!e.alive || e.coopBotId) continue;
            if (pvpOn() && e.pvpBotId) continue;               // PvP bots are participants: handled through pvpm below
            float sc = e.scale > 0 ? e.scale : 1.0f;
            Vec3 centre = e.pos + Vec3(0, 0.9f * sc, 0);
            float d = length(centre - at);
            if (d >= R || !exposed(e.pos, 0)) continue;
            damageEnemy(e, rpg::enemyDamage(d, c), false, centre, false, W_RPG);
            if (e.alive) { e.hurtT = std::max(e.hurtT, 0.6f); rpgLaunchEnemy(e, rpg::knockbackImpulse(at, centre, heading, c), at); }
        }
        creditKill = savedCredit; hfx.shooter.clear(); hfx.shooterWeapon = -1; hfx.srcTag = nullptr;
    }

    // ---- players
    if (!lan && !pvpOn()) {                               // solo / co-op offline: the local player is the shooter
        if (state == ST_PLAY && player.health > 0) {
            float d = distTo(player.pos);
            if (d < R && exposed(player.pos, pvpLocalId())) {
                float dmg = rpg::playerDamage(d, true, c);
                if (dmg > 0.01f) damagePlayer(dmg, at);
                rpg::Impulse imp = rpg::knockbackImpulse(at, player.pos + Vec3(0, 0.9f, 0), heading, c);
                if (imp.scale > 0) rpgLaunchLocal(imp.v, at);
            }
        }
    } else if (pvpOn() && !lan) {                         // offline PvP: host-equivalent authority over pvpm
        for (auto& p : pvpm.pl) {
            if (!p.present || !p.alive) continue;
            const bool local = p.id == pvpLocalId();
            Enemy* body = nullptr;
            if (!local) for (auto& e : enemies) if (e.pvpBotId == p.id) { body = &e; break; }
            Vec3 base = local ? player.pos : (body ? body->pos : p.pos);
            float d = distTo(base);
            if (d >= R || !exposed(base, p.id)) continue;
            const bool self = p.id == owner;
            bool hit = pvpDamage(owner, p.id, rpg::playerDamage(d, self, c), false, at, W_RPG);
            if (!hit && !self) continue;                  // teammates / protected players are not shoved either
            rpg::Impulse imp = rpg::knockbackImpulse(at, base + Vec3(0, 0.9f, 0), heading, c);
            if (imp.scale <= 0) continue;
            if (local) rpgLaunchLocal(imp.v, at);
            else if (body && body->alive) rpgLaunchEnemy(*body, imp, at);
        }
    } else if (net.isHost()) {                            // LAN host: damage + one reliable impulse per remote victim
        for (auto& p : net.players()) {
            if (!net.blastEligible(g.throwOwner, p.id, g.throwTeam)) continue;
            Vec3 base = p.local ? player.pos : Vec3(p.x, p.y, p.z);
            float d = distTo(base);
            if (d >= R || !exposed(base, p.id)) continue;
            const bool self = p.id == g.throwOwner || (g.throwOwner == 0 && p.local);
            float dmg = rpg::playerDamage(d, self, c);
            if (dmg > 0.01f) {
                if (pvpOn()) pvpDamage(g.throwOwner > 0 ? g.throwOwner : -1, p.id, dmg, false, at, W_RPG);
                else net.blastHit(g.throwOwner, p.id, dmg, at.x, at.z, g.throwTeam, W_RPG);
            }
            rpg::Impulse imp = rpg::knockbackImpulse(at, base + Vec3(0, 0.9f, 0), heading, c);
            if (imp.scale <= 0) continue;
            if (p.local) rpgLaunchLocal(imp.v, at);
            else {
                char b[200];
                snprintf(b, sizeof b, "RK %d %d %d %.3f %.3f %.3f %.3f %.3f %.3f", throwEpoch, g.throwId, ++rpgs.serial,
                         imp.v.x, imp.v.y, imp.v.z, at.x, at.y, at.z);
                net.sendThrowable(b, true, p.id);
            }
        }
    }

    // ---- loose grenades get shoved too (host-owned, replicated by their snapshots)
    for (auto& o : grenadesList) {
        if (!o.alive || o.rocket || &o == &g || o.type == GT_AIR) continue;
        Vec3 dv = o.pos - at; float d = length(dv);
        if (d >= R || d < 1e-3f) continue;
        o.vel += dv / d * (14.0f * rpg::falloff(d, R, c.knockbackFalloff)) + Vec3(0, 3.0f * rpg::falloff(d, R, 1), 0);
    }
    evoDogsBlast(at,R,rpg::playerDamage(0,false,c),W_RPG,owner);
    structureBlast(at, R, c.enemyDamage, owner, W_RPG);
    sentryBlast(at,R,c.enemyDamage,g.owner?-1:owner);
}

// ---------------------------------------------------------------------------------------------- launched bodies
namespace {
// SKYFALL victim-launch cap: the deck is R14 with spawns on an R8 ring, so
// the global feel-retuned launches (Flint-Knock 13/9, dropkick 15.5/10.5)
// would ring a victim out from anywhere, including dead centre. In-mode
// every launch is scaled down to at most 12 flat / 8.5 up (~10 m to first
// touchdown plus the ground bounce): still a ring-out from the outer half
// of the deck, recoverable from the middle. This replaces the old
// scale-up of the pre-retune 8/4.5 Flint shove (SKY_ENEMY_KNOCK_SCALE in
// new_modes.h, now unused by this path). Every victim path funnels through
// rpgLaunchLocal / rpgLaunchEnemy - bot shove, host RK impulse, client
// RK read - so capping here covers solo and LAN exactly once.
Vec3 skyfallKnockScale(const Vec3& v, bool skyfall) {
    if (!skyfall) return v;
    const float flat = std::sqrt(v.x * v.x + v.z * v.z);
    float scale = 1.0f;
    if (flat > 12.0f) scale = std::min(scale, 12.0f / flat);
    if (v.y > 8.5f) scale = std::min(scale, 8.5f / v.y);
    return v * scale;
}
} // namespace

void Game::rpgLaunchLocal(const Vec3& impulseIn, const Vec3& blast) {
    if(deathRaceOn())return; // Vehicle motion owns both seats, even during a swap.
    if ((state != ST_PLAY && !(state == ST_PAUSE && net.active())) || player.health <= 0) return;
    if (!std::isfinite(impulseIn.x + impulseIn.y + impulseIn.z)) return;
    const Vec3 impulse = skyfallKnockScale(impulseIn, skyfallOn());
    const rpg::Config& c = rpg::config();
    rpg::Impulse imp; imp.v = impulse; imp.scale = 1;
    player.vel = rpg::applyImpulse(player.vel, imp, c);
    if (player.vel.y > 0.5f) { player.onGround = false; player.pos.y += 0.02f; }
    else if (length2(Vec3(player.vel.x, 0, player.vel.z)) > 36.0f) player.onGround = false;
    if (player.onGround) return;                          // a weak push on the ground is just a shove
    player.mantleT = 0; player.sprinting = false; sprintLatch = false;
    Vec3 away = player.pos - blast;
    rpg::launchBegin(player.launch, player.vel, length2(away) > 1e-6f ? normalize(away) : Vec3(0, 1, 0), (unsigned)(rpgNextSeed() * 4294967040.0f), c);
    rpgs.launches++;
    audio.play(SND_JUMP, 0.5f, 0.0f, 0.8f);
}

void Game::rpgLaunchEnemy(Enemy& e, const rpg::Impulse& impIn, const Vec3& blast) {
    // PvP bots are passive-flagged participants, not scenery: exempt them
    // from the passive refusal or Flint-Knock / dropkick can never move a
    // bot (the SKYFALL solo P0). True passive AI stays unlaunchable.
    if (!e.alive || impIn.scale <= 0 || e.creature >= 0 || e.type == ET_BOSS ||
        (e.passive && !e.pvpBotId)) return;
    rpg::Impulse imp = impIn;
    imp.v = skyfallKnockScale(imp.v, skyfallOn());
    const rpg::Config& c = rpg::config();
    e.flyVel = rpg::applyImpulse(e.launch.active ? e.flyVel : Vec3(), imp, c);
    if (e.flyVel.y < 2.0f && length2(Vec3(e.flyVel.x, 0, e.flyVel.z)) < 25.0f) { e.flyVel = Vec3(); return; }
    e.pos.y += 0.02f;
    Vec3 away = e.pos - blast;
    rpg::launchBegin(e.launch, e.flyVel, length2(away) > 1e-6f ? normalize(away) : Vec3(0, 1, 0), (unsigned)(rpgNextSeed() * 4294967040.0f), c);
    rpgs.launches++;
}

void Game::rpgUpdateEnemyFlight(Enemy& e, float dt) {
    const rpg::Config& c = rpg::config();
    if (!e.launch.active) { rpg::launchStep(e.launch, dt, true); e.staggerT = std::max(e.staggerT, e.launch.recover); return; }
    float sc = e.scale > 0 ? e.scale : 1.0f;
    const float rad = 0.34f * sc, hull = 1.8f * sc;
    int n = clampInt((int)std::ceil(dt * 120.0f), 1, 12);
    float h = dt / n;
    bool grounded = false;
    for (int i = 0; i < n && !grounded; i++) {
        const bool lowGravity=e.pvpBotId&&rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY);
        e.flyVel.y = std::max(lowGravity?-8.5f:-40.0f, e.flyVel.y - 20.0f * (lowGravity?.35f:1.f) * h);
        Vec3 delta(e.flyVel.x * h, 0, e.flyVel.z * h), before = e.pos;
        moveCircle(e.pos, rad, delta, hull, AIR_STEP_HEIGHT);
        clampToWorld(e.pos);
        if (std::fabs(e.pos.x - before.x) < std::fabs(delta.x) - 1e-4f) e.flyVel.x = -e.flyVel.x * c.restitution;
        if (std::fabs(e.pos.z - before.z) < std::fabs(delta.z) - 1e-4f) e.flyVel.z = -e.flyVel.z * c.restitution;
        float newY = e.pos.y + e.flyVel.y * h;
        if (e.flyVel.y > 0) {
            float ceil = ceilingHeightAt(e.pos.x, e.pos.z, rad, e.pos.y + 0.05f);
            if (newY + hull > ceil) { newY = std::max(e.pos.y, ceil - hull); e.flyVel.y = -e.flyVel.y * c.restitution * 0.5f; }
        }
        float gA = groundHeightAt(e.pos.x, e.pos.z, rad, e.pos.y, AIR_STEP_HEIGHT);
        if (e.flyVel.y <= 0 && newY <= gA) {
            float impact = -e.flyVel.y;
            e.pos.y = gA;
            if (impact > 7.0f && e.launch.bounces < 2) {      // ragdoll bounce(s), then the body stays down
                // Feel retune: rebound was impact*restitution*0.55 (~0.17x, a
                // 0.1 m hop nobody saw). 0.34x capped at 4.6 reads as the body
                // hitting and skidding on; a second, smaller bounce is allowed
                // for genuinely huge flights (rebound must clear 7 again).
                e.launch.bounces++; e.flyVel.y = std::min(4.6f, impact * 0.34f); e.flyVel.x *= 0.7f; e.flyVel.z *= 0.7f;
                audio.playAt(SND_LAND, e.pos, cameraPos(), cameraRight(), 0.5f, 0.8f);
            } else {
                rpg::launchLand(e.launch, impact, c);
                e.flyVel = Vec3(); grounded = true;
                audio.playAt(SND_LAND, e.pos, cameraPos(), cameraRight(), 0.45f, 0.85f);
            }
        } else e.pos.y = newY;
    }
    if (e.launch.active && e.launch.t > 10.0f) { rpg::launchLand(e.launch, 0, c); e.flyVel = Vec3(); }
    rpg::launchStep(e.launch, dt, !e.launch.active);
    e.yaw += e.launch.yawV * dt;
}

void Game::rpgUpdateLocal(float dt, bool grounded) {
    rpg::launchStep(player.launch, dt, grounded && !player.launch.active);
    rpgs.flash = std::max(0.0f, rpgs.flash - dt * 2.2f);
    rpgs.ringing = std::max(0.0f, rpgs.ringing - dt);
    if (player.health <= 0 || state == ST_DEAD) { player.launch = rpg::Launch(); }
}

// Launched local player: substepped ballistic integration through the ordinary collision queries.
// Never teleports: every substep moves at most ~0.3 m through moveCircle, so bodies cannot tunnel or stick in walls.
bool Game::rpgMoveLaunched(float dt, float hull, float radius) {
    const rpg::Config& c = rpg::config();
    rpg::Launch& L = player.launch;
    int n = clampInt((int)std::ceil(dt * 120.0f), 1, 12);
    float h = dt / n;
    bool landed = false;
    for (int i = 0; i < n && !landed; i++) {
        player.vel.y = std::max(rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY)?-8.5f:-40.0f, player.vel.y - 20.0f * rocketRiotGravityScale() * h);
        Vec3 delta(player.vel.x * h, 0, player.vel.z * h), before = player.pos;
        moveCircle(player.pos, radius, delta, hull, AIR_STEP_HEIGHT);
        clampToWorld(player.pos);
        bool bx = std::fabs(player.pos.x - before.x) < std::fabs(delta.x) - 1e-4f;
        bool bz = std::fabs(player.pos.z - before.z) < std::fabs(delta.z) - 1e-4f;
        if (bx || bz) {                                   // wall slam: bounce off with restitution
            float vn = std::sqrt((bx ? player.vel.x * player.vel.x : 0) + (bz ? player.vel.z * player.vel.z : 0));
            if (bx) player.vel.x = -player.vel.x * c.restitution;
            if (bz) player.vel.z = -player.vel.z * c.restitution;
            if (vn > 5.0f && L.wallCooldown <= 0) {
                L.wallCooldown = 0.25f; L.bounces++;
                L.rollV += (fr01() < 0.5f ? -1.0f : 1.0f) * std::min(6.0f, vn * 0.25f);
                player.shake = std::min(1.6f, player.shake + std::min(0.6f, vn * 0.03f) * c.shakeIntensity);
                audio.play(SND_LAND, clampf(0.25f + vn * 0.025f, 0.2f, 0.9f), 0.0f, 0.75f);
            }
        }
        float newY = player.pos.y + player.vel.y * h;
        if (player.vel.y > 0) {
            float ceil = ceilingHeightAt(player.pos.x, player.pos.z, radius, player.pos.y + 0.05f);
            if (newY + hull > ceil) { newY = std::max(player.pos.y, ceil - hull); player.vel.y = -player.vel.y * c.restitution * 0.5f; }
        }
        float gA = groundHeightAt(player.pos.x, player.pos.z, radius, player.pos.y, AIR_STEP_HEIGHT);
        if (player.vel.y <= 0 && newY <= gA) {
            float impact = -player.vel.y;
            player.pos.y = gA;
            if (impact > 8.5f && L.bounces < 2 && L.t > 0.15f) {   // a hard touchdown bounces (ragdoll skid)
                // Feel retune: threshold 11 -> 8.5 and rebound
                // impact*restitution*0.5 (~0.15x) -> 0.38x capped at 5, so a
                // dropkick (10.5 up) / Flint-Knock (9 up) victim visibly
                // bounces and skids instead of stopping dead. A bounce is not
                // fall immunity: a touchdown past FALL_SAFE_SPEED still pays
                // the same halved, non-lethal fall damage as a final landing.
                if (impact > FALL_SAFE_SPEED && !rocketArenaOn()) {
                    float dmg = std::min(fallDamage(impact) * 0.5f, std::max(0.0f, player.health - 1.0f));
                    if (dmg > 0.5f) damagePlayer(dmg, player.pos + Vec3(0, 0.1f, 0));
                }
                L.bounces++;
                player.vel.y = std::min(5.0f, impact * 0.38f);
                player.vel.x *= 0.75f; player.vel.z *= 0.75f;
                player.landDipV += std::min(0.22f, impact * 0.013f) * 22.0f;
                audio.play(SND_LAND, 0.8f, 0.0f, 0.85f);
                continue;
            }
            float s = rpg::launchLand(L, impact, c);
            player.vel.y = 0; player.onGround = true; landed = true;
            player.landDipV += (0.08f + 0.16f * s) * 22.0f;
            player.shake = std::min(1.6f, player.shake + 0.25f * s * c.shakeIntensity);
            audio.play(SND_LAND, clampf(0.35f + 0.6f * s, 0.2f, 0.95f), 0.0f, 0.9f);
            audio.play((SoundId)stepSoundAt(player.pos), 0.4f + 0.3f * s, 0.0f, 0.85f);
            for (int k = 0; k < fxCount(8); k++) {          // landing dust
                float a = fr01() * 6.2832f, sp = frr(1.5f, 3.5f) * (0.5f + s);
                Particle p = mk(player.pos + Vec3(0, 0.1f, 0), Vec3(std::cos(a) * sp, frr(0.1f, 0.6f), std::sin(a) * sp), Vec3(0.42f, 0.38f, 0.32f),
                                frr(0.6f, 1.1f), 0.25f, frr(0.9f, 1.5f), 0.35f, 0, 3);
                p.drag = 3.0f; fx.ps.push_back(p);
            }
            if (impact > FALL_SAFE_SPEED && !rocketArenaOn()) { // Riot keeps its no-fall-damage rule on this flight path too.
                float dmg = std::min(fallDamage(impact) * 0.5f, std::max(0.0f, player.health - 1.0f));
                if (dmg > 0.5f) damagePlayer(dmg, player.pos + Vec3(0, 0.1f, 0));
            }
        } else player.pos.y = newY;
    }
    if (L.active && L.t > 12.0f) { rpg::launchLand(L, 0, c); player.onGround = true; }
    return landed;
}

// ---------------------------------------------------------------------------------------------- LAN
bool Game::rpgRead(int sender, const std::string& line) {
    if (line.compare(0, 3, "RK ") != 0) return false;
    if (!net.active() || net.isHost() || sender != 0 || line.size() > 200) return true;
    int epoch = 0, id = 0, serial = 0; Vec3 v, at;
    if (sscanf(line.c_str() + 3, "%d %d %d %f %f %f %f %f %f", &epoch, &id, &serial, &v.x, &v.y, &v.z, &at.x, &at.y, &at.z) != 9) return true;
    if (epoch != throwEpoch || id <= 0 || !std::isfinite(v.x + v.y + v.z + at.x + at.y + at.z) || length(v) > 200.0f) return true;
    auto seen = rpgs.impulseSeen.find(id);
    if (seen != rpgs.impulseSeen.end()) return true;      // one push per rocket, even if the reliable message is resent
    rpgs.impulseSeen[id] = serial;
    while (rpgs.impulseSeen.size() > 256) rpgs.impulseSeen.erase(rpgs.impulseSeen.begin());
    rpgLaunchLocal(v, at);
    return true;
}

// ---------------------------------------------------------------------------------------------- rendering
void Game::rpgDrawRockets() {
    static Mesh rocket;
    if (!rocket.indexCount) {
        MeshBuilder b;
        const Vec3 olive(0.30f, 0.34f, 0.20f), dark(0.12f, 0.12f, 0.11f), steel(0.45f, 0.45f, 0.45f);
        // PG-7 style: conical warhead, fat body, thin motor tube; lathe about +Y, nose at +Y
        b.addLathe({Vec2(0.0f, 0.42f), Vec2(0.025f, 0.36f), Vec2(0.050f, 0.24f), Vec2(0.052f, 0.12f), Vec2(0.040f, 0.06f), Vec2(0.0f, 0.06f)}, 14, olive);
        b.addLathe({Vec2(0.0f, 0.06f), Vec2(0.022f, 0.06f), Vec2(0.022f, -0.40f), Vec2(0.0f, -0.40f)}, 10, dark);
        for (int i = 0; i < 4; i++) {
            float a = i * 1.5708f;
            b.addBoxMat(Mat4::rotationY(a) * Mat4::translation(Vec3(0.045f, -0.34f, 0)), Vec3(0.05f, 0.10f, 0.006f), steel);
        }
        rocket = b.build();
    }
    sceneShader.set3f("uBaseColor", Vec3(1, 1, 1));
    for (auto& g : grenadesList) {
        if (!g.alive || !g.rocket) continue;
        Vec3 hd = length2(g.heading) > 0.01f ? g.heading : (length2(g.vel) > 0.01f ? normalize(g.vel) : Vec3(0, 0, -1));
        float yaw = std::atan2(-hd.x, -hd.z), pitch = std::asin(clampf(hd.y, -1, 1));
        Mat4 m = Mat4::translation(g.pos) * Mat4::rotationY(yaw) * Mat4::rotationX(pitch) * Mat4::rotationX(-1.5708f) * Mat4::rotationY(g.rocketAge * 9.0f);
        sceneShader.setMat4("uModel", m);
        rocket.draw();
    }
}

void Game::rpgDrawHud() {
    if (rpgs.flash > 0.01f) hud.rect(0, 0, (float)width, (float)height, Vec4(1.0f, 0.96f, 0.88f, rpgs.flash * rpgs.flash));
}
