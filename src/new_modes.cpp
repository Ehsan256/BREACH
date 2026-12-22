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

// Ladder: Runner -> Harpy -> Knightmare -> Screamer -> Ironhide.
// EVOLVE! owns its stat table instead of borrowing Infection numbers
// (tuned vs rifles): promotion must never be a nerf. HP and claw DPS
// rise every stage; speed eases 1.35x -> 0.98x (bounded, monotonic) so
// the final form can still catch prey, with dash/leap/lunge/scream/slam
// abilities on top. Ironhide claw (95) does not one-shot a full Runner.
struct EvolveStats { float health, speed, damage, cooldown; };
static const EvolveStats EVOLVE_TABLE[EVOLVE_STAGES] = {
    { 100.f, 1.35f, 40.f, .70f },   // RUNNER     57 dps
    { 130.f, 1.26f, 50.f, .80f },   // HARPY      63 dps
    { 165.f, 1.18f, 62.f, .90f },   // KNIGHTMARE 69 dps
    { 205.f, 1.08f, 75.f, .95f },   // SCREAMER   79 dps
    { 300.f,  .98f, 95.f, 1.00f },  // IRONHIDE   95 dps
};
static const EvolveStats& evolveStats(int stage) {
    return EVOLVE_TABLE[clampInt(stage, 0, EVOLVE_STAGES - 1)];
}
int evolveKind(int stage) {
    static const int kinds[EVOLVE_STAGES] = { INFECTION_RUNNER, INFECTION_HARPY,
        INFECTION_KNIGHTMARE, INFECTION_SCREAMER, INFECTION_BRUTE };
    return kinds[clampInt(stage, 0, EVOLVE_STAGES - 1)];
}
const char* evolveName(int stage) { return infectionClassDef(evolveKind(stage)).name; }
float evolveHealth(int stage) { return evolveStats(stage).health; }
float evolveSpeed(int stage) { return evolveStats(stage).speed; }
float evolveClawDamage(int stage) { return evolveStats(stage).damage; }
float evolveClawCooldown(int stage) { return evolveStats(stage).cooldown; }
float evolveClawDps(int stage) { return evolveStats(stage).damage / evolveStats(stage).cooldown; }

