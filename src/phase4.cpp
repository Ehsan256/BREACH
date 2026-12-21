#include "phase4.h"
#include <algorithm>
#include <cmath>

namespace p4 {
namespace {
float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
unsigned mix(unsigned x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
} // namespace

float clampHandicap(float v) {
    if (!std::isfinite(v)) return 1.f;
    v = clampf(v, HANDICAP_MIN, HANDICAP_MAX);
    return std::round(v / HANDICAP_STEP) * HANDICAP_STEP;
}
Handicap clampHandicap(Handicap h) { return {clampHandicap(h.hp), clampHandicap(h.dmg), clampHandicap(h.respawn)}; }
bool handicapNeutral(const Handicap& h) {
    return std::fabs(h.hp - 1) < .001f && std::fabs(h.dmg - 1) < .001f && std::fabs(h.respawn - 1) < .001f;
}
Handicap handicapForMode(Handicap h, bool specialHealthMode) {
    h = clampHandicap(h);
    if (!specialHealthMode) return h;
    // Authored health pools (Juggernaut 600, Skyfall 300, forms, cars) must
    // not be doubled/halved; a narrow band still lets the host balance.
    h.hp = clampf(h.hp, 0.75f, 1.25f);
    h.dmg = clampf(h.dmg, 0.75f, 1.25f);
    return h;
}
bool anyHandicapActive(const std::vector<Handicap>& all) {
    for (const auto& h : all) if (!handicapNeutral(h)) return true;
    return false;
}
bool progressionAllowed(bool cheats, const std::vector<Handicap>& all) {
    return !cheats && !anyHandicapActive(all);
}
std::vector<int> shuffleTeams(int count, unsigned seed) {
    std::vector<int> order;
    if (count <= 0) return order;
    order.resize(count);
    for (int i = 0; i < count; i++) order[i] = i;
    unsigned rng = seed ? seed : 0x9e3779b9u;
    for (int i = count - 1; i > 0; i--) {
        rng = mix(rng + 0x9e3779b9u);
        std::swap(order[i], order[rng % unsigned(i + 1)]);
    }
    std::vector<int> team(count, 0);
    for (int i = 0; i < count; i++) team[order[i]] = i % 2;
    return team;
}
int queueWinner(const std::vector<int>& votes, const std::vector<int>& allowed) {
    int best = -1, bestVotes = 0;
    for (int mode : allowed) {
        int n = 0;
        for (int v : votes) if (v == mode) n++;
        if (n > bestVotes) { bestVotes = n; best = mode; }
    }
    return best;
}

bool assistPromotes(int assistsAfterAward, int stage, int stageCount) {
    if (assistsAfterAward <= 0 || assistsAfterAward % 2 != 0) return false;
    // Never into the katana (final) stage and never past it.
    return stage >= 0 && stage + 1 < stageCount - 1;
}
DashDecision katanaDash(float dist, bool los, float cooldownLeft) {
    DashDecision d;
    if (!los || cooldownLeft > 0 || dist < KATANA_DASH_MIN || dist > KATANA_DASH_MAX) return d;
    d.dash = true;
    d.impulse = clampf(dist * 1.6f, 6.f, 13.f);   // arrive in ~0.5 s, under host motion caps
    return d;
}

BotAbility infectionBotAbility(const BotAbilityInput& in) {
    if (in.cooldownLeft > 0) return BA_NONE;
    switch (in.kind) {
        case 1: // Spitter: lob poison at mid range with LOS, not point blank
            return (in.los && in.dist >= 6.f && in.dist <= 26.f) ? BA_SPIT : BA_NONE;
        case 3: // Screamer: scream when survivors are grouped nearby
            return (in.survivorsNear >= 2 && in.dist <= 30.f) ? BA_SCREAM : BA_NONE;
        case 5: // Teleporter: blink to close a gap it cannot run down
            return (in.los && in.dist >= 7.f && in.dist <= 16.f) ? BA_TELEPORT : BA_NONE;
        case 9: // Shape Shifter: disguise when unseen, drop it to strike
            if (!in.disguised && !in.seenBySurvivor && in.dist > 10.f) return BA_SHAPE;
            if (in.disguised && in.dist <= 3.5f) return BA_SHAPE;
            return BA_NONE;
        case 7: // Stalker: grapple to a surface at mid range, pounce from it
            if (in.onSurface) return (in.los && in.dist >= 3.f && in.dist <= 20.f) ? BA_POUNCE : BA_NONE;
            return (in.los && in.dist >= 8.f && in.dist <= 28.f) ? BA_STALK : BA_NONE;
        case 8: // Mind Controller: lock a survivor it can see at range
            return (in.los && in.dist >= 6.f && in.dist <= 30.f) ? BA_MIND : BA_NONE;
        default: return BA_NONE; // Runner/Harpy/Knightmare/Brute claw
    }
}
int survivorBotGadget(float dist, bool los, int frags, int flashes, int smokes,
                      bool targetGrouped, bool retreating) {
    if (retreating && smokes > 0 && dist < 22.f) return 3;
    if (!los) return 0;
    if (frags > 0 && dist >= 8.f && dist <= 30.f && targetGrouped) return 1;
    if (flashes > 0 && dist >= 6.f && dist <= 24.f) return 2;
    if (frags > 0 && dist >= 10.f && dist <= 28.f) return 1;
    return 0;
}

bool huntBotEngage(bool los, bool undisguised, bool moving, bool revealed,
                   bool scanContact, float dist) {
    if (!los || dist > 45.f) return false;
    return undisguised || moving || revealed || scanContact;
}
float rubberBandScale(float gapToLeader) {
    if (gapToLeader <= 20.f) return 1.f;
    return 1.f + RUBBER_BAND_CAP * clampf((gapToLeader - 20.f) / 120.f, 0.f, 1.f);
}
RaceControl raceBotControl(const RaceInput& in) {
    RaceControl c;
    c.steer = clampf(in.headingErr * 1.8f, -1.f, 1.f);
    const float curveSpeed = in.topSpeed * (1.f - 0.55f * clampf(in.curvature, 0.f, 1.f));
    const float target = curveSpeed * rubberBandScale(in.gapToLeader);
    c.throttle = in.speed < target ? 1.f : (in.speed > target * 1.08f ? -0.6f : 0.25f);
    if (std::fabs(in.headingErr) > 2.4f && in.speed < 4.f) { c.reverse = true; c.throttle = -1.f; c.steer = -c.steer; }
    if (in.stuckFor > 2.5f) { c.reverse = true; c.throttle = -1.f; }   // recover wedged
    c.nitro = !c.reverse && in.curvature < 0.15f && std::fabs(in.headingErr) < 0.12f && in.gapToLeader > 15.f;
    return c;
}

float breachDamageAt(float dist, bool los) {
    if (!los || dist > BREACH_RADIUS) return 0;
    return BREACH_DAMAGE * (1.f - 0.65f * clampf(dist / BREACH_RADIUS, 0.f, 1.f));
}
float breachStunAt(float dist, bool los) {
    if (!los || dist > BREACH_RADIUS) return 0;
    return BREACH_STUN * (1.f - 0.5f * clampf(dist / BREACH_RADIUS, 0.f, 1.f));
}
bool trophyIntercepts(bool enemyOwned, int projKind, float dist, bool los, int chargesLeft) {
    return enemyOwned && los && chargesLeft > 0 && dist <= TROPHY_RADIUS &&
           projKind >= 0 && projKind <= 2;
}

WallRunOut wallRunStep(WallRun& s, const WallRunInput& in) {
    WallRunOut out;
    if (in.grounded) { s = WallRun(); return out; }
    if (!s.active) {
        if (!in.airborne || !in.wallNear || in.speed < WALLRUN_MIN_SPEED ||
            in.stamina <= 0 || in.wallId < 0 || in.wallId == s.lastWallId) return out;
        s.active = true; s.time = 0; s.wallId = in.wallId; s.side = in.side;
    }
    s.time += std::max(0.f, in.dt);
    const bool expired = s.time >= WALLRUN_MAX || !in.wallNear ||
                         in.wallId != s.wallId || in.stamina <= 0 ||
                         in.speed < WALLRUN_MIN_SPEED * 0.7f;
    if (in.jumpPressed) {           // wall-kick: leave the wall, no regrab
        out.wallKick = true;
        s.lastWallId = s.wallId; s.active = false;
        return out;
    }
    if (expired) { s.lastWallId = s.wallId; s.active = false; return out; }
    out.active = true;
    // Grip phase first: a slight rise easing into the sink, instead of
    // pinning vy to -WALLRUN_SINK on the catch frame (which read as glue).
    out.vy = s.time < WALLRUN_GRIP
        ? 0.9f - (0.9f + WALLRUN_SINK) * (s.time / WALLRUN_GRIP)
        : -WALLRUN_SINK;
    out.roll = 0.16f * (s.side >= 0 ? 1.f : -1.f);
    out.staminaDrain = WALLRUN_STAMINA * std::max(0.f, in.dt);
    return out;
}

std::vector<Superlative> superlatives(const std::vector<PlayerStats>& rows, int maxCards) {
    std::vector<Superlative> cards;
    auto best = [&](auto value, float minValue) -> const PlayerStats* {
        const PlayerStats* b = nullptr; float bv = minValue;
        for (const auto& r : rows) { float v = value(r); if (v > bv) { bv = v; b = &r; } }
        return b;
    };
    auto add = [&](const char* title, const PlayerStats* p, const std::string& detail) {
        if (p && (int)cards.size() < maxCards) cards.push_back({title, p->id, detail});
    };
    if (const auto* p = best([](const PlayerStats& r) { return (float)r.kills; }, 0))
        add("PLAY OF THE MATCH", p, std::to_string(p->kills) + " KILLS");
    if (const auto* p = best([](const PlayerStats& r) { return (float)r.dropkickKills; }, 0))
        add("DROPKICK DEMON", p, std::to_string(p->dropkickKills) + " DROPKICK KILLS");
    if (const auto* p = best([](const PlayerStats& r) { return (float)r.carDestructions; }, 0))
        add("WRECKING CREW", p, std::to_string(p->carDestructions) + " CARS DESTROYED");
    if (const auto* p = best([](const PlayerStats& r) { return (float)r.headshots; }, 0))
        add("HEADHUNTER", p, std::to_string(p->headshots) + " HEADSHOTS");
    if (const auto* p = best([](const PlayerStats& r) { return (float)r.meleeKills; }, 0))
        add("CLOSE ENCOUNTERS", p, std::to_string(p->meleeKills) + " MELEE KILLS");
    if (const auto* p = best([](const PlayerStats& r) { return r.longestLife; }, 19.9f))
        add("SURVIVOR", p, std::to_string((int)p->longestLife) + "S LONGEST LIFE");
    if (const auto* p = best([](const PlayerStats& r) { return (float)r.assists; }, 0))
        add("TEAM PLAYER", p, std::to_string(p->assists) + " ASSISTS");
    for (const auto& r : rows) if (r.firstBlood) { add("FIRST BLOOD", &r, "OPENED THE SCORING"); break; }
    return cards;
}

void CaptionQueue::push(const std::string& text, float now, float seconds, float bearing, bool directional) {
    prune(now);
    for (auto& c : items) if (c.text == text) { c.until = now + seconds; c.bearing = bearing; c.directional = directional; return; }
    if (items.size() >= MAX) items.erase(items.begin());
    items.push_back({text, now + seconds, bearing, directional});
}
void CaptionQueue::prune(float now) {
    items.erase(std::remove_if(items.begin(), items.end(),
                [&](const Caption& c) { return now >= c.until; }), items.end());
}
float CaptionQueue::arcX(float bearing, float camYaw) {
    float d = bearing - camYaw;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    return clampf(std::sin(d), -1.f, 1.f);
}

bool VoiceMutes::muted(const std::string& name) const {
    return std::find(names.begin(), names.end(), name) != names.end();
}
void VoiceMutes::toggle(const std::string& name) {
    auto it = std::find(names.begin(), names.end(), name);
    if (it == names.end()) { if (!name.empty() && names.size() < 64) names.push_back(name); }
    else names.erase(it);
}
std::string VoiceMutes::encode() const {
    std::string out;
    for (size_t i = 0; i < names.size(); i++) { if (i) out += ','; out += names[i]; }
    return out;
}
void VoiceMutes::decode(const std::string& s) {
    names.clear();
    size_t at = 0;
    while (at < s.size() && names.size() < 64) {
        size_t comma = s.find(',', at);
        std::string name = s.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
        if (!name.empty() && name.size() <= 32 && !muted(name)) names.push_back(name);
        if (comma == std::string::npos) break;
        at = comma + 1;
    }
}

PerfTier perfTier(int quality, bool scalingEnabled) {
    if (!scalingEnabled) return {4, 160.f, true, true};   // legacy full path
    switch (std::max(0, std::min(3, quality))) {
        case 0: return {1, 70.f, false, false};   // cascade counts match shadowAtlasLayout
        case 1: return {2, 100.f, false, true};
        case 2: return {3, 140.f, true, true};
        default: return {4, 160.f, true, true};
    }
}

} // namespace p4
