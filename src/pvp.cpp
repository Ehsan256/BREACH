// PvP match logic (see pvp.h). Pure functions first, Game glue at the bottom.
#include "pvp.h"
#include "game.h"
#include "modes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>

const char* const PVP_MODE_NAMES[PVP_COUNT] = { "TEAM DEATHMATCH", "FREE-FOR-ALL", "DOMINATION", "SEARCH & DESTROY", "KILL CONFIRMED", "HARDPOINT" };
const char* const PVP_MODE_DESC[PVP_COUNT] = {
    "TWO TEAMS - THE FIRST TEAM TO THE KILL LIMIT WINS",
    "EVERY PLAYER FOR THEMSELVES - FIRST TO THE KILL LIMIT WINS",
    "HOLD POINTS A, B AND C - OWNED POINTS TICK YOUR TEAM SCORE",
    "ATTACK OR DEFEND - PLANT THE BOMB AT A OR B, ONE LIFE PER ROUND",
    "COLLECT DOG TAGS FROM FALLEN ENEMIES TO SCORE - DENY YOUR OWN",
    "HOLD THE ROTATING ZONE - ONLY ONE TEAM INSIDE SCORES"
};

// ---------------------------------------------------------------------------------------------------------------------
// rules registry
// ---------------------------------------------------------------------------------------------------------------------
static std::map<int, PvpRules>& rulesTable() { static std::map<int, PvpRules> t; return t; }
void pvpRegisterRules(int mapIndex, const PvpRules& r) {
    PvpRules c = r;
    c.modeMask |= (1u << PVP_SND) | (1u << PVP_KC) | (1u << PVP_HP);     // every map offers the objective modes; supports() still needs the sites / zones (derived from points A/B/C)
    rulesTable()[mapIndex] = c;
}
void pvpClearRules(int mapIndex) { rulesTable().erase(mapIndex); }
const PvpRules* pvpRulesForMap(int mapIndex) {
    auto it = rulesTable().find(mapIndex);
    return it == rulesTable().end() ? nullptr : &it->second;
}

static float dist2d(const Vec3& a, const Vec3& b) { float dx = a.x - b.x, dz = a.z - b.z; return std::sqrt(dx * dx + dz * dz); }

bool pvpValidateRules(const PvpRules& r, std::string& err, const std::function<float(const Vec3&, const Vec3&)>& pathTime) {
    auto T = [&](const Vec3& a, const Vec3& b) { return pathTime ? pathTime(a, b) : dist2d(a, b) / 5.0f; };
    char b[160];
    if (!(r.modeMask & 3)) { err = "no TDM / FFA support (every map must support both)"; return false; }
    if (r.team[0].size() < 4 || r.team[1].size() < 4) { err = "fewer than 4 spawn candidates for a team"; return false; }
    if (r.ffa.size() < 8) { err = "fewer than 8 FFA spawn candidates"; return false; }
    if (r.fallback.empty()) { err = "no fallback spawn list"; return false; }
    if (r.protectTime <= 0 || r.respawnDelay < 0 || r.dangerRadius <= 0) { err = "bad protection / respawn / danger values"; return false; }
    if (r.modeMask & (1u << PVP_DOM)) {
        if (r.points.size() != 3) { err = "domination needs exactly 3 points"; return false; }
        Vec3 c[2];
        for (int t = 0; t < 2; t++) {
            for (auto& s : r.team[t]) c[t] = c[t] + s.pos;
            c[t] = c[t] * (1.0f / (float)r.team[t].size());
        }
        float a0 = T(c[0], r.points[0].pos), a1 = T(c[1], r.points[0].pos);
        float cc0 = T(c[0], r.points[2].pos), cc1 = T(c[1], r.points[2].pos);
        float b0 = T(c[0], r.points[1].pos), b1 = T(c[1], r.points[1].pos);
        if (!(a0 < a1)) { err = "point A is not closer to team A"; return false; }
        if (!(cc1 < cc0)) { err = "point C is not closer to team B"; return false; }
        float mir = std::fabs(a0 - cc1) / std::max(a0, cc1);
        if (mir > 0.10f) { snprintf(b, sizeof(b), "A / C travel times are not mirrored (%.1fs vs %.1fs)", a0, cc1); err = b; return false; }
        if (std::fabs(b0 - b1) / std::max(b0, b1) > 0.10f) { snprintf(b, sizeof(b), "B is not equidistant (%.1fs vs %.1fs)", b0, b1); err = b; return false; }
        for (auto& p : r.points)
            for (int t = 0; t < 2; t++)
                for (auto& s : r.team[t])
                    if (dist2d(p.pos, s.pos) < p.radius + 8.0f) { err = "a domination point sits inside a spawn safe zone"; return false; }
    }
    err.clear();
    return true;
}

