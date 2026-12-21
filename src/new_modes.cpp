// Phase 3 new fun modes: pure rules + PvpMatch integration (see new_modes.h).
#include "new_modes.h"
#include "phase6.h"
#include "pvp.h"
#include "dropkick.h"
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>

namespace newmodes {

bool enabled(const matchset::Config& cfg, int mode) {
    switch (mode) {
        case SKYFALL: return cfg.skyfallEnabled;
        case PROP: return cfg.propPanicEnabled;
        case DERBY: return cfg.derbyEnabled;
        case LOOT: return cfg.lootRunEnabled;
        case EVOLVE: return cfg.evolveEnabled;
        case p6::BLACKBOX: return cfg.blackBoxEnabled;
        case p6::CONVOY: return cfg.convoyEnabled;
        default: return true;
    }
}

// Ladder: Runner -> Harpy -> Knightmare -> Screamer (stats only) -> Ironhide.
int evolveKind(int stage) {
    static const int kinds[EVOLVE_STAGES] = { INFECTION_RUNNER, INFECTION_HARPY,
        INFECTION_KNIGHTMARE, INFECTION_SCREAMER, INFECTION_BRUTE };
    return kinds[clampInt(stage, 0, EVOLVE_STAGES - 1)];
}
const char* evolveName(int stage) { return infectionClassDef(evolveKind(stage)).name; }
float evolveHealth(int stage) {
    // Ironhide's Infection health (450) is tuned against rifles; against
    // claws it would be a wall, so the final form is scaled to the ladder.
    if (clampInt(stage, 0, EVOLVE_STAGES - 1) == EVOLVE_STAGES - 1) return 320.f;
    return infectionClassDef(evolveKind(stage)).health;
}
float evolveSpeed(int stage) { return infectionClassDef(evolveKind(stage)).speed; }
float evolveClawDamage(int stage) {
    // Ironhide's 700 is a one-shot vs humans; vs forms it stays a one-shot
    // only against the first two stages.
    if (clampInt(stage, 0, EVOLVE_STAGES - 1) == EVOLVE_STAGES - 1) return 130.f;
    return infectionClassDef(evolveKind(stage)).damage;
}
float evolveClawCooldown(int stage) { return infectionClassDef(evolveKind(stage)).cooldown; }

Vec3 derbySpawn(int team) { return Vec3(team ? 18.f : -18.f, 0, 0); }
float derbyYaw(int team) { return team ? PI * .5f : -PI * .5f; }  // face centre: forward(yaw)=(-sin,-cos)
Vec3 derbyNitro(int index) {
    static const Vec3 spots[DERBY_NITRO_COUNT] = { {-12,0,-12}, {12,0,12}, {-12,0,12}, {12,0,-12} };
    return spots[clampInt(index, 0, DERBY_NITRO_COUNT - 1)];
}

static float wrapAngle(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }

DerbyInput derbyBotInput(const Vec3& pos, float yaw, float speed, const Vec3& target, float stuckFor) {
    DerbyInput in;
    const Vec3 to = target - pos;
    const float dist = std::sqrt(to.x * to.x + to.z * to.z);
    // Desired heading in the car's yaw convention (forward = (-sin, -cos)).
    const float want = std::atan2(-to.x, -to.z);
    const float err = wrapAngle(want - yaw);
    // Steering: deathRaceDrive turns yaw by -steer, so steer against error.
    in.steer = clampf(-err * 1.6f, -1.f, 1.f);
    if (stuckFor > 1.2f) {          // wedged on a wall / the other car: back out
        in.throttle = -1.f;
        in.steer = err > 0 ? 1.f : -1.f;
        return in;
    }
    if (std::fabs(err) > 2.2f && std::fabs(speed) < 3.f) {
        in.throttle = -1.f;         // target behind and slow: reverse-turn
        in.steer = err > 0 ? -1.f : 1.f;
        return in;
    }
    in.throttle = std::fabs(err) > 1.2f ? .45f : 1.f;
    in.brake = std::fabs(err) > 1.6f && speed > 14.f;
    in.nitro = dist > 16.f && std::fabs(err) < .18f && speed > 6.f;
    return in;
}

Vec3 skyfallBotGoal(const Vec3& pos, const Vec3& enemy, bool hasEnemy, float safeRadius) {
    const float r = std::sqrt(pos.x * pos.x + pos.z * pos.z);
    if (r > safeRadius - 2.5f) return Vec3(0, SKY_PLATFORM_Y, 0);   // rim first
    if (hasEnemy) {
        const float er = std::sqrt(enemy.x * enemy.x + enemy.z * enemy.z);
        // Push the enemy outward: aim past them toward the rim, but never
        // follow them off it.
        Vec3 goal = enemy;
        if (er > 1.f) goal = enemy * std::min(1.25f, std::max(1.f, safeRadius - 1.f) / er);
        goal.y = SKY_PLATFORM_Y;
        return goal;
    }
    return Vec3(0, SKY_PLATFORM_Y, 0);
}

} // namespace newmodes

