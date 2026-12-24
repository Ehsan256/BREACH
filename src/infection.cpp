#include "pvp.h"
#include "mapdef.h"
#include "extraction.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>
#include <string_view>

const InfectionClassDef& infectionClassDef(int kind) {
    static const InfectionClassDef forms[]={
        {"RUNNER",100,1.82f,70,.8f,.36f,.58f,-1},
        {"BILEWEAVER",125,1.05f,45,1.f,.36f,.58f,XC_SPITTER},
        {"IRONHIDE",450,.72f,700,1.35f,.55f,.82f,XC_BRUTE},
        {"SCREAMER",140,1.12f,85,.95f,.38f,.64f,XC_SIREN},
        {"HARPY",125,1.16f,42,.90f,.28f,.56f,XC_HUNTER},
        {"TELEPORTER",135,1.08f,85,.95f,.36f,.60f,XC_CHOIR},
        {"KNIGHTMARE",160,1.04f,55,1.f,.38f,.64f,XC_HUNTER},
        {"CEILING STALKER",120,1.18f,40,.85f,.28f,.55f,XC_HUNTER},
        {"MIND CONTROLLER",140,.96f,40,1.f,.38f,.64f,XC_CHOIR},
        {"SHAPE SHIFTER",125,1.08f,700,.9f,.32f,.58f,XC_CHOIR},
        {"SWAPPER",150,1.25f,45,.95f,.34f,.60f,XC_CHOIR},
        {"LEASH",150,1.02f,45,1.f,.40f,.64f,XC_CHOIR}
    };
    return forms[clampInt(kind,0,INFECTION_CLASS_COUNT-1)];
}
float infectionCullDistance(bool infected) {
    // The shader uses exp(-(distance * density * .6)^2); no visible
    // contribution remains at this conservative cut-off.
    return std::ceil(7.f/infectionLighting(infected,false).fogDensity);
}

const InfectionConfig& infectionConfig() {
    static const InfectionConfig config;
    return config;
}

const char* infectionEventName(int event) {
    static constexpr const char* names[] = {"", "SUPPLY DROP", "HUNT SURGE", "BLACKOUT", "DOUBLE POINTS", "QUIET STEPS", "RESUPPLY"};
    return names[clampInt(event,0,INFECTION_EVENT_COUNT-1)];
}

const char* infectionPresetName(int preset) {
    static constexpr const char* names[] = {"BALANCED", "SURVIVOR FAVOR", "HORDE FAVOR"};
    return names[clampInt(preset,0,INFECTION_PRESET_COUNT-1)];
}

InfectionLighting infectionLighting(bool infected, bool blackout) {
    const auto& config = infectionConfig();
    if (infected) {
        const float sight = config.infectedSight * (blackout ? .8f : 1.f);
        return {blackout ? .8f : .63f, sight, .92f/sight, blackout ? .15f : 1.f};
    }
    return {1.f, config.survivorSight, 1.85f/config.survivorSight, 0.f};
}

float infectionEmergencyLamp(float clock, int site) {
    const float age = std::fmod(std::max(0.f,clock) + site*3.17f, 12.f);
    const float dip = smoothstepf(8.35f,8.52f,age) * (1.f-smoothstepf(8.79f,9.08f,age));
    return 1.f - .48f*dip;
}

float InfectionFlashlight::advance(bool switchedOn, float dt, unsigned seed, float drain) {
    const float recovery = std::min(dt,outage);
    outage -= recovery;
    if (!switchedOn || outage > 0) return 0;

    const unsigned sequence = seed + cycle*0x9e3779b9u;
    const float limit = lerpf(24.f,38.f,hashf(sequence));
    used += (dt-recovery)*drain;
    if (used >= limit) {
        outage = lerpf(1.5f,2.5f,hashf(sequence+1));
        used = 0;
        ++cycle;
        return 0;
    }
    const float warning = clampf(1-(limit-used)/.7f,0,1);
    const float pulse = std::cos(2*PI*warning);
    return .22f + .78f*pulse*pulse;
}

bool infectionSurgeAllowed(float now, float duration, float nextReveal, float revealUntil, int players) {
    return players != 2 || (now >= revealUntil && (nextReveal <= 0 ||
        now + duration <= nextReveal-infectionConfig().revealWarning));
}

InfectionArenaCue infectionArenaCue(int map, float elapsed) {
    if (!infectionMapSupported(map)) return {};
    const std::string_view key = mapDef(map).key;
    InfectionArenaCue cue = {"YARD FLOODLIGHT",1,0,0};
    if (key == "night") cue = {"FREIGHT TRAIN",2,0,0};
    if (key == "foundry") cue = {"FURNACE CYCLE",2,0,0};
    if (key == "street") cue = {"FAILING STREETLIGHT",0,0,0};
    if (key == "maze") cue = {"CONTAINER ALARM",0,0,0};
    if (key == "nuketown") cue = {"SECURITY LIGHT",2,0,0};
    if (key == "frostlight_infected") cue = {"WINTER POWER FAILURE",2,0,0};
    if (key == "cookie_land") cue = {"PORTAL FLICKER",2,0,0};
    if (key == "wooden_palace") cue = {"COURTYARD LIGHT",1,0,0};
    if (key == "the_train") cue = {"CARRIAGE POWER SURGE",2,0,0};
    if (key == "night_city") cue = {"NEON POWER SURGE",3,0,0};
    if (elapsed >= 25.f) {
        const float phase = std::fmod(elapsed-25.f,48.f);
        if (phase < 2.f) cue.warning = 2.f-phase;
        else if (phase < 8.f) cue.active = 8.f-phase;
    }
    return cue;
}

bool infectionMapSupported(int map) {
    if (map < 0 || map >= mapDefCount()) return false;
    // Vehicle courses, arenas and very large battlefields do not play as an outbreak.
    static const char* const excluded[] = {"sirocco","wooden_palace","the_train","cookie_land","christmas_valley",
        "death_race","death_race_canyon","skyfall","knockout_stadium","rocket_riot"};
    for (const char* key : excluded) if (std::string_view(mapDef(map).key) == key) return false;
    int count;
    return !mapDef(map).hidden && infectionRoutes(map,count) != nullptr;
}