const char* pvpTeamName(int team) { return team == 0 ? "ALPHA" : team == 1 ? "BRAVO" : "FFA"; }
Vec4 pvpTeamColor(int team) {
    if (team == 0) return Vec4(0.45f, 0.68f, 1.0f, 1.0f);
    if (team == 1) return Vec4(1.0f, 0.62f, 0.26f, 1.0f);
    return Vec4(0.94f, 0.95f, 0.92f, 1.0f);
}

// ---------------------------------------------------------------------------------------------------------------------
// spawn selection
// ---------------------------------------------------------------------------------------------------------------------
PvpSpawnResult pvpPickSpawn(const PvpRules& r, int mode, int team, const std::vector<Vec3>& enemies, const std::vector<Vec3>& friends,
                            const PvpLosFn& los, PvpSpawnHistory& hist) {
    PvpSpawnResult res;
    const std::vector<PvpSpawn>& primary = mode == PVP_FFA ? r.ffa : r.team[team ? 1 : 0];
    struct C { const PvpSpawn* s; int idx; bool fb; float minD, score; int losN; bool danger; };
    std::vector<C> all;
    auto eval = [&](const PvpSpawn& s, int idx, bool fb) {
        C c{ &s, idx, fb, 40.0f, 0, 0, false };
        float sum = 0;
        Vec3 eye = s.pos + Vec3(0, r.eyeHeight, 0);
        for (auto& e : enemies) {
            float d = dist2d(s.pos, e);
            c.minD = std::min(c.minD, d);
            sum += std::min(d, 60.0f);
            if (d < r.dangerRadius) c.danger = true;
            if (d <= r.losRange && los && los(eye, e + Vec3(0, r.eyeHeight, 0))) c.losN++;
        }
        float mean = enemies.empty() ? 0.0f : sum / (float)enemies.size();
        c.score = std::min(c.minD, 40.0f) + 0.3f * mean;
        float nf = 1e9f;
        for (auto& f : friends) nf = std::min(nf, dist2d(s.pos, f));
        if (nf <= 25.0f) c.score += 3.0f;
        for (int a = 0; a < (int)hist.recent.size(); a++) {     // recent spawn history: newest entry has age 0
            const Vec3& h = hist.recent[hist.recent.size() - 1 - a];
            if (dist2d(h, s.pos) < 1.0f) c.score -= std::max(0.0f, 25.0f - 5.0f * (float)a);
        }
        all.push_back(c);
    };
    for (size_t i = 0; i < primary.size(); i++) eval(primary[i], (int)i, false);
    size_t nPrimary = all.size();
    for (size_t i = 0; i < r.fallback.size(); i++) eval(r.fallback[i], (int)i, true);

    std::vector<const C*> pool;
    int tier = 1;
    for (size_t i = 0; i < nPrimary; i++) if (all[i].losN == 0 && !all[i].danger) pool.push_back(&all[i]);
    if (pool.empty()) {
        tier = 2;
        for (auto& c : all) if (c.losN == 0) pool.push_back(&c);
    }
    if (pool.empty()) {
        tier = 3;
        int best = 1 << 30;
        for (auto& c : all) best = std::min(best, c.losN);
        for (auto& c : all) if (c.losN == best) pool.push_back(&c);
        for (auto& c : all) if (c.losN == best) { const_cast<C&>(c).score = c.minD - 100.0f * (float)c.losN; }
    }
    if (pool.empty()) { res.note = "pvp: no spawn candidates at all"; logLine("%s", res.note.c_str()); return res; }
    float top = -1e9f;
    for (auto* c : pool) top = std::max(top, c->score);
    std::vector<const C*> ties;                                 // rotate among near-equal candidates (original order)
    for (auto* c : pool) if (c->score >= top - 3.0f) ties.push_back(c);
    const C* pick = ties[hist.rot % ties.size()];
    hist.rot++;
    res.index = pick->idx;
    res.spawn = *pick->s;
    res.safe = tier == 1;
    res.fallback = tier >= 2;
    res.score = pick->score;
    if (tier >= 2) {
        char b[160];
        snprintf(b, sizeof(b), "pvp: no safe spawn for %s (tier %d, %d enemies) -> %s #%d", mode == PVP_FFA ? "FFA" : pvpTeamName(team), tier,
                 (int)enemies.size(), pick->fb ? "fallback" : "candidate", pick->idx);
        res.note = b;
        logLine("%s", b);
    }
    hist.recent.push_back(pick->s->pos);
    if (hist.recent.size() > 4) hist.recent.erase(hist.recent.begin());
    return res;
}

