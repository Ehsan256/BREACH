// What humans fight back with in Infection. The host decides all of it:
//  - the decoy heart: thrown, it turns into a running, screaming, shooting human
//    for ten seconds; an infected who claws it is stunned and lit up for everyone;
//  - the Bell: four seconds on E take every infected power away for twelve;
//  - Hunter's Hour: ninety seconds without a loss, and the infected are the prey.
// Pictures, sounds and screen text are in infection_survival_view.cpp.
#include "game.h"
#include "melee_contact.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace {
constexpr float LEASE = .45f;   // a ring message counts this long; the owner repeats it every .15 s

bool living(const PvpPlayer* p, int team) {
    return p && p->present && p->connected && p->alive && p->health > 0 && p->team == team;
}
Vec3 level(Vec3 v) { v.y = 0; return v; }
}

// ---------------------------------------------------------------- rules shared by host and clients

Vec3 InfectionHeart::spot(float now, float& heading) const {
    const float s = std::max(0.f, now - rises());
    heading = yaw;
    if (legs < 2) {
        heading = yaw + std::sin(s*1.3f)*1.1f;
        return route[0];
    }
    std::array<float, 5> at{};
    for (int i = 1; i < legs; ++i) at[i] = at[i-1] + length(route[i] - route[i-1]);
    const float whole = at[legs-1];
    if (whole < .01f) return route[0];
    const float beat = std::floor(s/INFECTION_HEART_BEAT);
    const float ran = INFECTION_HEART_SPEED*(beat*INFECTION_HEART_RUN + std::min(s - beat*INFECTION_HEART_BEAT, INFECTION_HEART_RUN));
    const float turn = std::fmod(ran, 2*whole);
    const bool back = turn > whole;
    const float along = back ? 2*whole - turn : turn;
    int leg = 1;
    while (leg < legs-1 && along > at[leg]) ++leg;
    const Vec3 way = level(route[leg] - route[leg-1])*(back ? -1.f : 1.f);
    if (length2(way) > .0001f) heading = std::atan2(-way.x, -way.z);
    return lerp(route[leg-1], route[leg], clampf((along - at[leg-1])/std::max(.01f, at[leg] - at[leg-1]), 0, 1));
}

bool PvpMatch::infectionBellOn() const {
    return mode == PVP_INFECTION && !over && infection.phase == INFECTION_ACTIVE && t < infection.bell.until;
}

bool PvpMatch::infectionSilenced(int id) const {
    const auto* p = infectionBellOn() ? find(id) : nullptr;
    return p && p->team == INFECTION_INFECTED;
}

bool PvpMatch::infectionHourOn() const {
    return mode == PVP_INFECTION && !over && infection.phase == INFECTION_ACTIVE && t < infection.hour.until;
}

float PvpMatch::infectionHourIn() const {
    if (mode != PVP_INFECTION || over || infection.phase != INFECTION_ACTIVE || !(infection.extras & IXR_HOUR) || infectionHourOn()) return -1;
    const float left = std::max(0.f, INFECTION_HOUR_CALM - (infection.elapsed - infection.hour.calm));
    return left + 1 > timeLeft ? -1 : left;
}

bool PvpMatch::infectionLit(int id) const {
    const auto* p = mode == PVP_INFECTION && !over && infection.phase == INFECTION_ACTIVE ? find(id) : nullptr;
    return p && p->present && p->connected && p->alive && p->team == INFECTION_INFECTED &&
        (t < p->infection.litUntil || infectionHourOn());
}

// ---------------------------------------------------------------- the decoy heart

Vec3 Game::infectionHeartFloor(Vec3 at) const {
    const float floor = groundHeightAt(at.x, at.z, .32f, at.y + .3f, .35f);
    if (std::fabs(floor - at.y) < .8f) at.y = floor;
    return at;
}