const InfectionRoute* infectionRoutes(int map, int& count) {
    static const InfectionRoute depot[] = {
        {"Warehouse south doors", {-16,0,-20}, {{-18.3f,0,-6.7f},{-7.6f,0,-25.8f}}, {-18.3f,2.9f,-8.6f}, 0},
        {"West service road", {-4,0,-14}, {{-5.6f,0,-24},{-5.6f,0,-3.5f}}, {-7.2f,1.4f,-10.6f}, 0},
        {"Rail yard crossing", {15.5f,0,14}, {{15.5f,0,9.5f},{14.2f,0,17.8f}}, {15.5f,1.6f,15.2f}, 0},
        {"South loading plaza", {-2,0,25}, {{-11.5f,0,26},{6,0,31.5f}}, {-2,1.05f,21.3f}, 1},
        {"Checkpoint", {-24,0,14}, {{-30,0,13},{-17,0,14}}, {-23.2f,1.5f,16.1f}, 1}
    };
    static const InfectionRoute foundry[] = {
        {"West channel", {-19,0,6.5f}, {{-18.5f,0,13.8f},{-13,0,6}}, {-18.5f,2.45f,11.25f}, 0},
        {"East channel", {19,0,6.5f}, {{18.5f,0,13.8f},{13,0,6}}, {18.5f,2.45f,11.25f}, 0},
        {"North bridge approach", {0,0,-14}, {{-10,0,-19},{10,0,-19}}, {0,2,-15.6f}, 0},
        {"South court", {0,0,14}, {{-6.5f,0,11.5f},{7,0,13}}, {0,1.05f,19.35f}, 1}
    };
    static const InfectionRoute street[] = {
        {"North road", {0,0,-31}, {{-6,0,-31},{6,0,-31}}, {0,1.15f,-31}, 0},
        {"West perimeter", {-30,0,0}, {{-30,0,-6},{-30,0,7}}, {-31,1.25f,0}, 0},
        {"East perimeter", {29,0,-8}, {{29,0,-14},{29,0,-2}}, {29,1.2f,-8}, 0},
        {"South approach", {0,0,30}, {{0,0,25},{0,0,34}}, {0,1.1f,30}, 1}
    };
    static const InfectionRoute cargo[] = {
        {"North cargo crossing", {4.5f,0,-19.5f}, {{-1,0,-19.5f},{10,0,-19.5f}}, {4.5f,1.2f,-19.5f}, 0},
        {"West service lane", {-19.5f,0,-12.5f}, {{-19.5f,0,-18},{-19.5f,0,-7}}, {-19.5f,1.2f,-12.5f}, 0},
        {"East service lane", {19.5f,0,-12.5f}, {{19.5f,0,-18},{19.5f,0,-7}}, {19.5f,1.2f,-12.5f}, 0},
        {"South freight apron", {-4.5f,0,19.5f}, {{-10,0,19.5f},{1,0,19.5f}}, {-4.5f,1.2f,19.5f}, 1}
    };
    static const InfectionRoute court[] = {
        {"North backyards", {-3,0,-18.8f}, {{-9,0,-18.8f},{3,0,-18.8f}}, {-3,1.2f,-18.8f}, 0},
        {"South backyards", {-3,0,18.8f}, {{-9,0,18.8f},{3,0,18.8f}}, {-3,1.2f,18.8f}, 0},
        {"West driveway", {-25.5f,0,0}, {{-25.5f,0,-6},{-25.5f,0,6}}, {-25.5f,1.2f,0}, 0},
        {"East driveway", {25.5f,0,0}, {{25.5f,0,-6},{25.5f,0,6}}, {25.5f,1.2f,0}, 1}
    };
    static const InfectionRoute yard[] = {
        {"West cross lane", {-35.5f,0,-16.5f}, {{-35.5f,0,-22},{-35.5f,0,-11}}, {-35.5f,1.2f,-16.5f}, 0},
        {"East cross lane", {35.5f,0,-16.5f}, {{35.5f,0,-22},{35.5f,0,-11}}, {35.5f,1.2f,-16.5f}, 0},
        {"South west yard", {-35.5f,0,14.8f}, {{-35.5f,0,9},{-35.5f,0,20}}, {-35.5f,1.2f,14.8f}, 0},
        {"South east yard", {35.5f,0,14.8f}, {{35.5f,0,9},{35.5f,0,20}}, {35.5f,1.2f,14.8f}, 1}
    };
    count = 0;
    if (map < 0 || map >= mapDefCount()) return nullptr;
    const std::string_view key = mapDef(map).key;
    if (key == "night") { count = (int)std::size(depot); return depot; }
    if (key == "foundry") { count = (int)std::size(foundry); return foundry; }
    if (key == "street") { count = (int)std::size(street); return street; }
    if (key == "maze") { count = (int)std::size(cargo); return cargo; }
    if (key == "nuketown") { count = (int)std::size(court); return court; }
    if (key == "shoothouse") { count = (int)std::size(yard); return yard; }
    if(key=="night_city"){
        static const InfectionRoute city[]={
            {"Violet concourse",{-24,0,6},{{-27,0,6},{-20,0,6}},{-27,3.35f,-6.7f},0},
            {"Azure concourse",{24,0,6},{{20,0,6},{27,0,6}},{17,3.35f,-6.7f},0},
            {"South plaza",{0,0,24},{{-4,0,24},{4,0,24}},{-11,6.38f,24.95f},0},
            {"Violet service floor",{-19,4,0},{{-23,4,0},{-16,4,0}},{-27,7.35f,-6.7f},1},
            {"Amber maintenance",{3,4,-25},{{0,4,-25},{6,4,-25}},{-5,7.35f,-29.7f},0},
            {"Azure skybridge",{19,8,5},{{16,8,5},{22,8,5}},{17,11.35f,-6.7f},1},
            {"Violet rooftop",{-24,12,5},{{-27,12,5},{-24,12,1}},{-22,15.2f,-4},0},
            {"Amber rooftop",{4,12,-22},{{6,12,-22},{4,12,-18}},{0,15.7f,-25.5f},0}
        };count=int(std::size(city));return city;
    }
    // Every other map derives its supply sectors from its own spawn points.
    static std::map<int,std::vector<InfectionRoute>> extra;
    auto& routes=extra[map];if(routes.empty()){
        std::vector<Vec3> points=mapDef(map).ffaSpawns;
        if(points.size()<4)points.assign(std::begin(mapDef(map).lanSpawns),std::end(mapDef(map).lanSpawns));
        const char* names[]={"Supply sector A","Supply sector B","Crossing cache","Medical station","Far route","Upper route","Outer cache","Rally supplies"};
        for(size_t i=0;i<std::min(size_t(8),points.size());++i){
            size_t index=i*points.size()/std::min(size_t(8),points.size());
            // The western yard cache at spawn 6 overlaps newer tunnel cover.
            if(std::string_view(mapDef(map).key)=="wooden_palace"&&i==2)index=1;
            const auto at=points[index];
            routes.push_back({names[i],at,{points[(index+1)%points.size()],points[(index+points.size()-1)%points.size()]},at+Vec3(.8f,2.4f,.3f),i==3||i==5?1:0});
        }
    }
    count=int(routes.size());return routes.data();
}

int infectionNearestRoute(int map, const Vec3& pos) {
    int count;
    const auto* routes = infectionRoutes(map, count);
    int nearest = -1;
    float distance = 0;
    for (int i = 0; i < count; ++i) {
        const float squared = length2(routes[i].pickup-pos);
        if (nearest < 0 || squared < distance) { nearest = i; distance = squared; }
    }
    return nearest;
}

