// Phase 6 pure rules + PvpMatch integration (see phase6.h / docs/PHASE6.md).
#include "phase6.h"
#include "pvp.h"
#include "infection.h"
#include <algorithm>
#include <cmath>

namespace p6 {

bool enabled(const matchset::Config& cfg, int mode) {
    if (mode == BLACKBOX) return cfg.blackBoxEnabled;
    if (mode == CONVOY) return cfg.convoyEnabled;
    return true;
}

int convoyClass(int selected, int slot) {
    if (selected >= 0 && selected < INFECTION_CLASS_COUNT) return selected;
    // Roster covers every infected class; Brute/Mind are rarer (slot 7/9).
    static const int roster[] = { INFECTION_RUNNER, INFECTION_HARPY,
        INFECTION_STALKER, INFECTION_SCREAMER, INFECTION_TELEPORTER,
        INFECTION_SHAPE_SHIFTER, INFECTION_KNIGHTMARE, INFECTION_SPITTER,
        INFECTION_RUNNER, INFECTION_BRUTE, INFECTION_MIND_CONTROLLER,
        INFECTION_HARPY };
    int s = slot % 12; if (s < 0) s += 12;
    return roster[s];
}
float convoyTruckClawDamage(int kind) {
    // Class claw damage vs the truck, capped: Ironhide's 700 is a
    // one-shot vs humans, not vs a 3200 HP truck.
    return std::min(90.f, infectionClassDef(kind).damage);
}
float convoySpeedScale(int escortsNear, int ambushersNear, float hp) {
    if (hp <= 0 || escortsNear <= 0) return 0.f;
    if (ambushersNear >= 2) return 0.f;
    return ambushersNear == 1 ? .4f : 1.f;
}
bool convoyTruckRolls(int escortsNear, int ambushersNear, float hp) {
    return convoySpeedScale(escortsNear, ambushersNear, hp) > 0;
}
float convoyTruckSpeed(float routeLength) {
    if (routeLength <= 1.f) return CV_TRUCK_SPEED;
    return std::min(CV_TRUCK_SPEED, routeLength / CV_MIN_DELIVERY);
}
bool convoyRouteViable(const std::vector<Vec3>& team0, const std::vector<Vec3>& team1,
                       const std::vector<Vec3>& points) {
    if (team0.size() < 4 || team1.size() < 4 || points.size() < 2) return false;
    auto centre = [](const std::vector<Vec3>& v) {
        Vec3 sum; for (const auto& p : v) sum = sum + p;
        return sum * (1.f / (float)v.size());
    };
    auto flat = [](const Vec3& a, const Vec3& b) {
        const float dx = a.x - b.x, dz = a.z - b.z;
        return std::sqrt(dx * dx + dz * dz);
    };
    const Vec3 a = centre(team0), b = centre(team1);
    if (flat(a, b) < 34.f) return false;          // homes too close: no ambush run
    float route = flat(a, points.front());
    for (size_t i = 1; i < points.size(); i++) route += flat(points[i - 1], points[i]);
    route += flat(points.back(), b);
    return route >= 45.f;
}
float convoyWaveAt(float now, int team) {
    const float period = team == 1 ? CV_INFECTED_WAVE : CV_ESCORT_WAVE;
    if (now <= 0) return period;
    return std::ceil(now / period) * period;
}

// ---- Mutation Draft
static const char* MUT_NAMES[MUT_COUNT] = {
    "HEAVY ROUNDS", "SWIFT BOOTS", "SECOND WIND", "THICK SKIN",
    "STEEL HEEL", "LONG LINE", "DEEP POCKETS", "ADRENAL GLAND",
    "PLATED VEST", "RIPPER" };
static const char* MUT_DESCS[MUT_COUNT] = {
    "+12% gun damage", "+5% move speed", "stamina drains 15% slower",
    "+25 max health (heals 25)", "+25% dropkick damage",
    "grapple recharges 25% faster", "refill reserve ammo now",
    "+1.5 hp/s regeneration", "+25 armor now", "+30% melee damage" };
const char* mutationName(int mut) { return MUT_NAMES[clampInt(mut, 0, MUT_COUNT - 1)]; }
const char* mutationDesc(int mut) { return MUT_DESCS[clampInt(mut, 0, MUT_COUNT - 1)]; }
static unsigned draftHash(unsigned seed, int wave, int playerId, int salt) {
    unsigned h = seed ^ (unsigned)(wave * 2654435761u) ^ (unsigned)(playerId * 40503u) ^ (unsigned)(salt * 97u);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return h;
}
void draftOffer(unsigned seed, int wave, int playerId, int out[DRAFT_CHOICES]) {
    int pool[MUT_COUNT];
    for (int i = 0; i < MUT_COUNT; i++) pool[i] = i;
    for (int i = 0; i < DRAFT_CHOICES; i++) {   // partial Fisher-Yates
        const int j = i + (int)(draftHash(seed, wave, playerId, i) % (unsigned)(MUT_COUNT - i));
        std::swap(pool[i], pool[j]);
        out[i] = pool[i];
    }
}
bool draftOfferContains(unsigned seed, int wave, int playerId, int mut) {
    int offer[DRAFT_CHOICES]; draftOffer(seed, wave, playerId, offer);
    for (int i = 0; i < DRAFT_CHOICES; i++) if (offer[i] == mut) return true;
    return false;
}
int draftBotPick(unsigned seed, int wave, int playerId) {
    // Bots favour damage/health early, speed later; deterministic.
    int offer[DRAFT_CHOICES]; draftOffer(seed, wave, playerId, offer);
    static const int weight[MUT_COUNT] = { 9, 6, 4, 8, 3, 3, 5, 7, 6, 4 };
    int best = 0;
    for (int i = 1; i < DRAFT_CHOICES; i++)
        if (weight[offer[i]] > weight[offer[best]]) best = i;
    return best;
}
int MutationStacks::total() const { int t = 0; for (int i = 0; i < MUT_COUNT; i++) t += n[i]; return t; }
float mutDamageScale(const MutationStacks& s) { return 1.f + .12f * s.n[MUT_DAMAGE]; }
float mutSpeedScale(const MutationStacks& s) { return 1.f + .05f * s.n[MUT_SPEED]; }
float mutStaminaScale(const MutationStacks& s) { return std::pow(.85f, (float)s.n[MUT_STAMINA]); }
float mutMaxHealth(const MutationStacks& s) { return 100.f + 25.f * s.n[MUT_HEALTH]; }
float mutDropkickScale(const MutationStacks& s) { return 1.f + .25f * s.n[MUT_DROPKICK]; }
float mutGrappleCooldown(const MutationStacks& s) { return 4.f * std::pow(.75f, (float)s.n[MUT_GRAPPLE]); }
float mutRegenPerSec(const MutationStacks& s) { return 1.5f * s.n[MUT_REGEN]; }
float mutArmorGrant(const MutationStacks& s) { return 25.f * s.n[MUT_ARMOR]; }
float mutMeleeScale(const MutationStacks& s) { return 1.f + .30f * s.n[MUT_MELEE]; }

// ---- Dynamic map events
static const char* EV_NAMES[EV_COUNT] = { "", "AIRDROP INBOUND", "STORM FRONT",
                                         "BLACKOUT", "OVERCLOCK" };
const char* mapEventName(int ev) { return EV_NAMES[clampInt(ev, 0, EV_COUNT - 1)]; }
bool eventModeAllowed(int pvpMode) {
    // Sealed where the mode owns its clock/bodies/arena: Hunt/Prop
    // (disguise), Infection (own event table), Christmas, Death Race /
    // Derby (seated), Skyfall (platform), Evolve! (forms), Convoy
    // (escort readability), Rocket Riot/Knockout (own chaos events).
    switch (pvpMode) {
        case 9: case 13: case 14: case 15: case 16: case 17: case 19:
        case 20: case 21: case 23: case 25: return false;
        default: return pvpMode >= 0 && pvpMode < 26;
    }
}
int eventKindFor(unsigned seed, int index) {
    unsigned h = seed ^ (unsigned)(index * 2246822519u);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    int kind = 1 + (int)(h % (EV_COUNT - 1));
    if (index > 0 && kind == eventKindFor(seed, index - 1))
        kind = 1 + (kind % (EV_COUNT - 1));   // never the same twice running
    return kind;
}
float eventStartAt(int index) { return EV_FIRST_AT + EV_EVERY * (float)std::max(0, index); }
float eventSpeedScale(int ev) { return ev == EV_STORM ? .88f : ev == EV_OVERCLOCK ? 1.15f : 1.f; }
float eventBotSightScale(int ev) { return ev == EV_BLACKOUT ? .45f : 1.f; }
float eventWindPush(int ev) { return ev == EV_STORM ? 1.6f : 0.f; }

} // namespace p6

