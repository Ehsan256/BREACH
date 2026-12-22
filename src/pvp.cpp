// PvP match logic (see pvp.h). Pure functions first, Game glue at the bottom.
#include "pvp.h"
#include "phase4.h"
#include "settings.h"
#include "ui/ui_theme.h"
#include "game.h"
#include "modes.h"
#include "level_pool.h"
#include "level_christmas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>
#include <tuple>

// PH/PF sequences belong to a life. A reliable health packet for the new
// life can follow PV or PS before a mode-specific body snapshot (such as CX).
// Reset at the first life adoption, never on a repeated same-life snapshot.
static void resetPvpLifeVitals(PvpPlayer& p) {
    p.vitalSeq=p.hitFeedbackSeq=p.impactSeq=p.impactLife=0;
    p.impactDamage=0;p.impactHead=false;p.impactSource={};
}

const char* const PVP_MODE_NAMES[PVP_COUNT] = { "TEAM DEATHMATCH", "FREE-FOR-ALL", "DOMINATION", "SEARCH & DESTROY", "KILL CONFIRMED", "HARDPOINT", "EVOLUTION", "WORLD WAR 2", "CASTEL", "HUNT", "THE TRAIN", "THROWING KNIVES", "JUGGERNAUT RELAY", "ROCKET RIOT", "SHOTGUN KNOCKOUT", "CHRISTMAS NIGHTMARE", "INFECTION", "DEATH RACE", "HIGH VALUE TARGET", "SKYFALL", "PROP PANIC", "DEMOLITION DERBY", "LOOT RUN", "EVOLVE!", "BLACK BOX", "CONVOY AMBUSH" };
static const char* killMethodLabel(int weapon) {
    if(weapon==CHRISTMAS_COOKIE_WEAPON)return "COOKIE GUN";
    if(weapon==INFECTION_POISON_WEAPON)return "TOXIC SPIT";
    if(weapon>=0&&weapon<WEAPON_COUNT)return WEAPON_SHORT[weapon];
    if(weapon==KNIFE_WEAPON)return "THROWN KNIFE";
    if(weapon==GUNSHIP_WEAPON)return "GUNSHIP";
    if(weapon==AIR_WEAPON)return "AIRSTRIKE";
    if(weapon==PVP_FRAG_WEAPON)return "FRAG";
    if(weapon==PVP_DSHK_WEAPON)return "DSHK";
    if(weapon==dropkick::WEAPON)return "DROPKICK";
    if(weapon==-2)return "MELEE";
    return "WORLD";
}
const char* const PVP_MODE_DESC[PVP_COUNT] = {
    "TWO TEAMS - THE FIRST TEAM TO THE KILL LIMIT WINS",
    "EVERY PLAYER FOR THEMSELVES - FIRST TO THE KILL LIMIT WINS",
    "HOLD POINTS A, B AND C - OWNED POINTS TICK YOUR TEAM SCORE",
    "ATTACK OR DEFEND - PLANT THE BOMB AT A OR B, ONE LIFE PER ROUND",
    "COLLECT DOG TAGS FROM FALLEN ENEMIES TO SCORE - DENY YOUR OWN",
    "HOLD THE ROTATING ZONE - ONLY ONE TEAM INSIDE SCORES",
    "TWO SHAPED GUN ROTATIONS - HOST PICKS 10/20/30/40 EACH - MELEE DEMOTES - FINAL KATANA KILL WINS",
    "ALLIES VS AXIS - PERIOD ARSENALS - FIRST TO 75 KILLS",
    "STEAL THE ENEMY FOURTH-FLOOR FLAG - RETURN IT TO YOUR OWN FLAG POINT",
    "24 MAP DISGUISES - SIX HUNTER AREA SCANS - SURVIVE AND EXTRACT",
    "RED ARMS THE DEAD END - BLUE HOLDS F AT THE BRAKES - TEN MINUTES",
    "KNIVES ONLY - ONE HIT KILLS - RECOVER YOUR BLADES FROM WALLS AND FLOORS - FIRST TO 20",
    "+1 PER SECOND AS JUGGERNAUT - +25 TO TAKE THE ROLE - ALL WEAPONS AND GADGETS - MOST POINTS WINS",
    "RPG-7 ONLY - MOST KILLS IN FIVE MINUTES WINS - SHARED ARENA EVENTS - ROCKET JUMP TO THE ROOFS",
    "RED VS BLUE - GOALS +5 / KILLS +1 - FIVE MINUTES - RPG STADIUM CHAOS",
    "HUNT / HOUSE SIEGE / HONEY LAKE ESCAPE - DEFEND TOGETHER - EVERYONE ROTATES AS SANTA",
    "SURVIVE THE OUTBREAK OR INFECT EVERY SURVIVOR - 2 TO 8 PLAYERS",
    "TWO COMBAT CARS - DRIVE / GUN / F SWAP - FIRST TO FINISH THE CHRISTMAS CIRCUIT",
    "HIGH VALUE TARGET - ESCORT THE PAYLOAD TO THE DESTINATION - OVERWATCH-STYLE OPERATOR COMBAT",
    "RING-OUT PLATFORM - FLINT-KNOCK AND DROPKICK - PLATFORM SHRINKS - FIRST TO 10",
    "DISGUISE AS A PROP - 30S TO HIDE, ONE CHANGE, A DECOY - SURVIVE THE HUNTERS",
    "N-CAR FFA STADIUM DERBY - 4-8 CARS - FIRST DRIVER TO 3 DESTRUCTIONS",
    "GRAB LOOT, CARRY UP TO 3, BANK IT AT THE EXTRACTION ZONE - FIRST TO 6",
    "CLAW KILLS EVOLVE YOUR FORM - ABILITY PER FORM (G) - FINAL FORM KILL WINS",
    "HOLD THE CASE - CARRIER SCORES 1 PT/S, MARKED, SLOWED, PISTOL ONLY - FIRST TO 120",
    "ESCORT THE TRUCK WITH GUNS AND CARS - INFECTED CLASSES AMBUSH IT - DELIVER OR DESTROY"
};

// ---------------------------------------------------------------------------------------------------------------------
// rules registry
// ---------------------------------------------------------------------------------------------------------------------
static std::map<int, PvpRules>& rulesTable() { static std::map<int, PvpRules> t; return t; }
void pvpRegisterRules(int mapIndex, const PvpRules& r) {
    PvpRules c = r;
    c.modeMask &= ~pvpRemovedModeMask();   // removed modes stay tombstoned even on maps that authored them
    // Older maps may use an all-modes mask; appended modes still need their own authored objectives.
    if(!c.castleAuthored)c.modeMask &= ~(1u << PVP_CASTEL);
    c.huntAuthored=huntMapFor(mapIndex)!=nullptr;
    if(c.huntAuthored)c.modeMask|=1u<<PVP_HUNT;else c.modeMask&=~(1u<<PVP_HUNT);
    if(!c.trainAuthored)c.modeMask &= ~(1u << PVP_TRAIN);
    if(!c.deathRaceAuthored)c.modeMask &= ~(1u << PVP_DEATH_RACE);
    if(!c.christmasAuthored)c.modeMask &= ~(1u << PVP_CHRISTMAS);
    if(!c.knockoutAuthored)c.modeMask &= ~(1u << PVP_KNOCKOUT);
    if(!c.riotAuthored)c.modeMask &= ~(1u << PVP_ROCKET_RIOT);
    if(!c.hvtAuthored)c.modeMask &= ~(1u << PVP_HVT);
    // Phase 3 modes are derived from authored data, never from an all-modes
    // mask (Sirocco / Wooden Palace author (1<<PVP_COUNT)-1): strip any
    // authored bits first, then add back only what the map really supports.
    c.modeMask &= ~((1u << PVP_SKYFALL) | (1u << PVP_PROP) | (1u << PVP_DERBY) |
                    (1u << PVP_LOOT) | (1u << PVP_EVOLVE) |
                    (1u << PVP_BLACKBOX) | (1u << PVP_CONVOY));
    if(c.skyfallAuthored)c.modeMask |= 1u << PVP_SKYFALL;
    if(c.derbyAuthored)c.modeMask |= 1u << PVP_DERBY;
    if(c.huntAuthored)c.modeMask |= 1u << PVP_PROP;
    // Legacy arenas derive objectives for these modes. Pool Day deliberately
    // supplies a limited mask; its compact original layout has no bomb sites.
    if(!c.christmasAuthored&&!c.trainAuthored&&!c.riotAuthored&&!c.knockoutAuthored&&!c.convoyAuthored&&mapIndex!=poolMapId())c.modeMask |= (1u << PVP_WW2) | (1u << PVP_EVOLUTION) | (1u << PVP_SND) | (1u << PVP_KC) | (1u << PVP_HP) | (1u << PVP_KNIVES);
    if(!c.christmasAuthored&&!c.trainAuthored&&!c.riotAuthored&&!c.knockoutAuthored&&!c.convoyAuthored&&!c.ffa.empty())c.modeMask|=1u<<PVP_JUGGERNAUT;
    else c.modeMask&=~(1u<<PVP_JUGGERNAUT);
    // Cookie Land is the campaign realm offered for Evolution and Infection. Do
    // not synthesize bomb sites, team objectives or Christmas stage rules.
    // LOOT RUN needs rotating points; EVOLVE! rides Evolution maps. Compact
    // maps (Shipment, Pool Day) qualify through their authored points.
    if(!c.christmasAuthored&&!c.trainAuthored&&!c.riotAuthored&&!c.knockoutAuthored&&
       !c.deathRaceAuthored&&!c.skyfallAuthored&&!c.convoyAuthored&&c.points.size()>=3&&c.ffa.size()>=8)
        c.modeMask |= 1u << PVP_LOOT;
    if((c.modeMask & (1u << PVP_EVOLUTION)) && c.ffa.size()>=8 && !c.skyfallAuthored)
        c.modeMask |= 1u << PVP_EVOLVE;
    // Phase 6: BLACK BOX rides LOOT RUN maps (mid point + FFA spawns).
    // CONVOY AMBUSH runs only on its dedicated authored-route map
    // (AMBUSH PASS): borrowing other maps' points ghosted the truck
    // through buildings, so the geometry whitelist is gone.
    if((c.modeMask & (1u << PVP_LOOT)) && !c.skyfallAuthored)
        c.modeMask |= 1u << PVP_BLACKBOX;
    if(c.convoyAuthored && c.convoyRoute.size()>=8 &&
       c.team[0].size()>=4 && c.team[1].size()>=4)
        c.modeMask |= 1u << PVP_CONVOY;
    if(mapIndex==cookieLandMapId())c.modeMask&=(1u<<PVP_EVOLUTION)|(1u<<PVP_INFECTION);
    if(r.modeMask==(1u<<PVP_INFECTION))c.modeMask=r.modeMask;
    if(c.deathRaceAuthored)c.modeMask=1u<<PVP_DEATH_RACE;
    if(c.convoyAuthored)c.modeMask=1u<<PVP_CONVOY;   // dedicated map: no borrowed modes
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
    if (!(r.modeMask & (3u | (1u << PVP_EVOLUTION) | (1u << PVP_INFECTION))) && !r.riotAuthored && !r.knockoutAuthored && !r.christmasAuthored) { err = "no supported combat mode"; return false; }
    if (!r.riotAuthored && (r.team[0].size() < 4 || r.team[1].size() < 4)) { err = "fewer than 4 spawn candidates for a team"; return false; }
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
    if (r.modeMask & (1u << PVP_CASTEL)) {
        if (!r.castleAuthored || r.castleCaptureRadius<=0 || r.castleCaptureVertical<=0) { err="Castel needs authored castle objectives"; return false; }
        for (int team=0;team<2;team++) {
            if (!r.castleHome(team,r.castleFlag[team])) { err="Castel flag outside its home castle"; return false; }
            for (const auto& spawn:r.team[team]) if (!r.castleHome(team,spawn.pos)) { err="Castel spawn outside its own castle"; return false; }
        }
    }
    if(r.modeMask & (1u << PVP_ROCKET_RIOT)) {
        if(!r.supports(PVP_ROCKET_RIOT)||!std::isfinite(r.riotRotate+r.riotVertical)) { err="Rocket Riot needs authored zones and valid timing";return false; }
        for(const auto& p:r.points)if(!std::isfinite(p.pos.x+p.pos.y+p.pos.z+p.radius)||p.radius<1||p.radius>20) { err="Rocket Riot zone has invalid position or radius";return false; }
    }
    if(r.modeMask & (1u << PVP_KNOCKOUT)) {
        if(!r.supports(PVP_KNOCKOUT)||r.timeLimit[PVP_KNOCKOUT]!=300||r.scoreLimit[PVP_KNOCKOUT]!=0){err="Knockout needs its authored stadium and five-minute team rules";return false;}
        for(int team=0;team<2;team++)for(const auto& spawn:r.team[team]) {
            if(!std::isfinite(spawn.pos.x+spawn.pos.y+spawn.pos.z+spawn.yaw)||spawn.pos.x*spawn.pos.x+spawn.pos.z*spawn.pos.z>38.f*38.f||(team?spawn.pos.z<=0:spawn.pos.z>=0)){err="Knockout spawn outside its protected home half";return false;}
        }
    }
    err.clear();
    return true;
}

const char* pvpTeamName(int team,int mode) { if(mode==PVP_JUGGERNAUT)return team==0?"CHALLENGERS":team==1?"JUGGERNAUT":"SPECTATOR";if(mode==PVP_INFECTION)return team==0?"SURVIVORS":team==1?"INFECTED":"SPECTATOR";if(mode==PVP_HUNT)return team==0?"SURVIVORS":team==1?"HUNTER":"SPECTATOR";if(mode==PVP_WW2)return team==0?"ALLIES":team==1?"AXIS":"SPECTATOR";return team == 0 ? "BLUE" : team == 1 ? "RED" : "FFA"; }
Vec4 pvpTeamColor(int team) {
    const uitheme::TeamPalette p = uitheme::palette(g_set.colorblind);
    return team == 0 ? p.friendly : team == 1 ? p.enemy : p.neutral;
}