float infectionClawPose(float swingProgress, float contactPose, int kind) {
    const auto& form = infectionClassDef(kind);
    const float contact = form.windup / form.duration;
    const float progress = clampf(swingProgress, 0, 1);
    return progress < contact ? contactPose * (progress/contact) :
        lerpf(contactPose, 1, (progress-contact)/(1-contact));
}

static std::mt19937& infectionRandom() {
    static std::mt19937 random(std::random_device{}());
    return random;
}

int PvpMatch::infectionCount(int team) const {
    return (int)std::count_if(pl.begin(), pl.end(), [team](const PvpPlayer& p) {
        return p.present && p.connected && p.team == team && (p.alive || p.respawnAt >= 0); // includes a cured human awaiting a body
    });
}

float PvpMatch::infectionHealth(int id) const {
    const auto* p = find(id);
    const auto& config = infectionConfig();
    if (p && p->team == INFECTION_INFECTED) {
        const float alpha = id == infection.powers.alpha ? INFECTION_ALPHA_HEALTH : 1.f;
        if (id == infection.first && infection.playersAtStart >= 2)
            return alpha * config.lobbies[clampInt(infection.playersAtStart - 2,0,6)].openingHealth * infectionClassDef(p->infection.kind).health / config.infectedHealth;
        return alpha * infectionClassDef(p->infection.kind).health;
    }
    return id == infection.last ? config.lastHealth : 100;
}

bool PvpMatch::infectionScreamerLocked() const {
    // Respawning infected still belong to the horde. Dying cannot temporarily
    // unlock screams; disconnected players no longer affect the balance.
    return mode==PVP_INFECTION&&!over&&infection.phase==INFECTION_ACTIVE&&
        infectionCount(INFECTION_INFECTED)>infectionCount(INFECTION_SURVIVOR);
}

bool PvpMatch::infectionMindLocked() const {
    // Two or more infected against one human already have the numbers.
    return mode==PVP_INFECTION&&!over&&infection.phase==INFECTION_ACTIVE&&(infection.extras&IXR_LAST_BOOST)&&
        infection.last>0&&infectionCount(INFECTION_SURVIVOR)==1&&infectionCount(INFECTION_INFECTED)>=2;
}

bool PvpMatch::infectionFormLocked(int kind) const {
    return (kind==INFECTION_SCREAMER&&infectionScreamerLocked())||(kind==INFECTION_MIND_CONTROLLER&&infectionMindLocked());
}

bool PvpMatch::infectionBoosted(int id) const {
    const auto* p=find(id);
    return mode==PVP_INFECTION&&!over&&infection.phase==INFECTION_ACTIVE&&(infection.extras&IXR_LAST_BOOST)&&
        p&&p->alive&&p->team==INFECTION_SURVIVOR&&infection.last==id;
}

const PvpPlayer* PvpMatch::infectionCarriedBox(int id) const {
    if(mode==PVP_INFECTION&&id>0)for(const auto& p:pl)if(p.infection.box.live&&p.infection.box.carrier==id)return &p;
    return nullptr;
}

const PvpPlayer* PvpMatch::infectionChainOn(int id) const {
    if(mode==PVP_INFECTION&&id>0)for(const auto& p:pl) {
        const auto& l=p.infection.leash;
        if(l.phase==ILP_HELD&&l.life==p.life&&(l.first==id||l.second==id))return &p;
    }
    return nullptr;
}

float PvpMatch::infectionCampTime(int id) const {
    const auto* p=find(id);
    if(mode!=PVP_INFECTION||over||infection.phase!=INFECTION_ACTIVE||!p||!p->alive||p->team!=INFECTION_SURVIVOR||
       p->infection.campSince<0||infectionBoosted(id))return 0;
    return std::max(0.f,t-p->infection.campSince);
}

bool PvpMatch::infectionParanoid(int id) const {
    // Ten seconds for every full period spent in one place. Game::infectionParanoia lets a started one finish.
    const float period=infectionParanoiaPeriod(infection.extras),camp=infectionCampTime(id);
    return period>0&&camp>=period&&std::fmod(camp,period)<INFECTION_PARANOIA_SECONDS;
}

float PvpMatch::infectionSpeed(int id) const {
    const auto* p = find(id);
    if(infectionStunned(id))return 0;
    float power = 1;
    if(p&&p->team==INFECTION_INFECTED) {
        if(infectionHourOn())power=INFECTION_HOUR_SPEED;
        if(id==infection.powers.alpha)power*=INFECTION_ALPHA_SPEED;
        for(const auto& lamp:pl)if(lamp.infection.uvOn&&length2(lamp.infection.uvPos-p->pos)<INFECTION_UV_RADIUS*INFECTION_UV_RADIUS) {
            power*=INFECTION_UV_SLOW;break;
        }
    }
    if(p&&p->alive&&p->team==INFECTION_INFECTED&&p->infection.kind==INFECTION_SHAPE_SHIFTER&&
        p->infection.shape.human&&p->infection.shape.life==p->life&&p->infection.shape.serial>0)return INFECTION_SHAPE_SPEED*power;
    const auto& config = infectionConfig();
    float speed = 1;
    if (p && p->team == INFECTION_INFECTED)
        speed = infectionClassDef(p->infection.kind).speed * (id == infection.first ? config.openingSpeed/config.infectedSpeed : 1.f);
    else if (id == infection.last) speed = config.lastSpeed;
    if (p && p->team == INFECTION_SURVIVOR && infectionCarriedBox(id)) speed *= INFECTION_BOX_SPEED;
    return speed * power * (infection.event == INFECTION_HUNT_SURGE && p && p->team == INFECTION_INFECTED ? 1.12f : 1.f);
}

void PvpMatch::infectionAward(PvpPlayer& p, int points) const {
    p.score += points * (infection.event == INFECTION_DOUBLE_POINTS ? 2 : 1);
}

void PvpMatch::infectionFinish(int team) {
    if (over) return;
    if (infection.outcome == INFECTION_OUTCOME_NONE)
        infection.outcome = team == INFECTION_INFECTED ? INFECTION_OUTCOME_CONVERTED : INFECTION_OUTCOME_HELD;
    for (auto& p : pl) if (p.present && p.connected && p.team == team) infectionAward(p, 200);
    infection.phase = INFECTION_FINISHED;
    infection.event = INFECTION_NO_EVENT;
    infection.revealUntil = 0;
    infection.breakerSite = -1;
    infection.breakerUntil = 0;
    winnerTeam = team;
    over = true;
    PvpEvent end;
    end.type = PvpEvent::END;
    end.a = team;
    events.push_back(end);
}