// Where the fake human's feet are: on the floor of its route.
Vec3 Game::infectionHeartFeet(const InfectionHeart& heart, float& heading) const {
    Vec3 at = heart.spot(pvpm.t, heading);
    return infectionHeartFloor(at);
}

// Up to four straight, free, walkable legs from the landing spot. Planned once
// and replicated, so every screen sees the same run.
void Game::infectionHeartRoute(InfectionHeart& heart) const {
    const auto free = [&](const Vec3& from, Vec3& to) {
        const float floor = groundHeightAt(to.x, to.z, .32f, from.y, .4f);
        if (std::fabs(floor - from.y) > .4f) return false;
        to.y = floor;
        Vec3 bounded = to;
        clampToWorld(bounded);
        if (length2(bounded - to) > .0001f || trav.deepAt(to.x, to.z, to.y)) return false;
        for (const auto& kill : trav.kills) if (kill.box.contains(to + Vec3(0, .05f, 0))) return false;
        return !circleBlocked(to.x, to.z, to.y, .36f, 1.8f, .4f) && ceilingHeightAt(to.x, to.z, .34f, to.y + .05f) - to.y >= 1.82f;
    };
    // The whole leg once more, exactly the way it will be drawn.
    const auto clean = [&](const Vec3& a, const Vec3& b) {
        const int n = std::max(1, int(length(b - a)/.05f));
        for (int i = 0; i <= n; ++i) {
            const Vec3 at = infectionHeartFloor(lerp(a, b, float(i)/n));
            if (circleBlocked(at.x, at.z, at.y, .3f, 1.78f, .45f) || std::fabs(infectionHeartFloor(at).y - at.y) > .22f) return false;
        }
        return true;
    };
    heart.legs = 1;
    Vec3 last;
    while (heart.legs < int(heart.route.size())) {
        const Vec3 from = heart.route[heart.legs-1];
        Vec3 best;
        float score = 0;
        for (int i = 0; i < 16; ++i) {
            const float angle = i*PI/8;
            const Vec3 way(std::sin(angle), 0, std::cos(angle));
            Vec3 at = from;
            float reach = 0;
            std::vector<Vec3> steps;
            Vec3 end = from;
            for (float d = .2f; d <= 7.f; d += .2f) {
                Vec3 next = from + way*d;
                next.y = at.y;
                if (!free(at, next)) break;
                at = next;
                steps.push_back(at);
                // A leg is a straight line: it may only end where the floor follows that line.
                bool straight = true;
                for (size_t k = 0; k < steps.size() && straight; ++k)
                    straight = std::fabs(from.y + (at.y - from.y)*float(k + 1)/float(steps.size()) - steps[k].y) < .22f;
                if (straight) { end = at; reach = d; }
            }
            at = end;
            if (reach < 1.5f) continue;
            float value = reach*rndRange(.6f, 1.f);
            if (heart.legs > 1) value *= 1.15f + dot(way, last);   // go on rather than straight back
            if (value > score && clean(from, at)) { score = value; best = at; }
        }
        if (score <= 0) break;
        last = normalize(level(best - from));
        heart.route[heart.legs++] = best;
    }
}

bool Game::infectionHeartThrow(PvpPlayer& p, const Vec3& feet, const Vec3& aim) {
    auto& heart = p.infection.heart;
    if (!net.isHost() || !infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE || !living(&p, INFECTION_SURVIVOR) ||
        !(pvpm.infection.extras & IXR_HEART) || heart.used >= INFECTION_HEARTS || heart.live(pvpm.t)) return false;
    InfectionHeart next;
    next.path = infectionThrowPath(feet, aim*10.f + Vec3(0, 3.f, 0));
    const Vec3 end = next.path.end;
    Vec3 at(end.x, groundHeightAt(end.x, end.z, .07f, end.y, .1f), end.z);
    // Thrown off the world: keep the heart instead of wasting it.
    if (!std::isfinite(at.y) || end.y - at.y > 25.f || at.y < -30.f) return false;
    const bool room = infectionStandingRoom(feet, at);
    next.path.end = at + Vec3(0, .09f, 0);
    next.route[0] = at;
    next.legs = 1;
    next.yaw = std::atan2(-aim.x, -aim.z);
    if (room) infectionHeartRoute(next);
    next.used = heart.used + 1;
    next.ends = next.rises() + INFECTION_HEART_SECONDS;
    heart = next;
    infectionBroadcastState();
    return true;
}