Vec3 derbySpawn(int team) { return Vec3(team ? 18.f : -18.f, 0, 0); }
// Tangent spawns: both cars roll the same way around the arena instead of
// meeting head-on in a centre pile-up. forward(yaw)=(-sin,-cos), so yaw 0
// drives -Z from the west spawn and yaw PI drives +Z from the east spawn.
float derbyYaw(int team) { return team ? PI : 0.f; }
Vec3 derbyNitro(int index) {
    static const Vec3 spots[DERBY_NITRO_COUNT] = { {-12,0,-12}, {12,0,12}, {-12,0,12}, {12,0,-12} };
    return spots[clampInt(index, 0, DERBY_NITRO_COUNT - 1)];
}
Vec3 derbyRepair(int index) {
    static const Vec3 spots[DERBY_REPAIR_COUNT] = { {0,0,-26}, {0,0,26} };
    return spots[clampInt(index, 0, DERBY_REPAIR_COUNT - 1)];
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

Vec3 skyfallBotGoal(const Vec3& pos, const Vec3& enemy, bool hasEnemy, float safeRadius, int botId) {
    const float safe = std::max(3.f, safeRadius);
    const float r = std::sqrt(pos.x * pos.x + pos.z * pos.z);
    // Recovery first: outside / near the ring edge (or knocked toward it),
    // head for a point well inside at our own angle - not the centre pile.
    if (r > safe - 2.5f) {
        const float want = std::max(0.f, safe - 4.f);
        if (r < .01f) return Vec3(0, SKY_PLATFORM_Y, 0);
        return Vec3(pos.x * want / r, SKY_PLATFORM_Y, pos.z * want / r);
    }
    if (!hasEnemy) {
        // Hold a spread ring inside the deck instead of stacking centre.
        const float a = (float)(botId % 8) * PI / 4.f;
        const float hold = std::max(0.f, safe - 5.f);
        return Vec3(std::sin(a) * hold, SKY_PLATFORM_Y, std::cos(a) * hold);
    }
    const float er = std::sqrt(enemy.x * enemy.x + enemy.z * enemy.z);
    Vec3 goal = enemy;
    if (er > safe - 3.5f && r < er) {
        // Enemy is on the rim and we hold the inside: aim past them so the
        // shove / dropkick line points off the deck, capped inside the ring.
        if (er > .01f) goal = enemy * std::min(1.3f, (safe - 1.f) / er);
    } else if (r > er + 2.f && er > .01f) {
        // We are outside the enemy: do not chase outward into a self
        // ring-out. Cut to their inside shoulder first, then push.
        goal = enemy * (std::max(0.f, er - 1.5f) / er);
    } else {
        // Close with a per-bot tangential offset so a bot pack does not
        // queue on one line (and the Flint-Knock self-knock has a lane).
        Vec3 to = enemy - pos; to.y = 0;
        const float d = std::sqrt(to.x * to.x + to.z * to.z);
        if (d > 3.f) {
            const float side = (float)((botId % 3) - 1) * 1.6f;
            goal.x += -to.z / d * side;
            goal.z += to.x / d * side;
        }
    }
    // Never set a goal outside the safe ring.
    const float gr = std::sqrt(goal.x * goal.x + goal.z * goal.z);
    if (gr > safe - 1.f && gr > .01f) { goal.x *= (safe - 1.f) / gr; goal.z *= (safe - 1.f) / gr; }
    goal.y = SKY_PLATFORM_Y;
    return goal;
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
    auto inZone = [&](const PvpPlayer& p) {
        return flatDist(p.pos, zone.pos) <= zoneR && std::fabs(p.pos.y - zone.pos.y) < 2.5f;
    };
    // Contest: any other living player standing in the zone pauses banking.
    int zoneOccupants = 0;
    for (const auto& p : pl) if (p.present && p.alive && inZone(p)) zoneOccupants++;
    for (auto& p : pl) {
        if (!p.present || !p.alive) continue;
        NmPlayer& q = nm.ensure(p.id);
        // Pickup.
        if (q.carry < newmodes::LOOT_CARRY_MAX) {
            for (size_t i = 0; i < nm.loot.size(); i++) {
                if (flatDist(p.pos, nm.loot[i].pos) <= newmodes::LOOT_PICKUP_R &&
                    std::fabs(p.pos.y - nm.loot[i].pos.y) < 2.2f) {
                    nm.loot.erase(nm.loot.begin() + (int)i);
                    // Reveal schedule starts when you become a carrier. The
                    // old min() against a default 0 revealed on first pickup.
                    if (q.carry == 0) q.nextRevealAt = t + newmodes::LOOT_REVEAL_EVERY;
                    q.carry++;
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
        // Extraction hold: bank everything carried. Leaving decays progress
        // at half rate; a contesting player in the zone pauses it outright.
        if (q.carry > 0 && inZone(p)) {
            if (zoneOccupants <= 1) q.extractProg += dt;
            if (q.extractProg >= newmodes::LOOT_EXTRACT_HOLD) {
                const int banked = q.carry;
                q.carry = 0; q.extractProg = 0; q.revealUntil = 0;
                p.score += banked; p.objective += banked;
                nm.events.push_back({ NmEvent::LOOT_BANK, p.id, banked });
                nm.extractPoint = (nm.extractPoint + 1) % (int)points.size();
                nm.extractRotateAt = t + newmodes::LOOT_EXTRACT_ROTATE;
                nm.events.push_back({ NmEvent::LOOT_EXTRACT_MOVE, nm.extractPoint, 0 });
                checkEnd();
                if (over) return;
            }
        } else if (q.extractProg > 0)
            q.extractProg = std::max(0.f, q.extractProg - dt * newmodes::LOOT_EXTRACT_DECAY);
    }
}

void PvpMatch::nmOnKill(int killer, int victim, int weapon, bool credited) {
    if (!newmodes::isNewMode(mode)) return;
    PvpPlayer* k = credited ? find(killer) : nullptr;
    PvpPlayer* v = find(victim);
    if (mode == PVP_SKYFALL && v) nm.ensure(victim).lastKnockBy = -1;   // credit is spent with this life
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
            q.carry = 0; q.extractProg = 0; q.revealUntil = 0;
        }
    }
    if (mode == PVP_EVOLVE && v) {
        const int victimStage = v->evolutionStage;
        auto demoteVictim = [&]() {
            if (v->evolutionStage > 0) {
                v->evolutionStage--;
                v->infection.kind = newmodes::evolveKind(v->evolutionStage);
                nm.events.push_back({ NmEvent::EVOLVE_DEMOTE, victim, v->evolutionStage });
            }
            v->score = v->evolutionStage;
        };
        if (!k) {   // suicide / world death demotes, like Evolution
            demoteVictim();
        } else if (weapon == dropkick::WEAPON) {
            // Dropkick kill: victim demotes, attacker does not promote.
            demoteVictim();
        } else {
            // Claw (or Ironhide slam) kill promotes; the final-form kill
            // wins (score reaches the stage count, the score limit).
            // Comeback: killing a higher form demotes it (the leader is
            // hunted, death is not free) and fully heals the killer into
            // the new form; an equal/lower kill heals to at least half.
            const bool upset = victimStage > k->evolutionStage;
            k->score = k->evolutionStage + 1;
            if (k->evolutionStage < newmodes::EVOLVE_STAGES - 1) {
                k->evolutionStage++;
                k->infection.kind = newmodes::evolveKind(k->evolutionStage);
                nm.events.push_back({ NmEvent::EVOLVE_PROMOTE, killer, k->evolutionStage });
            }
            if (k->alive)
                k->health = upset ? newmodes::evolveHealth(k->evolutionStage)
                                  : std::max(k->health, newmodes::evolveHealth(k->evolutionStage) * .5f);
            if (upset) demoteVictim();
            // Assist: the previous distinct claw attacker (within 8 s)
            // who is behind the victim heals to full -- helping hunt the
            // leader pays even without the last hit.
            NmPlayer& qv = nm.ensure(victim);
            if (qv.prevHurtBy >= 0 && qv.prevHurtBy != killer && t - qv.prevHurtAt <= 8.f) {
                if (PvpPlayer* a = find(qv.prevHurtBy);
                    a && a->alive && a->evolutionStage < victimStage) {
                    a->health = newmodes::evolveHealth(a->evolutionStage);
                    nm.events.push_back({ NmEvent::EVOLVE_ASSIST, a->id, victim });
                }
            }
            qv.lastHurtBy = qv.prevHurtBy = -1;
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
    if (qa.carry == 0) qa.nextRevealAt = t + newmodes::LOOT_REVEAL_EVERY;
    qv.carry--; qa.carry++;
    if (qv.carry == 0) qv.revealUntil = 0;
    // Mutual short cooldown: prevents instant snatch-back ping-pong while
    // still letting either side steal again after 1.5 s.
    qa.snatchReadyAt = qv.snatchReadyAt = t + 1.5f;
    nm.events.push_back({ NmEvent::LOOT_SNATCH, attacker, victim });
    return true;
}
int PvpMatch::nmCarry(int id) const { const NmPlayer* q = nm.find(id); return q ? q->carry : 0; }
bool PvpMatch::nmRevealed(int id) const { const NmPlayer* q = nm.find(id); return q && t < q->revealUntil; }
float PvpMatch::nmSpeedScale(int id) const {
    if (mode == PVP_LOOT) return newmodes::lootSpeedScale(nmCarry(id));
    if (mode == PVP_EVOLVE) {
        const PvpPlayer* p = find(id);
        if (!p) return 1.f;
        float scale = newmodes::evolveSpeed(p->evolutionStage);
        // Comeback pace: trailing the leader by 2+ forms runs 8% hotter
        // so a runaway finalist can actually be caught and hunted.
        int lead = p->evolutionStage;
        for (const auto& q : pl) if (q.present) lead = std::max(lead, q.evolutionStage);
        if (lead - p->evolutionStage >= 2) scale *= 1.08f;
        return scale;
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
        const Vec3 zone = rules->points[nm.extractPoint % (int)rules->points.size()].pos;
        const int carry = nmCarry(id);
        // Bank at 2: carrying a third at 21% slow to a camped zone is how
        // bots used to donate loot. Only top up if a piece is right there.
        if (carry >= 2) {
            bool adjacent = false;
            if (carry < newmodes::LOOT_CARRY_MAX)
                for (const auto& item : nm.loot)
                    if (flatDist(bot->pos, item.pos) < 7.f) adjacent = true;
            if (!adjacent) { goal = zone; return true; }
        }
        // Intercept: an empty-handed bot near a revealed carrier hunts the
        // carrier (only while revealed, the same information humans get).
        if (carry == 0) {
            const PvpPlayer* prey = nullptr; float bestPrey = 35.f;
            for (const auto& p : pl) {
                if (!p.present || !p.alive || p.id == id || nmCarry(p.id) < 2 || !nmRevealed(p.id)) continue;
                const float d = flatDist(bot->pos, p.pos);
                if (d < bestPrey) { bestPrey = d; prey = &p; }
            }
            if (prey) { goal = prey->pos; return true; }
        }
        // Assignment: prefer loot nobody else is clearly closer to, so the
        // bot pack spreads over the supply instead of stacking one item.
        float best = 1e18f; bool found = false;
        for (const auto& item : nm.loot) {
            const float d = flatDist(bot->pos, item.pos);
            float rival = 1e18f;
            for (const auto& p : pl) {
                if (!p.present || !p.alive || p.id == id) continue;
                rival = std::min(rival, flatDist(p.pos, item.pos));
            }
            const float cost = d + (rival < d - 4.f ? 30.f : 0.f);
            if (cost < best) { best = cost; goal = item.pos; found = true; }
        }
        if (found) return true;
        if (carry > 0) { goal = zone; return true; }
        goal = rules->points[nm.lootPoint % (int)rules->points.size()].pos;
        return true;
    }
    if (mode == PVP_SKYFALL) {
        // Prefer a ring-out-able target: near the rim counts for more than
        // raw closeness, protected / already-falling bodies are skipped.
        const PvpPlayer* enemy = nullptr; float best = 1e18f;
        for (const auto& p : pl) {
            if (!p.present || !p.alive || p.id == id) continue;
            if (p.pos.y < newmodes::SKY_PLATFORM_Y - 1.f) continue;   // already gone
            if (isProtected(p.id)) continue;
            const float er = std::sqrt(p.pos.x * p.pos.x + p.pos.z * p.pos.z);
            const float rimBonus = std::max(0.f, er - (p5.skyRadius - 5.f)) * 1.6f;
            const float score = flatDist(bot->pos, p.pos) - rimBonus;
            if (score < best) { best = score; enemy = &p; }
        }
        goal = newmodes::skyfallBotGoal(bot->pos, enemy ? enemy->pos : Vec3(),
                                        enemy != nullptr, p5.skyRadius, id);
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