void P6State::reset(int mode) {
    *this = P6State();
    (void)mode;
    for (auto& car : cars) { car = DeathRaceCar(); car.health = p6::CV_CAR_HP; }
}

namespace {
float flatDist(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}
Vec3 centroid(const std::vector<PvpSpawn>& spawns, const Vec3& fallback) {
    if (spawns.empty()) return fallback;
    Vec3 sum;
    for (const auto& s : spawns) sum = sum + s.pos;
    return sum * (1.f / (float)spawns.size());
}
// Convoy route: the authored centreline from the dedicated map
// (PvpRules::convoyRoute). The spawn-centroid fallback only serves
// pure-rule tests that build their own rules; real maps must author
// the route or supports(PVP_CONVOY) is false.
std::vector<Vec3> convoyRoute(const PvpRules& r) {
    if (r.convoyRoute.size() >= 2) return r.convoyRoute;
    std::vector<Vec3> route;
    route.push_back(centroid(r.team[0], Vec3()));
    for (const auto& p : r.points) route.push_back(p.pos);
    route.push_back(centroid(r.team[1], route.back()));
    return route;
}
float routeLength(const std::vector<Vec3>& route) {
    float total = 0;
    for (size_t i = 1; i < route.size(); i++) total += flatDist(route[i - 1], route[i]);
    return std::max(1.f, total);
}
Vec3 routeAt(const std::vector<Vec3>& route, float prog, float* yawOut = nullptr) {
    const float total = routeLength(route);
    float want = clampf(prog, 0.f, 1.f) * total;
    for (size_t i = 1; i < route.size(); i++) {
        const float seg = flatDist(route[i - 1], route[i]);
        if (want <= seg || i + 1 == route.size()) {
            const float f = seg > .01f ? clampf(want / seg, 0.f, 1.f) : 0.f;
            Vec3 pos = route[i - 1] + (route[i] - route[i - 1]) * f;
            if (yawOut) {
                const Vec3 d = route[i] - route[i - 1];
                *yawOut = std::atan2(-d.x, -d.z);
            }
            return pos;
        }
        want -= seg;
    }
    return route.back();
}
Vec3 caseHome(const PvpRules& r) {
    if (!r.points.empty()) return r.points[r.points.size() / 2].pos;   // mid-map point
    return centroid(r.ffa, Vec3());
}
} // namespace