int Game::infectionAimedDecoy(const Vec3& eye, const Vec3& aim, float range, float score) const {
    int best = 0;
    for (const auto& p : pvpm.pl) if (p.infection.heart.human(pvpm.t)) {
        float heading;
        const Vec3 feet = infectionHeartFeet(p.infection.heart, heading);
        for (float y : {.45f, 1.05f, 1.65f}) {   // the same cone a power uses on real humans
            const Vec3 delta = feet + Vec3(0, y, 0) - eye;
            const float distance = length(delta), along = dot(delta, aim);
            if (along <= .15f || distance < .01f || distance > range) continue;
            const float miss = length(delta - aim*along), radius = .40f + along*.004f;
            float hit = 0;
            Vec3 normal;
            if (miss > radius || rayBallistic(eye, delta/distance, std::max(0.f, distance - .12f), hit, normal)) continue;
            const float candidate = miss/radius + distance*.00001f;
            if (candidate < score) { score = candidate; best = INFECTION_HEART_ID + p.id; }
        }
    }
    return best;
}

bool Game::infectionHeartStruck(int owner, int zombie, bool byHand) {
    if (!net.isHost() || !infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE) return false;
    auto* thrower = pvpm.find(owner);
    auto* victim = pvpm.find(zombie);
    if (!thrower || !living(victim, INFECTION_INFECTED) || pvpm.infectionStunned(zombie) || !thrower->infection.heart.human(pvpm.t)) return false;
    auto& heart = thrower->infection.heart;
    float heading;
    const Vec3 feet = infectionHostBody(zombie), off = infectionHeartFeet(heart, heading) - feet;
    if (byHand && (length2(level(off)) > INFECTION_HEART_REACH*INFECTION_HEART_REACH || std::fabs(off.y) > 2.4f)) return false;
    heart.ends = heart.hitAt = pvpm.t;
    heart.hitBy = zombie;
    victim->infection.stunUntil = std::max(victim->infection.stunUntil, pvpm.t + INFECTION_HEART_STUN);
    victim->infection.litUntil = pvpm.t + INFECTION_HEART_LIT;
    if (infectionGrappleActive(zombie)) infectionGrappleEnd(*victim, false);
    if (infectionStalkerActive(zombie)) infectionStalkerEnd(*victim);
    if (thrower->team == INFECTION_SURVIVOR) pvpm.infectionAward(*thrower, 50);
    infectionBroadcastState();
    return true;
}

// The owner of the nearest fake human inside a claw swing, 0 = none.
int Game::infectionHeartContact(const Vec3& eye, const Vec3& forward, float reach, float halfCos, float& distance) const {
    int found = 0;
    if (!infectionOn()) return 0;
    for (const auto& p : pvpm.pl) {
        if (!p.infection.heart.human(pvpm.t)) continue;
        float heading, wall;
        Vec3 contact, normal;
        const Vec3 feet = infectionHeartFeet(p.infection.heart, heading);
        if (!meleeCapsuleContact(eye, forward, feet, 1.8f, reach, halfCos, contact)) continue;
        const Vec3 delta = contact - eye;
        const float d = length(delta);
        if (d >= reach || (d > .01f && rayBallistic(eye, delta/d, std::max(0.f, d - .04f), wall, normal))) continue;
        reach = distance = d;
        found = p.id;
    }
    return found;
}

