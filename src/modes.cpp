// Search & Destroy, Kill Confirmed, Hardpoint, killstreaks and perks (see modes.h). Pure logic.
#include "modes.h"
#include "sentry_render.h"
#include "pvp.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <iomanip>

const char* const PERK_NAMES[PERK_COUNT] = { "NONE", "QUICK RELOAD", "FAST SPRINT", "EXTRA REGEN", "SILENT STEPS", "SCAVENGER", "OVERKILL", "GHOST", "TRACKER", "BATTLE HARDENED" };
const char* const PERK_ABOUT[PERK_COUNT] = { "No perk in this slot.", "Reload 30% faster.", "Sprint 12% faster.", "Lost health returns twice as fast.",
    "Your footsteps are much quieter.", "Every kill gives back half a magazine of reserve ammo.", "Switch between your guns 50% faster.",
    "You stay off the enemy radar.", "See where nearby enemies have just walked.", "Flashes blind you for less than half the time." };
const char* const STREAK_NAMES[STK_COUNT] = { "-", "UAV", "CARE PACKAGE", "SENTRY GUN", "AIR SUPPORT", "C130 GUNSHIP", "COUNTER-UAV" };
const char* const CRATE_NAMES[CR_COUNT] = { "HEALTH", "AMMO", "UAV", "SENTRY" };

float perkReloadScale(int p) { return p == PERK_QUICK_RELOAD ? 0.7f : 1.0f; }
float perkSwitchScale(int p) { return p == PERK_OVERKILL ? 1.5f : 1.0f; }
float perkSprintScale(int p) { return p == PERK_FAST_SPRINT ? 1.12f : 1.0f; }
float perkRegenScale(int p) { return p == PERK_REGEN ? 2.0f : 1.0f; }
float perkStepScale(int p) { return p == PERK_SILENT ? 0.2f : 1.0f; }
float perkScavengeAmmo(int p) { return p == PERK_SCAVENGER ? 0.5f : 0.0f; }
float perkFlashScale(int p) { return p == PERK_HARDENED ? 0.4f : 1.0f; }

static float d2(const Vec3& a, const Vec3& b) { float dx = a.x - b.x, dz = a.z - b.z; return std::sqrt(dx * dx + dz * dz); }

