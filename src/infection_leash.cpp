// The Leash: a thrown hook that chains one human to the nearest wall or object,
// or two humans to each other; the Leash itself always stays free to move. The host owns the flight, the catch, the burn and the breaking;
// every screen draws the same chain from the replicated InfectionLeash.
#include "game.h"
#include "hud_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr float HOOK_HAND = 1.35f, HOOK_HIT = .55f, CHAIN_CHEST = 1.15f, CHAIN_PICK = .25f, CHAIN_DRAG_SPEED = 7.f;
constexpr float LINK = .085f;      // distance between link centres
constexpr int MAX_LINKS = 40;

bool living(const PvpPlayer* p) { return p && p->present && p->connected && p->alive && p->health > 0; }

// Closest distance between two segments; s receives the metres along the first one.
float segmentDistance(const Vec3& p0, const Vec3& p1, const Vec3& q0, const Vec3& q1, float& s) {
    const Vec3 u = p1 - p0, v = q1 - q0, w = p0 - q0;
    const float a = dot(u, u), b = dot(u, v), c = dot(v, v), d = dot(u, w), e = dot(v, w), den = a*c - b*b;
    float t = den > 1e-8f ? clampf((b*e - c*d)/den, 0, 1) : 0.f;
    const float k = c > 1e-8f ? clampf((b*t + e)/c, 0, 1) : 0.f;
    t = a > 1e-8f ? clampf((b*k - d)/a, 0, 1) : 0.f;
    s = t*std::sqrt(a);
    return length((p0 + u*t) - (q0 + v*k));
}

float chainLength(const InfectionLeash& l) { return l.second ? INFECTION_LEASH_PAIR_LENGTH : INFECTION_LEASH_SOLO_LENGTH; }
float chainSag(float span, float rest) { return span >= rest ? 0.f : std::min(1.1f, .25f*std::sqrt((rest - span)*rest)); }
// A slack chain hangs; it never sinks below the floor under the two bodies.
Vec3 chainPoint(const Vec3& a, const Vec3& b, float sag, float u) {
    Vec3 p = lerp(a, b, u);
    p.y = std::max(p.y - sag*4*u*(1 - u), std::min(a.y, b.y) - 1.08f);
    return p;
}

// Baked key light: the chain is drawn unlit so it stays readable in the dark.
void shade(MeshBuilder& mesh) {
    const Vec3 key = normalize(Vec3(.45f, .8f, .4f));
    for (auto& v : mesh.vertices) v.color = v.color*(.35f + .65f*clampf(dot(v.normal, key)*.5f + .5f, 0, 1));
}

Mat4 basis(const Vec3& x, const Vec3& y, const Vec3& z, const Vec3& at) {
    Mat4 m;
    m.m[0] = x.x; m.m[1] = x.y; m.m[2] = x.z;
    m.m[4] = y.x; m.m[5] = y.y; m.m[6] = y.z;
    m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z;
    m.m[12] = at.x; m.m[13] = at.y; m.m[14] = at.z;
    return m;
}
}

// ---------------------------------------------------------------- host

bool Game::infectionLeashAction(int id, int epoch, int life, int yaw, int pitch, int request) {
    if (!net.isHost() || !infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE || epoch != pvpm.epoch ||
        request < 1 || request > 1000000 || yaw < -3142 || yaw > 3142 || pitch < -1520 || pitch > 1520) return false;
    auto* actor = pvpm.find(id);
    if (!living(actor) || actor->life != life || actor->team != INFECTION_INFECTED ||
        actor->infection.kind != INFECTION_LEASH) return false;
    auto& l = actor->infection.leash;
    if (request <= l.request) return false;
    l.request = request;
    const auto finish = [&](int result) { l.result = result; infectionBroadcastState(); return result == ILR_THROWN; };
    if (pvpm.t < l.ready) return finish(ILR_RECHARGING);
    if (pvpm.isProtected(id)) return finish(ILR_PROTECTED);
    if (l.phase != ILP_NONE || pvpm.infectionStunned(id) || infectionMindControlled(id) ||
        !infectionTeleportPoseAllowed(id) || !infectionWarpPoseAllowed(id)) return finish(ILR_UNAVAILABLE);
    const float y = yaw*.001f, p = pitch*.001f;
    ++l.serial;
    l.life = life;
    l.phase = ILP_WINDUP;
    l.aim = Vec3(-std::sin(y)*std::cos(p), std::sin(p), -std::cos(y)*std::cos(p));
    l.from = infectionHostBody(id) + Vec3(0, HOOK_HAND, 0);
    l.at = pvpm.t;
    l.until = l.at + INFECTION_LEASH_WINDUP;
    l.ready = pvpm.t + INFECTION_LEASH_REUSE;
    l.first = l.second = l.firstLife = l.secondLife = 0;
    l.health = l.reach = l.tip = 0;
    return finish(ILR_THROWN);
}