// Survivor bots throw theirs when an infected closes in.
void Game::infectionHeartBots() {
    static std::unordered_map<int, float> thinkAt;
    if (!(pvpm.infection.extras & IXR_HEART)) return;
    for (const auto& e : enemies) {
        auto* bot = e.alive && e.pvpBotId > 0 ? pvpm.find(e.pvpBotId) : nullptr;
        if (!living(bot, INFECTION_SURVIVOR) || bot->infection.heart.used >= INFECTION_HEARTS || e.blindT > 0) continue;
        float& next = thinkAt[bot->id];
        if (pvpm.t < next && next - pvpm.t < 1.f) continue;
        next = pvpm.t + .5f;
        const Vec3 feet = infectionHostBody(bot->id), eye = feet + Vec3(0, 1.5f, 0);
        for (const auto& q : pvpm.pl) {
            if (!living(&q, INFECTION_INFECTED)) continue;
            const Vec3 d = infectionHostBody(q.id) - feet;
            const float distance = length(d);
            if (distance < 4 || distance > 16 || rndRange(0, 1) > .2f || !lineOfSight(eye, eye + d)) continue;
            // To one side, so the infected turns away from the thrower.
            const float angle = std::atan2(d.x, d.z) + (rndRange(0, 1) < .5f ? -1.f : 1.f)*rndRange(.7f, 1.2f);
            infectionHeartThrow(*bot, feet, Vec3(std::sin(angle), 0, std::cos(angle)));
            break;
        }
    }
}

// ---------------------------------------------------------------- the Bell

// One place per map, as central as the routes allow, on open floor under a high
// enough ceiling and clear of the breakers, shutters and supplies that also use E.
bool Game::infectionBellPlace(Vec3& at) const {
    int count = 0;
    const auto* routes = infectionRoutes(mapIndex, count);
    if (!routes || count < 1) return false;
    std::vector<Vec3> keep, from;
    Vec3 centre;
    for (int i = 0; i < count; ++i) {
        for (const Vec3& p : {routes[i].approach[0], routes[i].approach[1], routes[i].pickup}) {
            keep.push_back(p);
            from.push_back(p);
            centre += p;
        }
    }
    centre = centre/float(from.size());
    struct Fit { float wide, tall, apart; };
    for (const Fit& fit : {Fit{.95f, 2.6f, 3.4f}, Fit{.8f, 2.4f, 2.9f}, Fit{.62f, 2.35f, 2.7f}}) {
        float best = 1e30f;
        for (const Vec3& base : from) for (int ring = 0; ring < 6; ++ring) for (int i = 0; i < 16; ++i) {
            const float angle = i*PI/8, radius = fit.apart + ring*1.1f;
            const Vec3 way(std::sin(angle), 0, std::cos(angle));
            Vec3 spot = base;
            bool walk = true;
            for (float d = .4f; walk && d <= radius + .001f; d += .4f) {   // somebody can walk there from the route
                Vec3 step = base + way*std::min(d, radius);
                step.y = groundHeightAt(step.x, step.z, .34f, spot.y, .4f);
                walk = std::fabs(step.y - spot.y) < .4f && !circleBlocked(step.x, step.z, step.y, .36f, 1.8f, .4f);
                spot = step;
            }
            spot = Vec3(base.x + way.x*radius, spot.y, base.z + way.z*radius);
            const float far2 = length2(level(spot - centre));
            if (!walk || far2 >= best) continue;
            if (std::any_of(keep.begin(), keep.end(), [&](const Vec3& p) {
                return std::fabs(p.y - spot.y) < 3 && length2(level(p - spot)) < (fit.apart - .05f)*(fit.apart - .05f); })) continue;
            Vec3 stand = spot;
            if (!infectionStandingRoom(base, stand) || length2(stand - spot) > .01f) continue;
            if (circleBlocked(spot.x, spot.z, spot.y, fit.wide, fit.tall, .1f) ||
                ceilingHeightAt(spot.x, spot.z, fit.wide, spot.y + .05f) - spot.y < fit.tall) continue;
            bool flat = true;
            for (int k = 0; k < 8 && flat; ++k) {
                const Vec3 rim = spot + Vec3(std::sin(k*PI/4), 0, std::cos(k*PI/4))*fit.wide;
                flat = std::fabs(groundHeightAt(rim.x, rim.z, .05f, spot.y, .2f) - spot.y) < .15f;
            }
            if (!flat) continue;
            best = far2;
            at = stand;
        }
        if (best < 1e29f) return true;
    }
    return false;
}

