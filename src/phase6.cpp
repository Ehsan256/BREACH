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
bool convoyTruckRolls(int escortsNear, int ambushersNear, float hp) {
    return hp > 0 && escortsNear > 0 && ambushersNear == 0;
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
// Convoy route: escort home -> authored points -> ambusher home.
std::vector<Vec3> convoyRoute(const PvpRules& r) {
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
    (void)killer;
    if (mode == PVP_BLACKBOX && p6.carrier == victim) {
        const PvpPlayer* v = find(victim);
        p6.carrier = -1;
        p6.casePos = v ? v->pos : p6.casePos;
        p6.caseHome = false; p6.caseIdle = 0; p6.scoreAcc = 0;
        p6.pickupGraceUntil = t + p6::BB_GRACE;
        p6.events.push_back({ P6Event::BB_DROP, victim, 0 });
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
            if (t >= p6.pickupGraceUntil) {
                for (auto& p : pl) {
                    if (!p.present || !p.alive) continue;
                    if (flatDist(p.pos, p6.casePos) <= p6::BB_PICKUP_R &&
                        std::fabs(p.pos.y - p6.casePos.y) < 2.2f) {
                        p6.carrier = p.id; p6.caseHome = false; p6.scoreAcc = 0;
                        p6.events.push_back({ P6Event::BB_PICKUP, p.id, 0 });
                        break;
                    }
                }
            }
        } else if (PvpPlayer* c = find(p6.carrier)) {
            if (!c->alive) { p6OnKill(-1, c->id); return; }
            p6.casePos = c->pos;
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
        if (p.team == 0 && d <= p6::CV_ESCORT_R) escortsNear++;
        if (p.team == 1 && d <= p6::CV_CONTEST_R) ambushersNear++;
    }
    p6.truckContested = ambushersNear > 0;
    p6.truckMoving = p6::convoyTruckRolls(escortsNear, ambushersNear, p6.truckHp);
    if (p6.truckMoving) p6.truckProg = std::min(1.f, p6.truckProg + p6::CV_TRUCK_SPEED * dt / total);
    float yaw = p6.truckYaw;
    p6.truckPos = routeAt(route, p6.truckProg, &yaw);
    p6.truckYaw = yaw;
    // Escort cars flank the truck (Death Race car state, mobile cover).
    const Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));
    const Vec3 side(std::cos(yaw), 0, -std::sin(yaw));
    for (int i = 0; i < 2; i++) {
        DeathRaceCar& car = p6.cars[i];
        if (car.health > 0) {
            car.pos = p6.truckPos + fwd * (i == 0 ? 6.f : -6.f) + side * (i == 0 ? 2.5f : -2.5f);
            car.yaw = yaw;
            car.speed = p6.truckMoving ? p6::CV_TRUCK_SPEED : 0.f;
            car.wheels += car.speed * dt;
        }
    }
    // Infected claws vs truck / cars (host cadence per player slot).
    for (size_t i = 0; i < pl.size() && i < 16; i++) {
        PvpPlayer& p = pl[i];
        if (!p.present || !p.alive || p.team != 1 || t < p6.clawReady[i]) continue;
        const float dmg = p6::convoyTruckClawDamage(p.infection.kind);
        bool struck = false;
        if (flatDist(p.pos, p6.truckPos) <= p6::CV_CLAW_R && std::fabs(p.pos.y - p6.truckPos.y) < 3.f) {
            p6.truckHp = std::max(0.f, p6.truckHp - dmg);
            p.objective += (int)dmg;
            struck = true;
        } else {
            for (int c = 0; c < 2; c++) {
                DeathRaceCar& car = p6.cars[c];
                if (car.health > 0 && flatDist(p.pos, car.pos) <= p6::CV_CLAW_R) {
                    car.health = std::max(0.f, car.health - dmg);
                    p.objective += (int)dmg;
                    struck = true;
                    if (car.health <= 0) p6.events.push_back({ P6Event::CV_CAR_DOWN, c, p.id });
                    break;
                }
            }
        }
        if (struck) p6.clawReady[i] = t + infectionClassDef(p.infection.kind).cooldown;
    }
    // Checkpoints: repair + fresh escort cars.
    const int reached = p6.truckProg >= 1.f ? 3 : p6.truckProg >= 2.f / 3.f ? 2
                        : p6.truckProg >= 1.f / 3.f ? 1 : 0;
    if (reached > p6.checkpoint && reached < 3) {
        p6.checkpoint = reached;
        p6.truckHp = std::min(p6::CV_TRUCK_HP, p6.truckHp + 500.f);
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
            // Carrier kites: head for the farthest FFA spawn from trouble.
            float best = -1;
            for (const auto& s : rules->ffa) {
                float nearest = 1e9f;
                for (const auto& p : pl)
                    if (p.present && p.alive && p.id != id)
                        nearest = std::min(nearest, flatDist(s.pos, p.pos));
                if (nearest > best) { best = nearest; goal = s.pos; }
            }
            return best >= 0;
        }
        if (p6.carrier >= 0) {
            const PvpPlayer* c = find(p6.carrier);
            if (c) { goal = c->pos; return true; }   // marked carrier: hunt them
        }
        goal = p6.casePos;
        return true;
    }
    if (mode == PVP_CONVOY) {
        if (bot->team == 0) {
            // Escort ring around the truck, staggered by id.
            const float a = (float)(bot->id % 6) * PI / 3.f;
            goal = p6.truckPos + Vec3(std::cos(a) * 5.f, 0, std::sin(a) * 5.f);
            return true;
        }
        // Ambushers: strike the truck, unless an escort is closer prey.
        goal = p6.truckPos;
        return true;
    }
    return false;
}