// ---------------------------------------------------------------------------------------------------------------------
// spawn selection
// ---------------------------------------------------------------------------------------------------------------------
PvpSpawnResult pvpPickSpawn(const PvpRules& r, int mode, int team, const std::vector<Vec3>& enemies, const std::vector<Vec3>& friends,
                            const PvpLosFn& los, PvpSpawnHistory& hist) {
    PvpSpawnResult res;
    const std::vector<PvpSpawn>& primary = pvpIndividualMode(mode) ? r.ffa : r.team[team ? 1 : 0];
    struct C { const PvpSpawn* s; int idx; bool fb; float minD, score; int losN; bool danger; bool crowded=false; };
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
        c.crowded=nf<1.2f;
        if(c.crowded)c.score-=35;
        for (int a = 0; a < (int)hist.recent.size(); a++) {     // recent spawn history: newest entry has age 0
            const Vec3& h = hist.recent[hist.recent.size() - 1 - a];
            if (dist2d(h, s.pos) < 1.0f) c.score -= std::max(0.0f, 25.0f - 5.0f * (float)a);
        }
        all.push_back(c);
    };
    for (size_t i = 0; i < primary.size(); i++)
        if ((mode!=PVP_CASTEL || r.castleHome(team,primary[i].pos)) && (mode!=PVP_TRAIN || TrainLayout::insideHome(primary[i].pos,team))) eval(primary[i], (int)i, false);
    size_t nPrimary = all.size();
    if (mode!=PVP_CASTEL && mode!=PVP_TRAIN && mode!=PVP_KNOCKOUT) for (size_t i = 0; i < r.fallback.size(); i++) eval(r.fallback[i], (int)i, true);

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
    if(std::any_of(pool.begin(),pool.end(),[](const C* c){return !c->crowded;}))
        pool.erase(std::remove_if(pool.begin(),pool.end(),[](const C* c){return c->crowded;}),pool.end());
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
        snprintf(b, sizeof(b), "pvp: no safe spawn for %s (tier %d, %d enemies) -> %s #%d", pvpIndividualMode(mode) ? "FFA" : pvpTeamName(team), tier,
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
    evolutionGunsPerRotation=pvpEvolutionGunCount(evolutionGunsPerRotation);
    evolutionSeed=m==PVP_EVOLUTION?pvpEvolutionNextSeed(evolutionSeed):0;
    std::vector<PvpPlayer> keep;     // players survive a restart, stats do not
    for (auto& p : pl) if (p.present) { PvpPlayer q; q.id = p.id; q.team = p.team; q.name = p.name; q.infection.selected=p.infection.selected;keep.push_back(q); }
    rules = &r; mode = m; active = true; over = false; winnerTeam = winnerPlayer = -1;
    t = 0; timeLeft = m!=PVP_CASTEL && r.timeLimit[m] > 0 ? r.timeLimit[m] : 0;
    teamScore[0] = teamScore[1] = 0;
    castleCarrier[0] = castleCarrier[1] = -1;
    juggernautId=juggernautLast=-1;juggernautEvent=0;juggernautHealth=600;juggernautSecond=0;
    riotZone=riotEvent=0;riotOccupant=-1;riotContested=riotOvertime=false;riotWaiting=true;riotZoneLeft=m==PVP_KNOCKOUT?0:r.riotRotate;riotProgress=0;
    pl = keep;
    infection = InfectionRound();
    if (m == PVP_INFECTION) { timeLeft = 0; friendlyFire = false; }
    if(m==PVP_JUGGERNAUT||m==PVP_INFECTION)for(auto& p:pl)p.team=0;
    pts.assign(m == PVP_DOM ? r.points.size() : 0, PvpPointState());
    for (auto& h : hist) h = PvpSpawnHistory();
    events.clear();
    domAcc = 0;
    ms.reset(r, m);
    hvt = HvtMatch();
    nm.reset(m);
    p5.reset();
    p6.reset(m);
    if(m==PVP_BLACKBOX && !r.points.empty()) p6.casePos=r.points[r.points.size()/2].pos;
    if(m==PVP_CONVOY){
        int slot=0;
        for(auto& p:pl){ if(p.team==1){ p.infection.kind=p6::convoyClass(p.infection.selected,slot++); } }
        // Truck starts on the authored route (start depot), facing
        // down it; escort cars flank fore/aft. Never a spawn centroid.
        if(r.convoyRoute.size()>=2){
            p6.truckPos=r.convoyRoute.front();
            const Vec3 d=r.convoyRoute[1]-r.convoyRoute[0];
            p6.truckYaw=std::atan2(-d.x,-d.z);
        } else if(!r.team[0].empty()){ Vec3 sum; for(auto& s:r.team[0])sum=sum+s.pos; p6.truckPos=sum*(1.f/(float)r.team[0].size()); }
        const Vec3 tf(-std::sin(p6.truckYaw),0,-std::cos(p6.truckYaw));
        const Vec3 ts(std::cos(p6.truckYaw),0,-std::sin(p6.truckYaw));
        for(int i=0;i<2;i++){ p6.cars[i].pos=p6.truckPos+tf*(i?-6.5f:6.5f)+ts*(i?-2.3f:2.3f); p6.cars[i].yaw=p6.truckYaw; }
    }
    p7.reset();
    if(m==PVP_EVOLVE)for(auto& p:pl){p.team=INFECTION_INFECTED;p.infection.kind=newmodes::evolveKind(0);}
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
    p.team = mode == PVP_INFECTION ? (infection.phase == INFECTION_ACTIVE ? INFECTION_INFECTED : INFECTION_SURVIVOR) : mode==PVP_JUGGERNAUT ? 0 : mode==PVP_EVOLVE ? INFECTION_INFECTED : team ? 1 : 0;
    if(mode==PVP_EVOLVE)p.infection.kind=newmodes::evolveKind(p.evolutionStage);
    if(mode==PVP_CONVOY&&p.team==1)p.infection.kind=p6::convoyClass(p.infection.selected,id);
    if (mode == PVP_INFECTION && infection.phase == INFECTION_ACTIVE) { p.alive = false; p.health = 0; }
    pl.push_back(p);
    return pl.back();
}
void PvpMatch::removePlayer(int id) {
    castleRelease(id);
    if(mode==PVP_LOOT)nmOnKill(-1,id,-1,false);   // carried loot drops where they stood
    if(mode==PVP_BLACKBOX)p6OnKill(-1,id);        // the case drops where they stood
    if (PvpPlayer* p = find(id)) p->present = false;
    if(mode==PVP_JUGGERNAUT&&(id==juggernautId||juggernautParticipants()<2)) {
        if(over&&id==juggernautId){juggernautId=-1;++juggernautEvent;for(auto& p:pl)p.team=0;}
        else juggernautAssign();
    }
    if (mode == PVP_INFECTION) {
        if (infection.first == id) infection.first = -1;
        infectionCheckEnd();
    }
    if(mode==PVP_KNOCKOUT)knockoutTick(0);
    if(mode==PVP_ROCKET_RIOT) {
        riotWaiting=riotParticipants()<2;
        if(riotWaiting||riotOccupant==id){riotOccupant=-1;riotProgress=0;riotContested=false;}
    }
}
bool PvpMatch::isProtected(int id) const { const PvpPlayer* p = find(id); return p && p->alive && t < p->protectUntil; }
bool PvpMatch::canDamage(int attacker, int victim) const {
    if (!active || over || (mode == PVP_INFECTION && infection.phase != INFECTION_ACTIVE)) return false;
    const PvpPlayer* a = find(attacker); const PvpPlayer* v = find(victim);
    if (!a || !v || !a->alive || !v->alive) return false;
    if (a->id == v->id) return true;                         // self damage (fall, own grenade) is allowed
    if (sameSide(*a, *v) && !friendlyFire) return false;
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
int PvpMatch::juggernautParticipants() const {
    int n=0;for(const auto& p:pl)if(p.present&&p.connected&&p.life>0)++n;return n;
}
int PvpMatch::juggernautMaxHealth() const {
    return std::min(PVP_JUGGERNAUT_MAX_HEALTH,600+200*std::max(0,juggernautParticipants()-2));
}
bool PvpMatch::juggernautAssign(int preferred) {
    if(!active||over||mode!=PVP_JUGGERNAUT)return false;
    auto eligible=[](const PvpPlayer* p){return p&&p->present&&p->connected&&p->alive&&p->life>0&&p->health>0;};
    PvpPlayer* chosen=nullptr;
    if(juggernautParticipants()>=2) {
        chosen=find(preferred);
        if(!eligible(chosen)) {
            chosen=nullptr;
            for(auto& p:pl)if(eligible(&p)) {
                // Rotate equal candidates after the previous owner, so list
                // order or a consistently low client ID never owns every relay.
                const auto rank=[&](const PvpPlayer& q){return std::make_pair(q.juggernautTurns,std::make_pair(q.id<=juggernautLast,q.id));};
                if(!chosen||rank(p)<rank(*chosen))chosen=&p;
            }
        }
    }
    const int next=chosen?chosen->id:-1;
    if(next==juggernautId)return false;
    if(auto* old=find(juggernautId)) {
        if(old->alive){old->health=std::min(100.f,old->health);old->armor=0;old->protectUntil=std::min(t,old->protectUntil);++old->vitalSeq;}
    }
    juggernautId=next;++juggernautEvent;juggernautSecond=0;
    for(auto& p:pl)p.team=p.id==next?1:0;
    if(chosen) {
        juggernautLast=next;++chosen->juggernautTurns;
        juggernautHealth=juggernautMaxHealth();
        chosen->health=(float)juggernautHealth;chosen->armor=PVP_JUGGERNAUT_ARMOR;
        chosen->lastDamage=99;chosen->protectUntil=t+PVP_JUGGERNAUT_PROTECTION;++chosen->vitalSeq;
    }
    return true;
}
void PvpMatch::juggernautTick(float dt) {
    if(!active||over||mode!=PVP_JUGGERNAUT||!std::isfinite(dt)||dt<0)return;
    const auto* owner=find(juggernautId);
    if(juggernautParticipants()<2||!owner||!owner->connected||!owner->alive||owner->health<=0) { juggernautAssign();return; }
    // Ownership pays once per complete second, including the short acquisition
    // shield. Transfers reset the fraction; late joins never reset it.
    juggernautSecond+=dt;
    const int points=(int)std::floor(juggernautSecond+0.00001f);
    if(points>0) {
        if(auto* p=find(juggernautId)){p->score+=points;p->objective+=points;}
        juggernautSecond=std::max(0.f,juggernautSecond-points);
    }
}
int PvpMatch::riotParticipants() const {
    int n=0;for(const auto& p:pl)if(p.present&&p.connected&&p.life>0)++n;return n;
}
void PvpMatch::riotTick(float dt,const PvpLosFn& los) {
    if(!active||over||mode!=PVP_ROCKET_RIOT||!rules||!rules->supports(mode)||!std::isfinite(dt)||dt<0)return;
    // Keep the legacy RR fields neutral for snapshots. Arena landmarks remain
    // useful to navigation and events, but occupancy never grants match points.
    riotZone=riotEvent=0;riotOccupant=-1;riotContested=false;riotProgress=0;
    riotZoneLeft=rules->riotRotate;
    riotWaiting=riotParticipants()<2;
    if(riotWaiting)return;
    if(!infiniteWarmup)timeLeft=std::max(0.f,timeLeft-dt);
    checkEnd();
}
int PvpMatch::evolutionWeapon(int stage) const { return pvpEvolutionWeapon(stage,evolutionSeed,evolutionGunsPerRotation); }
int PvpMatch::evolutionLeader() const {
    if(!active||over||mode!=PVP_EVOLUTION)return -1;
    int highest=-1,id=-1,ties=0;
    // A dead or protected first-place player does not turn the runner-up into
    // a bounty. Tied first place has no target, avoiding arbitrary ID tie-breaks.
    for(const auto& p:pl)if(p.present) {
        if(p.evolutionStage>highest){highest=p.evolutionStage;id=p.id;ties=1;}
        else if(p.evolutionStage==highest)++ties;
    }
    const auto* leader=find(id);
    return highest>=2&&ties==1&&leader&&leader->alive&&!isProtected(id)?id:-1;
}
bool PvpMatch::evolutionPulseActive() const {
    if(evolutionLeader()<0||!std::isfinite(t)||t<0)return false;
    return std::fmod(t,PVP_EVOLUTION_PULSE_PERIOD)>=PVP_EVOLUTION_PULSE_PERIOD-PVP_EVOLUTION_PULSE_SECONDS;
}
float PvpMatch::evolutionReloadScale(int id) const {
    const auto* p=find(id);
    if(!active||over||mode!=PVP_EVOLUTION||!p||!p->alive)return 1.f;
    int best=p->evolutionStage;
    for(const auto& q:pl)if(q.present)best=std::max(best,q.evolutionStage);
    // A racer far behind the front needs one fewer same-stage death to earn
    // the same bounded reload help; the boost itself never grows.
    const int needed=best-p->evolutionStage>=PVP_EVOLUTION_COMEBACK_GAP
        ?PVP_EVOLUTION_COMEBACK_DEATHS-1:PVP_EVOLUTION_COMEBACK_DEATHS;
    return p->evolution.deathsAtStage>=needed?.8f:1.f;
}
float PvpMatch::evolutionRushScale(int id) const {
    const auto* p=find(id);
    const float age=p?t-p->evolution.eventAt:99.f;
    return active&&!over&&mode==PVP_EVOLUTION&&p&&p->present&&p->alive&&p->health>0&&
        p->evolution.combo>0&&p->evolution.event>0&&age>=0&&age<2.f?1.2f:1.f;
}
PvpKillResult PvpMatch::kill(int killer, int victim, bool head, int weapon) {
    PvpKillResult kr;
    if (!active || over) return kr;
    PvpPlayer* v = find(victim);
    if (!v || !v->alive) return kr;
    if (mode == PVP_INFECTION) return infectionKill(killer, *v, weapon);
    PvpPlayer* k = killer == victim ? nullptr : find(killer);
    if(mode==PVP_JUGGERNAUT&&k&&k->life<=0)return kr;
    if(pvpRocketArenaMode(mode)&&k&&(k->life<=0||weapon!=RIOT_WEAPON||isProtected(victim)))return kr;
    // Reject obsolete firearm/projectile kills after promotion. A single
    // launcher blast may promote its owner once, never skip several stages.
    // A gun-bash is the one exception: it demotes the victim (below) and
    // never advances the attacker, so it cannot substitute for the ladder.
    const bool evolutionMelee=mode==PVP_EVOLUTION&&k&&(weapon==PVP_EVOLUTION_MELEE_WEAPON||weapon==dropkick::WEAPON);   // bash and dropkick both demote, never advance
    if (mode == PVP_EVOLUTION && k && !evolutionMelee && weapon != evolutionWeapon(k->evolutionStage)) return kr;
    if (evolutionMelee && (!k->alive || evolutionWeapon(k->evolutionStage)==W_KATANA)) return kr;
    // Phase 3 weapon identities: Skyfall is Flint-Knock/melee/dropkick only,
    // Evolve! is claw (-2) / dropkick only, Prop Panic props are unarmed
    // (team 0) and the hunter uses ordinary firearms.
    if(k && mode==PVP_SKYFALL && weapon>=0 && weapon!=W_FLINTKNOCK)return kr;
    if(k && mode==PVP_EVOLVE && weapon!=-2 && weapon!=dropkick::WEAPON && weapon!=newmodes::EVOLVE_SLAM_WEAPON)return kr;
    if(k && mode==PVP_PROP && k->team==0)return kr;
    if(k && mode==PVP_CONVOY && k->team==1 && weapon!=-2 && weapon!=dropkick::WEAPON && weapon!=newmodes::EVOLVE_SLAM_WEAPON)return kr;   // ambushers claw, never shoot
    if(k && weapon>=0 && mode!=PVP_DEATH_RACE && mode!=PVP_DERBY && mode!=PVP_JUGGERNAUT && mode!=PVP_EVOLUTION && mode!=PVP_CHRISTMAS && (mode==PVP_WW2?!worldWarCanUseWeapon(weapon,k->team):isWorldWarWeapon(weapon)))return kr;
    const bool killedJuggernaut=mode==PVP_JUGGERNAUT&&victim==juggernautId;
    if(mode==PVP_JUGGERNAUT&&k&&isProtected(victim))return kr;
    const bool evolutionBounty=mode==PVP_EVOLUTION&&k&&k->alive&&evolutionLeader()==victim;
    // A runaway leader still promotes, but momentum healing shrinks so one
    // hot streak cannot keep refilling the health bar it is defending.
    bool evolutionSnowball=false;
    if(mode==PVP_EVOLUTION&&k&&!evolutionMelee) {
        int runnerUp=-1;
        for(const auto& q:pl)if(q.present&&q.id!=k->id)runnerUp=std::max(runnerUp,q.evolutionStage);
        evolutionSnowball=runnerUp>=0&&k->evolutionStage-runnerUp>=PVP_EVOLUTION_SNOWBALL_LEAD;
    }
    kr.valid = true;
    castleRelease(victim);
    v->alive = false; v->health=0; v->deaths++;
    if (v->lifeStart > 0 || t > 0) v->longestLife = std::max(v->longestLife, t - v->lifeStart);   // Phase 4 superlative
    { const float baseDelay = (mode==PVP_JUGGERNAUT||pvpRocketArenaMode(mode)||mode==PVP_SKYFALL||mode==PVP_EVOLVE)?2.f:(rules ? rules->respawnDelay : 2.0f);
      const float mul = partyOn ? p4::clampHandicap(v->handicapRespawn) : 1.f;   // Phase 4 handicap
      v->respawnAt = mode==PVP_CONVOY ? p6::convoyWaveAt(t+2.f,v->team)   // respawn waves
                   : (mode == PVP_SND||mode==PVP_HUNT||mode==PVP_PROP) ? -1.0f : t + baseDelay * mul; }
    v->protectUntil = 0;
    if(pvpRocketArenaMode(mode)){v->respawnRequested=true;if(riotOccupant==victim){riotOccupant=-1;riotProgress=0;}}
    if(mode==PVP_EVOLUTION){v->evolution.combo=0;v->evolution.comboUntil=0;}
    PvpEvent ev; ev.type = PvpEvent::KILL; ev.a = k ? k->id : -1; ev.b = victim; ev.head = head;
    if (!k) {
        kr.suicide = true;
        if (mode == PVP_FFA || mode == PVP_KNIVES || mode == PVP_SKYFALL) { v->score = std::max(0, v->score - 1); kr.killerScore = -1; }
        if (mode == PVP_EVOLUTION) {
            // Suicide, falls and world deaths demote one stage (never below
            // the first gun): dying on purpose cannot deny a bounty hunter
            // their promotion, shed the katana mark, or buy a free reposition.
            // It also never charges comeback help at the new stage.
            v->evolutionStage=std::max(0,v->evolutionStage-1);
            v->score=v->evolutionStage;
            v->evolution.deathsAtStage=0;
        }
    } else if (sameSide(*k,*v)) {
        kr.teamKill = true; k->teamKills++;
    } else {
        kr.credited = true;
        if(mode!=PVP_JUGGERNAUT&&!pvpRocketArenaMode(mode))kr.medals=pvpAwardTeamwork(*this,killer,victim);
        k->kills++;
        // Phase 4 superlative counters + first blood.
        if (firstBloodId < 0) { firstBloodId = killer; k->firstBlood = true; }
        if (weapon == dropkick::WEAPON) k->dropkickKills++;
        else if (weapon == -2 || weapon == PVP_EVOLUTION_MELEE_WEAPON || weapon == W_KATANA) k->meleeKills++;
        if (mode == PVP_DERBY || mode == PVP_DEATH_RACE) k->carDestructions++;
        // Phase 4 (#6): every 2nd Evolution assist promotes one stage (never
        // into/past katana, no heal, demotion counter reset). Stage rides PV.
        if (mode == PVP_EVOLUTION && evoAssistOn) for (const auto& medal : kr.medals) {
            if (medal.kind != PVP_ASSIST) continue;
            if (auto* a = find(medal.player); a && a->present &&
                p4::assistPromotes(a->teamwork.assists, a->evolutionStage, evolutionStageCount())) {
                ++a->evolutionStage; a->score = a->evolutionStage;
                a->evolution.deathsAtStage = 0;
            }
        }
        // Recon drone resupply: a living killer with an empty drone stock earns exactly one new drone.
        if (mode!=PVP_JUGGERNAUT && pvpDronesInMode(mode) && k->alive && k->health > 0 && k->droneCharges <= 0) { k->droneCharges = 1; ++k->droneGrant; kr.droneGranted = true; }
        if (head) k->headshots++;
        if (mode == PVP_TDM || mode == PVP_WW2 || mode == PVP_KNOCKOUT) { teamScore[k->team]++; k->score++; kr.killerScore = 1; }
        else if (mode == PVP_FFA || mode == PVP_KNIVES) { k->score++; kr.killerScore = 1; }
        else if (mode == PVP_JUGGERNAUT) {
            if(killedJuggernaut&&juggernautParticipants()>=2){k->score+=PVP_JUGGERNAUT_KILL_POINTS;kr.killerScore=PVP_JUGGERNAUT_KILL_POINTS;}
        }
        else if(mode==PVP_ROCKET_RIOT) { k->score=k->kills;kr.killerScore=1; }
        else if (mode == PVP_EVOLUTION && evolutionMelee) {
            // Classic gun-game demotion: the victim drops one stage (the
            // finalist loses the katana), the attacker earns no stage, heal,
            // combo or rush for closing to bash range.
            v->evolutionStage=std::max(0,v->evolutionStage-1);
            v->score=v->evolutionStage;
            v->evolution.deathsAtStage=0;
            kr.killerScore=0;
        }
        else if (mode == PVP_EVOLUTION) {
            k->score = k->evolutionStage + 1; kr.killerScore = 1;
            if (k->evolutionStage + 1 < evolutionStageCount()) ++k->evolutionStage;
            v->evolution.deathsAtStage=std::min(PVP_EVOLUTION_COMEBACK_DEATHS,v->evolution.deathsAtStage+1);
            auto& run=k->evolution;run.deathsAtStage=0;
            run.combo=k->alive?(t<run.comboUntil?std::min(evolutionStageCount(),run.combo+1):1):0;
            run.comboUntil=run.combo?t+PVP_EVOLUTION_COMBO_SECONDS:0;
            ++run.event;run.eventAt=t;
            run.flags=(evolutionBounty?PVP_EVO_BOUNTY:0)|(k->evolutionStage==evolutionStageCount()-1?PVP_EVO_FINAL:0);
            const float before=k->health;
            if(k->alive&&k->health>0)k->health=std::min(100.f,k->health+(evolutionBounty?50.f:evolutionSnowball?10.f:25.f));
            run.heal=std::max(0.f,k->health-before);
        }
        else if (mode == PVP_SKYFALL) { k->score++; k->objective++; kr.killerScore = 1; }
        else if (mode == PVP_LOOT || mode == PVP_DERBY || mode == PVP_BLACKBOX || mode == PVP_CONVOY) { kr.killerScore = 0; }  // objective scores, kills do not
        else if (mode == PVP_PROP) { k->score += 10; k->objective++; kr.killerScore = 10; }
        else if (mode == PVP_EVOLVE) { kr.killerScore = 1; }   // stage/score set in nmOnKill
        else { k->score += 10; kr.killerScore = 10; }          // domination / KC / HP / S&D: kills only feed the player's own score
    }
    v->teamwork.lastKiller=kr.credited?killer:0;
    v->teamwork.incoming.clear();
    nmOnKill(kr.credited ? killer : -1, victim, weapon, kr.credited);
    p6OnKill(kr.credited ? killer : -1, victim);
    // Streaks run in LOOT RUN only among the Phase 3 modes; the others have
    // fixed kits / vehicles / disguises.
    if (!pvpRocketArenaMode(mode)&&mode!=PVP_SKYFALL&&mode!=PVP_PROP&&mode!=PVP_DERBY&&mode!=PVP_EVOLVE&&mode!=PVP_CONVOY&&(kr.suicide || kr.teamKill || kr.credited)) ms.onKill(*this, kr.credited ? killer : -1, victim, weapon != AIR_WEAPON && weapon != GUNSHIP_WEAPON);
    events.push_back(ev);
    if(killedJuggernaut)juggernautAssign(kr.credited?killer:-1);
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
                if (PvpPlayer* p = find(nearest[0])) { p->objective++; p->score += 100; ms.addPoints(*this, p->id, 150); }
            } else if (s.progress <= -1.0f && s.owner != 1) {
                s.owner = 1;
                PvpEvent e; e.type = PvpEvent::CAPTURE; e.a = (int)i; e.b = 1; events.push_back(e);
                if (PvpPlayer* p = find(nearest[1])) { p->objective++; p->score += 100; ms.addPoints(*this, p->id, 150); }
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
int PvpMatch::knockoutParticipants(int team) const {
    int n=0;for(const auto& p:pl)if(p.present&&p.connected&&p.life>0&&p.team==team)++n;return n;
}
void PvpMatch::knockoutTick(float dt) {
    if(mode!=PVP_KNOCKOUT)return;
    riotWaiting=knockoutParticipants(0)==0||knockoutParticipants(1)==0;
    riotZone=0;riotOccupant=-1;riotContested=false;riotProgress=0;riotZoneLeft=0;
    if(!riotWaiting&&!infiniteWarmup)timeLeft=std::max(0.f,timeLeft-dt);
}
bool PvpMatch::knockoutGoal(int team,int scorer) {
    if(!active||over||mode!=PVP_KNOCKOUT||team<0||team>1||!knockoutParticipants(0)||!knockoutParticipants(1))return false;
    teamScore[team]+=5;
    if(auto* p=find(scorer))if(p->present&&p->team==team){p->score+=5;p->objective++;}
    checkEnd();return true;
}
void PvpMatch::checkEnd() {
    if (!active || over || !rules || infiniteWarmup) return;
    if(mode==PVP_HUNT||mode==PVP_PROP||mode==PVP_TRAIN||mode==PVP_CHRISTMAS||mode==PVP_DEATH_RACE||mode==PVP_HVT||mode==PVP_CONVOY)return;   // Convoy finish is p6Tick (deliver/destroy/clock)   // Hunt/Prop and Death Race own their finish; Derby uses the generic team limit below
    if(mode==PVP_KNOCKOUT) {
        if(!knockoutParticipants(0)||!knockoutParticipants(1)||timeLeft>0)return;
        if(teamScore[0]==teamScore[1]){riotOvertime=true;return;}
        over=true;winnerTeam=teamScore[0]>teamScore[1]?0:1;winnerPlayer=-1;
        PvpEvent e;e.type=PvpEvent::END;e.a=winnerTeam;e.b=-1;events.push_back(e);return;
    }
    if(mode==PVP_ROCKET_RIOT) {
        if(riotParticipants()<2)return;
        const PvpPlayer* best=nullptr;bool tied=false;
        for(const auto& p:pl)if(p.present&&p.connected&&p.life>0) {
            if(!best||p.kills>best->kills){best=&p;tied=false;}
            else if(p.kills==best->kills)tied=true;
        }
        // The entire five-minute round remains playable even after a large
        // kill streak. Only kills decide the winner, never legacy zone points,
        // deaths, player IDs or an arbitrary score target.
        const bool timeout=rules->timeLimit[mode]>0&&timeLeft<=0;
        if(timeout&&tied)riotOvertime=true;
        if(timeout&&best&&!tied) {
            over=true;winnerPlayer=best->id;winnerTeam=-1;
            PvpEvent e;e.type=PvpEvent::END;e.a=-1;e.b=winnerPlayer;events.push_back(e);
        }
        return;
    }
    int limit = mode == PVP_JUGGERNAUT ? 0 : mode == PVP_EVOLUTION ? evolutionStageCount() : mode == PVP_CASTEL ? 1 : rules->scoreLimit[mode];
    bool end = false;
    if (pvpIndividualMode(mode)) {
        int best = -1, bs = -1000000;
        for (auto& p : pl) if (p.present && p.score > bs) { bs = p.score; best = p.id; }
        if (limit > 0 && bs >= limit) { end = true; winnerPlayer = best; }
    } else if (limit > 0 && (teamScore[0] >= limit || teamScore[1] >= limit)) {
        end = true;
        winnerTeam = teamScore[0] == teamScore[1] ? -1 : (teamScore[0] > teamScore[1] ? 0 : 1);
    }
    if (!end && mode != PVP_EVOLUTION && mode != PVP_CASTEL && rules->timeLimit[mode] > 0 && timeLeft <= 0) {
        end = true;
        if (mode == PVP_JUGGERNAUT) {
            const PvpPlayer* best=nullptr;bool tie=false;
            for(const auto& p:pl)if(p.present) {
                if(!best||p.score>best->score){best=&p;tie=false;}
                else if(p.score==best->score)tie=true;
            }
            winnerPlayer=best&&!tie?best->id:-1;
        } else if (pvpIndividualMode(mode)) {   // FFA / Knives / Skyfall / Loot / Evolve timeout: score, kills, fewer deaths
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
void PvpMatch::forceEnd() {
    if (!active || over) return;
    if (mode == PVP_INFECTION) { infectionFinish(infectionCount(INFECTION_SURVIVOR) ? INFECTION_SURVIVOR : INFECTION_INFECTED); return; }
    if (pvpIndividualMode(mode)) {
        const PvpPlayer* best = nullptr; bool tie = false;
        for (auto& p : pl) {
            if (!p.present) continue;
            if (!best || p.score > best->score) { best = &p; tie = false; }
            else if (p.score == best->score) tie = true;
        }
        winnerPlayer = (best && !tie) ? best->id : -1;
    } else {
        winnerTeam = teamScore[0] == teamScore[1] ? -1 : (teamScore[0] > teamScore[1] ? 0 : 1);
    }
    over = true;
    PvpEvent e; e.type = PvpEvent::END; e.a = winnerTeam; e.b = winnerPlayer; events.push_back(e);
}
std::vector<PvpSpawn> PvpMatch::infectionEntrances(int id, const PvpLosFn& los) const {
    if (!rules || !los) return {};
    const float eye = rules->eyeHeight;
    std::vector<std::pair<float,PvpSpawn>> covered;
    for (const auto& spawn : rules->team[INFECTION_INFECTED]) {
        float nearest = 60.f;
        bool safe = true;
        for (const auto& q : pl) {
            if (!q.present || !q.connected || !q.alive || q.id == id) continue;
            const float distance = length(q.pos-spawn.pos);
            if (distance < 1.4f) { safe = false; break; }
            if (q.team != INFECTION_SURVIVOR) continue;
            nearest = std::min(nearest,distance);
            if (distance < 5.f || los(q.pos+Vec3(0,eye,0),spawn.pos+Vec3(0,eye,0))) {
                safe = false;
                break;
            }
        }
        if (safe) covered.push_back({nearest,spawn});
    }
    std::stable_sort(covered.begin(),covered.end(),[](const auto& a,const auto& b){return a.first>b.first;});
    std::vector<PvpSpawn> entrances;
    for (const auto& candidate : covered) {
        if (entrances.empty() || length2(entrances.front().pos-candidate.second.pos)>12.f*12.f)
            entrances.push_back(candidate.second);
        if (entrances.size() == 2) break;
    }
    return entrances;
}

PvpRespawn PvpMatch::spawnNow(int id, const PvpLosFn& los) {
    PvpRespawn out; out.id = id;
    PvpPlayer* p = find(id);
    if (!p || !rules || (mode == PVP_INFECTION && over)) return out;
    if (mode == PVP_INFECTION && infection.phase == INFECTION_ACTIVE && p->team == INFECTION_INFECTED &&
        !p->alive && p->respawnAt < 0) {
        if (over || p->life != 0 || p->infection.respawnsUsed >= infection.respawnLimit) return out;
        ++p->infection.respawnsUsed;
        ++infection.ticketsUsed;
        p->respawnAt = t;
    }
    std::vector<Vec3> enemies, friends;
    for (auto& q : pl) {
        if (!q.present || !q.alive || q.id == id || (mode == PVP_INFECTION && !q.connected)) continue;
        if (sameSide(*p, q)) friends.push_back(q.pos); else enemies.push_back(q.pos);
    }
    int h = pvpIndividualMode(mode) ? 2 : (p->team ? 1 : 0);
    if (mode == PVP_INFECTION && p->infection.reinforcement) {
        const auto entrances = infectionEntrances(id,los);
        if (!entrances.empty()) {
            const int entrance = p->infection.entrance == 2 && entrances.size() == 2 ? 1 : 0;
            out.spawn.index = entrance;
            out.spawn.spawn = entrances[entrance];
            out.spawn.safe = true;
        }
    }
    // Corpse nest: a zombie that has not picked an entrance climbs out of it,
    // unless a survivor is standing on top of it.
    if (mode == PVP_INFECTION && p->team == INFECTION_INFECTED && p->infection.reinforcement &&
        p->infection.entrance == 0 && infection.powers.nestUses > 0 && infection.powers.on(IPW_NEST) &&
        std::none_of(enemies.begin(), enemies.end(), [this](const Vec3& e) {
            return length2(e - infection.powers.nest) < INFECTION_NEST_SPAWN_CLEARANCE*INFECTION_NEST_SPAWN_CLEARANCE; })) {
        --infection.powers.nestUses;
        out.spawn.index = 0;
        out.spawn.spawn.pos = infection.powers.nest;
        out.spawn.safe = true;
    }
    if (out.spawn.index < 0) out.spawn = pvpPickSpawn(*rules, mode, p->team, enemies, friends, los, hist[h]);
    // SKYFALL: pull the respawn ring inside the current shrink ring so a
    // late respawn is never a guaranteed ring-out (host grant + bot body
    // both read this spawn).
    if (mode == PVP_SKYFALL && out.spawn.index >= 0)
        out.spawn.spawn.pos = newmodes::skyClampSpawn(out.spawn.spawn.pos, p5.skyRadius);
    // CONVOY: forward respawns near the truck. The route is ~1.1 km;
    // respawning at the start depot would strand escorts minutes
    // behind it. Escorts rejoin behind the truck (road shoulder,
    // clear of props), ambushers re-enter ahead of it outside the
    // 7 m contest ring once it is rolling (authored ambush spawns
    // cover the opening).
    if (mode == PVP_CONVOY && out.spawn.index >= 0) {
        const Vec3 fwd(-std::sin(p6.truckYaw), 0, -std::cos(p6.truckYaw));
        const Vec3 side(std::cos(p6.truckYaw), 0, -std::sin(p6.truckYaw));
        const float lat = (id % 2) ? 1.f : -1.f;
        if (p->team == 0) {
            out.spawn.spawn.pos = p6.truckPos - fwd * 9.f + side * (lat * 5.f);
            out.spawn.spawn.yaw = p6.truckYaw;
        } else if (p6.truckProg > .02f) {
            out.spawn.spawn.pos = p6.truckPos + fwd * 24.f + side * (lat * 8.5f);
            out.spawn.spawn.yaw = p6.truckYaw + PI;
        }
        out.spawn.spawn.pos.y = p6.truckPos.y;
    }
    if ((mode==PVP_CASTEL||mode==PVP_TRAIN||mode==PVP_KNOCKOUT||mode==PVP_INFECTION) && out.spawn.index<0) { p->alive=false; p->respawnAt=t+1; return out; }
    castleRelease(id);
    p->alive = true; p->respawnAt = -1;
    p->teamwork.incoming.clear();
    ++p->life; ++p->vitalSeq; p->health=100; p->armor=0; p->lastDamage=99;
    if (mode == PVP_INFECTION) {
        p->infection.kind = p->infection.selected;
        if(p->infection.kind==INFECTION_SCREAMER&&infectionScreamerLocked())p->infection.kind=INFECTION_RUNNER;
        p->infection.nextSpit = 0;
        p->infection.spitAt = -10;
        p->infection.spitRequest=0;p->infection.spitResult=IP_READY;p->infection.spitHitSerial=0;
        p->infection.teleportUsed = 0;
        p->infection.teleportRequest=0;p->infection.teleportResult=IT_READY;
        p->infection.mind.until=0; // Cooldown survives respawn and class changes.
        p->infection.grapple.until=0; // Keep the cue and cooldown history; life stamps invalidate old tethers.
        p->infection.grapple.clinging=p->infection.grapple.armored=false;p->infection.ambushUntil=0;
        p->infection.redeploy = false;
        p->infection.screamUsed = 0; // Historical cue remains for reliable audio/reveal across respawns.
        p->health = infectionHealth(id);
        p->infection.nextStrike = 0;
        p->infection.stalker={};p->infection.shape={};p->infection.camping=false;
        p->infection.stunUntil=0;p->infection.uvOn=false;
        p->infection.reinforcement = false;
        p->infection.entrance = 0;
    }
    if(mode==PVP_EVOLUTION){p->evolution.combo=0;p->evolution.comboUntil=0;}
    p->lifeStart = t;
    if (partyOn && mode != PVP_INFECTION) {
        const bool special = mode==PVP_JUGGERNAUT||mode==PVP_SKYFALL||mode==PVP_EVOLVE||mode==PVP_HUNT||mode==PVP_PROP||mode==PVP_DEATH_RACE||mode==PVP_DERBY||mode==PVP_CHRISTMAS;
        p->health *= p4::handicapForMode({p->handicapHp,1,1}, special).hp;
    }
    if(mode==PVP_SKYFALL)p->health=newmodes::SKY_HEALTH * (partyOn ? p4::handicapForMode({p->handicapHp,1,1}, true).hp : 1.f);
    if(mode==PVP_EVOLVE){p->infection.kind=newmodes::evolveKind(p->evolutionStage);p->health=newmodes::evolveHealth(p->evolutionStage);p->score=p->evolutionStage;}
    if(mode==PVP_CONVOY&&p->team==1){p->infection.kind=p6::convoyClass(p->infection.selected,p->id);p->health=infectionClassDef(p->infection.kind).health;}
    p->droneCharges=PVP_DRONE_CHARGES;p->droneRequest=p->droneAcceptedRequest=p->droneGrant=0;p->droneLife=0;p->droneUntil=0;p->droneTargets.clear();
    // Evolution respawns that could not find a safe candidate (every spawn in
    // enemy sight or inside the danger radius) get one extra protected second
    // to break contact; dealing damage still ends protection immediately.
    p->protectUntil = t + ((mode==PVP_EVOLUTION&&!out.spawn.safe)
        ?std::max(rules->protectTime,3.f):rules->protectTime);
    if (out.spawn.index >= 0) p->pos = out.spawn.spawn.pos;
    PvpEvent e; e.type = PvpEvent::RESPAWN; e.a = id; events.push_back(e);
    return out;
}
std::vector<PvpRespawn> PvpMatch::tick(float dt, const PvpLosFn& los) {
    std::vector<PvpRespawn> out;
    if (!active || over || !rules) return out;
    if(mode==PVP_HUNT||mode==PVP_PROP||mode==PVP_CHRISTMAS||mode==PVP_HVT)return out; // HVT/Christmas/Hunt/Prop own their phase clock and never schedule respawns through the generic tick.
    if(!std::isfinite(dt)||dt<0)return out;
    if (mode == PVP_INFECTION) return infectionTick(dt, los);
    const bool relayClock=mode==PVP_JUGGERNAUT&&juggernautParticipants()>=2;
    const float relayElapsed=relayClock?(infiniteWarmup?dt:std::min(dt,timeLeft)):0;
    // Cap scoring at the exact round boundary, including a long final frame.
    if(mode==PVP_JUGGERNAUT) { t+=relayElapsed;juggernautTick(relayElapsed);t+=dt-relayElapsed; }
    else { t += dt;if(mode==PVP_ROCKET_RIOT)riotTick(dt,los);else if(mode==PVP_KNOCKOUT)knockoutTick(dt); }
    if(mode==PVP_EVOLUTION)for(auto& p:pl)if(p.evolution.combo&&t>=p.evolution.comboUntil){p.evolution.combo=0;p.evolution.comboUntil=0;}
    if (mode!=PVP_TRAIN && !pvpRocketArenaMode(mode) && !infiniteWarmup && rules->timeLimit[mode] > 0 && (mode!=PVP_JUGGERNAUT||relayClock)) timeLeft = std::max(0.0f, timeLeft - dt);
    tickDomination(dt);
    tickCastel(los);
    nmTick(dt);
    p6Tick(dt);
    std::vector<int> mr = ms.tickMode(*this, dt, los);
    for (int id : mr) { out.push_back(spawnNow(id, los)); if (PvpPlayer* q = find(id)) q->protectUntil = t + rules->sndFreeze; }
    checkEnd();
    if (over) return out;
    for (auto& p : pl)
        if (p.present && !p.alive && p.respawnAt >= 0 && (p.respawnRequested||pvpRocketArenaMode(mode)) && t >= p.respawnAt && mode != PVP_SND) out.push_back(spawnNow(p.id, los));
    if(mode==PVP_JUGGERNAUT&&juggernautId<0)juggernautAssign();
    return out;
}

PvpSummary PvpMatch::summary() const {
    PvpSummary s;
    s.mode = mode; s.winnerTeam = winnerTeam; s.winnerPlayer = winnerPlayer; s.duration = t;
    s.teamScore[0] = teamScore[0]; s.teamScore[1] = teamScore[1];
    // Derby FFA crowns a driver (winnerPlayer, winnerTeam -1); legacy 2v2
    // crowns a team. Without this the FFA summary always read DRAW.
    const bool individual = pvpIndividualMode(mode) || (mode == PVP_DERBY && winnerPlayer >= 0);
    s.draw = over && (individual ? winnerPlayer < 0 : winnerTeam < 0);
    for (auto& p : pl) {
        if (!p.present) continue;
        PvpRow r;
        r.teamwork=p.teamwork;r.teamwork.incoming.clear();
        r.id = p.id; r.team = individual ? -1 : p.team; r.kills = p.kills; r.deaths = p.deaths; r.score = mode==PVP_ROCKET_RIOT?p.kills:p.score;
        r.name = p.name; r.infection = p.infection; r.objective = p.objective; r.damage = (int)std::lround(p.damage);
        r.accuracy = p.shots > 0 ? clampInt((int)std::lround(100.0f * p.hits / p.shots), 0, 100) : -1;
        r.headshotPct = p.kills > 0 ? clampInt((int)std::lround(100.0f * p.headshots / p.kills), 0, 100) : -1;
        r.winnerSide = s.draw ? true : (individual ? p.id == winnerPlayer : p.team == winnerTeam);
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
        float pts = r.kills * 100.0f + (r.headshotPct >= 0 ? r.kills * r.headshotPct * 0.25f : 0.0f) + r.damage * 0.5f + r.objective * 150.0f - r.deaths * 30.0f + r.teamwork.bonus;
        if (pts > bestPts) { bestPts = pts; s.mvpId = r.id; }
    }
    if (mode == PVP_INFECTION && !s.rows.empty()) {
        auto rank = [](const PvpRow& r) { return std::make_tuple(r.score, r.infection.infections, std::lround(r.infection.survived*10), r.damage, -r.id); };
        std::sort(s.rows.begin(), s.rows.end(), [&](const auto& a, const auto& b) { return rank(a) > rank(b); });
        s.mvpId = s.rows.front().id;
    }
    for (auto& r : s.rows) r.mvp = r.id == s.mvpId;
    if (!over) s.headline = "MATCH IN PROGRESS";
    else if (s.draw) s.headline = "DRAW";
    else if (mode == PVP_INFECTION) s.headline = winnerTeam == INFECTION_INFECTED ? "INFECTION COMPLETE" : "HUMANITY SURVIVES";
    else if (individual) { const PvpPlayer* w = find(winnerPlayer); s.headline = (w ? w->name : std::string("PLAYER")) + " WINS"; }
    else s.headline = std::string(pvpTeamName(winnerTeam,mode)) + " WINS";
    return s;
}

PvpSnapshot PvpMatch::snapshot() const {
    PvpSnapshot s;
    s.epoch=epoch;
    s.infection = infection;
    s.evolutionSeed=evolutionSeed;
    s.evolutionGunsPerRotation=evolutionGunsPerRotation;
    s.mode = mode; s.over = over; s.winnerTeam = winnerTeam; s.winnerPlayer = winnerPlayer; s.t = t; s.timeLeft = timeLeft;
    s.teamScore[0] = teamScore[0]; s.teamScore[1] = teamScore[1];
    s.castleCarrier[0]=castleCarrier[0]; s.castleCarrier[1]=castleCarrier[1];
    s.juggernautId=juggernautId;s.juggernautEvent=juggernautEvent;s.juggernautHealth=juggernautHealth;
    s.riotZone=riotZone;s.riotEvent=riotEvent;s.riotOccupant=riotOccupant;s.riotContested=riotContested;s.riotOvertime=riotOvertime;s.riotWaiting=riotWaiting;s.riotZoneLeft=riotZoneLeft;s.riotProgress=riotProgress;
    s.nm = nm;
    s.p5 = p5;
    s.p6 = p6; s.p6.events.clear();
    s.p7 = p7;
    s.hvtProgress = (float)hvt.progress;
    s.hvtOutcome = hvt.outcome;
    s.hvtWinner = hvt.winner;
    for (auto& p : pts) { PvpSnapshot::Pt q; q.owner = p.owner; q.progress = p.progress; s.pts.push_back(q); }
    for (auto& p : pl) {
        if (!p.present) continue;
        PvpSnapshot::Pl q;
        q.id = p.id; q.team = p.team; q.kills = p.kills; q.deaths = p.deaths; q.score = mode==PVP_ROCKET_RIOT?p.kills:p.score; q.alive = p.alive;
        q.protect = p.alive ? std::max(0.0f, p.protectUntil - t) : 0.0f;
        q.respawn=p.respawnAt<0?-1:std::max(0.f,p.respawnAt-t); q.life=p.life; q.evolutionStage=p.evolutionStage;
        q.evolution=p.evolution;
        q.infection = p.infection;
        q.connected = p.connected;
        q.damage = (int)std::lround(p.damage);
        q.handicapHp=p.handicapHp; q.handicapDmg=p.handicapDmg; q.handicapRespawn=p.handicapRespawn;
        q.dropkickKills=p.dropkickKills; q.meleeKills=p.meleeKills; q.carDestructions=p.carDestructions;
        q.longestLife=std::max(p.longestLife, p.alive ? t - p.lifeStart : 0.f); q.firstBlood=p.firstBlood;
        s.pl.push_back(q);
    }
    return s;
}
void PvpMatch::apply(const PvpSnapshot& s) {
    const bool sameEvolution=active&&mode==PVP_EVOLUTION&&s.mode==PVP_EVOLUTION&&epoch==s.epoch;
    if(active&&mode==PVP_JUGGERNAUT&&s.mode==PVP_JUGGERNAUT&&epoch==s.epoch&&s.juggernautEvent<juggernautEvent)return;
    if(active&&mode==PVP_ROCKET_RIOT&&s.mode==PVP_ROCKET_RIOT&&epoch==s.epoch&&s.riotEvent<riotEvent)return;
    if(s.mode==PVP_ROCKET_RIOT&&rules&&s.riotZone>=(int)rules->points.size())return;
    // The host selects one ladder per epoch. A client with seed zero has not
    // adopted its first authoritative ladder yet (a spawn grant may arrive
    // first); established rounds never reinterpret earned stages as new guns.
    if(sameEvolution&&evolutionSeed&&(s.evolutionSeed!=evolutionSeed||s.evolutionGunsPerRotation!=evolutionGunsPerRotation))return;
    epoch=s.epoch;
    infection = s.infection;infection.snapshotClock=s.t;
    evolutionSeed=s.evolutionSeed;
    evolutionGunsPerRotation=s.evolutionGunsPerRotation;
    mode = clampInt(s.mode, 0, PVP_COUNT - 1);
    over = s.over; winnerTeam = s.winnerTeam; winnerPlayer = s.winnerPlayer; t = s.t; timeLeft = s.timeLeft;
    teamScore[0] = s.teamScore[0]; teamScore[1] = s.teamScore[1];
    castleCarrier[0]=s.castleCarrier[0]; castleCarrier[1]=s.castleCarrier[1];
    juggernautId=s.juggernautId;juggernautEvent=s.juggernautEvent;juggernautHealth=s.juggernautHealth;
    riotZone=s.riotZone;riotEvent=s.riotEvent;riotOccupant=s.riotOccupant;riotContested=s.riotContested;riotOvertime=s.riotOvertime;riotWaiting=s.riotWaiting;riotZoneLeft=s.riotZoneLeft;riotProgress=s.riotProgress;
    if (newmodes::isNewMode(s.mode)) nm = s.nm;
    p5 = s.p5;
    { std::vector<P6Event> keep=p6.events; p6 = s.p6; p6.events=keep; }
    if (s.mode == PVP_CONVOY) for (auto& q : s.pl) if (q.team == 1) if (auto* p = find(q.id)) p->infection.kind = p6::convoyClass(p->infection.selected, q.id);
    {   // Phase 7: snapshot carries emotes + layout rev/hash; the layout
        // body arrives on the reliable LAY line, so keep the applied body
        // while the revision matches and drop it when the host moves on.
        p7::Layout keep = p7.layout; bool keepApplied = p7.layoutApplied;
        int keepRev = p7.layoutRev; unsigned keepHash = p7.layoutHash;
        p7 = s.p7;
        if (keepApplied && keepRev == p7.layoutRev && keepHash == p7.layoutHash) {
            p7.layout = keep; p7.layoutApplied = true;
        }
    }
    if (s.mode == PVP_HVT) {
        hvt.progress = s.hvtProgress;
        hvt.outcome = s.hvtOutcome;
        hvt.winner = s.hvtWinner;
        hvt.clock = s.t;
        hvt.epoch = s.epoch;
        if (hvt.finished()) { over = true; winnerTeam = hvt.winner; timeLeft = hvt.remaining(); }
    }
    pts.resize(s.pts.size());
    for (size_t i = 0; i < s.pts.size(); i++) { pts[i].owner = s.pts[i].owner; pts[i].progress = s.pts[i].progress; }
    for (auto& q : s.pl) {
        PvpPlayer* p = find(q.id);
        if (!p) { addPlayer(q.id, q.team, "PLAYER"); p = find(q.id); }
        // Spawn/health grants can overtake PV. Never restore a previous life's
        // combo or remove earned comeback assistance. A stage rollback in the
        // same life is stale state; a lower stage on a newer life is a real
        // melee/suicide demotion the host applied before that respawn.
        if(sameEvolution&&(q.life<p->life||q.evolution.event<p->evolution.event||
           (q.evolutionStage<p->evolutionStage&&q.life==p->life)))continue;
        p->team = q.team; p->kills = q.kills; p->deaths = q.deaths; p->score = q.score; p->evolutionStage=q.evolutionStage;
        p->handicapHp=q.handicapHp; p->handicapDmg=q.handicapDmg; p->handicapRespawn=q.handicapRespawn;
        p->dropkickKills=q.dropkickKills; p->meleeKills=q.meleeKills; p->carDestructions=q.carDestructions;
        p->longestLife=q.longestLife; p->firstBlood=q.firstBlood;
        p->evolution=q.evolution;
        if (mode == PVP_INFECTION) { p->infection = q.infection; p->connected = q.connected; p->damage = (float)q.damage; }
        if (mode == PVP_EVOLVE) p->infection.kind = newmodes::evolveKind(p->evolutionStage);
        if(mode==PVP_CASTEL)p->objective=over&&winnerPlayer==p->id?1:0;
        if(mode==PVP_ROCKET_RIOT){p->score=q.kills;p->objective=0;}
        if(mode==PVP_KNOCKOUT)p->objective=std::max(0,(q.score-q.kills)/5);
        if(q.life>p->life) {
            resetPvpLifeVitals(*p);
            p->droneCharges=PVP_DRONE_CHARGES;p->droneRequest=p->droneAcceptedRequest=p->droneGrant=0;
            p->droneLife=0;p->droneUntil=0;p->droneTargets.clear();
        }
        if(q.life>=p->life) { p->alive=q.alive&&(q.life>p->life||p->alive);p->life=q.life; p->respawnAt=q.respawn<0?-1:t+q.respawn; }
        p->protectUntil = t + q.protect;
    }
    for(auto& p:pl) { bool found=false; for(auto& q:s.pl)if(q.id==p.id)found=true; if(!found)p.present=false; }
}

// ---------------------------------------------------------------------------------------------------------------------
// wire format
// ---------------------------------------------------------------------------------------------------------------------
std::string pvpEncodeState(const PvpSnapshot& s) {
    std::ostringstream o;
    o << "PV " << s.epoch << ' ' << s.seq << ' ' << s.mode << ' ' << s.map << ' ' << (s.over ? 1 : 0) << ' ' << s.winnerTeam << ' ' << s.winnerPlayer << ' ' << (int)std::lround(s.t * 10.0f) << ' '
      << (int)std::lround(s.timeLeft * 10.0f) << ' ' << s.teamScore[0] << ' ' << s.teamScore[1] << ' ' << s.pts.size();
    for (auto& p : s.pts) o << ' ' << p.owner << ' ' << (int)std::lround(p.progress * 100.0f);
    o << ' ' << s.pl.size();
    for (auto& p : s.pl) o << ' ' << p.id << ' ' << p.team << ' ' << p.kills << ' ' << p.deaths << ' ' << p.score << ' ' << (p.alive ? 1 : 0) << ' ' << (int)std::lround(p.protect * 10.0f) << ' ' << (int)std::ceil(p.respawn*100.f) << ' ' << p.life << ' ' << p.evolutionStage;
    o << ' ' << s.castleCarrier[0] << ' ' << s.castleCarrier[1];
    if(s.mode==PVP_EVOLUTION) {
        o << " EV " << s.evolutionSeed << ' ' << s.evolutionGunsPerRotation;
        for(const auto& p:s.pl) {
            const auto& e=p.evolution;
            o << ' ' << e.deathsAtStage << ' ' << e.combo << ' ' << e.event << ' ' << e.flags
              << ' ' << (int)std::lround(e.comboUntil*10.f) << ' ' << (int)std::lround(e.eventAt*10.f)
              << ' ' << (int)std::lround(e.heal*10.f);
        }
    }
    if(s.mode==PVP_JUGGERNAUT)o << " JG 1 " << s.juggernautId << ' ' << s.juggernautEvent << ' ' << s.juggernautHealth;
    if(pvpRocketArenaMode(s.mode))o << " RR 1 " << s.riotZone << ' ' << s.riotEvent << ' ' << s.riotOccupant << ' ' << (s.riotContested?1:0) << ' ' << (s.riotOvertime?1:0) << ' ' << (s.riotWaiting?1:0) << ' ' << (int)std::lround(s.riotZoneLeft*1000.f) << ' ' << std::min(999,(int)std::floor(s.riotProgress*1000.f));
    if (s.mode == PVP_INFECTION) infectionEncode(o, s);
    if(newmodes::isNewMode(s.mode))nmEncode(o, s.nm);
    if(s.mode==PVP_HVT)o << " HV 1 " << std::min(99999,(int)std::floor(s.hvtProgress*100000.f)) << ' ' << s.hvtOutcome << ' ' << s.hvtWinner;
    o << " P4 1";   // Phase 4: handicaps (x100) + superlative counters per player
    for (const auto& p : s.pl) o << ' ' << (int)std::lround(p.handicapHp*100) << ' ' << (int)std::lround(p.handicapDmg*100)
        << ' ' << (int)std::lround(p.handicapRespawn*100) << ' ' << p.dropkickKills << ' ' << p.meleeKills
        << ' ' << p.carDestructions << ' ' << (int)std::lround(p.longestLife*10) << ' ' << (p.firstBlood?1:0);
    // Phase 5: skyfall safe-ring radius, prop decoys, live grapple anchors.
    o << " P5 1 " << (int)std::lround(s.p5.skyRadius*10.f) << ' ' << s.p5.decoys.size();
    for (const auto& d : s.p5.decoys)
        o << ' ' << d.kind << ' ' << d.owner << ' ' << (int)std::lround(d.pos.x*10.f)
          << ' ' << (int)std::lround(d.pos.y*10.f) << ' ' << (int)std::lround(d.pos.z*10.f)
          << ' ' << (int)std::lround(d.yaw*100.f);
    o << ' ' << s.p5.grapples.size();
    for (const auto& g : s.p5.grapples)
        o << ' ' << g.id << ' ' << (int)std::lround(g.anchor.x*10.f)
          << ' ' << (int)std::lround(g.anchor.y*10.f) << ' ' << (int)std::lround(g.anchor.z*10.f)
          << ' ' << (int)std::lround(g.until*10.f);
    // Phase 6: case/carrier, truck + escort cars, dynamic event.
    o << " P6 1 " << s.p6.carrier
      << ' ' << (int)std::lround(s.p6.casePos.x*10.f) << ' ' << (int)std::lround(s.p6.casePos.y*10.f) << ' ' << (int)std::lround(s.p6.casePos.z*10.f)
      << ' ' << (int)std::lround(s.p6.truckPos.x*10.f) << ' ' << (int)std::lround(s.p6.truckPos.y*10.f) << ' ' << (int)std::lround(s.p6.truckPos.z*10.f)
      << ' ' << (int)std::lround(s.p6.truckYaw*100.f) << ' ' << (int)std::lround(s.p6.truckHp)
      << ' ' << (int)std::lround(s.p6.truckProg*1000.f) << ' ' << s.p6.checkpoint
      << ' ' << (s.p6.truckMoving?1:0) << ' ' << (s.p6.truckContested?1:0);
    for (int i = 0; i < 2; i++)
        o << ' ' << (int)std::lround(s.p6.cars[i].pos.x*10.f) << ' ' << (int)std::lround(s.p6.cars[i].pos.y*10.f)
          << ' ' << (int)std::lround(s.p6.cars[i].pos.z*10.f) << ' ' << (int)std::lround(s.p6.cars[i].yaw*100.f)
          << ' ' << (int)std::lround(s.p6.cars[i].health);
    o << ' ' << s.p6.evKind << ' ' << s.p6.evIndex << ' ' << s.p6.evSerial
      << ' ' << (int)std::lround(s.p6.evUntil*10.f)
      << ' ' << (int)std::lround(s.p6.evPos.x*10.f) << ' ' << (int)std::lround(s.p6.evPos.y*10.f) << ' ' << (int)std::lround(s.p6.evPos.z*10.f)
      << ' ' << (s.p6.evTaken?1:0);
    // Phase 7: live emotes + shared arena layout revision/hash (body on LAY).
    o << " P7 1 " << s.p7.layoutRev << ' ' << s.p7.layoutHash << ' ' << s.p7.emotes.size();
    for (const auto& e : s.p7.emotes)
        o << ' ' << e.id << ' ' << e.emote << ' ' << (int)std::lround(e.until*10.f);
    return o.str();
}
bool pvpDecodeState(const char* line, PvpSnapshot& out) {
    if (!line || strncmp(line, "PV ", 3) != 0) return false;
    std::istringstream in(line + 3);
    PvpSnapshot s;
    int over, t10, tl10; size_t np, nl;
    if (!(in >> s.epoch >> s.seq >> s.mode >> s.map >> over >> s.winnerTeam >> s.winnerPlayer >> t10 >> tl10 >> s.teamScore[0] >> s.teamScore[1] >> np)) return false;
    if(s.map < -1 || s.map>1024)return false;
    if (s.epoch<0 || s.seq<0 || s.mode < 0 || s.mode >= PVP_COUNT || np > 8 || t10<0 || tl10<0 || over<0 || over>1) return false;
    s.over = over != 0; s.t = t10 / 10.0f; s.timeLeft = tl10 / 10.0f;
    for (size_t i = 0; i < np; i++) { PvpSnapshot::Pt p; int pr; if (!(in >> p.owner >> pr)) return false; p.progress = pr / 100.0f; s.pts.push_back(p); }
    if (!(in >> nl) || nl > (size_t)PVP_MAX_PLAYERS) return false;
    for (size_t i = 0; i < nl; i++) {
        PvpSnapshot::Pl p; int al, pr, rs;
        if (!(in >> p.id >> p.team >> p.kills >> p.deaths >> p.score >> al >> pr >> rs >> p.life >> p.evolutionStage)) return false;
        if(p.id<=0||p.team<0||p.team>1||al<0||al>1||pr<0||rs<-100||p.life<0||p.kills<0||p.deaths<0||p.score<0||!pvpEvolutionValidStage(p.evolutionStage))return false;
        for(auto& q:s.pl)if(q.id==p.id)return false;
        p.respawn=rs<0?-1:rs/100.f;
        p.alive = al != 0; p.protect = pr / 10.0f;
        s.pl.push_back(p);
    }
    if (!(in>>s.castleCarrier[0]>>s.castleCarrier[1])) return false;
    for(int flag=0;flag<2;flag++) {
        int id=s.castleCarrier[flag];
        if(id==-1)continue;
        if(s.mode!=PVP_CASTEL || id<=0)return false;
        const auto it=std::find_if(s.pl.begin(),s.pl.end(),[&](const PvpSnapshot::Pl& p){return p.id==id;});
        if(it==s.pl.end() || !it->alive || it->team==flag || it->life<=0)return false;
    }
    if(s.mode==PVP_EVOLUTION) {
        std::string extension;unsigned long long seed=0;
        if(!(in>>extension>>seed>>s.evolutionGunsPerRotation)||extension!="EV"||seed==0||seed>0x7fffffffu)return false;
        if(s.evolutionGunsPerRotation!=10&&s.evolutionGunsPerRotation!=20&&s.evolutionGunsPerRotation!=30&&s.evolutionGunsPerRotation!=40)return false;
        for(const auto& p:s.pl)if(p.evolutionStage>=pvpEvolutionStageCount(s.evolutionGunsPerRotation)||p.score>pvpEvolutionStageCount(s.evolutionGunsPerRotation))return false;
        s.evolutionSeed=(unsigned)seed;
        for(auto& p:s.pl) {
            auto& e=p.evolution;int until10,at10,heal10;
            if(!(in>>e.deathsAtStage>>e.combo>>e.event>>e.flags>>until10>>at10>>heal10))return false;
            if(e.deathsAtStage<0||e.deathsAtStage>PVP_EVOLUTION_COMEBACK_DEATHS||e.combo<0||e.combo>pvpEvolutionStageCount(s.evolutionGunsPerRotation)||
               e.event<0||e.event>pvpEvolutionStageCount(s.evolutionGunsPerRotation)||e.combo>e.event||e.flags<0||e.flags>(PVP_EVO_BOUNTY|PVP_EVO_FINAL)||
               until10<0||at10<0||(long long)at10>(long long)t10+1||heal10<0||heal10>500)return false;
            if((e.combo==0&&until10!=0)||(e.combo>0&&((long long)until10<(long long)t10-1||(long long)until10>(long long)t10+101)))return false;
            if(!e.event&&(e.flags||at10||heal10))return false;
            e.comboUntil=until10/10.f;e.eventAt=at10/10.f;e.heal=heal10/10.f;
        }
    }
    if(s.mode==PVP_JUGGERNAUT) {
        std::string extension;int version=0;
        if(std::strlen(line)>=1000||!(in>>extension>>version>>s.juggernautId>>s.juggernautEvent>>s.juggernautHealth)||extension!="JG"||version!=1)return false;
        if(s.juggernautId==0||s.juggernautId< -1||s.juggernautEvent<0||s.juggernautEvent>1000000||
           s.juggernautHealth<600||s.juggernautHealth>PVP_JUGGERNAUT_MAX_HEALTH||(s.juggernautHealth-600)%200)return false;
        if(s.winnerTeam!=-1||s.winnerPlayer< -1||s.winnerPlayer==0||s.winnerPlayer>1000000||s.teamScore[0]||s.teamScore[1]||!s.pts.empty()||(!s.over&&s.winnerPlayer!=-1))return false;
        int owners=0,participants=0;
        for(const auto& p:s.pl) {
            if(p.id>1000000||p.kills>100000||p.deaths>100000||p.score>1000000||p.life>100000||p.protect>60||p.respawn>60||p.evolutionStage)return false;
            if(p.life>0)++participants;
            if(p.id==s.juggernautId){if(!p.alive||p.life<=0||p.team!=1)return false;++owners;}
            else if(p.team!=0)return false;
        }
        if(s.juggernautId>0&&(owners!=1||(!s.over&&participants<2)||s.juggernautEvent==0))return false;
    }
    if(pvpRocketArenaMode(s.mode)) {
        std::string extension;int version=0,contested=0,overtime=0,waiting=0,left=0,progress=0;
        if(std::strlen(line)>=1000||!(in>>extension>>version>>s.riotZone>>s.riotEvent>>s.riotOccupant>>contested>>overtime>>waiting>>left>>progress)||extension!="RR"||version!=1)return false;
        if(s.riotZone<0||s.riotZone>=8||s.riotEvent<0||s.riotEvent>1000000||s.riotOccupant< -1||s.riotOccupant==0||s.riotOccupant>1000000||
           contested<0||contested>1||overtime<0||overtime>1||waiting<0||waiting>1||left<0||left>300000||progress<0||progress>=1000)return false;
        if(!s.pts.empty()||(overtime&&tl10>0)||(waiting&&contested)||((waiting||contested)&&(s.riotOccupant!=-1||progress))||(s.riotOccupant==-1&&progress))return false;
        if(s.mode==PVP_KNOCKOUT) {
            if(s.winnerPlayer!=-1||s.winnerTeam< -1||s.winnerTeam>1||(!s.over&&s.winnerTeam!=-1)||
               s.teamScore[0]<0||s.teamScore[1]<0||s.teamScore[0]>1000000||s.teamScore[1]>1000000||
               s.riotZone||s.riotOccupant!=-1||contested||left||progress)return false;
        } else if(s.winnerTeam!=-1||s.winnerPlayer< -1||s.winnerPlayer==0||s.winnerPlayer>1000000||s.teamScore[0]||s.teamScore[1]||(!s.over&&s.winnerPlayer!=-1))return false;
        int owners=0,participants=0;
        for(const auto& p:s.pl) {
            if(p.id>1000000||p.kills>100000||p.deaths>100000||p.score>1000000||p.life>100000||p.protect>60||p.respawn>60||p.evolutionStage)return false;
            if(p.life>0)++participants;
            if(p.id==s.riotOccupant){if(!p.alive||p.life<=0||p.protect>0)return false;++owners;}
        }
        if((s.riotOccupant>0&&owners!=1)||(!waiting&&participants<2))return false;
        if(s.mode==PVP_KNOCKOUT) {
            int teams[2]={0,0};for(const auto& p:s.pl)if(p.life>0)++teams[p.team];
            if(!s.over&&!waiting&&(!teams[0]||!teams[1]))return false;
            if(s.over&&(s.winnerTeam<0?s.teamScore[0]!=s.teamScore[1]:s.teamScore[s.winnerTeam]<=s.teamScore[1-s.winnerTeam]))return false;
        }
        s.riotContested=contested!=0;s.riotOvertime=overtime!=0;s.riotWaiting=waiting!=0;s.riotZoneLeft=left/1000.f;s.riotProgress=progress/1000.f;
    }
    if (s.mode == PVP_INFECTION && !infectionDecode(in, s)) return false;
    if (newmodes::isNewMode(s.mode)) {
        if (std::strlen(line) >= 1400) return false;
        std::vector<int> ids;
        for (const auto& p : s.pl) ids.push_back(p.id);
        if (!nmDecode(in, s.mode, s.nm, ids)) return false;
        if (s.mode == PVP_EVOLVE) for (const auto& p : s.pl)
            if (p.evolutionStage >= newmodes::EVOLVE_STAGES || p.score > newmodes::EVOLVE_STAGES) return false;
        if (s.mode == PVP_LOOT) for (const auto& p : s.pl) if (p.score > 1000) return false;
        if (s.mode == PVP_SKYFALL) for (const auto& p : s.pl) if (p.score > 1000) return false;
    }
    if(s.mode==PVP_HVT) {
        std::string extension;int version=0,pr=0;
        if(!(in>>extension>>version>>pr>>s.hvtOutcome>>s.hvtWinner)||extension!="HV"||version!=1)return false;
        if(pr<0||pr>100000||s.hvtOutcome<0||s.hvtOutcome>HVT_ABORTED||s.hvtWinner<-1||s.hvtWinner>1)return false;
        if(s.hvtOutcome==HVT_NO_RESULT&&s.hvtWinner!=-1)return false;
        if(s.hvtOutcome!=HVT_NO_RESULT&&s.hvtWinner<0)return false;
        s.hvtProgress=pr/100000.f;
    }
    { std::string ext; int ver=0;
      if(!(in>>ext>>ver)||ext!="P4"||ver!=1)return false;
      for (auto& p : s.pl) { int hp,dmg,rs,ll,fb;
        if(!(in>>hp>>dmg>>rs>>p.dropkickKills>>p.meleeKills>>p.carDestructions>>ll>>fb))return false;
        if(hp<50||hp>200||dmg<50||dmg>200||rs<50||rs>200||p.dropkickKills<0||p.dropkickKills>100000||
           p.meleeKills<0||p.meleeKills>100000||p.carDestructions<0||p.carDestructions>100000||ll<0||ll>1000000||fb<0||fb>1)return false;
        p.handicapHp=hp/100.f; p.handicapDmg=dmg/100.f; p.handicapRespawn=rs/100.f;
        p.longestLife=ll/10.f; p.firstBlood=fb!=0; } }
    { std::string ext; int ver=0, sky10=0; size_t nd=0, ng=0;
      if(!(in>>ext>>ver>>sky10>>nd)||ext!="P5"||ver!=1)return false;
      if(sky10<0||sky10>200||nd>16)return false;
      s.p5.skyRadius=sky10/10.f;
      for(size_t i=0;i<nd;i++){ P5Decoy d; int x,y,z,yaw100;
        if(!(in>>d.kind>>d.owner>>x>>y>>z>>yaw100))return false;
        if(d.kind<-1||d.kind>64||d.owner<0||d.owner>1000000||std::abs(x)>2000||std::abs(y)>1000||std::abs(z)>2000||std::abs(yaw100)>400)return false;
        d.pos=Vec3(x/10.f,y/10.f,z/10.f); d.yaw=yaw100/100.f; s.p5.decoys.push_back(d); }
      if(!(in>>ng)||ng>16)return false;
      for(size_t i=0;i<ng;i++){ P5Grapple g; int x,y,z,until10;
        if(!(in>>g.id>>x>>y>>z>>until10))return false;
        if(g.id<=0||g.id>1000000||std::abs(x)>2000||std::abs(y)>1000||std::abs(z)>2000||until10<0||until10>36000)return false;
        g.anchor=Vec3(x/10.f,y/10.f,z/10.f); g.until=until10/10.f; s.p5.grapples.push_back(g); } }
    { std::string ext; int ver=0;
      if(!(in>>ext>>ver)||ext!="P6"||ver!=1)return false;
      int cx,cy,cz,tx,ty,tz,tyaw,thp,tprog,moving,contested;
      if(!(in>>s.p6.carrier>>cx>>cy>>cz>>tx>>ty>>tz>>tyaw>>thp>>tprog>>s.p6.checkpoint>>moving>>contested))return false;
      if(s.p6.carrier<-1||s.p6.carrier>1000000||std::abs(cx)>3000||std::abs(cy)>1500||std::abs(cz)>3000||
         std::abs(tx)>3000||std::abs(ty)>1500||std::abs(tz)>3000||std::abs(tyaw)>400||thp<0||thp>10000||
         tprog<0||tprog>1000||s.p6.checkpoint<0||s.p6.checkpoint>3||moving<0||moving>1||contested<0||contested>1)return false;
      if(s.p6.carrier>=0&&s.mode!=PVP_BLACKBOX)return false;
      s.p6.casePos=Vec3(cx/10.f,cy/10.f,cz/10.f);
      s.p6.truckPos=Vec3(tx/10.f,ty/10.f,tz/10.f); s.p6.truckYaw=tyaw/100.f;
      s.p6.truckHp=(float)thp; s.p6.truckProg=tprog/1000.f;
      s.p6.truckMoving=moving!=0; s.p6.truckContested=contested!=0;
      for(int i=0;i<2;i++){ int x,y,z,yaw,hp;
        if(!(in>>x>>y>>z>>yaw>>hp))return false;
        if(std::abs(x)>3000||std::abs(y)>1500||std::abs(z)>3000||std::abs(yaw)>400||hp<0||hp>10000)return false;
        s.p6.cars[i].pos=Vec3(x/10.f,y/10.f,z/10.f); s.p6.cars[i].yaw=yaw/100.f; s.p6.cars[i].health=(float)hp; }
      int evUntil10,ex,ey,ez,taken;
      if(!(in>>s.p6.evKind>>s.p6.evIndex>>s.p6.evSerial>>evUntil10>>ex>>ey>>ez>>taken))return false;
      if(s.p6.evKind<0||s.p6.evKind>=p6::EV_COUNT||s.p6.evIndex<0||s.p6.evIndex>1000||s.p6.evSerial<0||s.p6.evSerial>100000||
         evUntil10<0||evUntil10>36000||std::abs(ex)>3000||std::abs(ey)>1500||std::abs(ez)>3000||taken<0||taken>1)return false;
      s.p6.evUntil=evUntil10/10.f; s.p6.evPos=Vec3(ex/10.f,ey/10.f,ez/10.f); s.p6.evTaken=taken!=0; }
    { std::string ext; int ver=0; size_t ne=0;
      if(!(in>>ext>>ver>>s.p7.layoutRev>>s.p7.layoutHash>>ne)||ext!="P7"||ver!=1)return false;
      if(s.p7.layoutRev<0||s.p7.layoutRev>1000000||ne>16)return false;
      for(size_t i=0;i<ne;i++){ P7Emote e; int until10;
        if(!(in>>e.id>>e.emote>>until10))return false;
        if(e.id<=0||e.id>1000000||!p7::emoteValid(e.emote)||until10<0||until10>36000)return false;
        for(const auto& q:s.p7.emotes)if(q.id==e.id)return false;
        e.until=until10/10.f; s.p7.emotes.push_back(e); } }
    std::string extra; if(in>>extra)return false;
    out = s;
    return true;
}
std::string pvpEncodeSpawn(int id, const PvpSpawn& sp, float protect,int epoch,int life) {
    char b[120];
    snprintf(b, sizeof(b), "PS %d %.2f %.2f %.2f %.3f %d %d %d", id, sp.pos.x, sp.pos.y, sp.pos.z, sp.yaw, (int)std::lround(protect * 10.0f),epoch,life);
    return b;
}
bool pvpDecodeSpawn(const char* line, int& id, PvpSpawn& sp, float& protect,int* epoch,int* life) {
    if (!line || strncmp(line, "PS ", 3) != 0) return false;
    int pr=0,ep=0,lf=0; char extra;
    if (sscanf(line, "PS %d %f %f %f %f %d %d %d %c", &id, &sp.pos.x, &sp.pos.y, &sp.pos.z, &sp.yaw, &pr,&ep,&lf,&extra) != 8) return false;
    if(id<=0||ep<0||lf<0||pr<0||pr>600||!std::isfinite(sp.pos.x+sp.pos.y+sp.pos.z+sp.yaw))return false;
    if(epoch)*epoch=ep;if(life)*life=lf;
    protect = pr / 10.0f;
    return true;
}
std::string pvpEncodeKill(int killer, int victim, bool head,int epoch,int event,bool credited,int weapon) {
    char b[96];
    snprintf(b, sizeof(b), "PK %d %d %d %d %d %d %d", killer, victim, head ? 1 : 0,epoch,event,credited?1:0,weapon);
    return b;
}
bool pvpDecodeKill(const char* line, int& killer, int& victim, bool& head,int* epoch,int* event,bool* credited,int* weapon) {
    if(!line || strncmp(line,"PK ",3)!=0)return false;
    std::istringstream in(line+3);std::string extra;
    int h=0,ep=0,ev=0,cr=0,w=-1;
    if(!(in>>killer>>victim>>h>>ep>>ev>>cr>>w) || in>>extra)return false;
    if(victim<=0||ep<0||ev<0||h<0||h>1||cr<0||cr>1||(w<GUNSHIP_WEAPON&&w!=KNIFE_WEAPON&&w!=PVP_FRAG_WEAPON&&w!=PVP_DSHK_WEAPON&&w!=CHRISTMAS_COOKIE_WEAPON&&w!=INFECTION_POISON_WEAPON)||w>=WEAPON_COUNT)return false;
    if(epoch)*epoch=ep;if(event)*event=ev;if(credited)*credited=cr!=0;if(weapon)*weapon=w;
    head = h != 0;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Game glue. Authored PvP maps provide objective rules. Legacy human LAN maps
// use their existing spawn positions without changing solo or co-op rules.
// ---------------------------------------------------------------------------------------------------------------------
int Game::pvpLocalId() const { return net.active() ? net.myId() : 1; }

bool Game::pvpStart(int mode) {
    if (pvpModeRemoved(mode)) { logLine("pvp: refusing removed mode %d", mode); return false; }
    if (!newmodes::enabled(matchApplied, mode)) { logLine("pvp: host disabled mode %d", mode); return false; }   // host toggle OFF removes the mode entirely
    const PvpRules* r = pvpRulesForMap(mapIndex);
    if((mode==PVP_HUNT||mode==PVP_PROP)&&!r){
        const auto* map=huntMapFor(mapIndex);std::string error;if(!map||!huntMapValid(*map,error))return false;
        // Hunt-only manifests do not turn legacy campaign/tower maps into
        // ordinary competitive maps or change their established LAN fallback.
        static std::map<int,PvpRules> authored;PvpRules rules;rules.modeMask=(1u<<PVP_HUNT)|(1u<<PVP_PROP);rules.huntAuthored=true;
        for(const auto& s:map->survivors)rules.team[0].push_back({s.pos,s.yaw});rules.team[1].push_back({map->prison.pos,map->prison.yaw});
        rules.ffa=rules.team[0];rules.fallback=rules.team[0];authored[mapIndex]=rules;r=&authored[mapIndex];
    }
    if(mode==PVP_DEATH_RACE){if(net.active()&&net.peerCount()>4)return false;if(!matchApplied.huntRaceBots){pvpBotCount=0;botRoster.clear();}}   // Phase 4 bot fill
    if(mode==PVP_DERBY&&net.active()&&net.peerCount()>(matchApplied.derbyFfa?8:4))return false;   // N-car FFA grid; bots fill empty cars
    if (mode == PVP_INFECTION) {
        if (!net.active() || net.coop() || !infectionMapSupported(mapIndex)) return false;
        pvpBotCount = 0;
        infectionSupplyEvent = 0;
        botRoster.clear();
        infectionRules = r ? *r : PvpRules();
        infectionRules.modeMask |= 1u << PVP_INFECTION;
        if (!r) for (int i = 0; i < 9; ++i) {
            const PvpSpawn spawn{spawnPoints[i], i%2 ? PI : 0.f};
            infectionRules.team[i%2].push_back(spawn);
            infectionRules.fallback.push_back(spawn);
        }
        // Arenas built for another mode may author no free-for-all or team lists.
        if (infectionRules.ffa.empty()) for (const auto& at : mapDef(mapIndex).ffaSpawns) infectionRules.ffa.push_back({at, 0.f});
        if (infectionRules.ffa.empty()) for (const auto& at : spawnPoints) infectionRules.ffa.push_back({at, 0.f});
        if (infectionRules.team[INFECTION_SURVIVOR].empty()) infectionRules.team[INFECTION_SURVIVOR] = infectionRules.ffa;
        if (infectionRules.fallback.empty()) infectionRules.fallback = infectionRules.ffa;
        for (const auto& spawn : infectionRules.ffa) infectionRules.team[INFECTION_INFECTED].push_back(spawn);
        r = &infectionRules;
    }
    // Legacy maps have LAN spawn positions but no objective-mode manifest.
    // Give human matches the same lifecycle without registering PvP rules for
    // later solo/co-op sessions on those maps.
    if(!r&&mode!=PVP_HUNT&&mode!=PVP_PROP&&!pvpRocketArenaMode(mode)&&net.active()&&!net.coop()&&gameMode!=MODE_EXTRACTION) {
        static std::map<int,PvpRules> legacy;
        PvpRules fallback;fallback.modeMask=(1u<<PVP_TDM)|(1u<<PVP_FFA)|(1u<<PVP_EVOLUTION)|(1u<<PVP_KNIVES)|(1u<<PVP_JUGGERNAUT);
        for(int i=0;i<9;i++) {
            PvpSpawn s;s.pos=spawnPoints[i];s.yaw=i%2?3.14159265f:0;
            fallback.ffa.push_back(s);fallback.fallback.push_back(s);
            fallback.team[i%2].push_back(s);
        }
        legacy[mapIndex]=fallback;r=&legacy[mapIndex];
        if(!r->supports(mode))mode=PVP_TDM;
    }
    if (!r || !r->supports(mode)) return false;
    infectionWorldStop();
    pvpm.pl.clear();
    pvpm.evolutionGunsPerRotation=pvpEvolutionGunCount(matchApplied.evolutionGunsPerRotation);
    if(!pvpm.start(*msRulesFor(*r,mode),mode))return false;
    if (infectionOn()) { pvpm.infection.preset = matchApplied.infectionPreset; pvpm.infection.respawnLimit = matchApplied.infectionRespawns; }
    matchChange=MatchChange();
    pvpm.friendlyFire=(mode==PVP_DEATH_RACE||mode==PVP_DERBY||mode==PVP_PROP||mode==PVP_KNOCKOUT||mode==PVP_CHRISTMAS||mode==PVP_INFECTION)?false:matchApplied.friendlyFire;pvpm.infiniteWarmup=matchApplied.infiniteWarmup;pvpm.evoAssistOn=matchApplied.evoAssist;pvpm.partyOn=matchApplied.partyLobby;pvpm.firstBloodId=-1;
    thermalEnabled=false;
    juggernautAppliedEvent=juggernautAppliedEpoch=juggernautSeenEvent=-1;juggernautAnnounce=0;
    rocketRiotReset();knockoutReset();christmasReset();
    // A joining client adopts the host's shuffle in its first PV snapshot.
    // Seed zero is only this uninitialized local state, never a hosted round.
    if(net.active()&&!net.isHost())pvpm.evolutionSeed=0;
    // A reliable Train state may precede the first generic PvP snapshot.
    // Preserve that validated dependency while adopting the new match.
    const std::string pendingTrain=net.active()&&!net.isHost()?trainRt.pending:std::string();
    trainReset();trainRt.pending=pendingTrain;
    hvtReset();
    const auto pendingRace=net.active()&&!net.isHost()?raceRt.pending:std::string();deathRaceReset();raceRt.pending=pendingRace;
    worldWarLife=worldWarEpoch=0;worldWarAppliedTeam=-1;
    pvpGrant = false;
    pvpSpawnResend.clear();pvpSpawnResendT=0;
    pvpLastEnd = false;
    pvpPost=PvpPostMatch();
    pvpMedalSeq=pvpSeenMedal=pvpTeamworkSeq=0;pvpTeamworkSync=0;hfx.pvpMedals=PvpMedalFeedback();
    progMatchBegin();
    static int nextEpoch=0;
    pvpm.epoch=(!net.active()||net.isHost())?++nextEpoch:0;
    pvpAppliedLife=pvpGrantLife=pvpKillSeq=pvpSnapshotSeq=pvpDamageRequest=0;
    pvpSeenSnapshot=-1; pvpSeenKills.clear(); hfx.pvpKill.reset();
    pvpDroneReset();
    evoDogsReset();evoDecoyReset();evolutionChaosReset();evoReplayReset();evoRivalryReset();
    throwReset();grenadesList.clear();
    // A new host epoch is also a new scoreboard. Clients can adopt it without
    // resetGame(), so clear all match-local counters here, including Net caches.
    netKills=netDeaths=kills=headshots=score=0;
    hfx.stats = decltype(hfx.stats)();
    net.resetMatchStats();
    evolutionStageApplied=-1; evolutionPromoteT=0;
    pvpm.addPlayer(pvpLocalId(), net.active() ? net.myTeam() : std::max(0,net.preferredTeam()), playerName);
    pvpm.setStats(pvpLocalId(),hfx.stats.shotsFired,hfx.stats.shotsHit,headshots);
    if (net.active()) {
        for (auto& p : net.players()) {pvpm.addPlayer(p.id, p.team, p.name);pvpm.setStats(p.id,p.shots,p.hits,p.headshots);}
        net.setFfa(pvpIndividualMode(mode));
        net.pvpHealth=true; net.pvpEpoch=pvpm.epoch;
        for(auto& p:net.players()){p.pvpLife=p.ownerLife=0;}
        net.hitGate = [this](int s, int t, float d, bool head, int weapon) {
            if(christmasOn()){christmasRemoteHit(s,t,d,head,weapon);return false;}
            if(deathRaceOn()&&!deathRaceCanFire(s))return false;
            if(rocketArenaOn())return false; // Only host-simulated launcher blasts may issue Riot damage.
            if(worldWarOn()) {
                // Grenade damage enters pvpDamage from the host simulation, never HP.
                if(weapon<0&&weapon!=-2&&weapon!=dropkick::WEAPON&&weapon!=KNIFE_WEAPON)return false;
                const auto* peer=net.findById(s);
                if(weapon>=0&&(!peer||!worldWarCanUseWeapon(weapon,peer->team)))return false;
                // Net validates the at-fire build/damage; the current held gun may already have changed.
            }
            if(pvpEvolutionOn()&&weapon>=0&&weapon<WEAPON_COUNT&&WEAPONS[weapon].kind==2)return false; // launcher damage comes from host-simulated blast only
            const auto* shooter=pvpm.find(s);
            pvpDamage(s,t,d,head,shooter?shooter->pos:Vec3(),weapon);
            if (weapon == W_FLINTKNOCK) {
                // Validated Flint-Knock hit (host or remote shooter): shove the
                // victim along the shot line. Direction/distance come from the
                // host's own replicated bodies, never from the report.
                const auto* victim = pvpm.find(t);
                if (victim && victim->alive && shooter) {
                    const Vec3 to = victim->pos - shooter->pos;
                    flintLaunchVictim(t, flint::enemyKnockback(to, flint::enemyScale(length(to))), shooter->pos);
                }
            }
            if (weapon == dropkick::WEAPON && s != pvpLocalId()) {
                // Validated client kick (net.cpp gate): launch the victim.
                // The host's own kick launches in dropkickStrike instead.
                const auto* victim = pvpm.find(t);
                const auto* peer = net.findById(s);
                if (victim && victim->alive && peer) {
                    const Vec3 fwd(-std::sin(peer->yaw), 0, -std::cos(peer->yaw));
                    const int eff = dropkickEffective();
                    dropkickLaunchVictim(s, t, dropkick::knockback(fwd, dropkick::knockScale(eff)), shooter ? shooter->pos : Vec3());
                }
            }
            return false; // PvP resolves armor, health and kill credit exactly once.
        };
        net.playerPoseGate=[this](int id){return infectionTeleportPoseAllowed(id)&&!infectionMindControlled(id);};
        net.meleeContact=[this](int s,int t,float yaw,float pitch){return meleePlayerContact(s,t,yaw,pitch);};
        net.dropkickGate=[this](int s,int t,float yaw,float pitch){
            return dropkickHostGate(s)&&(t<0||meleePlayerContact(s,t,yaw,pitch,true,dropkick::REACH,dropkick::CONE_DEG));
        };
        net.meleeCover=[this](int shooter,int target) {
            return katanaCover(shooter,target);
        };
        net.killHook=nullptr;
        net.damageAuthority=[this](int id,float d,float x,float z){pvpDamage(-1,id,d,false,Vec3(x,0,z));return true;};
    }
    p4ApplyHandicaps();   // Phase 4 party handicaps carried from postmatch
    if (infectionOn() && net.isHost()) {
        for (const auto& p : pvpm.pl) net.applyPvpTeam(p.id, p.team);
    }
    if (infectionOn()) {
        infectionPlaceSupplies();
        infectionField.rescueEnabled = false; // Infection ends only at conversion or the deadline.
    }
    pvpSyncT = 0;
    logLine("pvp: %s on %s (limit %d, time %.0fs)", PVP_MODE_NAMES[mode], mapDisplayName((int)mapIndex), mode==PVP_EVOLUTION?pvpm.evolutionStageCount():r->scoreLimit[mode], r->timeLimit[mode]);
    if(mode==PVP_HUNT||mode==PVP_PROP){huntReset();if(!huntStart()){pvpm.active=false;return false;}}
    else if(mode==PVP_CHRISTMAS)christmasUpdate(0);
    else if(!net.active()||net.isHost())pvpSpawnLocal();
    if(rocketArenaOn())rocketRiotLoadout();
    return true;
}
void Game::pvpStop() {
    postLoadoutsDrop();
    audio.stopClip(); infectionVoiceUntil=0;   // a long breath must not follow into the menu
    infectionWorldStop();
    rocketRiotReset();knockoutReset();christmasReset();
    trainReset();deathRaceReset();
    hvtReset();
    huntWorldStop();
    huntNetReset();
    net.meleeCover=nullptr;net.meleeContact=nullptr;net.dropkickGate=nullptr;net.playerPoseGate=nullptr;
    enemies.erase(std::remove_if(enemies.begin(),enemies.end(),[](const Enemy& e){return e.pvpBotId!=0;}),enemies.end());
    pvpBotWeapons.clear();
    pvpm.active = false;
    air=AirSupport();airEffectsReset();
    worldWarLoadout();
    pvpPost=PvpPostMatch();matchChange=MatchChange();hfx.pvpMedals=PvpMedalFeedback();
    net.hitGate = nullptr;
    net.killHook = nullptr;
    net.setFfa(false);
    net.pvpHealth=false;net.pvpEpoch=0;net.damageAuthority=nullptr;
    net.evPvp.clear();
    pvpGrant=false;pvpAppliedLife=pvpGrantLife=0;hfx.pvpKill.reset();
    pvpSpawnResend.clear();pvpSpawnResendT=0;
    pvpDroneReset();
    evoDogsReset();evoDecoyReset();evolutionChaosReset();evoReplayReset();evoRivalryReset();
}
void Game::pvpHandleKill(int killer, int victim, bool head, int weapon) {
    if (!pvpm.active) return;
    if(christmasOn()&&!christmas.fatal(victim,killer))return;
    const auto* before = infectionOn() ? pvpm.find(victim) : nullptr;
    const bool converted = before && before->team == INFECTION_SURVIVOR;
    PvpKillResult kr = pvpm.kill(killer, victim, head, weapon);
    if (!kr.valid) return;
    const bool botVictim=std::any_of(botRoster.begin(),botRoster.end(),[&](const auto& bot){return bot.id==victim;});
    if (converted && !pvpm.over) infectionWorldConverted(victim,before->pos);
    if(!botVictim&&pvpm.mode!=PVP_SND&&!huntOn()&&!hvtOn()&&!juggernautOn()&&!rocketArenaOn()&&!infectionOn()&&!deathRaceOn())if(auto* victimState=pvpm.find(victim))victimState->respawnRequested=false;
    if(juggernautOn())juggernautUpdate(0);
    pvpTeamworkMedals(kr.medals);
    if(kr.droneGranted)pvpDroneResupplied(killer);
    const PvpPlayer* k = pvpm.find(killer); const PvpPlayer* v = pvpm.find(victim);
    if (infectionOn() && v) { net.applyPvpTeam(victim, v->team); pvpSyncT = 0; }
    // Match rules grant Evolution momentum once, before this authoritative
    // health message. Replayed kill packets never enter the reward path.
    if(pvpEvolutionOn()&&kr.credited&&k&&k->alive&&k->health>0)pvpSyncVitals(killer,false);
    // VAMPIRE mutator: +35 on a credited kill, capped (Juggernaut role never
    // heals past 100; sealed modes never allow the mutator at all).
    if(kr.credited&&k&&k->alive&&k->health>0&&mutatorOn(mutators::VAMPIRE)){
        if(auto* kh=pvpm.find(killer)){
            const float heal=mutators::healOnKill(matchApplied,pvpm.mode,kh->health,pvpMaxHealth(killer));
            if(heal>0){kh->health+=heal;pvpSyncVitals(killer,false);}
        }
    }
    int me = pvpLocalId();
    const int event=++pvpKillSeq;
    if(kr.credited){evoRivalryOnKill(killer,victim,event);evoReplayOnKill(killer,victim,weapon,event);}
    pvpFeedKill(k ? k->name : std::string("WORLD"), v ? v->name : std::string("PLAYER"), k ? k->team : -1, v ? v->team : -1, head, killer == me && kr.credited, victim == me);
    if(!hfx.killFeed.empty())hfx.killFeed.front().weapon=killMethodLabel(weapon);
    hudFxPvpKill(event,v?v->name:"PLAYER",head,killer==me&&kr.credited);
    // PvP's -1 means non-weapon damage; progKill's -1 means the held weapon.
    if (killer == me && kr.credited) progKill(head, true, weapon==dropkick::WEAPON?weapon:(weapon<0?-2:weapon));
    if(victim==me)pvpGrant=false;
    if(auto* np=net.findById(victim)){np->health=0;np->alive=false;np->deaths=v?v->deaths:np->deaths;}
    if(auto* np=net.findById(killer))if(k)np->kills=k->kills;
    pvpSyncT=0;
    if (net.isHost()) { net.sendPvp(pvpEncodeKill(killer, victim, head,pvpm.epoch,event,kr.credited,weapon), true); if(!huntOn()&&!infectionOn()&&!evoReplayActive())progKillcamOnKill(killer, victim); }
    if (kr.credited) p5NoteKill(killer, victim, head, weapon);   // Phase 5 POTM moment
}
void Game::pvpFeedKill(const std::string& killer, const std::string& victim, int kTeam, int vTeam, bool head, bool byYou, bool victimYou) {
    if (byYou && !pvpEvolutionOn()&&!huntOn()&&!juggernautOn()&&!rocketArenaOn()) modesScavenge();
    addKillFeed(killer, victimYou ? std::string("YOU") : victim, "", head, byYou, victimYou);
    if (!hfx.killFeed.empty() && pvpm.teamMode()) { hfx.killFeed.front().kTeam = kTeam; hfx.killFeed.front().vTeam = vTeam; }
}
void Game::pvpSpawnLocal() {
    if(huntOn()||christmasOn()||hvtOn())return;
    const PvpPlayer* p = pvpm.find(pvpLocalId());
    if (!p || !pvpm.rules) return;
    PvpRespawn rs = pvpm.spawnNow(pvpLocalId(), [this](const Vec3& a, const Vec3& b) { return lineOfSight(a, b); });
    if (rs.spawn.index >= 0) { pvpSpawn = rs.spawn.spawn; pvpGrant = true; pvpGrantLife=pvpm.find(pvpLocalId())->life; }
    respawnPlayer();
}
void Game::pvpApplyLocalSpawn() {
    if (!pvpm.active || !pvpGrant) return;
    pvpGrant = false;
    pvpAppliedLife=pvpGrantLife;
    msPendingLocalRespawn=false;
    sentryCharges=SENTRY_GADGET_CHARGES;
    refillGadgetCharges();
    knifeRefill();
    pvpDroneCharges=PVP_DRONE_CHARGES;pvpDroneRequest=pvpDronePending=0;pvpDroneLaunchT=pvpDroneScanUntil=pvpDroneExposedUntil=0;pvpDroneExposedBy.clear();
    if(auto* p=pvpm.find(pvpLocalId())){p->droneCharges=PVP_DRONE_CHARGES;p->droneRequest=p->droneAcceptedRequest=p->droneGrant=0;p->droneUntil=0;p->droneTargets.clear();}
    if(auto* p=pvpm.find(pvpLocalId())) {if(pvpAppliedLife>p->life)resetPvpLifeVitals(*p);p->life=pvpAppliedLife;p->alive=true;p->respawnAt=-1;spawnShield=std::max(0.f,p->protectUntil-pvpm.t);}
    if(auto* p=net.findById(pvpLocalId())){p->pvpLife=pvpAppliedLife;p->ownerLife=pvpAppliedLife;p->alive=true;p->health=100;}
    player.pos = pvpSpawn.pos;
    player.yaw = pvpSpawn.yaw;
    player.pitch = 0;
}
bool Game::pvpLocalMayRespawn() const {
    if(!pvpm.active)return true;
    return !pvpm.over&&pvpGrant&&pvpGrantLife>pvpAppliedLife&&
        (state!=ST_DEAD||pvpAppliedLife==0||pvpm.mode==PVP_SND||huntOn()||hvtOn()||christmasOn()||infectionOn()||player.deathTimer+.0001f>=((juggernautOn()||rocketArenaOn()||deathRaceOn())?2.f:pvpm.rules->respawnDelay));
}
void Game::pvpQueueSpawnResend(int id,int life,const std::string& line) {
    if(!net.active()||!net.isHost()||id==pvpLocalId()||life<=0||line.empty())return;
    // Initial joins, respawns and live team switches all pass through here.
    // Publish the assigned body immediately, retaining ownerLife until a real
    // pose confirms the owner has consumed the grant. RCN and third-party
    // roster snapshots must never advertise the previous corpse's position.
    auto* peer=net.findById(id);const auto* player=pvpm.find(id);
    int assignedId=0,epoch=0,assignedLife=0;PvpSpawn spawn;float protection=0;
    if(peer&&player&&player->life==life&&pvpDecodeSpawn(line.c_str(),assignedId,spawn,protection,&epoch,&assignedLife)&&
       assignedId==id&&assignedLife==life&&epoch==pvpm.epoch) {
        peer->x=peer->rx=player->pos.x;peer->y=peer->ry=player->pos.y;peer->z=peer->rz=player->pos.z;
        peer->yaw=peer->rYaw=spawn.yaw;peer->pitch=0;peer->motion=NetMotion();
    }
    pvpSpawnResend[id]=std::make_pair(life,line);
}

void Game::pvpUpdate(float dt) {
    if(pvpPostReceiveLaunch())return;
    if(msPendingLocalRespawn&&!net.active()){msPendingLocalRespawn=false;if(pvpOn()&&!pvpm.over&&!huntOn())pvpSpawnLocal();}
    if (!pvpm.active) {
        // a client joins the host's PvP match when the first state line arrives
        if (net.active() && !net.isHost() && !net.coop() && !net.evPvp.empty() && gameMode!=MODE_EXTRACTION) {
            PvpSnapshot s;
            for (auto& ln : net.evPvp) if (pvpDecodeState(ln.c_str(), s)) { pvpStart(s.mode); break; }
        }
        if (!pvpm.active) { if(!net.active()||net.isHost()||net.coop()||gameMode==MODE_EXTRACTION)net.evPvp.clear(); return; }
    }
    int me = pvpLocalId();
    bool authority = !net.active() || net.isHost();
    // Adopt the newest authenticated match snapshot before processing grants or
    // damage; a reliable spawn packet may overtake the initial snapshot.
    if(!authority) {
        PvpSnapshot newest;bool have=false;
        for(auto& ln:net.evPvp){PvpSnapshot s;if(pvpDecodeState(ln.c_str(),s)&&(!have||s.epoch>newest.epoch||(s.epoch==newest.epoch&&s.seq>newest.seq))){newest=s;have=true;}}
        if(have&&(pvpm.epoch==0||newest.epoch>=pvpm.epoch)) {
            if(pvpm.epoch>0&&newest.epoch>pvpm.epoch)pvpStart(newest.mode);
            if(newest.seq>pvpSeenSnapshot){
                pvpSeenSnapshot=newest.seq;pvpm.apply(newest);net.pvpEpoch=pvpm.epoch;
                for(auto& q:pvpm.pl)if(auto* np=net.findById(q.id)){if(q.id==me&&q.team!=net.myTeam()&&!juggernautOn()&&!christmasOn()&&!infectionOn())msPendingLocalRespawn=true;net.applyPvpTeam(q.id,q.team);np->alive=q.alive;if(q.id!=me)np->pvpLife=q.life;if(np->name!="PLAYER")q.name=np->name;}
            }
        }
        // Death is persistent host state, not a one-shot notification. If the
        // reliable PH was dropped (or raced a life change), the repeated
        // snapshot must still put this client on the death screen instead of
        // leaving it in control of a host-side corpse.
        if(const PvpPlayer* local=pvpm.find(me)) {
            if(!local->alive&&local->life>=pvpAppliedLife&&
                (local->life>0 || (infectionOn() && pvpm.infection.phase==INFECTION_ACTIVE && local->team==INFECTION_INFECTED))) {
                if(pvpGrant&&pvpGrantLife<=local->life)pvpGrant=false;
                if(state!=ST_DEAD)pvpApplyVitals(0,local->armor,false,local->pos);
            }
        }
    }
    if(updateMatchChange(dt))return;
    if (infectionOn() && state == ST_DEAD && !deadPause && !deathLoadoutOpen) infectionReinforcementInput();
    const bool respawnInput=state==ST_DEAD&&!deadPause&&!deathLoadoutOpen&&!pressed['L']&&!gadgetPickOpen&&pvpm.mode!=PVP_SND&&!huntOn()&&!infectionOn()&&pvpm.rules;
    if(respawnInput&&pressed[VK_SPACE]) {
        if(auto* local=pvpm.find(me)) {
            // Remember one tap, including taps made during the countdown.
            // Only the host's tick may actually spawn the requested life.
            local->respawnRequested=true;
        }
    }
    if(respawnInput&&!authority)if(const auto* local=pvpm.find(me)) {
        // Retry the intent at 4 Hz until a grant arrives. A request can be
        // acknowledged before the host has processed the matching death.
        // The snapshot's life is authoritative; the applied life can trail it
        // when a spawn packet was lost.
        const int requestLife=local->life>0?local->life:pvpAppliedLife;
        if(local->respawnRequested&&requestLife>0&&(pressed[VK_SPACE]||(int)(gameTime*4)!=(int)((gameTime-dt)*4)))
            net.sendModeInput("MI RESP "+std::to_string(pvpm.epoch)+" "+std::to_string(requestLife));
    }
    if(!huntOn()&&!infectionOn())progHostKillcam(dt);
    // roster + positions + stats
    if (PvpPlayer* lp = pvpm.find(me)) {
        lp->pos = player.pos;
        if(!pvpm.over)pvpm.setStats(me, hfx.stats.shotsFired, hfx.stats.shotsHit, headshots);
    }
    if (net.active()) {
        if(authority)msReserveHumanSlots();
        for (auto& p : net.players()) {
            if (p.local) continue;
            if(authority&&christmasOn()){
                // Christmas retains the score/rotation slot of a departed
                // player. Reclaim that record rather than duplicating it.
                if(!pvpm.find(p.id))for(auto& q:pvpm.pl)if(q.id==p.id){q.present=q.connected=true;break;}
            }
            if (authority && !pvpm.find(p.id)) pvpm.addPlayer(p.id, p.team, p.name);
            PvpPlayer* q = pvpm.find(p.id);
            if (!q) continue;
            // A pose/roster packet can arrive before its name. Do not replace
            // a known match identity with the transport's default placeholder.
            if(p.name!="PLAYER"||q->name.empty())q->name=p.name;
            // A retained Christmas peer still owns a vulnerable body during
            // transport recovery. Only BYE or expired grace removes its slot.
            if(authority&&christmasOn())q->connected=true;
            else if((juggernautOn()||rocketArenaOn()||infectionOn()||deathRaceOn())&&authority)q->connected=!p.disconnected;
            // A respawn grant may arrive before the peer publishes its new
            // body. Preserve the assignment in every mode until movement
            // acknowledges this life, including ordinary TDM/FFA respawns.
            if((!authority || q->life<=0 || p.ownerLife==q->life)&&!(authority&&christmasOn()&&p.disconnected))
                q->pos = Vec3(p.x, p.y, p.z);
            if(!pvpm.over&&!authority&&p.pvpLife==q->life){q->shots=p.shots;q->hits=p.hits;q->headshots=p.headshots;}
            if (authority) {
                if(!pvpm.over)pvpm.setStats(p.id, p.shots, p.hits, p.headshots);
                if(q->life==0&&!pvpm.over&&!huntOn()&&!christmasOn()) {
                    if (infectionOn() && q->team == INFECTION_INFECTED &&
                        (q->respawnAt >= 0 || q->infection.respawnsUsed >= pvpm.infection.respawnLimit)) continue;
                    const auto rs=pvpm.spawnNow(p.id,[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);});
                    p.pvpLife=q->life;p.alive=q->alive;p.health=q->health;
                    if (infectionOn()) net.applyPvpTeam(p.id, q->team);
                    if(rs.spawn.index>=0) {
                        const auto line=pvpEncodeSpawn(p.id,rs.spawn.spawn,pvpm.rules->protectTime,pvpm.epoch,q->life);
                        net.sendPvp(line,true);pvpQueueSpawnResend(p.id,q->life,line);
                    }
                    pvpSyncVitals(p.id);pvpSyncT=0;
                    if(pvpEvolutionOn())net.sendPvp(evolutionChaosEncode(evoChaos),true);
                    if(rocketArenaOn())net.sendPvp(rocketRiotEventsEncode(riotEvents),true);
                    if(knockoutOn())net.sendPvp(knockoutSnapshot(),true);
                }
            }
        }
        if(authority&&!pvpm.over)for(auto& q:pvpm.pl)if(q.present&&q.id!=me&&!net.findById(q.id)&&
            std::none_of(botRoster.begin(),botRoster.end(),[&](const auto& bot){return bot.id==q.id;}))pvpm.removePlayer(q.id);
    }
    if(huntOn())huntUpdate(dt);
    if(christmasOn())christmasUpdate(dt);
    if (authority) {
        if(juggernautOn())juggernautUpdate(0);
        pvpWorldRequests();pvpTickVitals(dt);
        if((!huntOn()||propPanicOn())&&!christmasOn()&&!deathRaceOn())updatePvpBots(dt); // Infection bots hunt/claw in updatePvpBots; Prop Panic bots hide/search there too (plain Hunt stays human-only)
        if (!huntOn()&&!christmasOn()&&state == ST_DEAD && !pvpGrant) { const PvpPlayer* lp = pvpm.find(me); if (lp && lp->alive) pvpHandleKill(-1, me, false); }
        auto los = [this](const Vec3& a, const Vec3& b) { return lineOfSight(a, b); };
        std::vector<PvpRespawn> rs = pvpm.tick(dt, los);
        if (infectionOn()) {
            for (const auto& p : pvpm.pl) if (p.present) net.applyPvpTeam(p.id, p.team);
            infectionClassUpdate(dt);infectionFieldUpdate();
            infectionSupplyUpdate();
            infectionWorldUpdate();
            infectionPowersUpdate(dt);
        }
        for (auto& r : rs) {
            if (r.spawn.index < 0) continue;
            auto* q=pvpm.find(r.id);if(!q)continue;
            if(auto* np=net.findById(r.id)){np->pvpLife=q->life;np->alive=true;np->health=q->health;}
            if (r.id == me) {
                pvpSpawn = r.spawn.spawn; pvpGrant = true; pvpGrantLife = q->life;
                if (state != ST_DEAD) {
                    const bool keepPause = infectionOn() && state == ST_PAUSE;
                    if (keepPause) deadPause = true;
                    respawnPlayer();
                }
            }
            else if (net.active()) {
                const auto line=pvpEncodeSpawn(r.id, r.spawn.spawn, std::max(0.f,q->protectUntil-pvpm.t),pvpm.epoch,q->life);
                net.sendPvp(line, true);pvpQueueSpawnResend(r.id,q->life,line);
            }
            if(r.id!=me || infectionOn())pvpSyncVitals(r.id);
        }
        if(juggernautOn())juggernautUpdate(dt);
        // Believable spawn positions must survive a lost/dropped reliable
        // packet: keep repeating the grant until the owner reports that life.
        if(net.active()&&!pvpSpawnResend.empty()) {
            pvpSpawnResendT-=dt;
            if(pvpSpawnResendT<=0) {
                pvpSpawnResendT=.25f;
                for(auto it=pvpSpawnResend.begin();it!=pvpSpawnResend.end();) {
                    const int id=it->first,life=it->second.first;
                    NetPlayer* np=net.findById(id);PvpPlayer* q=pvpm.find(id);
                    if(!np||np->local||!q||!q->alive||q->life!=life||np->ownerLife>=life) {it=pvpSpawnResend.erase(it);continue;}
                    if(!np->disconnected)net.sendPvp(it->second.second,true);
                    ++it;
                }
            }
        }
        if(trainOn())trainUpdate(dt);
        if(hvtOn())hvtUpdate(dt);
        if(deathRaceOn())deathRaceUpdate(dt);
        const bool flagChanged=pvpm.mode==PVP_CASTEL&&std::any_of(pvpm.events.begin(),pvpm.events.end(),[](const PvpEvent& e){
            return e.type==PvpEvent::FLAG_TAKEN||e.type==PvpEvent::FLAG_RETURNED||e.type==PvpEvent::CAPTURE;
        });
        pvpSyncT -= dt;
        if (net.active() && (pvpSyncT <= 0 || flagChanged || (pvpm.over && !pvpLastEnd))) {
            pvpSyncT=infectionOn()&&!pvpm.infection.spit.empty()?.10f:.25f;auto snap=pvpm.snapshot();snap.seq=++pvpSnapshotSeq;snap.map=mapIndex;
            net.sendPvp(pvpEncodeState(snap),flagChanged||(pvpm.over&&!pvpLastEnd));
        }
        for (auto& e : pvpm.events) {
            if (e.type == PvpEvent::CAPTURE) { const PvpPlayer* lp = pvpm.find(me); if (lp && lp->team == e.b) progObjective(); }
            if (e.type == PvpEvent::FLAG_TAKEN) addFeed(std::string(pvpTeamName(e.a))+" FLAG STOLEN - INTERCEPT THE CARRIER",Vec3(pvpTeamColor(e.a).x,pvpTeamColor(e.a).y,pvpTeamColor(e.a).z));
            else if (e.type == PvpEvent::FLAG_RETURNED) addFeed(std::string(pvpTeamName(e.a))+" FLAG RESET TO ITS CASTLE",Vec3(.75f,.85f,.95f));
            if (e.type == PvpEvent::CAPTURE && pvpm.mode==PVP_CASTEL) addFeed(std::string(pvpTeamName(e.b))+" RETURNED THE ENEMY FLAG",Vec3(.9f,.85f,.4f));
            else if (e.type == PvpEvent::CAPTURE) { addFeed(std::string("POINT ") + (char)('A' + e.a) + " CAPTURED BY " + pvpTeamName(e.b), Vec3(0.9f, 0.9f, 0.4f));
                p4Caption(std::string("[point ") + (char)('A' + e.a) + " captured]"); }   // Phase 4 caption
            else if (e.type == PvpEvent::NEUTRAL) addFeed(std::string("POINT ") + (char)('A' + e.a) + " NEUTRALISED", Vec3(0.8f, 0.8f, 0.8f));
        }
        pvpm.events.clear();
    } else {
        pvpTickVitals(dt);
        if(trainOn())trainUpdate(dt);
        if(hvtOn())hvtUpdate(dt);
        if(deathRaceOn())deathRaceUpdate(dt);
        pvpm.t += dt;                                          // client clock runs between snapshots
        if (!deathRaceOn() && !christmasOn() && !trainOn() && !hvtOn() && (!juggernautOn()||pvpm.juggernautId>0) && (!rocketArenaOn()||!pvpm.riotWaiting) && pvpm.timeLeft > 0 && !pvpm.over) pvpm.timeLeft = std::max(0.0f, pvpm.timeLeft - dt);
        // Rocket Riot has no capture-zone timer; its event clock is synchronized separately.
    }
    // Future-match grants can beat an unreliable initial snapshot. Keep them
    // until that epoch is adopted; reliable transport already acknowledged them.
    std::vector<std::string> pendingEpoch;
    // client side: consume sync lines
    for (auto& ln : net.evPvp) {
        PvpSnapshot s; int id, k, v,ep=0,life=0,event=0,weapon=-1; bool h,credited=false; PvpSpawn sp; float pr; ModeEvent mev;
        if (!authority && pvpDecodeState(ln.c_str(), s)) {
            if(pvpm.epoch>0&&s.epoch>pvpm.epoch){pvpStart(s.mode);}
            if((pvpm.epoch==0 || s.epoch==pvpm.epoch) && s.seq>pvpSeenSnapshot) {
                pvpSeenSnapshot=s.seq;pvpm.apply(s);net.pvpEpoch=pvpm.epoch;
                for(auto& q:pvpm.pl)if(auto* np=net.findById(q.id)){if(q.id==me&&q.team!=net.myTeam()&&!juggernautOn()&&!christmasOn()&&!infectionOn())msPendingLocalRespawn=true;net.applyPvpTeam(q.id,q.team);np->alive=q.alive;if(q.id!=me)np->pvpLife=q.life;if(np->name!="PLAYER")q.name=np->name;}
            }
        }
        else if (!authority && pvpDecodeSpawn(ln.c_str(), id, sp, pr,&ep,&life)) {
            if(ep>pvpm.epoch&&pvpm.epoch>0){if(pendingEpoch.size()<64)pendingEpoch.push_back(ln);continue;}
            if(pvpm.epoch==0){pvpm.epoch=ep;net.pvpEpoch=ep;}
            if(ep==pvpm.epoch && id==me && life>pvpAppliedLife && life>pvpGrantLife) {
                if (infectionOn()) {
                    const auto* role = pvpm.find(me);
                    if (!role || role->life < life) { if (pendingEpoch.size() < 64) pendingEpoch.push_back(ln); continue; }
                }
                if(christmasOn()){
                    // A PS may overtake the fragmented campaign snapshot.
                    // Preserve genuine future-life grants, but wait for the
                    // role owner to establish whether this life can play.
                    const auto* role=christmas.epoch==ep?christmas.find(me):nullptr;
                    if(!role||role->life<life){if(pendingEpoch.size()<64)pendingEpoch.push_back(ln);continue;}
                    if(role->life!=life||!role->connected||role->status!=CHRISTMAS_ALIVE)continue;
                }
                // A live team change needs its authoritative team snapshot
                // before applying a new life; PS can overtake that snapshot.
                const auto* local=pvpm.find(me);
                if(local&&(life<local->life||(life==local->life&&!local->alive)))continue;
                if(pvpAppliedLife>0&&state!=ST_DEAD&&pvpm.mode!=PVP_SND&&local&&local->life<life){if(pendingEpoch.size()<64)pendingEpoch.push_back(ln);continue;}
                if(pvpAppliedLife>0&&state!=ST_DEAD&&pvpm.mode!=PVP_SND&&!christmasOn()&&!msPendingLocalRespawn) {
                    pvpApplyingVitals=true;killPlayer();pvpApplyingVitals=false;
                }
                pvpSpawn=sp;pvpGrant=true;pvpGrantLife=life;
                if(auto* q=pvpm.find(me)){if(life>q->life)resetPvpLifeVitals(*q);q->life=life;q->alive=true;q->respawnAt=-1;q->protectUntil=pvpm.t+pr;}
                // Initial deployment and S&D round starts also consume their grant now.
                if (state != ST_DEAD) {
                    if (infectionOn() && state == ST_PAUSE) deadPause = true;
                    respawnPlayer();
                }
            }
        }
        else if (!authority && ln.rfind("LAY ",0)==0) p7LayoutReceive(ln);   // Phase 7 host-shared arena layout
        else if (!authority && modeDecode(ln.c_str(), pvpm)) {}
        else if (!authority && modeDecodeEvent(ln.c_str(), mev)) modesOnEvent(mev);
        else if (!authority && pvpDecodeKill(ln.c_str(), k, v, h,&ep,&event,&credited,&weapon)) {
            if(ep>pvpm.epoch){if(pendingEpoch.size()<64)pendingEpoch.push_back(ln);continue;}
            if(ep!=pvpm.epoch || event<=0 || event<=pvpKillSeq-128 || std::find(pvpSeenKills.begin(),pvpSeenKills.end(),event)!=pvpSeenKills.end())continue;
            pvpKillSeq=std::max(pvpKillSeq,event);
            pvpSeenKills.push_back(event);if(pvpSeenKills.size()>128)pvpSeenKills.erase(pvpSeenKills.begin());
            const PvpPlayer* kp = pvpm.find(k); const PvpPlayer* vp = pvpm.find(v);
            pvpFeedKill(kp ? kp->name : std::string("WORLD"), vp ? vp->name : std::string("PLAYER"), kp ? kp->team : -1, vp ? vp->team : -1, h, k == me&&credited, v == me);
            if(!hfx.killFeed.empty())hfx.killFeed.front().weapon=killMethodLabel(weapon);
            hudFxPvpKill(event,vp?vp->name:"PLAYER",h,k==me&&credited);
            if(k==me&&credited)progKill(h,true,weapon==dropkick::WEAPON?weapon:(weapon<0?-2:weapon));
        }
    }
    // Spawn assignments are applied before health messages, even when UDP reordered them.
    if(state==ST_DEAD&&pvpLocalMayRespawn())respawnPlayer();
    if (infectionOn()) { if(!authority)infectionClassUpdate(dt); infectionPresentation(); infectionVoiceUpdate(); }
    if(!authority)for(auto& ln:net.evPvp) {
        if(ln.rfind("NC ",0)==0){int e=0;if(sscanf(ln.c_str(),"NC %d",&e)==1&&e>pvpm.epoch){if(pendingEpoch.size()<96)pendingEpoch.push_back(ln);}else nightCityRead(ln);continue;}
        if(ln.rfind("IX ",0)==0){
            if(!infectionOn())continue;
            int epoch=0;
            if(sscanf(ln.c_str(),"IX %d",&epoch)==1&&epoch>pvpm.epoch){if(pendingEpoch.size()<96)pendingEpoch.push_back(ln);}
            else infectionWorldRead(ln);
            continue;
        }
        if(ln.rfind("CX ",0)==0){int ep=0;sscanf(ln.c_str(),"CX %d",&ep);if(ep>pvpm.epoch){if(pendingEpoch.size()<96)pendingEpoch.push_back(ln);}else christmasRead(ln);continue;}
        if(ln.rfind("KD ",0)==0||ln.rfind("ER ",0)==0||ln.rfind("ED ",0)==0||ln.rfind("EC ",0)==0||ln.rfind("REVT ",0)==0||ln.rfind("KO ",0)==0||ln.rfind("EVR ",0)==0) {
            int epoch=0;char kind=0;
            if(ln.rfind("EC ",0)==0)sscanf(ln.c_str(),"EC %d",&epoch);
            else if(ln.rfind("REVT ",0)==0)sscanf(ln.c_str(),"REVT %d",&epoch);
            else if(ln.rfind("KO ",0)==0)sscanf(ln.c_str(),"KO %d",&epoch);
            else if(ln.rfind("EVR ",0)==0)sscanf(ln.c_str(),"EVR %c %d",&kind,&epoch);
            else sscanf(ln.c_str()+3,"%c %d",&kind,&epoch);
            if(epoch>pvpm.epoch){if(pendingEpoch.size()<96)pendingEpoch.push_back(ln);continue;}
            evoDogsRead(ln.c_str());evoDecoyRead(ln.c_str());evolutionChaosRead(ln);rocketRiotEventsRead(ln);knockoutRead(0,ln);evoReplayRead(ln.c_str());evoRivalryRead(ln.c_str());
            continue;
        }
        int rewardEpoch=0;
        if(sscanf(ln.c_str(),"PTM %d",&rewardEpoch)==1&&rewardEpoch>pvpm.epoch){if(pendingEpoch.size()<64)pendingEpoch.push_back(ln);}
        else pvpTeamworkRead(ln.c_str());
        pvpReadVitals(ln.c_str());
        if(ln.rfind("PX ",0)==0)knifeNetReceive(ln.c_str());          // another player's thrown blade (visual only)
        PvpDroneEvent drone;
        if(pvpDecodeDrone(ln.c_str(),drone)) {
            const auto* owner=pvpm.find(drone.owner);
            if(drone.epoch>pvpm.epoch || (drone.epoch==pvpm.epoch&&(!owner||owner->life<drone.life||(drone.owner==me&&pvpAppliedLife<drone.life)))) {
                if(pendingEpoch.size()<64)pendingEpoch.push_back(ln);
            } else pvpDroneRead(ln.c_str());
        } else if(ln.rfind("PA ",0)==0)pvpDroneRead(ln.c_str());
        else if(ln.rfind("PR ",0)==0) {
            // A kill resupply for a life this client has not applied yet waits for that spawn, like a scan event.
            int supplyEpoch=0,supplyId=0,supplyLife=0;
            if(sscanf(ln.c_str(),"PR %d %d %d",&supplyEpoch,&supplyId,&supplyLife)==3&&(supplyEpoch>pvpm.epoch||(supplyEpoch==pvpm.epoch&&supplyId==me&&supplyLife>pvpAppliedLife))) {
                if(pendingEpoch.size()<64)pendingEpoch.push_back(ln);
            } else pvpDroneRead(ln.c_str());
        }
    }
    if(christmasOn())christmasReconcile();
    if(juggernautOn())juggernautUpdate(0);
    evoDogsUpdate(dt);evoDecoyUpdate(dt);evolutionChaosUpdate(dt);rocketRiotEventsUpdate(dt);knockoutUpdate(dt);evoReplayUpdate(dt);evoRivalryUpdate(dt);
    pvpTeamworkUpdate(dt);
    pvpPostUpdate(dt);
    nightCityUpdate(dt);
    net.evPvp=std::move(pendingEpoch);
    pvpEvolutionSyncLoadout();
    worldWarLoadout();
    pvpDroneUpdate(dt);
    modesUpdate(dt, authority);
    nmUpdate(dt);   // Phase 3 ring-outs / taunts / wrong-shot / events                                // streaks / S&D / KC / HP glue (modes_glue.cpp)
    if (pvpm.over) pvpLastEnd = true;
    // let a dead local player back in once the match granted a spawn
    if (state == ST_DEAD && pvpGrant && !pvpm.over) respawnPlayer();
    if(auto* lp=pvpm.find(me)){spawnShield=lp->alive?std::max(0.f,lp->protectUntil-pvpm.t):0;netKills=lp->kills;netDeaths=lp->deaths;}
    if(juggernautOn()&&authority)if(const auto* local=pvpm.find(me))if(local->alive&&local->life==pvpAppliedLife)pvpApplyVitals(local->health,local->armor,false,local->pos);
    if(huntOn())huntApplyLocal();
}