// ---------------------------------------------------------------------------------------------------------------------
// match
// ---------------------------------------------------------------------------------------------------------------------
bool PvpMatch::start(const PvpRules& r, int m) {
    if (!r.supports(m)) return false;
    std::vector<PvpPlayer> keep;     // players survive a restart, stats do not
    for (auto& p : pl) { PvpPlayer q; q.id = p.id; q.team = p.team; q.name = p.name; keep.push_back(q); }
    rules = &r; mode = m; active = true; over = false; winnerTeam = winnerPlayer = -1;
    t = 0; timeLeft = r.timeLimit[m] > 0 ? r.timeLimit[m] : 0;
    teamScore[0] = teamScore[1] = 0;
    pl = keep;
    pts.assign(m == PVP_DOM ? r.points.size() : 0, PvpPointState());
    for (auto& h : hist) h = PvpSpawnHistory();
    events.clear();
    domAcc = 0;
    ms.reset(r, m);
    return true;
}
PvpPlayer* PvpMatch::find(int id) { for (auto& p : pl) if (p.id == id && p.present) return &p; return nullptr; }
const PvpPlayer* PvpMatch::find(int id) const { for (auto& p : pl) if (p.id == id && p.present) return &p; return nullptr; }
PvpPlayer& PvpMatch::addPlayer(int id, int team, const std::string& name) {
    if (PvpPlayer* e = find(id)) return *e;
    PvpPlayer p;
    p.id = id; p.name = name;
    if (team < 0) {
        int n[2] = { 0, 0 };
        for (auto& q : pl) if (q.present) n[q.team ? 1 : 0]++;
        team = n[1] < n[0] ? 1 : 0;
    }
    p.team = team ? 1 : 0;
    pl.push_back(p);
    return pl.back();
}
void PvpMatch::removePlayer(int id) { if (PvpPlayer* p = find(id)) p->present = false; }
bool PvpMatch::isProtected(int id) const { const PvpPlayer* p = find(id); return p && p->alive && t < p->protectUntil; }
bool PvpMatch::canDamage(int attacker, int victim) const {
    if (!active || over) return false;
    const PvpPlayer* a = find(attacker); const PvpPlayer* v = find(victim);
    if (!a || !v || !a->alive || !v->alive) return false;
    if (a->id == v->id) return true;                         // self damage (fall, own grenade) is allowed
    if (sameSide(*a, *v)) return false;
    return !(t < v->protectUntil);
}
void PvpMatch::noteFire(int id, bool hit, bool head) {
    PvpPlayer* p = find(id); if (!p) return;
    p->shots++;
    if (hit) p->hits++;
    if (head) p->headshots += 0;                             // headshots are counted per kill (see kill())
    p->protectUntil = std::min(p->protectUntil, t);          // firing ends spawn protection
}
void PvpMatch::setStats(int id, int shots, int hits, int headshots) {
    PvpPlayer* p = find(id); if (!p) return;
    if (shots > p->shots) p->protectUntil = std::min(p->protectUntil, t);
    p->shots = shots; p->hits = hits;
    if (headshots > p->headshots) p->headshots = headshots;
}
int PvpMatch::leaderScore() const {
    int b = -1000000;
    for (auto& p : pl) if (p.present) b = std::max(b, p.score);
    return b;
}
PvpKillResult PvpMatch::kill(int killer, int victim, bool head) {
    PvpKillResult kr;
    if (!active || over) return kr;
    PvpPlayer* v = find(victim);
    if (!v || !v->alive) return kr;
    kr.valid = true;
    PvpPlayer* k = killer == victim ? nullptr : find(killer);
    v->alive = false; v->deaths++; v->respawnAt = mode == PVP_SND ? -1.0f : t + (rules ? rules->respawnDelay : 3.0f); v->protectUntil = 0;
    PvpEvent ev; ev.type = PvpEvent::KILL; ev.a = k ? k->id : -1; ev.b = victim; ev.head = head;
    if (!k) {
        kr.suicide = true;
        if (mode == PVP_FFA) { v->score = std::max(0, v->score - 1); kr.killerScore = -1; }
    } else if (teamMode() && k->team == v->team) {
        kr.teamKill = true; k->teamKills++;
    } else {
        kr.credited = true;
        k->kills++;
        if (head) k->headshots++;
        if (mode == PVP_TDM) { teamScore[k->team]++; k->score++; kr.killerScore = 1; }
        else if (mode == PVP_FFA) { k->score++; kr.killerScore = 1; }
        else { k->score += 10; kr.killerScore = 10; }          // domination / KC / HP / S&D: kills only feed the player's own score
    }
    if (kr.suicide || kr.teamKill || kr.credited) ms.onKill(*this, kr.credited ? killer : -1, victim);
    events.push_back(ev);
    checkEnd();
    return kr;
}
void PvpMatch::tickDomination(float dt) {
    if (mode != PVP_DOM || !rules) return;
    for (size_t i = 0; i < pts.size() && i < rules->points.size(); i++) {
        PvpPointState& s = pts[i];
        const PvpPoint& pt = rules->points[i];
        s.present[0] = s.present[1] = 0;
        int nearest[2] = { -1, -1 }; float nd[2] = { 1e9f, 1e9f };
        for (auto& p : pl) {
            if (!p.present || !p.alive) continue;
            if (std::fabs(p.pos.y - pt.pos.y) > rules->domVertical) continue;
            float d = dist2d(p.pos, pt.pos);
            if (d > pt.radius) continue;
            int tm = p.team ? 1 : 0;
            s.present[tm]++;
            if (d < nd[tm]) { nd[tm] = d; nearest[tm] = p.id; }
        }
        int dir = 0, n = 0;
        if (s.present[0] > 0 && s.present[1] == 0) { dir = 1; n = s.present[0]; }
        else if (s.present[1] > 0 && s.present[0] == 0) { dir = -1; n = s.present[1]; }   // both present = contested, frozen
        if (dir != 0) {
            float rate = dt / std::max(0.1f, rules->captureTime) * (1.0f + 0.5f * (float)(std::min(n, 3) - 1));
            s.progress = clampf(s.progress + (float)dir * rate, -1.0f, 1.0f);
            int side = dir > 0 ? 0 : 1;
            if (s.owner == 0 && s.progress <= 0.0f) { s.owner = -1; PvpEvent e; e.type = PvpEvent::NEUTRAL; e.a = (int)i; e.b = side; events.push_back(e); }
            if (s.owner == 1 && s.progress >= 0.0f) { s.owner = -1; PvpEvent e; e.type = PvpEvent::NEUTRAL; e.a = (int)i; e.b = side; events.push_back(e); }
            if (s.progress >= 1.0f && s.owner != 0) {
                s.owner = 0;
                PvpEvent e; e.type = PvpEvent::CAPTURE; e.a = (int)i; e.b = 0; events.push_back(e);
                if (PvpPlayer* p = find(nearest[0])) { p->objective++; p->score += 100; }
            } else if (s.progress <= -1.0f && s.owner != 1) {
                s.owner = 1;
                PvpEvent e; e.type = PvpEvent::CAPTURE; e.a = (int)i; e.b = 1; events.push_back(e);
                if (PvpPlayer* p = find(nearest[1])) { p->objective++; p->score += 100; }
            }
        }
    }
    if (rules->domTickSec > 0) {
        domAcc += dt;
        while (domAcc >= rules->domTickSec) {
            domAcc -= rules->domTickSec;
            for (auto& s : pts) if (s.owner >= 0) teamScore[s.owner] += rules->domTickScore;
        }
    }
}
void PvpMatch::checkEnd() {
    if (!active || over || !rules) return;
    int limit = rules->scoreLimit[mode];
    bool end = false;
    if (mode == PVP_FFA) {
        int best = -1, bs = -1000000;
        for (auto& p : pl) if (p.present && p.score > bs) { bs = p.score; best = p.id; }
        if (limit > 0 && bs >= limit) { end = true; winnerPlayer = best; }
    } else if (limit > 0 && (teamScore[0] >= limit || teamScore[1] >= limit)) {
        end = true;
        winnerTeam = teamScore[0] == teamScore[1] ? -1 : (teamScore[0] > teamScore[1] ? 0 : 1);
    }
    if (!end && rules->timeLimit[mode] > 0 && timeLeft <= 0) {
        end = true;
        if (mode == PVP_FFA) {
            const PvpPlayer* best = nullptr; bool tie = false;
            for (auto& p : pl) {
                if (!p.present) continue;
                if (!best) { best = &p; continue; }
                auto key = [](const PvpPlayer& q) { return std::make_pair(q.score, std::make_pair(q.kills, -q.deaths)); };
                if (key(p) > key(*best)) { best = &p; tie = false; }
                else if (key(p) == key(*best)) tie = true;
            }
            winnerPlayer = (best && !tie) ? best->id : -1;
        } else {
            winnerTeam = teamScore[0] == teamScore[1] ? -1 : (teamScore[0] > teamScore[1] ? 0 : 1);
        }
    }
    if (end) {
        over = true;
        PvpEvent e; e.type = PvpEvent::END; e.a = winnerTeam; e.b = winnerPlayer; events.push_back(e);
    }
}
PvpRespawn PvpMatch::spawnNow(int id, const PvpLosFn& los) {
    PvpRespawn out; out.id = id;
    PvpPlayer* p = find(id);
    if (!p || !rules) return out;
    std::vector<Vec3> enemies, friends;
    for (auto& q : pl) {
        if (!q.present || !q.alive || q.id == id) continue;
        if (sameSide(*p, q)) friends.push_back(q.pos); else enemies.push_back(q.pos);
    }
    int h = mode == PVP_FFA ? 2 : (p->team ? 1 : 0);
    out.spawn = pvpPickSpawn(*rules, mode, p->team, enemies, friends, los, hist[h]);
    p->alive = true; p->respawnAt = -1;
    p->protectUntil = t + rules->protectTime;
    if (out.spawn.index >= 0) p->pos = out.spawn.spawn.pos;
    PvpEvent e; e.type = PvpEvent::RESPAWN; e.a = id; events.push_back(e);
    return out;
}
std::vector<PvpRespawn> PvpMatch::tick(float dt, const PvpLosFn& los) {
    std::vector<PvpRespawn> out;
    if (!active || over || !rules) return out;
    t += dt;
    if (rules->timeLimit[mode] > 0) timeLeft = std::max(0.0f, timeLeft - dt);
    tickDomination(dt);
    std::vector<int> mr = ms.tickMode(*this, dt, los);
    for (int id : mr) { out.push_back(spawnNow(id, los)); if (PvpPlayer* q = find(id)) q->protectUntil = t + rules->sndFreeze; }
    checkEnd();
    if (over) return out;
    for (auto& p : pl)
        if (p.present && !p.alive && p.respawnAt >= 0 && t >= p.respawnAt && mode != PVP_SND) out.push_back(spawnNow(p.id, los));
    return out;
}