bool PvpMatch::p6Carrier(int id) const { return mode == PVP_BLACKBOX && p6.carrier == id; }
float PvpMatch::p6SpeedScale(int id) const {
    float scale = 1.f;
    if (mode == PVP_BLACKBOX) scale *= p6::bbSpeedScale(p6Carrier(id));
    if (mode == PVP_CONVOY) {
        const PvpPlayer* p = find(id);
        if (p && p->team == 1) scale *= infectionClassDef(p->infection.kind).speed;
    }
    if (p6.evKind != p6::EV_NONE && t < p6.evUntil) scale *= p6::eventSpeedScale(p6.evKind);
    return scale;
}

void PvpMatch::p6OnKill(int killer, int victim) {
    if (mode == PVP_BLACKBOX && p6.carrier == victim) {
        const PvpPlayer* v = find(victim);
        p6.carrier = -1;
        p6.casePos = v ? v->pos : p6.casePos;
        p6.caseHome = false; p6.caseIdle = 0; p6.scoreAcc = 0;
        // Killer-exclusive pickup window (was: grace blocked everyone,
        // including the killer who earned the drop).
        p6.dropKiller = (killer >= 0 && killer != victim && find(killer)) ? killer : -1;
        p6.pickupGraceUntil = t + p6::BB_KILLER_WINDOW;
        if (p6.dropKiller >= 0) {
            if (PvpPlayer* k = find(killer)) { k->score += p6::BB_KILL_BOUNTY; k->objective += p6::BB_KILL_BOUNTY; }
            checkEnd();
        }
        p6.events.push_back({ P6Event::BB_DROP, victim, p6.dropKiller });
    }
}