void Game::infectionLeashRelease(PvpPlayer& owner, int result) {
    auto& l = owner.infection.leash;
    if (l.phase == ILP_NONE) return;
    l.phase = ILP_NONE;
    l.result = result;
    l.first = l.second = l.firstLife = l.secondLife = 0;
    l.health = l.until = l.tip = 0;
    infectionBroadcastState();
}

void Game::infectionLeashDamage(int owner, float damage) {
    auto* p = pvpm.find(owner);
    if (!net.isHost() || !p || damage <= 0) return;
    auto& l = p->infection.leash;
    if (l.phase != ILP_HELD || l.life != p->life) return;
    l.health -= damage;
    if (l.health <= 0) infectionLeashRelease(*p, ILR_BROKEN);
    else pvpSyncT = 0; // publish the chain's health soon
}

void Game::infectionLeashUpdate(float dt) {
    if (!infectionOn() || !net.isHost()) return;
    for (auto& owner : pvpm.pl) {
        auto& l = owner.infection.leash;
        if (l.phase == ILP_NONE) continue;
        if (pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE || !living(&owner) || owner.team != INFECTION_INFECTED ||
            owner.infection.kind != INFECTION_LEASH || owner.life != l.life || pvpm.infectionStunned(owner.id) || pvpm.infectionSilenced(owner.id)) {
            infectionLeashRelease(owner, ILR_RELEASED);
            continue;
        }
        if (l.phase == ILP_WINDUP) {
            if (pvpm.t < l.at + INFECTION_LEASH_WINDUP) continue;
            l.from = infectionHostBody(owner.id) + Vec3(0, HOOK_HAND, 0);
            l.phase = ILP_FLIGHT;
            l.tip = 0;
            l.until = l.at + INFECTION_LEASH_WINDUP + INFECTION_LEASH_RANGE/INFECTION_LEASH_FLIGHT;
            infectionBroadcastState();
        }
        const auto catchable = [&](const PvpPlayer& p) {
            return living(&p) && p.team == INFECTION_SURVIVOR && !pvpm.isProtected(p.id) && !infectionMindControlled(p.id) &&
                !pvpm.infectionChainOn(p.id) && infectionWarpPoseAllowed(p.id);
        };
        if (l.phase == ILP_FLIGHT) {
            const float travelled = clampf((pvpm.t - l.at - INFECTION_LEASH_WINDUP)*INFECTION_LEASH_FLIGHT, 0, INFECTION_LEASH_RANGE);
            const float step = travelled - l.tip;
            if (step <= 0) continue;
            const Vec3 a = l.from + l.aim*l.tip;
            float wall = 0; Vec3 normal;
            const bool blocked = rayBallistic(a, l.aim, step + .05f, wall, normal);
            const Vec3 b = a + l.aim*(blocked ? std::min(step, wall) : step);
            PvpPlayer* caught = nullptr;
            float best = 1e9f;
            for (auto& p : pvpm.pl) if (catchable(p)) {
                const Vec3 feet = infectionHostBody(p.id);
                float along = 0;
                if (segmentDistance(a, b, feet + Vec3(0, .35f, 0), feet + Vec3(0, 1.5f, 0), along) <= HOOK_HIT && along < best) {
                    best = along;
                    caught = &p;
                }
            }
            int decoy = 0;
            for (const auto& p : pvpm.pl) if (p.infection.heart.human(pvpm.t)) {
                float along = 0, heading;
                const Vec3 feet = infectionHeartFeet(p.infection.heart, heading);
                if (segmentDistance(a, b, feet + Vec3(0, .35f, 0), feet + Vec3(0, 1.5f, 0), along) <= HOOK_HIT && along < best) { best = along; decoy = p.id; }
            }
            if (decoy) {   // the chain closes on nothing and the trap springs
                l.reach = l.tip + step*clampf(best, 0, 1);
                infectionLeashRelease(owner, ILR_MISSED);
                infectionHeartStruck(decoy, owner.id, false);
                continue;
            }
            l.tip = travelled;
            if (!caught) {
                if (blocked || travelled >= INFECTION_LEASH_RANGE) {
                    l.reach = blocked ? l.tip - step + wall : travelled;
                    infectionLeashRelease(owner, ILR_MISSED);
                }
                continue;
            }
            // A second human close by and in sight takes the other end.
            const Vec3 first = infectionHostBody(caught->id);
            PvpPlayer* other = nullptr;
            float closest = INFECTION_LEASH_PAIR_REACH;
            for (auto& p : pvpm.pl) if (p.id != caught->id && catchable(p)) {
                const Vec3 feet = infectionHostBody(p.id);
                const float d = length(feet - first);
                if (d <= closest && lineOfSight(first + Vec3(0, CHAIN_CHEST, 0), feet + Vec3(0, CHAIN_CHEST, 0))) {
                    closest = d;
                    other = &p;
                }
            }
            l.phase = ILP_HELD;
            l.result = ILR_CAUGHT;
            l.reach = std::max(.1f, length(first + Vec3(0, CHAIN_CHEST, 0) - l.from));
            l.first = caught->id;
            l.firstLife = caught->life;
            l.second = other ? other->id : 0;
            l.secondLife = other ? other->life : 0;
            l.health = INFECTION_LEASH_HEALTH;
            l.until = pvpm.t + INFECTION_LEASH_HOLD;
            // Alone: bolted to the nearest solid thing around, else staked to the floor.
            l.anchor = first + Vec3(0, .06f, 0);
            float nearest = INFECTION_LEASH_ANCHOR_REACH;
            if (!other) for (float up : {1.05f, .45f}) for (int i = 0; i < 32; ++i) {
                const float angle = i*2*PI/32;
                const Vec3 out(std::sin(angle), 0, std::cos(angle)), start = first + Vec3(0, up, 0);
                float hit = 0; Vec3 face;
                if (!rayBallistic(start, out, nearest, hit, face) || hit >= nearest - .05f) continue;
                nearest = hit;
                l.anchor = start + out*std::max(0.f, hit - .04f);
            }
            l.burnAt = 0;
            l.still = {0, 0};
            l.last = {first, other ? infectionHostBody(other->id) : Vec3()};
            infectionBroadcastState();
            continue;
        }
        // Held.
        auto* first = pvpm.find(l.first);
        auto* second = l.second ? pvpm.find(l.second) : nullptr;
        const auto held = [&](const PvpPlayer* p, int life) {
            return living(p) && p->team == INFECTION_SURVIVOR && p->life == life && !infectionMindControlled(p->id);
        };
        if (pvpm.t >= l.until || !held(first, l.firstLife) || (l.second && !held(second, l.secondLife))) {
            infectionLeashRelease(owner, ILR_RELEASED);
            continue;
        }
        const std::array<Vec3, 2> body = {infectionHostBody(first->id), second ? infectionHostBody(second->id) : l.anchor};
        // A catch at full range is longer than the snap limit: give the chain time to reel it in.
        const bool reeling = pvpm.t < l.until - INFECTION_LEASH_HOLD + 2.f;
        if (length(body[0] - body[1]) > (reeling ? INFECTION_LEASH_RANGE + 2.f : INFECTION_LEASH_SNAP)) {
            infectionLeashRelease(owner, ILR_BROKEN);
            continue;
        }
        if (!second) continue;
        // Standing still is judged against an anchor, not frame to frame: remote poses arrive in steps.
        for (int i = 0; i < 2; ++i) {
            if (length2(body[i] - l.last[i]) > .35f*.35f) { l.last[i] = body[i]; l.still[i] = 0; }
            else l.still[i] += dt;
        }
        if (l.still[0] <= INFECTION_LEASH_STILL || l.still[1] <= INFECTION_LEASH_STILL || pvpm.t < l.burnAt) continue;
        l.burnAt = pvpm.t + .5f;
        const int ids[2] = {first->id, second->id};
        for (int i = 0; i < 2; ++i) {
            infectionApplyingChain = true;
            pvpDamage(owner.id, ids[i], INFECTION_LEASH_BURN*.5f, false, body[i], INFECTION_CHAIN_WEAPON);
            infectionApplyingChain = false;
        }
    }
}