NmPlayer* NewModesState::find(int id) { for (auto& p : players) if (p.id == id) return &p; return nullptr; }
const NmPlayer* NewModesState::find(int id) const { for (auto& p : players) if (p.id == id) return &p; return nullptr; }
NmPlayer& NewModesState::ensure(int id) {
    if (NmPlayer* p = find(id)) return *p;
    NmPlayer p; p.id = id; players.push_back(p); return players.back();
}
void NewModesState::reset(int mode_) {
    *this = NewModesState();
    mode = mode_;
    hidePhase = mode_ == newmodes::PROP;
    phaseLeft = hidePhase ? newmodes::PROP_HIDE : 0.f;
    nextLootAt = 2.f;               // first loot drops shortly after deploy
    extractRotateAt = newmodes::LOOT_EXTRACT_ROTATE;
}

namespace {
float flatDist(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}
} // namespace

void PvpMatch::nmTick(float dt) {
    if (!newmodes::isNewMode(mode) || over) return;
    for (auto& p : pl) if (p.present) nm.ensure(p.id);
    if (mode == PVP_PROP) {
        if (nm.hidePhase) {
            nm.phaseLeft = std::max(0.f, nm.phaseLeft - dt);
            if (nm.phaseLeft <= 0) {
                nm.hidePhase = false;
                nm.events.push_back({ NmEvent::PROP_HIDE_END, 0, 0 });
                for (auto& q : nm.players) q.nextRevealAt = t + newmodes::PROP_TAUNT_EVERY + (q.id % 5);
            }
        } else {
            // Taunt: every living prop periodically gives itself away.
            for (auto& p : pl) {
                if (!p.present || !p.alive || p.team != 0) continue;
                NmPlayer& q = nm.ensure(p.id);
                if (t >= q.nextRevealAt) {
                    q.nextRevealAt = t + newmodes::PROP_TAUNT_EVERY;
                    q.revealUntil = t + newmodes::PROP_TAUNT_REVEAL;
                    nm.events.push_back({ NmEvent::PROP_TAUNT, p.id, 0 });
                }
            }
        }
        return;
    }
    if (mode != PVP_LOOT || !rules || rules->points.empty()) return;
    const auto& points = rules->points;
    // Rotating extraction zone.
    if (t >= nm.extractRotateAt) {
        nm.extractRotateAt = t + newmodes::LOOT_EXTRACT_ROTATE;
        nm.extractPoint = (nm.extractPoint + 1) % (int)points.size();
        nm.events.push_back({ NmEvent::LOOT_EXTRACT_MOVE, nm.extractPoint, 0 });
    }
    // Loot spawns at rotating points, capped so the map never floods.
    if (t >= nm.nextLootAt) {
        nm.nextLootAt = t + newmodes::LOOT_SPAWN_EVERY;
        if ((int)nm.loot.size() < newmodes::LOOT_MAX_ITEMS) {
            NmLoot item;
            item.id = nm.nextLootId++;
            item.pos = points[nm.lootPoint % (int)points.size()].pos;
            item.expire = t + newmodes::LOOT_EXPIRE;
            nm.loot.push_back(item);
        }
        nm.lootPoint = (nm.lootPoint + 1) % (int)points.size();
    }
    nm.loot.erase(std::remove_if(nm.loot.begin(), nm.loot.end(),
        [&](const NmLoot& item) { return t >= item.expire; }), nm.loot.end());
    const PvpPoint& zone = points[nm.extractPoint % (int)points.size()];
    const float zoneR = std::max(3.f, zone.radius);
    for (auto& p : pl) {
        if (!p.present || !p.alive) continue;
        NmPlayer& q = nm.ensure(p.id);
        // Pickup.
        if (q.carry < newmodes::LOOT_CARRY_MAX) {
            for (size_t i = 0; i < nm.loot.size(); i++) {
                if (flatDist(p.pos, nm.loot[i].pos) <= newmodes::LOOT_PICKUP_R &&
                    std::fabs(p.pos.y - nm.loot[i].pos.y) < 2.2f) {
                    nm.loot.erase(nm.loot.begin() + (int)i);
                    q.carry++;
                    q.nextRevealAt = std::min(q.nextRevealAt, t + newmodes::LOOT_REVEAL_EVERY);
                    nm.events.push_back({ NmEvent::LOOT_PICKUP, p.id, q.carry });
                    break;
                }
            }
        }
        // Carrier reveal pulse.
        if (q.carry > 0 && t >= q.nextRevealAt) {
            q.nextRevealAt = t + newmodes::LOOT_REVEAL_EVERY;
            q.revealUntil = t + newmodes::LOOT_REVEAL_FOR;
        }
        // Extraction hold: bank everything carried.
        if (q.carry > 0 && flatDist(p.pos, zone.pos) <= zoneR &&
            std::fabs(p.pos.y - zone.pos.y) < 2.5f) {
            q.extractProg += dt;
            if (q.extractProg >= newmodes::LOOT_EXTRACT_HOLD) {
                const int banked = q.carry;
                q.carry = 0; q.extractProg = 0;
                p.score += banked; p.objective += banked;
                nm.events.push_back({ NmEvent::LOOT_BANK, p.id, banked });
                nm.extractPoint = (nm.extractPoint + 1) % (int)points.size();
                nm.extractRotateAt = t + newmodes::LOOT_EXTRACT_ROTATE;
                nm.events.push_back({ NmEvent::LOOT_EXTRACT_MOVE, nm.extractPoint, 0 });
                checkEnd();
                if (over) return;
            }
        } else q.extractProg = 0;
    }
}