PvpSummary PvpMatch::summary() const {
    PvpSummary s;
    s.mode = mode; s.winnerTeam = winnerTeam; s.winnerPlayer = winnerPlayer; s.duration = t;
    s.teamScore[0] = teamScore[0]; s.teamScore[1] = teamScore[1];
    s.draw = over && (mode == PVP_FFA ? winnerPlayer < 0 : winnerTeam < 0);
    for (auto& p : pl) {
        if (!p.present) continue;
        PvpRow r;
        r.id = p.id; r.team = mode == PVP_FFA ? -1 : p.team; r.kills = p.kills; r.deaths = p.deaths; r.score = p.score;
        r.name = p.name; r.objective = p.objective; r.damage = (int)std::lround(p.damage);
        r.accuracy = p.shots > 0 ? clampInt((int)std::lround(100.0f * p.hits / p.shots), 0, 100) : -1;
        r.headshotPct = p.kills > 0 ? clampInt((int)std::lround(100.0f * p.headshots / p.kills), 0, 100) : -1;
        r.winnerSide = s.draw ? true : (mode == PVP_FFA ? p.id == winnerPlayer : p.team == winnerTeam);
        s.rows.push_back(r);
    }
    std::stable_sort(s.rows.begin(), s.rows.end(), [](const PvpRow& a, const PvpRow& b) {
        if (a.winnerSide != b.winnerSide) return a.winnerSide;
        if (a.score != b.score) return a.score > b.score;
        if (a.kills != b.kills) return a.kills > b.kills;
        return a.deaths < b.deaths;
    });
    // MVP: best performer on the winning side (everyone in a draw). points = kills, headshots, damage, objectives, minus deaths
    float bestPts = -1e9f;
    for (auto& r : s.rows) {
        if (!r.winnerSide) continue;
        float pts = r.kills * 100.0f + (r.headshotPct >= 0 ? r.kills * r.headshotPct * 0.25f : 0.0f) + r.damage * 0.5f + r.objective * 150.0f - r.deaths * 30.0f;
        if (pts > bestPts) { bestPts = pts; s.mvpId = r.id; }
    }
    for (auto& r : s.rows) r.mvp = r.id == s.mvpId;
    if (!over) s.headline = "MATCH IN PROGRESS";
    else if (s.draw) s.headline = "DRAW";
    else if (mode == PVP_FFA) { const PvpPlayer* w = find(winnerPlayer); s.headline = (w ? w->name : std::string("PLAYER")) + " WINS"; }
    else s.headline = std::string(pvpTeamName(winnerTeam)) + " WINS";
    return s;
}