void PvpMatch::p6Tick(float dt) {
    if (!active || over || !rules) return;
    // ---- dynamic events (host-owned; clients mirror via PV P6)
    if (eventsOn && p6::eventModeAllowed(mode)) {
        const unsigned seed = (unsigned)(epoch * 2654435761u) ^ (unsigned)(mode * 97u) ^ 0x9e3779b9u;
        const float start = p6::eventStartAt(p6.evIndex);
        if (p6.evKind == p6::EV_NONE && !p6.evWarned && t >= start - p6::EV_WARN && t < start) {
            p6.evWarned = true;
            p6.events.push_back({ P6Event::EV_WARN, p6::eventKindFor(seed, p6.evIndex), 0 });
        }
        if (p6.evKind == p6::EV_NONE && t >= start) {
            p6.evKind = p6::eventKindFor(seed, p6.evIndex);
            p6.evUntil = t + p6::EV_DURATION;
            p6.evTaken = false; p6.evSerial++;
            p6.evPos = !rules->points.empty()
                ? rules->points[p6.evIndex % (int)rules->points.size()].pos
                : centroid(rules->ffa, Vec3());
            p6.events.push_back({ P6Event::EV_START, p6.evKind, 0 });
        }
        if (p6.evKind != p6::EV_NONE) {
            if (p6.evKind == p6::EV_AIRDROP && !p6.evTaken) {
                for (auto& p : pl) {
                    if (!p.present || !p.alive) continue;
                    if (flatDist(p.pos, p6.evPos) <= 2.2f && std::fabs(p.pos.y - p6.evPos.y) < 2.5f) {
                        p6.evTaken = true;
                        p.health = std::min(150.f, p.health + 60.f);
                        p.armor = std::min(100.f, p.armor + 50.f);
                        p.objective++;
                        p6.events.push_back({ P6Event::EV_AIRDROP_TAKEN, p.id, 0 });
                        break;
                    }
                }
            }
            if (t >= p6.evUntil) {
                p6.events.push_back({ P6Event::EV_END, p6.evKind, 0 });
                p6.evKind = p6::EV_NONE; p6.evIndex++; p6.evWarned = false;
            }
        }
    }
    if (mode == PVP_BLACKBOX) {
        if (p6.carrier < 0) {
            p6.caseIdle += dt;
            if (!p6.caseHome && p6.caseIdle >= p6::BB_RETURN_AFTER) {
                p6.casePos = caseHome(*rules); p6.caseHome = true; p6.caseIdle = 0;
                p6.events.push_back({ P6Event::BB_RETURN, 0, 0 });
            }
            for (auto& p : pl) {
                if (!p.present || !p.alive) continue;
                if (!p6::bbPickupAllowed(t, p6.pickupGraceUntil, p6.dropKiller, p.id)) continue;
                if (flatDist(p.pos, p6.casePos) <= p6::BB_PICKUP_R &&
                    std::fabs(p.pos.y - p6.casePos.y) < 2.2f) {
                    p6.carrier = p.id; p6.caseHome = false; p6.scoreAcc = 0;
                    p6.dropKiller = -1;
                    p.armor = std::max(p.armor, p6::BB_ARMOR);   // carrier plate
                    p6.lastKnownPos = p.pos; p6.lastKnownAt = t;
                    p6.events.push_back({ P6Event::BB_PICKUP, p.id, 0 });
                    break;
                }
            }
        } else if (PvpPlayer* c = find(p6.carrier)) {
            if (!c->alive) { p6OnKill(-1, c->id); return; }
            p6.casePos = c->pos;
            // Bot hunters pulse: last-known refreshes every BB_PULSE_EVERY
            // seconds instead of tracking the carrier through walls.
            if (t - p6.lastKnownAt >= p6::BB_PULSE_EVERY) {
                p6.lastKnownPos = c->pos; p6.lastKnownAt = t;
            }
            p6.scoreAcc += dt;
            while (p6.scoreAcc >= 1.f) {   // 1 pt per second held
                p6.scoreAcc -= 1.f;
                c->score++; c->objective++;
            }
            checkEnd();
        } else p6.carrier = -1;
        return;
    }
    if (mode != PVP_CONVOY) return;
    // ---- CONVOY AMBUSH
    const std::vector<Vec3> route = convoyRoute(*rules);
    const float total = routeLength(route);
    int escortsNear = 0, ambushersNear = 0;
    for (const auto& p : pl) {
        if (!p.present || !p.alive) continue;
        const float d = flatDist(p.pos, p6.truckPos);
        if (p.team == 0 && d <= p6::CV_ESCORT_R && std::fabs(p.pos.y - p6.truckPos.y) < 4.f) escortsNear++;
        if (p.team == 1 && d <= p6::CV_CONTEST_R && std::fabs(p.pos.y - p6.truckPos.y) < 3.f) {
            // Contest needs line of sight (host glue verifies); without
            // host knowledge, distance+height is the pure fallback. An
            // ambusher inside/behind a wall no longer freezes the truck.
            if (!p6.contestKnown ||
                std::find(p6.contestIds.begin(), p6.contestIds.end(), p.id) != p6.contestIds.end())
                ambushersNear++;
        }
    }
    p6.truckContested = ambushersNear > 0;
    p6.truckSpeedScale = p6.routeBlocked ? 0.f
                                         : p6::convoySpeedScale(escortsNear, ambushersNear, p6.truckHp);
    p6.truckMoving = p6.truckSpeedScale > 0;
    if (p6.truckMoving)
        p6.truckProg = std::min(1.f, p6.truckProg +
            p6::convoyTruckSpeed(total) * p6.truckSpeedScale * dt / total);
    float yaw = p6.truckYaw;
    const float groundY = p6.truckPos.y;   // glue ground-snaps; route y is authored, not terrain
    p6.truckPos = routeAt(route, p6.truckProg, &yaw);
    p6.truckPos.y = groundY;
    // Ease the heading toward the segment direction (max ~0.9 rad/s)
    // so the 8.7 m truck steers through bends instead of snapping.
    float dyaw = yaw - p6.truckYaw;
    while (dyaw > PI) dyaw -= 2 * PI;
    while (dyaw < -PI) dyaw += 2 * PI;
    const float maxTurn = .9f * std::max(dt, .001f);
    p6.truckYaw += clampf(dyaw, -maxTurn, maxTurn);
    yaw = p6.truckYaw;
    // Escort cars flank the truck (Death Race car state, mobile cover).
    const Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));
    const Vec3 side(std::cos(yaw), 0, -std::sin(yaw));
    for (int i = 0; i < 2; i++) {
        DeathRaceCar& car = p6.cars[i];
        if (car.health > 0) {
            car.pos = p6.truckPos + fwd * (i == 0 ? 6.5f : -6.5f) + side * (i == 0 ? 2.3f : -2.3f);
            car.yaw = yaw;
            car.speed = p6.truckMoving ? p6::convoyTruckSpeed(total) * p6.truckSpeedScale : 0.f;
            car.wheels += car.speed * dt;
        }
    }
    // Truck/car damage is swing-driven now (p6::convoyTruckClaw): no
    // auto-damage for standing nearby.
    // Checkpoints: repair + fresh escort cars.
    const int reached = p6.truckProg >= 1.f ? 3 : p6.truckProg >= 2.f / 3.f ? 2
                        : p6.truckProg >= 1.f / 3.f ? 1 : 0;
    if (reached > p6.checkpoint && reached < 3) {
        p6.checkpoint = reached;
        p6.truckHp = std::min(p6::CV_TRUCK_HP, p6.truckHp + p6::CV_CHECKPOINT_REPAIR);
        for (auto& car : p6.cars) if (car.health <= 0) car.health = p6::CV_CAR_HP;
        teamScore[0] = reached;
        p6.events.push_back({ P6Event::CV_CHECKPOINT, reached, 0 });
    }
    if (p6.truckProg >= 1.f) {
        p6.checkpoint = 3; teamScore[0] = 3;
        over = true; winnerTeam = 0; winnerPlayer = -1;
        events.push_back({ PvpEvent::END, 0, -1, false });
    } else if (p6.truckHp <= 0) {
        p6.events.push_back({ P6Event::CV_TRUCK_DOWN, 0, 0 });
        over = true; winnerTeam = 1; winnerPlayer = -1;
        events.push_back({ PvpEvent::END, 1, -1, false });
    } else if (rules->timeLimit[mode] > 0 && timeLeft <= 0 && !infiniteWarmup) {
        over = true; winnerTeam = 1; winnerPlayer = -1;   // clock = ambushers
        events.push_back({ PvpEvent::END, 1, -1, false });
    }
}