void PvpMatch::nmOnKill(int killer, int victim, int weapon, bool credited) {
    if (!newmodes::isNewMode(mode)) return;
    PvpPlayer* k = credited ? find(killer) : nullptr;
    PvpPlayer* v = find(victim);
    if (mode == PVP_LOOT && v) {
        NmPlayer& q = nm.ensure(victim);
        if (q.carry > 0) {
            for (int i = 0; i < q.carry; i++) {
                NmLoot item;
                item.id = nm.nextLootId++;
                item.pos = v->pos + Vec3((i - 1) * .8f, 0, (i % 2) * .8f - .4f);
                item.expire = t + newmodes::LOOT_EXPIRE;
                nm.loot.push_back(item);
            }
            nm.events.push_back({ NmEvent::LOOT_DROP, victim, q.carry });
            q.carry = 0; q.extractProg = 0;
        }
    }
    if (mode == PVP_EVOLVE && v) {
        if (!k) {   // suicide / world death demotes, like Evolution
            if (v->evolutionStage > 0) {
                v->evolutionStage--;
                nm.events.push_back({ NmEvent::EVOLVE_DEMOTE, victim, v->evolutionStage });
            }
            v->score = v->evolutionStage;
        } else if (weapon == dropkick::WEAPON) {
            // Dropkick kill: victim demotes, attacker does not promote.
            if (v->evolutionStage > 0) {
                v->evolutionStage--;
                nm.events.push_back({ NmEvent::EVOLVE_DEMOTE, victim, v->evolutionStage });
            }
            v->score = v->evolutionStage;
        } else {
            // Claw kill promotes; the final-form kill wins (score reaches
            // the stage count, which is the score limit).
            k->score = k->evolutionStage + 1;
            if (k->evolutionStage < newmodes::EVOLVE_STAGES - 1) {
                k->evolutionStage++;
                k->infection.kind = newmodes::evolveKind(k->evolutionStage);
                if (k->alive) k->health = std::max(k->health, newmodes::evolveHealth(k->evolutionStage) * .5f);
                nm.events.push_back({ NmEvent::EVOLVE_PROMOTE, killer, k->evolutionStage });
            }
        }
    }
}