std::vector<Vec3> modeBombSites(const PvpRules& r, std::vector<float>* radii) {
    std::vector<Vec3> o;
    const std::vector<PvpPoint>& src = r.sites.size() >= 2 ? r.sites : r.points;
    for (size_t i = 0; i < src.size() && i < 2; i++) { o.push_back(src[i].pos); if (radii) radii->push_back(src[i].radius); }
    if (r.sites.size() < 2 && src.size() >= 3 && o.size() == 2 && d2(o[0], o[1]) < src[0].radius + src[1].radius + 2.0f) {   // compact map: A and B touch, use A and C
        o[1] = src[2].pos; if (radii) (*radii)[1] = src[2].radius;
    }
    return o;
}
std::vector<int> modeHillOrder(const PvpRules& r) {
    std::vector<int> o;
    for (int i : r.hpOrder) if (i >= 0 && i < (int)r.points.size()) o.push_back(i);
    if (o.empty()) for (int i = 0; i < (int)r.points.size(); i++) o.push_back(i);
    return o;
}
bool modeValidate(const PvpRules& r, std::string& err, const std::function<float(const Vec3&, const Vec3&)>& pathTime) {
    auto T = [&](const Vec3& a, const Vec3& b) { return pathTime ? pathTime(a, b) : d2(a, b) / 5.0f; };
    char b[160];
    std::vector<float> rad;
    std::vector<Vec3> s = modeBombSites(r, &rad);
    if (s.size() < 2) { err = "fewer than 2 bomb sites"; return false; }
    if (d2(s[0], s[1]) < rad[0] + rad[1] + 2.0f) { err = "bomb sites A and B overlap"; return false; }
    for (int i = 0; i < 2; i++)
        for (int t = 0; t < 2; t++) {
            if (r.team[t].empty()) { err = "no team spawns"; return false; }
            int ok = 0;
            for (auto& sp : r.team[t]) { float tm = T(sp.pos, s[i]); if (tm >= 0 && tm < 1000.0f) ok++; }
            if (ok == 0) { snprintf(b, sizeof b, "site %c unreachable from team %d spawns", 'A' + i, t); err = b; return false; }
            for (auto& sp : r.team[t]) if (d2(sp.pos, s[i]) < rad[i] + 4.0f) { err = "bomb site inside a spawn zone"; return false; }
        }
    if (r.hpOrder.size()) for (int i : r.hpOrder) if (i < 0 || i >= (int)r.points.size()) { err = "bad hardpoint order index"; return false; }
    err.clear();
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
void ModeState::reset(const PvpRules& r, int mode) {
    *this = ModeState();
    hpLeft = r.hpRotate;
    rng = 0x9E3779B9u ^ (unsigned)(mode * 7919);
}
ModeState::PlStreak& ModeState::st(int id) {
    for (auto& p : pls) if (p.id == id) return p;
    PlStreak s; s.id = id; pls.push_back(s);
    return pls.back();
}
void ModeState::setUse(int id, bool on) {
    for (auto& u : use) if (u.id == id) { u.on = on; return; }
    Use u; u.id = id; u.on = on; use.push_back(u);
}
bool ModeState::using_(int id) const { for (auto& u : use) if (u.id == id) return u.on; return false; }
bool ModeState::hasStreak(int id, int type) { for (int t : st(id).ready) if (t == type) return true; return false; }
void ModeState::addStreak(int id, int type) {
    PlStreak& s = st(id);
    if (s.ready.size() >= 3) return;
    s.ready.push_back(type);
    events.push_back({ ModeEvent::STREAK_EARNED, id, type });
}
bool ModeState::teamSeesEnemies(const PvpMatch& m, int team) const { return team >= 0 && team < 2 && m.t < uavUntil[team]; }
bool ModeState::teamJammed(const PvpMatch& m, int team) const { return team >= 0 && team < 2 && m.t < cuavUntil[1 - team]; }
const ModeState::PlStreak* ModeState::find(int id) const { for (auto& p : pls) if (p.id == id) return &p; return nullptr; }
int ModeState::readyCount(int id, int type) const {
    const PlStreak* s = find(id);
    return s ? (int)std::count(s->ready.begin(), s->ready.end(), type) : 0;
}
bool ModeState::consumeStreak(int id, int type) {
    PlStreak& s = st(id);
    auto it = std::find(s.ready.begin(), s.ready.end(), type);
    if (it == s.ready.end()) return false;
    s.ready.erase(it);
    events.push_back({ ModeEvent::STREAK_USED, id, type });
    return true;
}
static bool streakMode(int mode) { return mode != PVP_EVOLUTION && mode != PVP_KNIVES && !pvpRocketArenaMode(mode); }
void ModeState::addPoints(const PvpMatch& m, int id, int points) {
    if (!streakMode(m.mode) || points <= 0 || !m.find(id)) return;
    PlStreak& s = st(id);
    const int before = s.score;
    s.score += points;
    int top = 0;
    for (int t : s.pick) {
        if (t <= STK_NONE || t >= STK_COUNT || ((t == STK_UAV || t == STK_CUAV) && !m.teamMode())) continue;   // radar streaks need a team
        top = std::max(top, STREAK_COST[t]);
        if (before < STREAK_COST[t] && s.score >= STREAK_COST[t]) addStreak(id, t);
    }
    if (top && s.score >= top) s.score -= top;
}
void ModeState::setLoadout(int id, unsigned perks, const int picks[3]) {
    PlStreak& s = st(id);
    s.perks = perks & ((1u << PERK_COUNT) - 2u);
    if (s.picked && s.score > 0) return;      // picks are locked once this life has earned score
    for (int i = 0; i < 3; i++) s.pick[i] = picks[i] > STK_NONE && picks[i] < STK_COUNT ? picks[i] : STK_NONE;
    s.picked = true;
}

static bool enemyOf(const PvpMatch& m, const PvpPlayer& a, const PvpPlayer& b) { return !m.sameSide(a,b); }

int ModeState::sndAlive(const PvpMatch& m, int team) const {
    int n = 0;
    for (auto& p : m.pl) if (p.present && p.alive && p.team == team) n++;
    return n;
}
bool ModeState::sndNearSite(const PvpMatch& m, const Vec3& p, int* out) const {
    if (!m.rules) return false;
    std::vector<float> rad;
    std::vector<Vec3> s = modeBombSites(*m.rules, &rad);
    for (size_t i = 0; i < s.size(); i++)
        if (d2(p, s[i]) <= rad[i] && std::fabs(p.y - s[i].y) <= m.rules->domVertical) { if (out) *out = (int)i; return true; }
    return false;
}

void ModeState::onKill(PvpMatch& m, int killer, int victim, bool scores) {
    if (!streakMode(m.mode)) return;
    PlStreak& vs = st(victim);
    vs.kills = vs.score = 0;
    const PvpPlayer* v = m.find(victim);
    if (killer >= 0 && killer != victim) {
        st(killer).kills++;
        if (scores) addPoints(m, killer, STREAK_KILL_SCORE);
    }
    if (m.mode == PVP_KC && v) {
        ModeTag tg; tg.id = nextId++; tg.victim = victim; tg.killer = killer; tg.team = v->team; tg.pos = v->pos; tg.expire = m.t + (m.rules ? m.rules->tagLife : 30.0f);
        if (tags.size() >= 24) tags.erase(tags.begin());
        tags.push_back(tg);
    }
    if (m.mode == PVP_SND && victim == carrier) {
        carrier = -1;
        if (v) bombPos = v->pos;
        events.push_back({ ModeEvent::BOMB_DROP, victim, 0 });
    }
    if (m.mode == PVP_SND && victim == planter) plantProg = 0;
}

void ModeState::sndEndRound(PvpMatch& m, int winner, int reason) {
    if (!roundLive) return;
    roundLive = false; roundWinner = winner; roundReason = reason;
    wins[winner]++;
    m.teamScore[winner] = wins[winner];
    round++;
    interLeft = m.rules ? m.rules->sndInter : 5.0f;
    plantProg = defuseProg = 0; planter = defuser = -1;
    events.push_back({ ModeEvent::ROUND_END, winner, reason });
    int half = m.rules ? std::max(1, (2 * m.rules->scoreLimit[PVP_SND] - 1) / 2) : 5;
    if (round == half && !swapped) { swapped = true; attackers = 1; events.push_back({ ModeEvent::SWAP, attackers, 0 }); }
    m.checkEnd();
}

std::vector<int> ModeState::sndStartRound(PvpMatch& m) {
    std::vector<int> ids;
    attackers = swapped ? 1 : 0;
    planted = false; site = -1; bombLeft = 0; plantProg = defuseProg = 0; planter = defuser = -1; roundWinner = -1; roundReason = 0;
    startCount[0] = startCount[1] = 0;
    std::vector<int> att;
    for (auto& p : m.pl) {
        if (!p.present) continue;
        ids.push_back(p.id);
        startCount[p.team ? 1 : 0]++;
        if (p.team == attackers) att.push_back(p.id);
    }
    carrier = att.empty() ? -1 : att[(size_t)(rand01() * att.size()) % att.size()];
    roundLeft = m.rules ? m.rules->sndRound : 100.0f;
    roundLive = true;
    events.push_back({ ModeEvent::ROUND_START, round, attackers });
    return ids;
}

bool ModeState::useStreak(PvpMatch& m, int id, int type, const Vec3& pos, float yaw) {
    if (!streakMode(m.mode)) return false;
    const PvpPlayer* p = m.find(id);
    if (!p || !p->alive || m.over) return false;
    PlStreak& s = st(id);
    auto it = std::find(s.ready.begin(), s.ready.end(), type);
    if (it == s.ready.end()) return false;
    if (type == STK_CRATE && crates.size() >= 8) return false;
    if (type != STK_UAV && type != STK_CRATE && type != STK_SENTRY && type != STK_CUAV) return false;   // aircraft: air_support.cpp / gunship.cpp
    s.ready.erase(it);
    if (type == STK_UAV) uavUntil[p->team ? 1 : 0] = std::max(uavUntil[p->team ? 1 : 0], m.t + 30.0f);
    else if (type == STK_CUAV) cuavUntil[p->team ? 1 : 0] = std::max(cuavUntil[p->team ? 1 : 0], m.t + 20.0f);
    else if (type == STK_CRATE) {
        ModeCrate c; c.id = nextId++; c.owner = id; c.team = p->team; c.pos = pos; c.landT = m.t + 3.0f; c.expire = m.t + 60.0f;
        c.reward = (int)(rand01() * CR_COUNT) % CR_COUNT;
        if (c.reward == CR_UAV && !m.teamMode()) c.reward = CR_AMMO;
        crates.push_back(c);
    } else if (type == STK_SENTRY) {
        sentries.erase(std::remove_if(sentries.begin(), sentries.end(), [&](const ModeSentry& x) { return x.owner == id; }), sentries.end());
        ModeSentry t; t.id = nextId++; t.owner = id; t.team = p->team; t.pos = pos; t.yaw = -yaw-PI*.5f; t.expire = m.t + 45.0f;
        sentries.push_back(t);
    }
    events.push_back({ ModeEvent::STREAK_USED, id, type });
    return true;
}
bool ModeState::deploySentry(PvpMatch& m, int id, const Vec3& pos, float yaw) {
    if (m.mode == PVP_EVOLUTION || m.mode == PVP_WW2 || m.mode == PVP_KNIVES || pvpRocketArenaMode(m.mode)) return false;
    const PvpPlayer* p = m.find(id);
    if (!p || !p->alive || m.over) return false;
    int mine = 0; size_t oldest = sentries.size();
    for (size_t i = 0; i < sentries.size(); i++) if (sentries[i].owner == id && ++mine && (oldest == sentries.size() || sentries[i].expire < sentries[oldest].expire)) oldest = i;
    if(sentries.size()>=16&&mine<SENTRY_GADGET_MAX)return false;
    if (mine >= SENTRY_GADGET_MAX && oldest < sentries.size()) sentries.erase(sentries.begin() + oldest);
    ModeSentry t; t.id = nextId++; t.owner = id; t.team = p->team; t.pos = pos; t.yaw = -yaw-PI*.5f; t.expire = m.t + SENTRY_GADGET_SECONDS;
    sentries.push_back(t);
    events.push_back({ ModeEvent::STREAK_USED, id, STK_SENTRY });
    return true;
}
void ModeState::damageSentry(int sid, float dmg, int attacker, const PvpMatch& m) {
    for (auto& s : sentries) {
        if (s.id != sid) continue;
        if(!sentryDamageAllowed(s,dmg,attacker,m))return;
        s.hp = std::max(0.f,s.hp-dmg);
        return;
    }
}

std::vector<int> ModeState::tickMode(PvpMatch& m, float dt, const std::function<bool(const Vec3&, const Vec3&)>& los) {
    std::vector<int> respawn;
    if (!m.rules) return respawn;
    const PvpRules& R = *m.rules;
    // ---------------- Search & Destroy
    if (m.mode == PVP_SND) {
        if (!roundLive) {
            if (!m.over && interLeft > 0) interLeft -= dt;
            if (!m.over && interLeft <= 0) respawn = sndStartRound(m);
        } else {
            if (carrier >= 0) { const PvpPlayer* c = m.find(carrier); if (c && c->alive) bombPos = c->pos; else carrier = -1; }
            if (!planted && carrier < 0) {
                for (auto& p : m.pl)
                    if (p.present && p.alive && p.team == attackers && d2(p.pos, bombPos) < 1.5f) { carrier = p.id; events.push_back({ ModeEvent::BOMB_PICKUP, p.id, 0 }); break; }
            }
            if (!planted) {
                const PvpPlayer* c = carrier >= 0 ? m.find(carrier) : nullptr;
                int s = -1;
                if (c && c->alive && using_(carrier) && sndNearSite(m, c->pos, &s)) {
                    planter = carrier;
                    plantProg += dt / std::max(0.1f, R.sndPlant);
                    if (plantProg >= 1.0f) {
                        planted = true; site = s; bombPos = c->pos; bombLeft = R.sndBomb; plantProg = 0; planter = -1;
                        events.push_back({ ModeEvent::PLANT, s, carrier });
                        if (PvpPlayer* pp = m.find(carrier)) { pp->objective++; pp->score += 100; addPoints(m, pp->id, 200); }
                        carrier = -1;
                    }
                } else { plantProg = 0; planter = -1; }
                if (!planted) roundLeft -= dt;
            }
            if (planted) {
                bombLeft -= dt;
                int d = -1;
                for (auto& p : m.pl)
                    if (p.present && p.alive && p.team != attackers && using_(p.id) && d2(p.pos, bombPos) < 2.2f) { d = p.id; break; }
                if (d >= 0) { if (d != defuser) defuseProg = 0; defuser = d; defuseProg += dt / std::max(0.1f, R.sndDefuse); }
                else { defuser = -1; defuseProg = 0; }
                if (defuseProg >= 1.0f) {
                    events.push_back({ ModeEvent::DEFUSE, site, defuser });
                    if (PvpPlayer* pp = m.find(defuser)) { pp->objective++; pp->score += 100; addPoints(m, pp->id, 200); }
                    sndEndRound(m, 1 - attackers, 2);
                } else if (bombLeft <= 0) {
                    events.push_back({ ModeEvent::EXPLODE, site, 0 });
                    sndEndRound(m, attackers, 1);
                }
            }
            if (roundLive) {
                int def = 1 - attackers;
                int aA = sndAlive(m, attackers), aD = sndAlive(m, def);
                bool attDead = startCount[attackers] > 0 && aA == 0, defDead = startCount[def] > 0 && aD == 0;
                if (planted) { if (defDead) sndEndRound(m, attackers, 3); }
                else if (attDead) sndEndRound(m, def, 3);
                else if (defDead) sndEndRound(m, attackers, 3);
                else if (roundLeft <= 0) sndEndRound(m, def, 4);
            }
        }
    }
    // ---------------- Kill Confirmed
    if (m.mode == PVP_KC) {
        for (size_t i = 0; i < tags.size();) {
            ModeTag& tg = tags[i];
            bool gone = m.t >= tg.expire;
            if (!gone) {
                for (auto& p : m.pl) {
                    if (!p.present || !p.alive || d2(p.pos, tg.pos) > R.tagRadius || std::fabs(p.pos.y - tg.pos.y) > 2.5f) continue;
                    if (p.team == tg.team) { if(m.mode!=PVP_JUGGERNAUT&&!pvpRocketArenaMode(m.mode))p.score += 10; events.push_back({ ModeEvent::TAG_DENY, p.id, tg.victim }); addPoints(m, p.id, 50); }
                    else { m.teamScore[p.team ? 1 : 0]++; p.score += 50; p.objective++; events.push_back({ ModeEvent::TAG_CONFIRM, p.id, tg.victim }); addPoints(m, p.id, 100); }
                    gone = true;
                    break;
                }
            }
            if (gone) tags.erase(tags.begin() + i); else i++;
        }
    }
    // ---------------- Hardpoint
    if (m.mode == PVP_HP) {
        std::vector<int> ord = modeHillOrder(R);
        if (!ord.empty()) {
            hpLeft -= dt;
            if (hpLeft <= 0) { hpIndex = (hpIndex + 1) % (int)ord.size(); hpLeft = R.hpRotate; hpAcc = 0; events.push_back({ ModeEvent::HP_MOVE, hpIndex, ord[hpIndex] }); }
            const PvpPoint& z = R.points[ord[hpIndex % ord.size()]];
            int cnt[2] = { 0, 0 };
            for (auto& p : m.pl)
                if (p.present && p.alive && d2(p.pos, z.pos) <= z.radius && std::fabs(p.pos.y - z.pos.y) <= R.domVertical) cnt[p.team ? 1 : 0]++;
            hpContested = cnt[0] > 0 && cnt[1] > 0;
            hpOwner = hpContested ? -1 : (cnt[0] > 0 ? 0 : (cnt[1] > 0 ? 1 : -1));
            if (hpOwner >= 0) {
                hpAcc += dt;
                while (hpAcc >= 1.0f) {
                    hpAcc -= 1.0f;
                    m.teamScore[hpOwner]++;
                    for (auto& p : m.pl) if (p.present && p.alive && p.team == hpOwner && d2(p.pos, z.pos) <= z.radius) { p.score += 2; p.objective++; addPoints(m, p.id, 10); }
                }
            }
        }
    }
    // ---------------- crates / sentries (all modes)
    for (size_t i = 0; i < crates.size();) {
        ModeCrate& c = crates[i];
        bool gone = m.t >= c.expire;
        if (!gone && m.t >= c.landT) {
            for (auto& p : m.pl) {
                if (!p.present || !p.alive || d2(p.pos, c.pos) > 1.8f) continue;
                if (c.reward == CR_HEALTH || c.reward == CR_AMMO) rewards.push_back({ p.id, c.reward });
                else addStreak(p.id, c.reward == CR_UAV ? STK_UAV : STK_SENTRY);
                if(m.mode!=PVP_JUGGERNAUT&&!pvpRocketArenaMode(m.mode))p.score += 10;
                events.push_back({ ModeEvent::CRATE_CLAIMED, c.reward, p.id });
                gone = true;
                break;
            }
        }
        if (gone) crates.erase(crates.begin() + i); else i++;
    }
    for (size_t i = 0; i < sentries.size();) {
        ModeSentry& s = sentries[i];
        s.fireCd -= dt;
        if (s.hp > 0 && m.t < s.expire) {
            const PvpPlayer* owner = m.find(s.owner);
            const PvpPlayer* best = nullptr; float bd = 22.0f;
            Vec3 eye = s.pos + Vec3(0, 1.13f, 0);
            for (auto& p : m.pl) {
                if (!p.present || !p.alive || m.isProtected(p.id)) continue;
                if (owner ? !enemyOf(m, *owner, p) : p.team == s.team) continue;
                float d = d2(p.pos, s.pos);
                if (d < bd && (!los || los(eye, p.pos + Vec3(0, 1.4f, 0)))) { bd = d; best = &p; }
            }
            s.target = best&&s.ammo>0 ? best->id : -1;
            if (best&&s.ammo>0) {
                const Vec3 delta=best->pos+Vec3(0,1.4f,0)-eye;
                const float yaw=std::atan2(delta.z,delta.x),pitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));
                const float turn=std::remainder(yaw-s.yaw,2*PI);
                s.yaw+=clampf(turn,-dt*3.5f,dt*3.5f);s.pitch=clampf(s.pitch+clampf(pitch-s.pitch,-dt*2.5f,dt*2.5f),-.55f,.8f);
                if (s.fireCd <= 0&&std::fabs(turn)<.18f&&std::fabs(pitch-s.pitch)<.12f) {
                    s.fireCd = 0.2f;
                    s.ammo--;s.shots++;
                    if (rand01() < 0.6f) hits.push_back({ s.owner, best->id, 7.0f, true });
                }
            } else if(s.ammo>0){s.yaw+=dt*.35f;s.pitch*=std::max(0.f,1-dt*2);}
            i++;
        } else {
            events.push_back({ ModeEvent::SENTRY_DOWN, s.id, s.owner });
            sentries.erase(sentries.begin() + i);
        }
    }
    return respawn;
}