void PvpMatch::infectionCheckEnd() {
    if (infection.phase != INFECTION_ACTIVE || over) return;
    const int survivors = infectionCount(INFECTION_SURVIVOR);
    if (survivors == 0) { infectionFinish(INFECTION_INFECTED); return; }
    if (infectionCount(INFECTION_INFECTED) == 0) {
        if (infection.outcome == INFECTION_OUTCOME_NONE) infection.outcome = INFECTION_OUTCOME_DISCONNECTED;
        infectionFinish(INFECTION_SURVIVOR);
        return;
    }
    if (timeLeft <= 0) { infectionFinish(INFECTION_SURVIVOR); return; }
    if (survivors != 1 || infection.last > 0) return;
    for (auto& p : pl) if (p.present && p.connected && p.alive && p.team == INFECTION_SURVIVOR) {
        infection.last = p.id;
        infection.lastSurvivorAt = infection.elapsed;
        infection.nextReveal = t + (infection.playersAtStart == 2 ? infectionConfig().firstDuelReveal : infectionConfig().revealInterval);
        p.health = infectionHealth(p.id);
        if (!p.infection.wasLast) infectionAward(p, 100); // a cure can make the same player last twice
        p.infection.wasLast = true;
        break;
    }
}

PvpKillResult PvpMatch::infectionKill(int killer, PvpPlayer& victim, int weapon) {
    PvpKillResult result;
    if (infection.phase != INFECTION_ACTIVE || timeLeft <= 0 || !victim.connected) return result;
    auto* attacker = killer == victim.id ? nullptr : find(killer);
    if (attacker && (!attacker->alive || !attacker->connected || sameSide(*attacker, victim) ||
                     isProtected(victim.id) || (attacker->team == INFECTION_INFECTED && weapon != -2 && weapon != INFECTION_POISON_WEAPON && weapon != INFECTION_POUNCE_WEAPON && weapon != INFECTION_CHAIN_WEAPON))) return result;

    result.valid = true;
    result.credited = attacker != nullptr;
    result.suicide = !attacker;
    victim.alive = false;
    victim.infection.shape={};
    victim.infection.litUntil=0;
    victim.health = 0;
    victim.protectUntil = 0;
    ++victim.deaths;
    if (attacker) ++attacker->kills;
    const auto& config = infectionConfig();
    float delay = config.infectedRespawn;
    bool deploy = victim.team == INFECTION_SURVIVOR;
    if (victim.id == infection.first) {
        delay = config.lobbies[infection.playersAtStart - 2].openingRespawn;
        if (attacker && victim.deaths == 1) infectionAward(*attacker, 150);
    }
    if (victim.team == INFECTION_SURVIVOR) {
        if (attacker && infection.firstConversion < 0) {
            infection.firstConversion = infection.elapsed;
            infection.firstClawPos = victim.pos;
        }
        if (attacker) {
            ++attacker->infection.infections;
            infectionAward(*attacker, victim.id == infection.last ? 300 : 100);
            if (attacker->id == infection.first) {
                infection.first = -1;
                attacker->health = std::min(attacker->health, infectionHealth(attacker->id));
            }
        }
        victim.team = INFECTION_INFECTED;
        infection.powers.lastConversion = infection.elapsed;
        infection.hour.calm = std::max(infection.hour.calm, infection.elapsed);
        ++infection.conversion;
        infection.convertedId = victim.id;
    } else {
        if (attacker) {
            ++attacker->infection.ammoGrants;
            infectionAward(*attacker,35);
            // LAST STAND: every third kill by the last survivor bursts a
            // shockwave that stuns the horde and fully heals them.
            if (attacker->id == infection.last && infection.powers.on(IPW_LAST_STAND) &&
                ++infection.powers.standKills % INFECTION_STAND_KILLS == 0) {
                ++infection.powers.standSerial;
                attacker->health = infectionHealth(attacker->id);
                for (auto& q : pl) if (q.present && q.alive && q.team == INFECTION_INFECTED &&
                    length2(q.pos - attacker->pos) < INFECTION_STAND_RADIUS*INFECTION_STAND_RADIUS)
                    q.infection.stunUntil = t + INFECTION_STAND_STUN;
            }
        }
        if (victim.infection.respawnsUsed < infection.respawnLimit) {
            ++victim.infection.respawnsUsed;
            ++infection.ticketsUsed;
            if (infectionHourOn() && victim.infection.respawnsUsed < infection.respawnLimit) { // this death costs two lives
                ++victim.infection.respawnsUsed;
                ++infection.ticketsUsed;
            }
            victim.infection.reinforcement = true;
            victim.infection.entrance = 0;
            deploy = true;
        }
    }
    victim.respawnRequested = deploy;
    victim.respawnAt = deploy ? t + delay : -1;
    if (!deploy && infectionCount(INFECTION_INFECTED) == 0) infection.outcome = INFECTION_OUTCOME_EXHAUSTED;
    infectionCheckEnd();
    return result;
}