namespace p6 {
float convoyTruckClaw(PvpMatch& m, int playerId) {
    if (m.mode != PVP_CONVOY || m.over) return 0.f;
    PvpPlayer* p = m.find(playerId);
    if (!p || !p->present || !p->alive || p->team != 1) return 0.f;
    if (m.t + .075f < p->infection.nextStrike) return 0.f;   // shared claw cadence
    auto inBox = [&](const Vec3& centre, float yaw, float alongMin, float alongMax, float latMax) {
        const Vec3 rel = p->pos - centre;
        if (std::fabs(rel.y) > 3.f) return false;
        const Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));
        const Vec3 side(std::cos(yaw), 0, -std::sin(yaw));
        const float along = rel.x * fwd.x + rel.z * fwd.z;
        const float lat = rel.x * side.x + rel.z * side.z;
        return along >= alongMin && along <= alongMax && std::fabs(lat) <= latMax;
    };
    const float dmg = convoyTruckClawDamage(p->infection.kind);
    float dealt = 0;
    if (inBox(m.p6.truckPos, m.p6.truckYaw, -3.9f, 5.5f, 1.95f)) {
        dealt = std::min(dmg, m.p6.truckHp);
        m.p6.truckHp = std::max(0.f, m.p6.truckHp - dmg);
    } else {
        for (int c = 0; c < 2; c++) {
            DeathRaceCar& car = m.p6.cars[c];
            if (car.health > 0 && inBox(car.pos, car.yaw, -2.9f, 2.9f, 1.7f)) {
                dealt = std::min(dmg, car.health);
                car.health = std::max(0.f, car.health - dmg);
                if (car.health <= 0) m.p6.events.push_back({ P6Event::CV_CAR_DOWN, c, p->id });
                break;
            }
        }
    }
    if (dealt <= 0) return 0.f;
    p->infection.nextStrike = std::max(m.t, p->infection.nextStrike) +
                              infectionClassDef(p->infection.kind).cooldown;
    p->objective += (int)dealt;
    m.p6.events.push_back({ P6Event::CV_TRUCK_CLAW, p->id, (int)dealt });
    if (m.p6.truckHp <= 0 && !m.over) {   // finish now, not next tick
        m.p6.events.push_back({ P6Event::CV_TRUCK_DOWN, 0, 0 });
        m.over = true; m.winnerTeam = 1; m.winnerPlayer = -1;
        m.events.push_back({ PvpEvent::END, 1, -1, false });
    }
    return dealt;
}
} // namespace p6