// Standing where the Bell can be rung right now.
bool Game::infectionBellReach(const Vec3& feet) const {
    const auto& bell = pvpm.infection.bell;
    if (!infectionOn() || pvpm.over || pvpm.infection.phase != INFECTION_ACTIVE || !(pvpm.infection.extras & IXR_BELL) ||
        !bell.placed || bell.uses <= 0 || pvpm.infectionBellOn()) return false;
    const Vec3 off = feet - bell.pos;
    return std::fabs(off.y) < 1.5f && length2(level(off)) <= INFECTION_BELL_REACH*INFECTION_BELL_REACH;
}

void Game::infectionBellInput() {
    const auto* local = infectionOn() ? pvpm.find(pvpLocalId()) : nullptr;
    if (!living(local, INFECTION_SURVIVOR) || !infectionCanFight() || state != ST_PLAY || wpnMenuOpen || showScores || msUi.open ||
        !keys['E'] || gameTime < infectionBellSendAt || !infectionBellReach(player.pos)) return;
    infectionBellSendAt = gameTime + .15f;
    infectionWorldSend('b');
}

// Bots ring it only when no person is left among the humans: people choose the moment themselves.
bool Game::infectionBellBot(const PvpPlayer& bot, const Vec3& feet, Vec3& goal) const {
    const auto& bell = pvpm.infection.bell;
    if (!bell.placed || bell.uses <= 0 || pvpm.infectionBellOn() || pvpm.infection.phase != INFECTION_ACTIVE ||
        !(pvpm.infection.extras & IXR_BELL) || pvpm.infection.elapsed < 25 || pvpm.infectionCount(INFECTION_INFECTED) < 2) return false;
    if (bell.ringer) {   // whoever has the rope finishes
        if (bell.ringer == bot.id) goal = bell.pos;
        return bell.ringer == bot.id;
    }
    const float mine = length2(feet - bell.pos);
    if (mine > 40.f*40.f) return false;
    for (const auto& p : pvpm.pl) {
        if (!living(&p, INFECTION_SURVIVOR) || p.id == bot.id) continue;
        const float other = length2(infectionHostBody(p.id) - bell.pos);
        if (p.id < matchset::BOT_ID_BASE || other < mine || (other == mine && p.id < bot.id)) return false;
    }
    goal = bell.pos;
    return true;
}

// Everything an infected power holds at this moment lets go.
void Game::infectionBellToll() {
    auto& round = pvpm.infection;
    auto& bell = round.bell;
    if (auto* ringer = pvpm.find(bell.ringer)) pvpm.infectionAward(*ringer, 100);
    bell.progress = 0;
    bell.ringer = 0;
    --bell.uses;
    ++bell.serial;
    bell.until = pvpm.t + INFECTION_BELL_SILENCE;
    round.powers.alphaUntil = std::min(round.powers.alphaUntil, pvpm.t);
    round.powers.blackoutUntil = std::min(round.powers.blackoutUntil, pvpm.t);
    for (auto& p : pvpm.pl) {
        if (p.team != INFECTION_INFECTED) continue;
        if (infectionGrappleActive(p.id)) infectionGrappleEnd(p, false);
        if (infectionStalkerActive(p.id)) infectionStalkerEnd(p);
        p.infection.mind.until = 0;
        auto& shape = p.infection.shape;
        if (p.alive && shape.human && shape.serial > 0 && shape.life == p.life) {   // the mask falls off
            shape.human = false;
            shape.at = pvpm.t;
            ++shape.serial;
            shape.request = std::max(shape.request, shape.serial);   // a serial ahead of its request is refused by every client
        }
        p.infection.ambushUntil = 0;
        if (p.infection.box.live) {   // the Music Box breaks without a flash
            p.infection.box.live = false;
            p.infection.box.carrier = 0;
        }
    }
    round.spit.clear();
    infectionPoisonExposure.clear();
    infectionBroadcastState();
}