std::vector<PvpRespawn> PvpMatch::infectionTick(float dt, const PvpLosFn& los) {
    std::vector<PvpRespawn> respawns;
    const auto& config = infectionConfig();
    std::vector<int> eligible;
    if (infection.phase < INFECTION_ACTIVE) {
        for (const auto& p : pl) if (p.present && p.connected) eligible.push_back(p.id);
        if (eligible.size() < 2) {
            t += dt;
            const int preset = infection.preset, limit = infection.respawnLimit, extras = infection.extras;
            infection = InfectionRound();
            infection.preset = preset;
            infection.respawnLimit = limit;
            infection.extras = extras;
            timeLeft = 0;
            return respawns;
        }
        if (infection.phase == INFECTION_WAITING) {
            infection.phase = INFECTION_PREPARING;
            timeLeft = config.preparation;
        }
        const float preparation = std::min(dt, timeLeft);
        t += preparation;
        timeLeft -= preparation;
        if (timeLeft > 0) return respawns;
        dt -= preparation;

        infection.playersAtStart = (int)eligible.size();

        infectionStarters.erase(std::remove_if(infectionStarters.begin(), infectionStarters.end(), [&](int id) {
            return std::find(eligible.begin(), eligible.end(), id) == eligible.end();
        }), infectionStarters.end());
        if (infectionStarters.size() == eligible.size()) infectionStarters.clear();
        eligible.erase(std::remove_if(eligible.begin(), eligible.end(), [&](int id) {
            return std::find(infectionStarters.begin(), infectionStarters.end(), id) != infectionStarters.end();
        }), eligible.end());
        if (eligible.size() > 1)
            eligible.erase(std::remove(eligible.begin(), eligible.end(), infectionPreviousFirst), eligible.end());
        const size_t selected = std::uniform_int_distribution<size_t>(0, eligible.size()-1)(infectionRandom());
        infection.first = infectionPreviousFirst = eligible[selected];
        infectionStarters.push_back(infection.first);
        auto* patient = find(infection.first);
        patient->team = INFECTION_INFECTED;
        patient->infection.wasFirst = true;
        patient->respawnAt = t;
        infection.phase = INFECTION_ACTIVE;
        infection.nextEvent = config.firstEvent;
        timeLeft = config.lobbies[infection.playersAtStart-2].seconds;
        respawns.push_back(spawnNow(patient->id, los));
        infectionCheckEnd();
    }
    if (over) return respawns;
    const float elapsed = std::min(dt, timeLeft);
    t += elapsed;
    timeLeft -= elapsed;
    infection.elapsed += elapsed;
    for (auto& p : pl) if (p.present && p.connected) {
        if (p.team == INFECTION_INFECTED) p.infection.infectedTime += elapsed;
        else if (p.alive) {
            const float past = p.infection.survived;
            p.infection.survived += elapsed;
            if (past < 30 && p.infection.survived >= 30) infectionAward(p, 25);
            if (past < 60 && p.infection.survived >= 60) infectionAward(p, 50);
        }
    }
    infectionCheckEnd();
    if (over) return respawns;
    if (infection.event != INFECTION_NO_EVENT && t >= infection.eventUntil) infection.event = INFECTION_NO_EVENT;
    if (config.events && timeLeft > config.quietFinalSeconds+15 && infection.elapsed >= infection.nextEvent && infection.event == INFECTION_NO_EVENT) {
        struct EventOption { int event; float duration; };
        const EventOption options[] = {{INFECTION_SUPPLY_DROP,30},{INFECTION_HUNT_SURGE,13},
            {INFECTION_BLACKOUT,15},{INFECTION_DOUBLE_POINTS,20},{INFECTION_QUIET_STEPS,16},{INFECTION_RESTOCK,8}};
        std::vector<EventOption> available;
        for (const auto& option : options)
            if (option.event != infection.previousEvent && timeLeft >= config.quietFinalSeconds+option.duration &&
                (!infection.deferredSurge || option.event==INFECTION_HUNT_SURGE))
                available.push_back(option);
        bool deferred=false;
        if (!available.empty()) {
            const auto& option = available[std::uniform_int_distribution<size_t>(0,available.size()-1)(infectionRandom())];
            deferred=option.event==INFECTION_HUNT_SURGE &&
                !infectionSurgeAllowed(t,option.duration,infection.nextReveal,infection.revealUntil,infection.playersAtStart);
            if (!deferred) {
                ++infection.eventSerial;
                infection.event = infection.previousEvent = option.event;
                infection.eventUntil = t + option.duration;
            }
        }
        infection.deferredSurge=deferred;
        infection.nextEvent = infection.elapsed + (deferred?.2f:config.eventCooldown);
    }
    if (t >= infection.breakerUntil) infection.breakerSite = -1;
    if (infection.last > 0 && infection.nextReveal <= t) {
        const auto* survivor = find(infection.last);
        if (survivor && survivor->alive && survivor->connected) {
            constexpr float cell = 10;
            infection.reveal = {std::round(survivor->pos.x / cell)*cell, 0, std::round(survivor->pos.z / cell)*cell};
            infection.revealUntil = t + config.revealDuration;
        }
        infection.nextReveal = t + config.revealInterval;
    }
    for (auto& p : pl) if (p.present && p.connected && !p.alive && p.respawnAt >= 0 && t >= p.respawnAt) // infected, or cured back to human
        respawns.push_back(spawnNow(p.id, los));
    return respawns;
}

void infectionEncode(std::ostream& out, const PvpSnapshot& snapshot) {
    const auto& state = snapshot.infection;
    const auto deciseconds = [](float time) { return (int)std::lround(time * 10); };
    out << " IF 23 " << state.phase << ' ' << state.first << ' ' << state.last << ' ' << state.playersAtStart
        << ' ' << state.conversion << ' ' << state.convertedId << ' ' << state.event << ' ' << state.eventSerial
        << ' ' << state.supplySite << ' ' << deciseconds(state.elapsed) << ' ' << deciseconds(state.eventUntil)
        << ' ' << deciseconds(state.revealUntil) << ' ' << (int)state.reveal.x << ' ' << (int)state.reveal.z
        << ' ' << deciseconds(state.firstConversion) << ' ' << deciseconds(state.lastSurvivorAt)
        << ' ' << deciseconds(state.nextReveal) << ' ' << state.breakerSite
        << ' ' << deciseconds(state.breakerUntil) << ' ' << deciseconds(state.breakerReady)
        << ' ' << state.respawnLimit << ' ' << state.ticketsUsed << ' ' << state.outcome << ' ' << state.preset
        << ' ' << std::lround(snapshot.t*1000);
    for (const auto& player : snapshot.pl) {
        const auto& stats = player.infection;
        const int flags = (stats.wasFirst ? 1 : 0) | (stats.wasLast ? 2 : 0) | (player.connected ? 4 : 0) |
            (stats.reinforcement ? 8 : 0) | (stats.entrance << 4) | (stats.redeploy ? 64 : 0);
        out << ' ' << deciseconds(stats.survived) << ' ' << deciseconds(stats.infectedTime)
            << ' ' << stats.infections << ' ' << stats.supplies << ' ' << flags << ' ' << player.damage << ' ' << stats.ammoGrants;
        out << ' ' << (stats.kind+16*stats.selected) << ' ' << std::lround(stats.nextSpit*1000) << ' ' << std::lround(stats.spitAt*1000) << ' ' << deciseconds(stats.bottleAt) << ' ' << stats.screamUsed << ' ' << stats.screamSerial << ' ' << deciseconds(stats.screamAt);
        out << ' ' << stats.spitRequest << ' ' << stats.spitResult << ' ' << stats.spitHitSerial;
        out << ' ' << stats.teleportUsed << ' ' << stats.teleportSerial << ' ' << stats.teleportRequest << ' ' << stats.teleportResult;
        if(stats.teleportSerial>0) {
            out << ' ' << stats.teleportLife << ' ' << stats.teleportTarget << ' ' << deciseconds(stats.teleportAt) << ' ' << std::lround(stats.teleportYaw*1000);
            for(const auto& v:{stats.teleportPos,stats.teleportWarn})out << ' ' << std::lround(v.x*100) << ' ' << std::lround(v.y*100) << ' ' << std::lround(v.z*100);
        }
        const auto& grapple=stats.grapple;out << ' ' << grapple.serial;
        if(grapple.serial>0) {
            out << ' ' << grapple.life << ' ' << deciseconds(grapple.at) << ' ' << deciseconds(grapple.until) << ' ' << deciseconds(grapple.ready) << ' ' << (grapple.frame?3:grapple.window?2:int(grapple.ledge));
            for(const auto& v:{grapple.anchor,grapple.normal,grapple.landing})out << ' ' << std::lround(v.x*100) << ' ' << std::lround(v.y*100) << ' ' << std::lround(v.z*100);
            out << ' ' << grapple.target << ' ' << grapple.targetLife << ' ' << std::lround(grapple.targetHeight*100);
            if(grapple.window)for(const auto& v:{grapple.entry,grapple.exit})out<<' '<<std::lround(v.x*100)<<' '<<std::lround(v.y*100)<<' '<<std::lround(v.z*100);
            out << ' ' << (int(grapple.clinging)|int(grapple.armored)*2|(grapple.travel>=1.5f?4:0)) << ' ' << deciseconds(grapple.clingAt);
            if(grapple.clingAt>0)out << ' ' << std::lround(grapple.clingPos.x*100) << ' ' << std::lround(grapple.clingPos.y*100) << ' ' << std::lround(grapple.clingPos.z*100);
        }
        out << ' ' << deciseconds(stats.ambushUntil);
        infectionStalkerEncode(out,stats.stalker);infectionMindEncode(out,stats.mind);infectionShapeEncode(out,stats.shape);out << ' ' << int(stats.camping);
        if (stats.bottleAt > 0)
            out << ' ' << std::lround(stats.bottlePos.x*10) << ' ' << std::lround(stats.bottlePos.y*10)
                << ' ' << std::lround(stats.bottlePos.z*10);
        out << ' ' << stats.respawnsUsed << ' ' << stats.flaresUsed << ' ' << stats.visionUsed << ' ' << deciseconds(stats.visionUntil)
            << ' ' << stats.gearRequest << ' ' << deciseconds(stats.gearReady);
        for (int i=0;i<stats.flaresUsed;++i) {
            const auto& f=stats.flares[i];
            out << ' ' << deciseconds(f.born) << ' ' << std::lround(f.flight*1000) << ' ' << std::lround(f.arc*1000) << ' ' << deciseconds(f.burn);
            for (const auto& v : {f.start,f.end}) out << ' ' << std::lround(v.x*100) << ' ' << std::lround(v.y*100) << ' ' << std::lround(v.z*100);
        }
        out << ' ' << stats.device;
        if (stats.device != INFECTION_DEVICE_NONE)
            out << ' ' << deciseconds(stats.deviceUntil) << ' ' << std::lround(stats.devicePos.x*10)
                << ' ' << std::lround(stats.devicePos.y*10) << ' ' << std::lround(stats.devicePos.z*10);
    }
    int spitSerial=state.spitSerial;for(const auto& shot:state.spit)spitSerial=std::max(spitSerial,shot.id);
    out << ' ' << spitSerial << ' ' << state.spit.size();
    for(const auto& p:state.spit)out<<' '<<p.id<<' '<<p.owner<<' '<<p.life<<' '<<p.request<<' '<<int(p.released)
        <<' '<<std::lround(p.born*1000)<<' '<<std::lround(p.impact*1000)<<' '<<std::lround(std::max(p.simulated,p.released?p.born:0.f)*1000)
        <<' '<<std::lround(p.pos.x*100)<<' '<<std::lround(p.pos.y*100)<<' '<<std::lround(p.pos.z*100)
        <<' '<<std::lround(p.velocity.x*100)<<' '<<std::lround(p.velocity.y*100)<<' '<<std::lround(p.velocity.z*100);
    infectionPowersEncode(out, snapshot);
    infectionExtrasEncode(out, snapshot);
}