bool PvpMatch::p6BotGoal(int id, Vec3& goal) const {
    const PvpPlayer* bot = find(id);
    if (!bot || !rules) return false;
    if (p6.evKind == p6::EV_AIRDROP && !p6.evTaken && t < p6.evUntil &&
        (mode != PVP_CONVOY || bot->team == 0)) {   // bots react to the drop
        goal = p6.evPos;
        return true;
    }
    if (mode == PVP_BLACKBOX) {
        if (p6.carrier == id) {
            // Carrier kites between authored points / spawns, preferring
            // spots far from trouble but not map corners it cannot leave:
            // score = nearest-enemy distance, minus travel and cornering.
            float best = -1e18f; bool found = false;
            auto consider = [&](const Vec3& at) {
                float nearest = 1e9f;
                for (const auto& p : pl)
                    if (p.present && p.alive && p.id != id)
                        nearest = std::min(nearest, flatDist(at, p.pos));
                const float score = nearest - flatDist(bot->pos, at) * .35f;
                if (score > best) { best = score; goal = at; found = true; }
            };
            for (const auto& pt : rules->points) consider(pt.pos);
            for (const auto& s : rules->ffa) consider(s.pos);
            return found;
        }
        if (p6.carrier >= 0) {
            // Pulse-hunting: only the BB_HUNTERS closest bots chase the
            // carrier's last-known pulse (refreshed every 5 s); the rest
            // hold mid / cut off at a point instead of wallhack-swarming.
            int rank = 0;
            const float myDist = flatDist(bot->pos, p6.lastKnownPos);
            for (const auto& p : pl) {
                if (!p.present || !p.alive || p.id == id || p.id == p6.carrier) continue;
                if (flatDist(p.pos, p6.lastKnownPos) < myDist) rank++;
            }
            if (rank < p6::BB_HUNTERS) { goal = p6.lastKnownPos; return true; }
            if (!rules->points.empty()) {
                goal = rules->points[(size_t)(id < 0 ? 0 : id) % rules->points.size()].pos;
                return true;
            }
            goal = p6.lastKnownPos;
            return true;
        }
        goal = p6.casePos;
        return true;
    }
    if (mode == PVP_CONVOY) {
        // Ring positions staggered by id/radius: bots cover the truck
        // instead of piling into its box / one shared point.
        const float a = (float)(bot->id % 8) * PI / 4.f + (bot->team ? .4f : 0.f);
        const float r = bot->team == 0 ? 4.5f + (float)(bot->id % 3) * 1.6f
                                       : 2.9f + (float)(bot->id % 2) * .8f;
        goal = p6.truckPos + Vec3(std::cos(a) * r, 0, std::sin(a) * r);
        return true;
    }
    return false;
}