PvpSnapshot PvpMatch::snapshot() const {
    PvpSnapshot s;
    s.mode = mode; s.over = over; s.winnerTeam = winnerTeam; s.winnerPlayer = winnerPlayer; s.t = t; s.timeLeft = timeLeft;
    s.teamScore[0] = teamScore[0]; s.teamScore[1] = teamScore[1];
    for (auto& p : pts) { PvpSnapshot::Pt q; q.owner = p.owner; q.progress = p.progress; s.pts.push_back(q); }
    for (auto& p : pl) {
        if (!p.present) continue;
        PvpSnapshot::Pl q;
        q.id = p.id; q.team = p.team; q.kills = p.kills; q.deaths = p.deaths; q.score = p.score; q.alive = p.alive;
        q.protect = p.alive ? std::max(0.0f, p.protectUntil - t) : 0.0f;
        s.pl.push_back(q);
    }
    return s;
}
void PvpMatch::apply(const PvpSnapshot& s) {
    mode = clampInt(s.mode, 0, PVP_COUNT - 1);
    over = s.over; winnerTeam = s.winnerTeam; winnerPlayer = s.winnerPlayer; t = s.t; timeLeft = s.timeLeft;
    teamScore[0] = s.teamScore[0]; teamScore[1] = s.teamScore[1];
    pts.resize(s.pts.size());
    for (size_t i = 0; i < s.pts.size(); i++) { pts[i].owner = s.pts[i].owner; pts[i].progress = s.pts[i].progress; }
    for (auto& q : s.pl) {
        PvpPlayer* p = find(q.id);
        if (!p) { addPlayer(q.id, q.team, "PLAYER"); p = find(q.id); }
        p->team = q.team; p->kills = q.kills; p->deaths = q.deaths; p->score = q.score; p->alive = q.alive;
        p->protectUntil = t + q.protect;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// wire format
// ---------------------------------------------------------------------------------------------------------------------
std::string pvpEncodeState(const PvpSnapshot& s) {
    std::ostringstream o;
    o << "PV " << s.mode << ' ' << (s.over ? 1 : 0) << ' ' << s.winnerTeam << ' ' << s.winnerPlayer << ' ' << (int)std::lround(s.t * 10.0f) << ' '
      << (int)std::lround(s.timeLeft * 10.0f) << ' ' << s.teamScore[0] << ' ' << s.teamScore[1] << ' ' << s.pts.size();
    for (auto& p : s.pts) o << ' ' << p.owner << ' ' << (int)std::lround(p.progress * 100.0f);
    o << ' ' << s.pl.size();
    for (auto& p : s.pl) o << ' ' << p.id << ' ' << p.team << ' ' << p.kills << ' ' << p.deaths << ' ' << p.score << ' ' << (p.alive ? 1 : 0) << ' ' << (int)std::lround(p.protect * 10.0f);
    return o.str();
}
bool pvpDecodeState(const char* line, PvpSnapshot& out) {
    if (!line || strncmp(line, "PV ", 3) != 0) return false;
    std::istringstream in(line + 3);
    PvpSnapshot s;
    int over, t10, tl10; size_t np, nl;
    if (!(in >> s.mode >> over >> s.winnerTeam >> s.winnerPlayer >> t10 >> tl10 >> s.teamScore[0] >> s.teamScore[1] >> np)) return false;
    if (s.mode < 0 || s.mode >= PVP_COUNT || np > 8) return false;
    s.over = over != 0; s.t = t10 / 10.0f; s.timeLeft = tl10 / 10.0f;
    for (size_t i = 0; i < np; i++) { PvpSnapshot::Pt p; int pr; if (!(in >> p.owner >> pr)) return false; p.progress = pr / 100.0f; s.pts.push_back(p); }
    if (!(in >> nl) || nl > (size_t)PVP_MAX_PLAYERS) return false;
    for (size_t i = 0; i < nl; i++) {
        PvpSnapshot::Pl p; int al, pr;
        if (!(in >> p.id >> p.team >> p.kills >> p.deaths >> p.score >> al >> pr)) return false;
        p.alive = al != 0; p.protect = pr / 10.0f;
        s.pl.push_back(p);
    }
    out = s;
    return true;
}
std::string pvpEncodeSpawn(int id, const PvpSpawn& sp, float protect) {
    char b[120];
    snprintf(b, sizeof(b), "PS %d %.2f %.2f %.2f %.3f %d", id, sp.pos.x, sp.pos.y, sp.pos.z, sp.yaw, (int)std::lround(protect * 10.0f));
    return b;
}
bool pvpDecodeSpawn(const char* line, int& id, PvpSpawn& sp, float& protect) {
    if (!line || strncmp(line, "PS ", 3) != 0) return false;
    int pr = 0;
    if (sscanf(line, "PS %d %f %f %f %f %d", &id, &sp.pos.x, &sp.pos.y, &sp.pos.z, &sp.yaw, &pr) != 6) return false;
    protect = pr / 10.0f;
    return true;
}
std::string pvpEncodeKill(int killer, int victim, bool head) {
    char b[64];
    snprintf(b, sizeof(b), "PK %d %d %d", killer, victim, head ? 1 : 0);
    return b;
}
bool pvpDecodeKill(const char* line, int& killer, int& victim, bool& head) {
    int h = 0;
    if (!line || strncmp(line, "PK ", 3) != 0 || sscanf(line, "PK %d %d %d", &killer, &victim, &h) != 3) return false;
    head = h != 0;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Game glue. A PvP match only starts through pvpStart() on a map that registered PvpRules; all five current maps have none, so none of
// this runs for them (pvpOn() stays false and every hook is a no-op).
// ---------------------------------------------------------------------------------------------------------------------
int Game::pvpLocalId() const { return net.active() ? net.myId() : 1; }

bool Game::pvpStart(int mode) {
    const PvpRules* r = pvpRulesForMap(mapIndex);
    if (!r || !pvpm.start(*r, mode)) return false;
    pvpGrant = false;
    pvpLastEnd = false;
    pvpm.addPlayer(pvpLocalId(), net.active() ? net.myTeam() : 0, playerName);
    if (net.active()) {
        for (auto& p : net.players()) pvpm.addPlayer(p.id, p.team, p.name);
        net.setFfa(mode == PVP_FFA);
        net.hitGate = [this](int s, int t, float d, bool) {
            if (!pvpm.canDamage(s, t)) return false;
            pvpm.noteDamage(s, d);
            return true;
        };
        net.killHook = [this](int k, int v, bool head) { pvpHandleKill(k, v, head); };
    }
    pvpSyncT = 0;
    logLine("pvp: %s on %s (limit %d, time %.0fs)", PVP_MODE_NAMES[mode], mapDisplayName((int)mapIndex), r->scoreLimit[mode], r->timeLimit[mode]);
    pvpSpawnLocal();
    return true;
}
void Game::pvpStop() {
    pvpm.active = false;
    net.hitGate = nullptr;
    net.killHook = nullptr;
    net.setFfa(false);
}
void Game::pvpHandleKill(int killer, int victim, bool head) {
    if (!pvpm.active) return;
    PvpKillResult kr = pvpm.kill(killer, victim, head);
    if (!kr.valid) return;
    const PvpPlayer* k = pvpm.find(killer); const PvpPlayer* v = pvpm.find(victim);
    int me = pvpLocalId();
    pvpFeedKill(k ? k->name : std::string("WORLD"), v ? v->name : std::string("PLAYER"), k ? k->team : -1, v ? v->team : -1, head, killer == me, victim == me);
    if (killer == me && killer != victim && !kr.teamKill) progKill(head, true);     // XP (prog_game.cpp)
    if (net.isHost()) { net.sendPvp(pvpEncodeKill(killer, victim, head), true); progKillcamOnKill(killer, victim); }
}
void Game::pvpFeedKill(const std::string& killer, const std::string& victim, int kTeam, int vTeam, bool head, bool byYou, bool victimYou) {
    if (byYou) modesScavenge();
    addKillFeed(killer, victimYou ? std::string("YOU") : victim, "", head, byYou, victimYou);
    if (!hfx.killFeed.empty() && pvpm.teamMode()) { hfx.killFeed.front().kTeam = kTeam; hfx.killFeed.front().vTeam = vTeam; }
}
void Game::pvpSpawnLocal() {
    const PvpPlayer* p = pvpm.find(pvpLocalId());
    if (!p || !pvpm.rules) return;
    PvpRespawn rs = pvpm.spawnNow(pvpLocalId(), [this](const Vec3& a, const Vec3& b) { return lineOfSight(a, b); });
    if (rs.spawn.index >= 0) { pvpSpawn = rs.spawn.spawn; pvpGrant = true; }
    if (state == ST_DEAD) respawnPlayer();
    else pvpApplyLocalSpawn();
}
void Game::pvpApplyLocalSpawn() {
    if (!pvpm.active || !pvpGrant) return;
    pvpGrant = false;
    spawnShield = 5.0f;                 // 5 s spawn immunity in PvP too
    player.pos = pvpSpawn.pos;
    player.yaw = pvpSpawn.yaw;
}
bool Game::pvpLocalMayRespawn() const { return !pvpm.active || pvpGrant; }

void Game::pvpUpdate(float dt) {
    if (!pvpm.active) {
        // a client joins the host's PvP match when the first state line arrives
        if (net.active() && !net.isHost() && !net.evPvp.empty() && pvpRulesForMap(mapIndex)) {
            PvpSnapshot s;
            for (auto& ln : net.evPvp) if (pvpDecodeState(ln.c_str(), s)) { pvpStart(s.mode); break; }
        }
        if (!pvpm.active) { net.evPvp.clear(); return; }
    }
    int me = pvpLocalId();
    bool authority = !net.active() || net.isHost();
    progHostKillcam(dt);                                       // host: ring buffer of every player's view (prog_game.cpp)
    // roster + positions + stats
    if (PvpPlayer* lp = pvpm.find(me)) {
        lp->pos = player.pos;
        pvpm.setStats(me, hfx.stats.shotsFired, hfx.stats.shotsHit, headshots);
    }
    if (net.active()) {
        for (auto& p : net.players()) {
            if (p.local) continue;
            if (authority && !pvpm.find(p.id)) pvpm.addPlayer(p.id, p.team, p.name);
            PvpPlayer* q = pvpm.find(p.id);
            if (!q) continue;
            q->pos = Vec3(p.x, p.y, p.z);
            if (authority) {
                pvpm.setStats(p.id, p.shots, p.hits, p.headshots);
                if (!p.alive && q->alive && !pvpm.over) pvpHandleKill(-1, p.id, false);    // died without a credited kill (fall / kill volume)
            }
        }
    }
    if (authority) {
        if (state == ST_DEAD) { const PvpPlayer* lp = pvpm.find(me); if (lp && lp->alive) pvpHandleKill(-1, me, false); }
        auto los = [this](const Vec3& a, const Vec3& b) { return lineOfSight(a, b); };
        std::vector<PvpRespawn> rs = pvpm.tick(dt, los);
        for (auto& r : rs) {
            if (r.spawn.index < 0) continue;
            if (r.id == me) { pvpSpawn = r.spawn.spawn; pvpGrant = true; }
            else if (net.active()) net.sendPvp(pvpEncodeSpawn(r.id, r.spawn.spawn, pvpm.rules->protectTime), true);
        }
        pvpSyncT -= dt;
        if (net.active() && (pvpSyncT <= 0 || (pvpm.over && !pvpLastEnd))) { pvpSyncT = 0.5f; net.sendPvp(pvpEncodeState(pvpm.snapshot()), false); }
        for (auto& e : pvpm.events) {
            if (e.type == PvpEvent::CAPTURE) { const PvpPlayer* lp = pvpm.find(me); if (lp && lp->team == e.b) progObjective(); }
            if (e.type == PvpEvent::CAPTURE) addFeed(std::string("POINT ") + (char)('A' + e.a) + " CAPTURED BY " + pvpTeamName(e.b), Vec3(0.9f, 0.9f, 0.4f));
            else if (e.type == PvpEvent::NEUTRAL) addFeed(std::string("POINT ") + (char)('A' + e.a) + " NEUTRALISED", Vec3(0.8f, 0.8f, 0.8f));
        }
        pvpm.events.clear();
    } else {
        pvpm.t += dt;                                          // client clock runs between snapshots
        if (pvpm.timeLeft > 0 && !pvpm.over) pvpm.timeLeft = std::max(0.0f, pvpm.timeLeft - dt);
    }
    // client side: consume sync lines
    for (auto& ln : net.evPvp) {
        PvpSnapshot s; int id, k, v; bool h; PvpSpawn sp; float pr; ModeEvent mev;
        if (!authority && pvpDecodeState(ln.c_str(), s)) pvpm.apply(s);
        else if (!authority && pvpDecodeSpawn(ln.c_str(), id, sp, pr)) { if (id == me) { pvpSpawn = sp; pvpGrant = true; } }
        else if (!authority && modeDecode(ln.c_str(), pvpm)) {}
        else if (!authority && modeDecodeEvent(ln.c_str(), mev)) modesOnEvent(mev);
        else if (!authority && pvpDecodeKill(ln.c_str(), k, v, h)) {
            const PvpPlayer* kp = pvpm.find(k); const PvpPlayer* vp = pvpm.find(v);
            pvpFeedKill(kp ? kp->name : std::string("WORLD"), vp ? vp->name : std::string("PLAYER"), kp ? kp->team : -1, vp ? vp->team : -1, h, k == me, v == me);
        }
    }
    net.evPvp.clear();
    modesUpdate(dt, authority);                                // streaks / S&D / KC / HP glue (modes_glue.cpp)
    if (pvpm.over) pvpLastEnd = true;
    // let a dead local player back in once the match granted a spawn
    if (state == ST_DEAD && pvpGrant && !pvpm.over) respawnPlayer();
}