void PvpMatch::nmNoteKnock(int attacker, int victim, int weapon) {
    if (mode != PVP_SKYFALL || attacker == victim || attacker < 0) return;
    NmPlayer& q = nm.ensure(victim);
    q.lastKnockBy = attacker; q.lastKnockWeapon = weapon; q.lastKnockAt = t;
}
int PvpMatch::nmRingOutCredit(int victim) const {
    const NmPlayer* q = nm.find(victim);
    if (!q || q->lastKnockBy < 0 || q->lastKnockBy == victim) return -1;
    if (t - q->lastKnockAt > newmodes::SKY_KNOCK_CREDIT) return -1;
    const PvpPlayer* k = find(q->lastKnockBy);
    return k && k->present ? q->lastKnockBy : -1;
}
bool PvpMatch::nmSnatch(int attacker, int victim) {
    if (mode != PVP_LOOT || attacker == victim) return false;
    PvpPlayer* a = find(attacker); PvpPlayer* v = find(victim);
    if (!a || !v || !a->alive || !v->alive) return false;
    NmPlayer& qa = nm.ensure(attacker); NmPlayer& qv = nm.ensure(victim);
    if (qv.carry <= 0 || qa.carry >= newmodes::LOOT_CARRY_MAX || t < qa.snatchReadyAt) return false;
    if (flatDist(a->pos, v->pos) > 2.6f || std::fabs(a->pos.y - v->pos.y) > 1.8f) return false;
    qv.carry--; qa.carry++;
    qa.snatchReadyAt = t + 1.5f;
    qa.nextRevealAt = std::min(qa.nextRevealAt, t + newmodes::LOOT_REVEAL_EVERY);
    nm.events.push_back({ NmEvent::LOOT_SNATCH, attacker, victim });
    return true;
}
int PvpMatch::nmCarry(int id) const { const NmPlayer* q = nm.find(id); return q ? q->carry : 0; }
bool PvpMatch::nmRevealed(int id) const { const NmPlayer* q = nm.find(id); return q && t < q->revealUntil; }
float PvpMatch::nmSpeedScale(int id) const {
    if (mode == PVP_LOOT) return newmodes::lootSpeedScale(nmCarry(id));
    if (mode == PVP_EVOLVE) {
        const PvpPlayer* p = find(id);
        return p ? newmodes::evolveSpeed(p->evolutionStage) : 1.f;
    }
    return 1.f;
}
float PvpMatch::nmMaxHealth(int id) const {
    if (mode == PVP_SKYFALL) return newmodes::SKY_HEALTH;
    if (mode == PVP_EVOLVE) {
        const PvpPlayer* p = find(id);
        return p ? newmodes::evolveHealth(p->evolutionStage) : 0.f;
    }
    return 0.f;
}
bool PvpMatch::nmBotGoal(int id, Vec3& goal) const {
    const PvpPlayer* bot = find(id);
    if (!bot || !rules) return false;
    if (mode == PVP_LOOT && !rules->points.empty()) {
        if (nmCarry(id) >= newmodes::LOOT_CARRY_MAX ||
            (nmCarry(id) > 0 && nm.loot.empty())) {
            goal = rules->points[nm.extractPoint % (int)rules->points.size()].pos;
            return true;
        }
        float best = 1e18f; bool found = false;
        for (const auto& item : nm.loot) {
            const float d = flatDist(bot->pos, item.pos);
            if (d < best) { best = d; goal = item.pos; found = true; }
        }
        if (found) return true;
        if (nmCarry(id) > 0) {
            goal = rules->points[nm.extractPoint % (int)rules->points.size()].pos;
            return true;
        }
        goal = rules->points[nm.lootPoint % (int)rules->points.size()].pos;
        return true;
    }
    if (mode == PVP_SKYFALL) {
        const PvpPlayer* enemy = nullptr; float best = 1e18f;
        for (const auto& p : pl) {
            if (!p.present || !p.alive || p.id == id) continue;
            const float d = flatDist(bot->pos, p.pos);
            if (d < best) { best = d; enemy = &p; }
        }
        goal = newmodes::skyfallBotGoal(bot->pos, enemy ? enemy->pos : Vec3(), enemy != nullptr, p5.skyRadius);
        return true;
    }
    return false;
}

