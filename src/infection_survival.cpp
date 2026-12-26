// What humans fight back with in Infection. The host decides all of it:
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
        infectionHourOn();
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
        return;
    }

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