bool infectionDecode(std::istream& in, PvpSnapshot& snapshot) {
    auto& state = snapshot.infection;
    state.spit.clear();state.spitSerial=0;
    std::string tag;
    int version, elapsed, eventUntil, revealUntil, x, z, firstConversion, lastSurvivorAt, nextReveal, breakerUntil, breakerReady, clockMs;
    if (!(in >> tag >> version >> state.phase >> state.first >> state.last >> state.playersAtStart
             >> state.conversion >> state.convertedId >> state.event >> state.eventSerial >> state.supplySite
             >> elapsed >> eventUntil >> revealUntil >> x >> z >> firstConversion >> lastSurvivorAt
             >> nextReveal >> state.breakerSite >> breakerUntil >> breakerReady
             >> state.respawnLimit >> state.ticketsUsed >> state.outcome >> state.preset >> clockMs) || tag != "IF" || version != 23) return false;
    // A 200ms input buffer and 220ms release need the same precise clock as
    // their timestamps; the general PvP envelope is rounded to deciseconds.
    if(clockMs<0||clockMs>10000000||std::fabs(clockMs*.001f-snapshot.t)>.051f)return false;
    snapshot.t=clockMs*.001f;
    const auto validId = [](int id) { return id == -1 || (id > 0 && id <= 1000000); };
    if (snapshot.pl.size() > 8 || !snapshot.pts.empty() || snapshot.winnerPlayer != -1 ||
        state.phase < INFECTION_WAITING || state.phase > INFECTION_FINISHED ||
        snapshot.over != (state.phase == INFECTION_FINISHED) ||
        (snapshot.over ? snapshot.winnerTeam < 0 || snapshot.winnerTeam > 1 : snapshot.winnerTeam != -1) ||
        !validId(state.first) || !validId(state.last) || !validId(state.convertedId) ||
        state.playersAtStart < 0 || state.playersAtStart == 1 || state.playersAtStart > 8 ||
        (state.phase == INFECTION_ACTIVE && state.playersAtStart < 2) ||
        state.conversion < 0 || state.conversion > 100000 || state.event < INFECTION_NO_EVENT ||
        state.event >= INFECTION_EVENT_COUNT || state.eventSerial < 0 || state.eventSerial > 100 ||
        state.respawnLimit < 0 || state.respawnLimit > INFECTION_MAX_RESPAWNS || state.ticketsUsed < 0 || state.ticketsUsed > 1000 ||
        state.preset < INFECTION_BALANCED || state.preset >= INFECTION_PRESET_COUNT ||
        state.outcome < INFECTION_OUTCOME_NONE || state.outcome > INFECTION_OUTCOME_DISCONNECTED ||
        snapshot.over != (state.outcome != INFECTION_OUTCOME_NONE) ||
        state.supplySite < -1 || state.supplySite > 1024 || elapsed < 0 || elapsed > 4200 ||
        eventUntil < 0 || revealUntil < 0 || nextReveal < 0 || breakerUntil < 0 || breakerReady < 0 ||
        state.breakerSite < -1 || state.breakerSite > 1 || x < -2000 || x > 2000 || z < -2000 || z > 2000 ||
        (firstConversion != -10 && (firstConversion < 0 || firstConversion > elapsed)) ||
        (lastSurvivorAt != -10 && (lastSurvivorAt < 0 || lastSurvivorAt > elapsed))) return false;
    state.elapsed = elapsed * .1f;
    state.firstConversion = firstConversion * .1f;
    state.lastSurvivorAt = lastSurvivorAt * .1f;
    state.eventUntil = eventUntil * .1f;
    state.revealUntil = revealUntil * .1f;
    state.nextReveal = nextReveal * .1f;
    state.breakerUntil = breakerUntil * .1f;
    state.breakerReady = breakerReady * .1f;
    state.reveal = {float(x), 0, float(z)};
    for (auto& player : snapshot.pl) {
        auto& stats = player.infection;
        int survived, infected, flags, bottle, forms, nextSpit, spitAt, screamAt;
        if (!(in >> survived >> infected >> stats.infections >> stats.supplies >> flags >> player.damage
                 >> stats.ammoGrants >> forms >> nextSpit >> spitAt >> bottle >> stats.screamUsed >> stats.screamSerial >> screamAt) ||
            stats.screamUsed<0 || stats.screamUsed>INFECTION_SCREAM_CHARGES || stats.screamSerial<0 || stats.screamSerial>100000 ||
            (stats.screamUsed && stats.screamSerial==0) ||
            (stats.screamSerial==0 ? screamAt!=-100 : screamAt<0 || screamAt>int((snapshot.t+.1f)*10)) ||
            survived < 0 || infected < 0 || survived > 4200 || infected > 4200 || flags < 0 || (flags&~64) > 47 ||
            (((flags >> 4)&3) && !(flags & 8)) ||
            stats.infections < 0 || stats.infections > 100000 || stats.supplies < 0 || stats.supplies > 100 ||
            player.damage < 0 || player.damage > 1000000 || stats.ammoGrants < 0 || stats.ammoGrants > 100000 ||
            forms < 0 || (forms&15) >= INFECTION_CLASS_COUNT || (forms>>4) >= INFECTION_CLASS_COUNT ||
            nextSpit < 0 || nextSpit > 10000000 || spitAt < -10000 || spitAt > 10000000 ||
            bottle < 0 || bottle/10.f > snapshot.t+1) return false;
        stats.screamAt=screamAt*.1f;
        stats.kind=forms&15;stats.selected=forms>>4;stats.nextSpit=nextSpit*.001f;stats.spitAt=spitAt*.001f;
        if(!(in>>stats.spitRequest>>stats.spitResult>>stats.spitHitSerial)||stats.spitRequest<0||stats.spitRequest>10000000||
           stats.spitResult<IP_READY||stats.spitResult>IP_UNAVAILABLE||stats.spitHitSerial<0||stats.spitHitSerial>10000000||
           (stats.spitRequest==0)!=(stats.spitResult==IP_READY))return false;
        if(!(in>>stats.teleportUsed>>stats.teleportSerial)||stats.teleportUsed<0||stats.teleportUsed>INFECTION_TELEPORT_CHARGES||stats.teleportSerial<0||stats.teleportSerial>100000||(stats.teleportUsed&&!stats.teleportSerial))return false;
        if(!(in>>stats.teleportRequest>>stats.teleportResult)||stats.teleportRequest<0||stats.teleportRequest>1000000||
           stats.teleportResult<IT_READY||stats.teleportResult>IT_SUCCESS||
           (stats.teleportRequest==0)!=(stats.teleportResult==IT_READY)||
           (stats.teleportResult==IT_SUCCESS&&(!stats.teleportUsed||!stats.teleportSerial)))return false;
        if(stats.teleportSerial>0) {
            int at,yaw;
            if(!(in>>stats.teleportLife>>stats.teleportTarget>>at>>yaw)||stats.teleportLife<1||stats.teleportLife>player.life||
               stats.teleportTarget<1||stats.teleportTarget>1000000||at<0||at>int((snapshot.t+.1f)*10)||std::abs(yaw)>3142)return false;
            stats.teleportAt=at*.1f;stats.teleportYaw=yaw*.001f;
            for(auto* v:{&stats.teleportPos,&stats.teleportWarn}) {
                int x,y,z;if(!(in>>x>>y>>z)||std::abs(x)>200000||std::abs(y)>200000||std::abs(z)>200000)return false;
                *v={x*.01f,y*.01f,z*.01f};
            }
        }
        auto& grapple=stats.grapple;
        if(!(in>>grapple.serial)||grapple.serial<0||grapple.serial>100000)return false;
        if(grapple.serial>0) {
            int at,until,ready,ledge;
            const int recharge=int(std::lround(INFECTION_GRAPPLE_RECHARGE*10));
            const int refund=int(std::lround(INFECTION_AMBUSH_REFUND*10));
            if(!(in>>grapple.life>>at>>until>>ready>>ledge)||grapple.life<1||grapple.life>player.life||at<0||at>int((snapshot.t+.1f)*10)||until<0||until>at+int((INFECTION_GRAPPLE_DURATION+INFECTION_CLING_SECONDS)*10)+1||ready<at+recharge-refund-1||ready>at+recharge+1||ledge<0||ledge>3)return false;
            grapple.at=at*.1f;grapple.until=until*.1f;grapple.ready=ready*.1f;grapple.ledge=ledge==1;grapple.window=ledge>=2;grapple.frame=ledge==3;
            for(auto* v:{&grapple.anchor,&grapple.normal,&grapple.landing}) {
                int x,y,z;if(!(in>>x>>y>>z)||x< -200000||x>200000||y< -200000||y>200000||z< -200000||z>200000)return false;
                *v={x*.01f,y*.01f,z*.01f};
            }
            if(length2(grapple.normal)<.8f||length2(grapple.normal)>1.2f)return false;
            int height;
            if(!(in>>grapple.target>>grapple.targetLife>>height)||grapple.target<0||grapple.target>1000000||
               (grapple.target?(grapple.target==player.id||grapple.targetLife<1||grapple.targetLife>1000000||height<36||height>144||grapple.ledge||grapple.window):
               (grapple.targetLife!=0||height!=0)))return false;
            grapple.targetHeight=height*.01f;
            if(grapple.window) {
                for(auto* v:{&grapple.entry,&grapple.exit}) {
                    int x,y,z;if(!(in>>x>>y>>z)||std::abs(x)>200000||std::abs(y)>200000||std::abs(z)>200000)return false;
                    *v={x*.01f,y*.01f,z*.01f};
                }
                const float span=length(grapple.exit-grapple.entry);
                if(span<1.f||span>5.f||std::fabs(grapple.exit.y-grapple.entry.y)>.05f||length(grapple.landing-grapple.exit)>5.f)return false;
            }
            int stance,cling;
            if(!(in>>stance>>cling)||stance<0||stance>6||(stance&3)==3||cling<0||cling>int((snapshot.t+.1f)*10)||
               (cling>0&&(cling<at||cling>at+int(INFECTION_GRAPPLE_DURATION*10)+1||grapple.target||grapple.window||grapple.ledge)))return false;
            grapple.clinging=(stance&1)!=0;grapple.armored=(stance&2)!=0;grapple.clingAt=cling*.1f;
            // Preserve earned eligibility on host handoff. Movement arrives in
            // a separate stream; its first accepted pose seeds travel history.
            grapple.travel=(stance&4)?1.5f:0;grapple.previousAt=0;
            // A migrated host gets one input lease to receive the next held-G
            // heartbeat. The original eight-second deadline is never extended.
            if(grapple.clinging)grapple.holdUntil=snapshot.t+.8f;
            if(cling>0){
                int x,y,z;if(!(in>>x>>y>>z)||std::abs(x)>200000||std::abs(y)>200000||std::abs(z)>200000)return false;
                grapple.clingPos={x*.01f,y*.01f,z*.01f};
                if(length(grapple.clingPos+Vec3(0,1.25f,0)-grapple.anchor)>1.2f||std::fabs(grapple.normal.y)>.35f)return false;
            }
            if(grapple.clinging&&(!cling||!until||std::abs(until-cling-int(INFECTION_CLING_SECONDS*10))>1))return false;
            if(!grapple.clinging&&until>at+int(INFECTION_GRAPPLE_DURATION*10)+1)return false;
            if((grapple.clinging||grapple.armored)&&(grapple.life!=player.life||!player.alive||stats.kind!=INFECTION_KNIGHTMARE||!until))return false;
        }
        int ambush;if(!(in>>ambush)||ambush<0||ambush>int((snapshot.t+INFECTION_AMBUSH_SECONDS+.1f)*10)||
            (ambush&&(!grapple.serial||grapple.life!=player.life||stats.kind!=INFECTION_KNIGHTMARE)))return false;
        stats.ambushUntil=ambush*.1f;
        int camping;
        if(!infectionStalkerDecode(in,stats.stalker,player.life,snapshot.t)||!infectionMindDecode(in,stats.mind,player.life,snapshot.t)||
           !infectionShapeDecode(in,stats.shape,player.life,snapshot.t)||!(in>>camping)||camping<0||camping>1||
           (stats.shape.human&&(!player.alive||player.team!=INFECTION_INFECTED||stats.kind!=INFECTION_SHAPE_SHIFTER))||
           (stats.stalker.phase!=IS_GROUND&&(!player.alive||player.team!=INFECTION_INFECTED||stats.kind!=INFECTION_STALKER)))return false;
        stats.camping=camping!=0;
        if (bottle > 0) {
            int bx, by, bz;
            if (!(in >> bx >> by >> bz) || bx < -20000 || bx > 20000 || by < -20000 || by > 20000 || bz < -20000 || bz > 20000) return false;
            stats.bottlePos = Vec3(bx*.1f,by*.1f,bz*.1f);
            stats.bottleAt = bottle*.1f;
        }
        int visionUntil,gearReady;
        if (!(in>>stats.respawnsUsed>>stats.flaresUsed>>stats.visionUsed>>visionUntil>>stats.gearRequest>>gearReady) ||
            stats.respawnsUsed<0 || stats.respawnsUsed>state.respawnLimit ||
            stats.flaresUsed<0 || stats.flaresUsed>INFECTION_FLARES || stats.visionUsed<0 || stats.visionUsed>1 ||
            visionUntil<0 || visionUntil>int((snapshot.t+3.2f)*10) || (visionUntil>0 && !stats.visionUsed) ||
            stats.gearRequest<0 || stats.gearRequest>1000000 || gearReady<0 || gearReady>int((snapshot.t+1)*10)) return false;
        stats.visionUntil=visionUntil*.1f;stats.gearReady=gearReady*.1f;
        for (int i=0;i<stats.flaresUsed;++i) {
            auto& f=stats.flares[i];int born,flight,arc,burn;
            if (!(in>>born>>flight>>arc>>burn) || burn<1 || burn>int(std::lround(infectionConfig().flareDuration*10)) || born<0 || born>int((snapshot.t+.2f)*10) || flight<1 || flight>3000 || arc<0 || arc>12000) return false;
            f.born=born*.1f;f.flight=flight*.001f;f.arc=arc*.001f;f.burn=burn*.1f;
            for (auto* v : {&f.start,&f.end}) {
                int x,y,z;if (!(in>>x>>y>>z) || std::abs(x)>200000 || std::abs(y)>200000 || std::abs(z)>200000) return false;
                *v={x*.01f,y*.01f,z*.01f};
            }
        }
        if (!(in >> stats.device) || stats.device < INFECTION_DEVICE_NONE || stats.device > INFECTION_DEVICE_HOWL) return false;
        if (stats.device != INFECTION_DEVICE_NONE) {
            int deadline, dx, dy, dz;
            if (!(in >> deadline >> dx >> dy >> dz) || deadline <= 0 || deadline/10.f > snapshot.t+20 ||
                dx < -20000 || dx > 20000 || dy < -20000 || dy > 20000 || dz < -20000 || dz > 20000) return false;
            stats.devicePos = Vec3(dx*.1f,dy*.1f,dz*.1f);
            stats.deviceUntil = deadline*.1f;
        }
        stats.survived = survived * .1f;
        stats.infectedTime = infected * .1f;
        stats.wasFirst = (flags & 1) != 0;
        stats.wasLast = (flags & 2) != 0;
        stats.reinforcement = (flags & 8) != 0;
        stats.entrance = (flags >> 4)&3;
        stats.redeploy = (flags&64)!=0;
        if(stats.redeploy&&(player.alive||player.respawn<0))return false; // a cured human redeploys too
        player.connected = (flags & 4) != 0;
    }
    int count=0;if(!(in>>state.spitSerial>>count)||state.spitSerial<0||state.spitSerial>10000000||count<0||count>8)return false;
    for(int i=0;i<count;i++){
        InfectionSpit p;int born,impact,sampled,released,x,y,z,vx,vy,vz;
        if(!(in>>p.id>>p.owner>>p.life>>p.request>>released>>born>>impact>>sampled>>x>>y>>z>>vx>>vy>>vz)||
           p.id<1||p.id>state.spitSerial||p.owner<1||p.owner>1000000||p.life<1||p.request<0||p.request>10000000||released<0||released>1||
           born<0||born>10000000||impact< -1000||impact>10000000||sampled<0||sampled>10000000||(!released&&(impact!=-1000||vx||vy||vz))||
           std::abs(x)>200000||std::abs(y)>200000||std::abs(z)>200000||std::abs(vx)>4000||std::abs(vy)>4000||std::abs(vz)>4000)return false;
        for(const auto& old:state.spit)if(old.id==p.id)return false;
        p.released=released!=0;p.born=born*.001f;p.impact=impact*.001f;p.simulated=sampled*.001f;
        p.pos={x*.01f,y*.01f,z*.01f};p.velocity={vx*.01f,vy*.01f,vz*.01f};state.spit.push_back(p);
    }
    return infectionPowersDecode(in, snapshot) && infectionExtrasDecode(in, snapshot);
}