// ---------------------------------------------------------------------------------------------------------------------
// wire
// ---------------------------------------------------------------------------------------------------------------------
static int ds(float v) { return (int)std::lround(v * 10.0f); }
std::string modeEncode(const PvpMatch& m) {
    const ModeState& s = m.ms;
    std::ostringstream o;
    o.setf(std::ios::fixed); o.precision(1);
    o << "PM " << s.round << ' ' << s.wins[0] << ' ' << s.wins[1] << ' ' << s.attackers << ' ' << (s.roundLive ? 1 : 0) << ' ' << ds(s.roundLeft) << ' ' << ds(s.interLeft)
      << ' ' << s.carrier << ' ' << (s.planted ? 1 : 0) << ' ' << s.site << ' ' << ds(s.bombLeft) << ' ' << s.planter << ' ' << (int)std::lround(s.plantProg * 100) << ' ' << s.defuser
      << ' ' << (int)std::lround(s.defuseProg * 100) << ' ' << s.bombPos.x << ' ' << s.bombPos.y << ' ' << s.bombPos.z << ' ' << (s.swapped ? 1 : 0)
      << ' ' << s.hpIndex << ' ' << ds(s.hpLeft) << ' ' << s.hpOwner << ' ' << (s.hpContested ? 1 : 0)
      << ' ' << ds(std::max(0.0f, s.uavUntil[0] - m.t)) << ' ' << ds(std::max(0.0f, s.uavUntil[1] - m.t))
      << ' ' << ds(std::max(0.0f, s.cuavUntil[0] - m.t)) << ' ' << ds(std::max(0.0f, s.cuavUntil[1] - m.t));
    size_t n = std::min<size_t>(s.tags.size(), 10);
    o << ' ' << n;
    for (size_t i = 0; i < n; i++) { const ModeTag& t = s.tags[i]; o << ' ' << t.id << ' ' << t.victim << ' ' << t.team << ' ' << t.pos.x << ' ' << t.pos.y << ' ' << t.pos.z << ' ' << ds(t.expire - m.t); }
    n = std::min<size_t>(s.crates.size(), 4);
    o << ' ' << n;
    for (size_t i = 0; i < n; i++) { const ModeCrate& c = s.crates[i]; o << ' ' << c.id << ' ' << c.owner << ' ' << c.team << ' ' << c.reward << ' ' << c.pos.x << ' ' << c.pos.y << ' ' << c.pos.z << ' ' << ds(c.landT - m.t) << ' ' << ds(c.expire - m.t); }
    n = std::min<size_t>(s.sentries.size(), 16);
    o << ' ' << n;
    for (size_t i = 0; i < n; i++) { const ModeSentry& t = s.sentries[i]; o << ' ' << t.id << ' ' << t.owner << ' ' << t.team << ' ' << t.pos.x << ' ' << t.pos.y << ' ' << t.pos.z << ' ' << (int)t.hp << ' ' << std::setprecision(3) << t.yaw << std::setprecision(1) << ' ' << ds(t.expire - m.t) << ' ' << std::setprecision(3) << t.pitch << std::setprecision(1) << ' ' << t.ammo << ' ' << t.shots; }
    std::vector<const ModeState::PlStreak*> sp;
    for (auto& p : s.pls) if (p.kills > 0 || p.score > 0 || p.perks || !p.ready.empty()) sp.push_back(&p);
    std::stable_partition(sp.begin(), sp.end(), [](const ModeState::PlStreak* p) { return p->perks || !p->ready.empty(); });
    n = std::min<size_t>(sp.size(), 10);
    o << ' ' << n;
    for (size_t i = 0; i < n; i++) { o << ' ' << sp[i]->id << ' ' << sp[i]->kills << ' ' << sp[i]->score << ' ' << sp[i]->perks << ' ' << sp[i]->ready.size(); for (int r : sp[i]->ready) o << ' ' << r; }
    return o.str();
}
bool modeDecode(const char* line, PvpMatch& m) {
    if (!line || strncmp(line, "PM ", 3) != 0) return false;
    std::istringstream in(line + 3);
    ModeState s = m.ms;
    int live, planted, swapped, rl, il, bl, pp, dp, hl, cont, u0, u1, c0, c1; size_t n;
    if (!(in >> s.round >> s.wins[0] >> s.wins[1] >> s.attackers >> live >> rl >> il >> s.carrier >> planted >> s.site >> bl >> s.planter >> pp >> s.defuser >> dp
          >> s.bombPos.x >> s.bombPos.y >> s.bombPos.z >> swapped >> s.hpIndex >> hl >> s.hpOwner >> cont >> u0 >> u1 >> c0 >> c1)) return false;
    s.roundLive = live != 0; s.roundLeft = rl / 10.0f; s.interLeft = il / 10.0f; s.planted = planted != 0; s.bombLeft = bl / 10.0f;
    s.plantProg = pp / 100.0f; s.defuseProg = dp / 100.0f; s.swapped = swapped != 0; s.hpLeft = hl / 10.0f; s.hpContested = cont != 0;
    s.uavUntil[0] = m.t + u0 / 10.0f; s.uavUntil[1] = m.t + u1 / 10.0f;
    s.cuavUntil[0] = m.t + c0 / 10.0f; s.cuavUntil[1] = m.t + c1 / 10.0f;
    if (s.attackers < 0 || s.attackers > 1) return false;
    s.tags.clear(); s.crates.clear(); s.sentries.clear(); s.pls.clear();
    if (!(in >> n) || n > 10) return false;
    for (size_t i = 0; i < n; i++) { ModeTag t; int e; if (!(in >> t.id >> t.victim >> t.team >> t.pos.x >> t.pos.y >> t.pos.z >> e)) return false; t.expire = m.t + e / 10.0f; s.tags.push_back(t); }
    if (!(in >> n) || n > 4) return false;
    for (size_t i = 0; i < n; i++) { ModeCrate c; int l, e; if (!(in >> c.id >> c.owner >> c.team >> c.reward >> c.pos.x >> c.pos.y >> c.pos.z >> l >> e)) return false; c.landT = m.t + l / 10.0f; c.expire = m.t + e / 10.0f; s.crates.push_back(c); }
    if (!(in >> n) || n > 16) return false;
    for (size_t i = 0; i < n; i++) { ModeSentry t; int hp, e; if (!(in >> t.id >> t.owner >> t.team >> t.pos.x >> t.pos.y >> t.pos.z >> hp >> t.yaw >> e >> t.pitch >> t.ammo >> t.shots)) return false;
        if(t.id<=0||hp<0||hp>SENTRY_MAX_HP||t.ammo<0||t.ammo>SENTRY_ROUNDS||t.shots<0||t.shots>SENTRY_ROUNDS||!std::isfinite(t.pitch+t.yaw+t.pos.x+t.pos.y+t.pos.z)||std::fabs(t.pitch)>1.5f)return false;
        t.hp = (float)hp; t.expire = m.t + e / 10.0f; s.sentries.push_back(t); }
    if (!(in >> n) || n > 10) return false;
    for (size_t i = 0; i < n; i++) {
        ModeState::PlStreak p; size_t nr;
        if (!(in >> p.id >> p.kills >> p.score >> p.perks >> nr) || nr > 3) return false;
        for (size_t j = 0; j < nr; j++) { int r; if (!(in >> r)) return false; p.ready.push_back(r); }
        s.pls.push_back(p);
    }
    s.events = m.ms.events; s.hits = m.ms.hits; s.rewards = m.ms.rewards; s.use = m.ms.use;
    for(const auto& sentry:s.sentries)s.nextId=std::max(s.nextId,sentry.id+1);
    for(const auto& tag:s.tags)s.nextId=std::max(s.nextId,tag.id+1);
    for(const auto& crate:s.crates)s.nextId=std::max(s.nextId,crate.id+1);
    m.ms = s;
    if (m.mode == PVP_SND) { m.teamScore[0] = s.wins[0]; m.teamScore[1] = s.wins[1]; }
    return true;
}
std::string modeEncodeEvent(const ModeEvent& e) { char b[64]; snprintf(b, sizeof b, "PE %d %d %d", (int)e.type, e.a, e.b); return b; }
bool modeDecodeEvent(const char* line, ModeEvent& e) {
    int t, a, b;
    if (!line || strncmp(line, "PE ", 3) != 0 || sscanf(line, "PE %d %d %d", &t, &a, &b) != 3 || t < 0 || t > (int)ModeEvent::BOMB_PICKUP) return false;
    e.type = (decltype(e.type))t; e.a = a; e.b = b;
    return true;
}