bool Game::infectionChainHit(int id, int life, int owner, int pellets, int weapon) {
    if (!net.isHost() || !infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return false;
    auto* shooter = pvpm.find(id);
    auto* target = pvpm.find(owner);
    if (!living(shooter) || shooter->life != life || shooter->team != INFECTION_SURVIVOR || infectionCarrying(id) || !target ||
        weapon < 0 || weapon >= WEAPON_COUNT || WEAPONS[weapon].kind != 0 || weapon == W_M134 || isArsenalLmg(weapon)) return false;
    const auto& l = target->infection.leash;
    if (l.phase != ILP_HELD || l.life != target->life) return false;
    const auto& def = WEAPONS[weapon];
    const Vec3 a = l.second ? infectionHostBody(l.first) + Vec3(0, CHAIN_CHEST, 0) : l.anchor;
    const Vec3 b = infectionHostBody(l.second ? l.second : l.first) + Vec3(0, CHAIN_CHEST, 0);
    const Vec3 eye = infectionHostBody(id) + Vec3(0, 1.5f, 0), mid = (a + b)*.5f;
    float along = 0;
    if (segmentDistance(a, b, eye, eye, along) > def.range + 3 ||
        !(lineOfSight(eye, mid - Vec3(0, chainSag(length(b - a), chainLength(l))*.6f, 0)) || lineOfSight(eye, a) || lineOfSight(eye, b)))
        return false;
    // Survivors never use their own leash record, so it times their chain shots.
    float& next = shooter->infection.leash.shotAt;
    if (pvpm.t < next && next - pvpm.t < 2.f) return false;
    next = pvpm.t + 60.f/std::max(1.f, def.rpm)*.6f;
    infectionLeashDamage(owner, def.damage*clampInt(pellets, 1, std::max(1, def.pellets)));
    return true;
}

// ---------------------------------------------------------------- movement

bool Game::infectionLeashPull(int id, Vec3& pos, Vec3& vel, float dt) {
    if (!infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return false;
    const auto* owner = pvpm.infectionChainOn(id);
    if (!owner) return false;
    const auto& l = owner->infection.leash;
    const int other = l.first == id ? l.second : l.first;
    const Vec3 anchor = !l.second ? l.anchor : net.isHost() ? infectionHostBody(other) : infectionSeenBody(other);
    Vec3 to = anchor - pos;
    to.y = 0;
    const float distance = length(to), excess = distance - chainLength(l);
    if (excess <= 0 || distance > INFECTION_LEASH_RANGE + 2.f) return false;
    const Vec3 dir = to/distance;
    // Two chained humans each take up half of the slack; a lone one is held by the wall.
    const float step = std::min(l.second ? excess*.5f : excess, CHAIN_DRAG_SPEED*dt);
    Vec3 next = pos;
    moveCircle(next, .34f, dir*step, 1.8f, STEP_HEIGHT);
    clampToWorld(next);
    // A ledge is fair; a bottomless drop is not.
    if (groundHeightAt(next.x, next.z, .34f, next.y, STEP_HEIGHT) > pos.y - 6.f) pos = next;
    const float away = -dot(vel, dir);
    if (away > 0) vel += dir*away;
    return true;
}

void Game::infectionChainPull(float dt) {
    if (!infectionOn()) return;
    const auto* local = pvpm.find(pvpLocalId());
    if (!living(local) || local->life != pvpAppliedLife || local->team != INFECTION_SURVIVOR) return;
    infectionLeashPull(local->id, player.pos, player.vel, dt);
}

// ---------------------------------------------------------------- chain shots

bool Game::infectionChainEnds(const PvpPlayer& owner, Vec3& a, Vec3& b) const {
    const auto& l = owner.infection.leash;
    if (l.phase < ILP_FLIGHT || !owner.alive) return false;
    Vec3 hand = infectionSeenBody(owner.id) + Vec3(0, 1.2f, 0);
    if (owner.id == pvpLocalId()) hand = cameraPos() + cameraRight()*.22f - cameraUp()*.28f + cameraForward()*.35f;
    if (l.phase == ILP_FLIGHT) {
        const float d = clampf((pvpm.t - l.at - INFECTION_LEASH_WINDUP)*INFECTION_LEASH_FLIGHT, 0,
            l.reach > 0 ? l.reach : INFECTION_LEASH_RANGE);
        a = hand;
        b = l.from + l.aim*d;
        return true;
    }
    if (l.life != owner.life || !l.first) return false;
    a = l.second ? infectionSeenBody(l.first) + Vec3(0, CHAIN_CHEST, 0) : l.anchor;
    b = infectionSeenBody(l.second ? l.second : l.first) + Vec3(0, CHAIN_CHEST, 0);
    // Our own end hangs at the hip, below the sights.
    if (l.first == pvpLocalId()) (l.second ? a : b).y -= .4f;
    else if (l.second == pvpLocalId()) b.y -= .4f;
    return true;
}

void Game::infectionChainShot(const Vec3& ro, const Vec3& rd, float range) {
    if (!infectionOn() || infectionInfected(pvpLocalId())) return;
    const Vec3 end = ro + rd*range;
    int found = 0;
    float best = 1e9f;
    for (const auto& p : pvpm.pl) {
        Vec3 a, b;
        if (p.infection.leash.phase != ILP_HELD || !infectionChainEnds(p, a, b)) continue;
        const float sag = chainSag(length(b - a), chainLength(p.infection.leash));
        Vec3 previous = a;
        for (int i = 1; i <= 8; ++i) {
            const Vec3 point = chainPoint(a, b, sag, i/8.f);
            float along = 0;
            if (segmentDistance(ro, end, previous, point, along) <= CHAIN_PICK && along < best) {
                best = along;
                found = p.id;
            }
            previous = point;
        }
    }
    if (!found) return;
    // One trigger pull reports once: pellets are collected and sent by infectionLeashPresent.
    if (infectionChainOwner != found) { infectionChainOwner = found; infectionChainPellets = 0; }
    ++infectionChainPellets;
    hitmarker = .18f;
    hitmarkerHead = false;
    if (infectionChainPellets > 1) return;
    const Vec3 at = ro + rd*best;
    audio.playAt(SND_IMPACT_METAL, at, cameraPos(), cameraRight(), .8f, 1.35f);
    for (int i = 0; i < 9 && fxRoom(); ++i) {
        Particle s;
        s.pos = at; s.vel = Vec3(rndRange(-2.5f, 2.5f), rndRange(-.5f, 3.f), rndRange(-2.5f, 2.5f));
        s.color = {1, .72f, .25f}; s.life = s.maxLife = rndRange(.12f, .3f);
        s.size0 = .035f; s.size1 = .01f; s.gravity = 9; s.additive = 1; s.streak = .1f;
        fx.ps.push_back(s);
    }
}

// ---------------------------------------------------------------- presentation

void Game::infectionLeashPresent() {
    if (!infectionOn()) return;
    if (infectionChainPellets > 0) {
        infectionWorldSend('d', infectionChainOwner, infectionChainPellets, curWeapon);
        infectionChainPellets = 0;
        infectionChainOwner = 0;
    }
    const Vec3 eye = cameraPos(), right = cameraRight();
    const auto sparks = [&](const Vec3& at, int count, const Vec3& color) {
        for (int i = 0; i < count && fxRoom(); ++i) {
            Particle s;
            s.pos = at; s.vel = Vec3(rndRange(-2.f, 2.f), rndRange(-.4f, 2.6f), rndRange(-2.f, 2.f));
            s.color = color; s.life = s.maxLife = rndRange(.15f, .4f);
            s.size0 = .04f; s.size1 = .008f; s.gravity = 8; s.additive = 1; s.streak = .09f;
            fx.ps.push_back(s);
        }
    };
    for (const auto& p : pvpm.pl) {
        const auto& l = p.infection.leash;
        auto& seen = infectionExtrasSeen[p.id];
        if (!l.serial) continue;
        // [0],[1] last chain ends; [2],[3] stillness anchors; [4] x: last movement, y: last change.
        auto& trail = infectionChainTrail[p.id];
        trail.resize(5);
        if (l.serial != seen.leash || l.phase != seen.phase) {
            const bool fresh = pvpm.t - l.at < 3.f;
            trail[4].y = gameTime;
            if (l.phase == ILP_WINDUP && fresh) {
                audio.playAt(SND_IMPACT_METAL, infectionSeenBody(p.id) + Vec3(0, 1.2f, 0), eye, right, .55f, .55f);
                audio.playAt(SND_RACE_HOOK, infectionSeenBody(p.id) + Vec3(0, 1.2f, 0), eye, right, .35f, .55f);
            } else if (l.phase == ILP_FLIGHT && fresh) {
                audio.playAt(SND_RACE_HOOK, l.from, eye, right, .9f, .8f);
            } else if (l.phase == ILP_HELD && pvpm.t < l.until) {
                const Vec3 at = infectionSeenBody(l.first) + Vec3(0, CHAIN_CHEST, 0);
                audio.playAt(SND_IMPACT_METAL, at, eye, right, 1.f, .6f);
                audio.playAt(SND_RACE_HOOK, at, eye, right, .6f, 1.25f);
                sparks(at, 14, {1, .75f, .35f});
                trail[2] = infectionSeenBody(l.first);
                trail[3] = infectionSeenBody(l.second);
                trail[4].x = gameTime;
                trail[0] = trail[1] = at;
            } else if (l.phase == ILP_NONE && seen.phase == ILP_HELD && l.serial == seen.leash) {
                const Vec3 at = (trail[0] + trail[1])*.5f;
                audio.playAt(SND_IMPACT_METAL, at, eye, right, 1.f, l.result == ILR_BROKEN ? 1.4f : .85f);
                sparks(at, l.result == ILR_BROKEN ? 26 : 8, {1, .6f, .2f});
            } else if (l.phase == ILP_NONE && l.result == ILR_MISSED && fresh && l.reach > 0) {
                const Vec3 at = l.from + l.aim*l.reach;
                if (l.reach < INFECTION_LEASH_RANGE - .05f) sparks(at, 10, {1, .7f, .3f});
                audio.playAt(SND_IMPACT_METAL, at, eye, right, .7f, 1.f);
            }
            seen.leash = l.serial;
            seen.phase = l.phase;
        }
        Vec3 a, b;
        if (l.phase != ILP_HELD || !infectionChainEnds(p, a, b)) continue;
        trail[0] = a;
        trail[1] = b;
        if (!l.second) continue;
        // The same stillness rule the host burns by, so the glow needs no extra state.
        const Vec3 one = infectionSeenBody(l.first), two = infectionSeenBody(l.second);
        if (length2(one - trail[2]) > .35f*.35f) { trail[2] = one; trail[4].x = gameTime; }
        if (length2(two - trail[3]) > .35f*.35f) { trail[3] = two; trail[4].x = gameTime; }
        if (gameTime - trail[4].x > INFECTION_LEASH_STILL && rndRange(0, 1) < frameTime*25 && length2(a - eye) < 900) {
            sparks(chainPoint(a, b, chainSag(length(b - a), chainLength(l)), rndRange(0, 1)), 2, {1, .42f, .08f});
        }
    }
}

void Game::infectionLeashDraw() {
    if (!infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return;
    static Mesh link, hook, shackle;
    static bool built = false;
    if (!built) {
        built = true;
        const Vec3 white(1, 1, 1);
        MeshBuilder m; // one oval link, long along +Z, lying in the XZ plane
        for (float side : {-1.f, 1.f}) {
            m.addCapsule({side*.028f, 0, -.037f}, {side*.028f, 0, .037f}, .0095f, 8, white);
            m.addCapsule({-.016f, 0, side*.052f}, {.016f, 0, side*.052f}, .0095f, 8, white);
            for (float end : {-1.f, 1.f}) m.addCapsule({side*.028f, 0, end*.037f}, {side*.016f, 0, end*.052f}, .0095f, 8, white);
        }
        shade(m);
        link = m.build();
        MeshBuilder h; // three barbed prongs, pointing along +Z
        h.addCapsule({0, 0, -.16f}, {0, 0, .07f}, .022f, 10, white);
        h.addSphere({0, 0, -.19f}, Vec3(.036f), white, 10, 8);
        h.addSphere({0, 0, .06f}, Vec3(.042f, .042f, .03f), white, 10, 8);
        for (int i = 0; i < 3; ++i) {
            const float angle = i*2*PI/3 + PI/2;
            const Vec3 out(std::cos(angle), std::sin(angle), 0);
            const Vec3 bend = out*.085f + Vec3(0, 0, .11f), barb = out*.135f + Vec3(0, 0, .02f);
            h.addCapsule({0, 0, .07f}, bend, .017f, 8, white);
            h.addCapsule(bend, barb, .012f, 8, white);
            h.addCapsule(barb, barb + out*(-.03f) + Vec3(0, 0, .025f), .006f, 6, white);
        }
        shade(h);
        hook = h.build();
        MeshBuilder s; // the collar clamped around a caught chest
        for (int i = 0; i < 16; ++i) {
            const float a0 = i*2*PI/16, a1 = (i + 1)*2*PI/16;
            s.addCapsule({std::cos(a0)*.29f, 0, std::sin(a0)*.22f}, {std::cos(a1)*.29f, 0, std::sin(a1)*.22f}, .022f, 8, white);
        }
        for (float side : {-1.f, 1.f}) s.addRoundedBox({0, 0, side*.225f}, {.11f, .085f, .04f}, .012f, white);
        shade(s);
        shackle = s.build();
    }
    sceneShader.set1i("uUseTex", 0);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set1i("uUseRough", 0);
    sceneShader.set1f("uEmissive", 1);
    const Vec3 eye = cameraPos(), metal(.13f, .135f, .15f);
    const float sight = infectionSight() + 14;
    const auto drawAt = [&](Mesh& mesh, const Mat4& model, const Vec3& color) {
        sceneShader.set3f("uBaseColor", color);
        sceneShader.setMat4("uModel", model);
        mesh.draw();
    };
    // Z along the direction, X sideways; odd links turn a quarter so the loops interlock.
    const auto frame = [](const Vec3& direction, const Vec3& at, bool quarter, float stretch) {
        const Vec3 z = normalize(direction);
        Vec3 x = cross(Vec3(0, 1, 0), z);
        x = length2(x) > 1e-5f ? normalize(x) : Vec3(1, 0, 0);
        Vec3 y = cross(z, x);
        if (quarter) { const Vec3 old = x; x = y; y = -old; }
        return basis(x, y, z*stretch, at);
    };
    const auto chain = [&](const Vec3& a, const Vec3& b, float sag, const Vec3& color) {
        float run = 0;
        Vec3 previous = a;
        for (int i = 1; i <= 8; ++i) { const Vec3 p = chainPoint(a, b, sag, i/8.f); run += length(p - previous); previous = p; }
        if (run < .02f) return;
        const int count = clampInt(int(std::ceil(run/LINK)), 1, MAX_LINKS);
        const float stretch = std::max(1.f, run/count/LINK);
        for (int i = 0; i < count; ++i) {
            const float u = (i + .5f)/count;
            const Vec3 at = chainPoint(a, b, sag, u);
            if (length2(at - eye) < .8f*.8f) continue; // links at our own chest would fill the screen
            const Vec3 ahead = chainPoint(a, b, sag, std::min(1.f, u + .5f/count)) - chainPoint(a, b, sag, std::max(0.f, u - .5f/count));
            drawAt(link, frame(ahead, at, i & 1, stretch), i & 1 ? color*.82f : color);
        }
    };
    for (const auto& p : pvpm.pl) {
        const auto& l = p.infection.leash;
        if (l.phase == ILP_NONE || !p.alive) continue;
        // A held chain can hang far from the Leash that threw it.
        const Vec3 place = infectionSeenBody(l.phase == ILP_HELD ? l.first : p.id);
        if (length2(place - eye) > sight*sight) continue;
        if (l.phase == ILP_WINDUP) { // the hook whirls in the hand: the warning to move
            const float spin = (pvpm.t - l.at)*24;
            Vec3 forward(l.aim.x, 0, l.aim.z);
            forward = length2(forward) > 1e-4f ? normalize(forward) : Vec3(0, 0, -1);
            const Vec3 side(-forward.z, 0, forward.x);
            Vec3 hand = infectionSeenBody(p.id) + Vec3(0, 1.2f, 0) + side*.3f;
            if (p.id == pvpLocalId()) hand = cameraPos() + cameraRight()*.3f - cameraUp()*.2f + cameraForward()*.8f;
            const Vec3 swing = forward*std::cos(spin) + Vec3(0, std::sin(spin), 0);
            const Vec3 tip = hand + swing*(p.id == pvpLocalId() ? .24f : .45f);
            chain(hand, tip, 0, metal);
            drawAt(hook, frame(swing, tip, false, 1), metal*1.25f);
            continue;
        }
        Vec3 a, b;
        if (!infectionChainEnds(p, a, b)) continue;
        if (l.phase == ILP_FLIGHT) {
            chain(a, b, .1f, metal);
            drawAt(hook, frame(l.aim, b, false, 1), metal*1.25f);
            continue;
        }
        const auto trail = infectionChainTrail.find(p.id);
        const bool burning = l.second && trail != infectionChainTrail.end() && trail->second.size() == 5 &&
            gameTime - trail->second[4].x > INFECTION_LEASH_STILL;
        const float worn = clampf(1 - l.health/(INFECTION_LEASH_HEALTH*.5f), 0, 1);
        const float heat = burning ? .75f + .25f*std::sin(gameTime*14) : worn*(.65f + .35f*std::sin(gameTime*9));
        const Vec3 color = lerp(metal, Vec3(2.4f, .55f, .08f), heat);
        chain(a, b, chainSag(length(b - a), chainLength(l)), color);
        if (!l.second && length2(b - a) > .01f) drawAt(hook, frame(a - b, a, false, 1), color); // the hook bites into the anchor
        for (int end = l.second ? 0 : 1; end < 2; ++end) {
            const int human = end ? (l.second ? l.second : l.first) : l.first;
            if (human != pvpLocalId())
                drawAt(shackle, Mat4::translation(infectionSeenBody(human) + Vec3(0, CHAIN_CHEST, 0)), color);
        }
    }
    sceneShader.set3f("uBaseColor", 1, 1, 1);
    sceneShader.setMat4("uModel", Mat4::identity());
}

void Game::infectionLeashHud() {
    const auto* local = pvpm.find(pvpLocalId());
    if (!infectionOn() || !living(local) || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return;
    const float u = hud720(float(width), float(height)), x = width*.5f;
    const Vec4 pale(.82f, .9f, .94f, 1), red(1, .42f, .34f, 1), amber(1, .76f, .3f, 1);
    if (local->team == INFECTION_SURVIVOR) {
        const auto* owner = pvpm.infectionChainOn(local->id);
        if (!owner) return;
        const auto& l = owner->infection.leash;
        const auto trail = infectionChainTrail.find(owner->id);
        const bool burning = l.second && trail != infectionChainTrail.end() && trail->second.size() == 5 &&
            gameTime - trail->second[4].x > INFECTION_LEASH_STILL;
        const float y = height*.60f, health = clampf(l.health/INFECTION_LEASH_HEALTH, 0, 1);
        hud.rect(x - 200*u, y - 14*u, 400*u, 66*u, {.05f, .02f, 0, .78f});
        hud.centered(fontSmall, x, y, .46f*u, burning ? red : amber, l.second ? "CHAINED TOGETHER / KEEP MOVING" : "CHAINED IN PLACE");
        hud.centered(fontSmall, x, y + 22*u, .30f*u, pale,
            burning ? "THE CHAIN IS BURNING - MOVE" : "SHOOT THE CHAIN OR THE LEASH");
        hud.rect(x - 160*u, y + 41*u, 320*u, 5*u, {.18f, .16f, .15f, .95f});
        hud.rect(x - 160*u, y + 41*u, 320*u*health, 5*u, burning ? red : amber);
        hud.text(fontSmall, x + 168*u, y + 34*u, .28f*u, pale, std::to_string(int(std::ceil(std::max(0.f, l.until - pvpm.t)))) + "s");
        return;
    }
    if (local->infection.kind != INFECTION_LEASH) return;
    const auto& l = local->infection.leash;
    const float y = height*.73f, wait = std::max(0.f, l.ready - pvpm.t);
    const float progress = 1 - clampf(wait/INFECTION_LEASH_REUSE, 0, 1);
    const auto trail = infectionChainTrail.find(local->id);
    const bool recent = l.serial && trail != infectionChainTrail.end() && trail->second.size() == 5 && gameTime - trail->second[4].y < 2.f;
    std::string label;
    if (gameTime < infectionCast.feedbackUntil && l.result >= ILR_RECHARGING)
        label = l.result == ILR_RECHARGING ? "CHAIN STILL RECHARGING" : l.result == ILR_PROTECTED ? "SPAWN PROTECTED" : "CANNOT THROW NOW";
    else if (l.phase == ILP_WINDUP) label = "SWINGING THE CHAIN...";
    else if (l.phase == ILP_FLIGHT) label = "CHAIN IN FLIGHT";
    else if (l.phase == ILP_HELD)
        label = std::string(l.second ? "TWO CHAINED / " : "HUMAN CHAINED IN PLACE / ") +
            std::to_string(int(std::ceil(std::max(0.f, l.until - pvpm.t)))) + "s / CHAIN " +
            std::to_string(int(std::ceil(std::max(0.f, l.health))));
    else if (recent && l.result == ILR_MISSED) label = "CHAIN MISSED";
    else if (recent && l.result == ILR_BROKEN) label = "CHAIN BROKEN";
    else if (recent && l.result == ILR_RELEASED) label = "CHAIN RELEASED";
    else if (wait > 0) label = "CHAIN / RECHARGING " + std::to_string(int(std::ceil(wait))) + "s";
    else label = keyName(g_set.key[ACT_GRENADE]) + std::string(" / THROW CHAIN");
    hud.centered(fontSmall, x, y, .36f*u, {1, .66f, .28f, 1}, label);
    hud.rect(x - 90*u, y - 9*u, 180*u, 3*u, {.18f, .1f, .04f, .9f});
    hud.rect(x - 90*u, y - 9*u, 180*u*progress, 3*u, {1, .56f, .12f, 1});
    if (l.phase != ILP_NONE || wait > 0) return;
    // Reticle: it closes and brightens when a human is in reach.
    const bool target = infectionAimedHuman(local->id, player.yaw, player.pitch, INFECTION_LEASH_RANGE) != 0;
    const float r = (target ? 13.f : 19.f)*u, cy = height*.5f;
    const Vec4 color = target ? Vec4(1, .5f, .12f, .95f) : Vec4(.8f, .72f, .62f, .5f);
    for (int i = 0; i < 3; ++i) hud.arc(x, cy, r, 2*u, i*2.0944f - .5f, 1.f, color);
}