// ------------------------------------------------------------------ wire
void nmEncode(std::ostream& out, const NewModesState& nm) {
    out << " NM 1 " << nm.extractPoint << ' ' << nm.lootPoint << ' '
        << (int)std::lround(nm.phaseLeft * 10.f) << ' ' << (nm.hidePhase ? 1 : 0)
        << ' ' << nm.destructions[0] << ' ' << nm.destructions[1]
        << ' ' << nm.loot.size();
    for (const auto& item : nm.loot)
        out << ' ' << (int)std::lround(item.pos.x * 10.f) << ' ' << (int)std::lround(item.pos.y * 10.f)
            << ' ' << (int)std::lround(item.pos.z * 10.f);
    out << ' ' << nm.players.size();
    for (const auto& q : nm.players)
        out << ' ' << q.id << ' ' << q.carry << ' ' << q.charges << ' '
            << (int)std::lround(q.extractProg * 10.f) << ' ' << (int)std::lround(q.revealUntil * 10.f);
}
bool nmDecode(std::istream& in, int mode, NewModesState& nm, const std::vector<int>& playerIds) {
    std::string tag; int version = 0, phase10 = 0, hide = 0;
    size_t lootCount = 0, playerCount = 0;
    NewModesState next;
    next.mode = mode;
    if (!(in >> tag >> version >> next.extractPoint >> next.lootPoint >> phase10 >> hide
          >> next.destructions[0] >> next.destructions[1] >> lootCount)
        || tag != "NM" || version != 1) return false;
    if (next.extractPoint < 0 || next.extractPoint > 16 || next.lootPoint < 0 || next.lootPoint > 16
        || phase10 < 0 || phase10 > 3600 || hide < 0 || hide > 1
        || next.destructions[0] < 0 || next.destructions[0] > 99
        || next.destructions[1] < 0 || next.destructions[1] > 99
        || lootCount > 16) return false;
    next.phaseLeft = phase10 / 10.f;
    next.hidePhase = hide != 0;
    for (size_t i = 0; i < lootCount; i++) {
        int x, y, z;
        if (!(in >> x >> y >> z)) return false;
        if (std::abs(x) > 2000 || std::abs(y) > 1000 || std::abs(z) > 2000) return false;
        NmLoot item; item.id = (int)i + 1;
        item.pos = Vec3(x / 10.f, y / 10.f, z / 10.f);
        next.loot.push_back(item);
    }
    if (!(in >> playerCount) || playerCount > 32) return false;
    for (size_t i = 0; i < playerCount; i++) {
        NmPlayer q; int prog10 = 0, reveal10 = 0;
        if (!(in >> q.id >> q.carry >> q.charges >> prog10 >> reveal10)) return false;
        if (q.carry < 0 || q.carry > newmodes::LOOT_CARRY_MAX
            || q.charges < 0 || q.charges > newmodes::PROP_DISGUISE_CHARGES
            || prog10 < 0 || prog10 > 100 || reveal10 < 0 || reveal10 > 36000) return false;
        if (std::find(playerIds.begin(), playerIds.end(), q.id) == playerIds.end()) return false;
        if (next.find(q.id)) return false;
        q.extractProg = prog10 / 10.f;
        q.revealUntil = reveal10 / 10.f;
        next.players.push_back(q);
    }
    nm = next;
    return true;
}