// ---------------------------------------------------------------- host tick

void Game::infectionSurvivalUpdate(float dt) {
    if (!net.isHost() || !infectionOn()) return;
    auto& round = pvpm.infection;
    auto& bell = round.bell;
    const bool active = !pvpm.over && round.phase == INFECTION_ACTIVE;
    if ((round.extras & IXR_BELL) && !bell.placed && !pvpm.over && round.phase >= INFECTION_PREPARING && round.phase <= INFECTION_ACTIVE) {
        bell.placed = infectionBellPlace(bell.pos);
        if (!bell.placed) round.extras &= ~IXR_BELL;   // nowhere to stand it: do not promise one
        infectionBroadcastState();
    }
    if (!active) {
        bell.ringer = 0;
        bell.progress = 0;
        for (auto& p : pvpm.pl) {
            if (p.infection.heart.live(pvpm.t)) p.infection.heart.ends = pvpm.t;
            p.infection.litUntil = 0;
        }
        return;
    }
    infectionHeartBots();

    // One ringer at a time; the first keeps the rope while they hold on.
    PvpPlayer* ringer = nullptr;
    if ((round.extras & IXR_BELL) && bell.placed && bell.uses > 0 && !pvpm.infectionBellOn()) for (auto& p : pvpm.pl) {
        if (!living(&p, INFECTION_SURVIVOR) || infectionMindControlled(p.id) || infectionCarrying(p.id)) continue;
        const Vec3 feet = infectionHostBody(p.id), off = feet - bell.pos;
        if (std::fabs(off.y) > 1.8f || length2(level(off)) > (INFECTION_BELL_REACH + .4f)*(INFECTION_BELL_REACH + .4f)) continue;
        Vec3 goal;
        if (infectionBotActor(p.id) && length2(level(off)) < 2.3f*2.3f && infectionBellBot(p, feet, goal)) p.infection.bellAt = pvpm.t;
        if (pvpm.t - p.infection.bellAt > LEASE || p.infection.bellAt > pvpm.t) continue;
        if (!lineOfSight(feet + Vec3(0, 1.2f, 0), bell.pos + Vec3(0, 1.2f, 0))) continue;
        if (!ringer || p.id == bell.ringer) ringer = &p;
    }
    const int holding = ringer ? ringer->id : 0;
    if (holding != bell.ringer) {
        bell.ringer = holding;
        infectionBroadcastState();
    }
    if (ringer) {
        bell.progress += dt/INFECTION_BELL_RING;
        pvpSyncT = std::min(pvpSyncT, .1f);
        if (bell.progress >= 1) infectionBellToll();
    } else if (bell.progress > 0) {
        bell.progress = std::max(0.f, bell.progress - dt/2);
        pvpSyncT = std::min(pvpSyncT, .1f);
    }

    auto& hour = round.hour;
    if ((round.extras & IXR_HOUR) && pvpm.infectionHourIn() == 0 && pvpm.infectionCount(INFECTION_INFECTED) > 0) {
        hour.until = pvpm.t + INFECTION_HOUR_SECONDS;
        hour.calm = round.elapsed + INFECTION_HOUR_SECONDS;
        ++hour.serial;
        infectionBroadcastState();
    }
}
