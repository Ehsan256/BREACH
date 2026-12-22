#pragma once
// PvP game modes (Team Deathmatch, Free-for-All, Domination): pure match logic, no GL / sockets / Game dependency, so it is unit testable.
//
//   * PvpRules  - the mode data of ONE map (spawn candidate lists, domination points, score / time limits, protection times).
//                 A map's definition registers it with pvpRegisterRules(mapIndex, rules); pvpRulesForMap(mapIndex) returns nullptr for maps
//                 without authored PvP data; human LAN uses existing spawn points on those maps.
//   * PvpMatch  - scores, kill credit, spawn protection, respawn queue, domination capture math, end of match, summary card.
//   * pvpPickSpawn - spawn selection per the map pack ("Spawn selection"): reject enemy line of sight and the danger radius, score the rest
//                 by distance to enemies / recent history, rotate between near-equal candidates, log + fall back when nothing is safe.
//   * pvpEncode*/pvpDecode* - host-authoritative LAN sync lines ("PV" state snapshot, "PS" spawn assignment).
// World coordinates are the engine's: X / Z ground plane, Y up (the map pack's X / Y top-down maps to X / Z).
// Game glue (Game::pvp*) lives at the bottom of pvp.cpp.
#include "math.h"
// Host-simulated frag damage has its own kill method; -2 is melee.
constexpr int PVP_FRAG_WEAPON = -6;
constexpr int PVP_DSHK_WEAPON = -7; // Only host-simulated emplacement fire may issue this method.
#include "modes.h"
#include "infection.h"
#include "pvp_drone.h"
#include "pvp_evolution.h"
#include "pvp_teamwork.h"
#include "hvt_mode.h"
#include "new_modes.h"
#include "phase5.h"
#include "phase6.h"
#include "phase7.h"
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

// Persisted/wire ids: never reorder or reuse. PVP_SND (3), PVP_CASTEL (8) and PVP_TRAIN (10) are
// REMOVED modes (Phase 1 mode cleanup): Search & Destroy was the bomb plant/defuse mode, Castel was
// locked to the Wooden Palace map and The Train to the Train map. Their ids, names and dormant
// names and wire fields stay as tombstones (Phase 7 deleted their simulations) so old saves, favourites, recents, Quick Play ticks and net
// lines decode safely, but no menu, Quick Play, lobby, match-settings or start path offers them:
// pvpModeRemoved() is the single gate (PvpRules::supports, Game::pvpStart, menu, net sync).
// The Wooden Palace and Train maps remain playable in the surviving modes.
enum PvpMode { PVP_TDM = 0, PVP_FFA, PVP_DOM, PVP_SND, PVP_KC, PVP_HP, PVP_EVOLUTION, PVP_WW2, PVP_CASTEL, PVP_HUNT, PVP_TRAIN, PVP_KNIVES, PVP_JUGGERNAUT, PVP_ROCKET_RIOT, PVP_KNOCKOUT, PVP_CHRISTMAS, PVP_INFECTION, PVP_DEATH_RACE, PVP_HVT,
    PVP_SKYFALL = 19, PVP_PROP = 20, PVP_DERBY = 21, PVP_LOOT = 22, PVP_EVOLVE = 23,
    PVP_BLACKBOX = 24, PVP_CONVOY = 25, PVP_COUNT };   // Phase 3/6 appends; ids stable, bitmasks stay unsigned
inline bool pvpModeRemoved(int mode) { return mode == PVP_SND || mode == PVP_CASTEL || mode == PVP_TRAIN; }
inline bool pvpModeSelectable(int mode) { return mode >= 0 && mode < PVP_COUNT && !pvpModeRemoved(mode); }
inline int pvpSelectableModeCount() { int n = 0; for (int m = 0; m < PVP_COUNT; m++) if (pvpModeSelectable(m)) n++; return n; }
// Migrate a persisted/wire mode id: removed or out-of-range ids fall back (default Team Deathmatch).
inline int pvpSanitizeMode(int mode, int fallback = PVP_TDM) { return pvpModeSelectable(mode) ? mode : fallback; }
inline unsigned pvpRemovedModeMask() { return (1u << PVP_SND) | (1u << PVP_CASTEL) | (1u << PVP_TRAIN); }
inline bool pvpFixedArenaMode(int mode) { return mode == PVP_DEATH_RACE || mode == PVP_CHRISTMAS || mode == PVP_ROCKET_RIOT || mode == PVP_KNOCKOUT || mode == PVP_SKYFALL || mode == PVP_DERBY || mode == PVP_CONVOY; }   // CONVOY: dedicated AMBUSH PASS map only
inline bool pvpRocketArenaMode(int mode) { return mode == PVP_ROCKET_RIOT || mode == PVP_KNOCKOUT; }
inline bool pvpIndividualMode(int mode) { return mode == PVP_CHRISTMAS || mode == PVP_FFA || mode == PVP_EVOLUTION || mode == PVP_KNIVES || mode == PVP_JUGGERNAUT || mode == PVP_ROCKET_RIOT || mode == PVP_SKYFALL || mode == PVP_LOOT || mode == PVP_EVOLVE || mode == PVP_BLACKBOX; }
inline bool pvpDronesInMode(int mode) { return mode != PVP_DEATH_RACE && mode != PVP_CHRISTMAS && mode != PVP_HUNT && mode != PVP_WW2 && mode != PVP_INFECTION && mode != PVP_HVT && mode != PVP_SKYFALL && mode != PVP_PROP && mode != PVP_DERBY && mode != PVP_LOOT && mode != PVP_EVOLVE && mode != PVP_CONVOY && !pvpRocketArenaMode(mode); }   // LOOT RUN: no drones (extraction-zone camping); BLACK BOX keeps drones
extern const char* const PVP_MODE_NAMES[PVP_COUNT];
extern const char* const PVP_MODE_DESC[PVP_COUNT];
static const int PVP_MAX_PLAYERS = 16;
constexpr int PVP_JUGGERNAUT_KILL_POINTS = 25;
constexpr int PVP_JUGGERNAUT_MAX_HEALTH = 2400;
constexpr float PVP_JUGGERNAUT_ARMOR = 150.f;
constexpr float PVP_JUGGERNAUT_PROTECTION = .75f;

struct PvpSpawn { Vec3 pos; float yaw = 0; };
struct PvpPoint { Vec3 pos; float radius = 4.5f; char name = 'A'; };

struct PvpRules {
    unsigned modeMask = 127;                        // bit per PvpMode this map supports
    int   scoreLimit[PVP_COUNT] = { 75, 30, 200, 6, 65, 250, PVP_EVOLUTION_STAGES, 75, 1, 1, 1, 20, 0, 0, 0, 0, 0, 0, 0, newmodes::SKY_TARGET, 0, newmodes::DERBY_TARGET, newmodes::LOOT_TARGET, newmodes::EVOLVE_STAGES, p6::BB_TARGET, 0 };
    float timeLimit[PVP_COUNT] = { 600, 600, 600, 0, 600, 600, 0, 600, 0, 600, 600, 480, 300, 300, 300, 300, 0, 0, 480, newmodes::SKY_TIME, newmodes::PROP_HIDE + newmodes::PROP_HUNT, newmodes::DERBY_TIME, newmodes::LOOT_TIME, newmodes::EVOLVE_TIME, p6::BB_TIME, p6::CV_TIME }; // Evolution ends only with the final katana kill
    float protectTime = 2.0f;                       // spawn protection after (re)spawn; ends early when the protected player fires
    float respawnDelay = 2.0f;
    float dangerRadius = 12.0f;                     // candidates closer than this to a living enemy are rejected
    float losRange = 70.0f;                         // enemy line of sight is only checked inside this distance
    float eyeHeight = 1.6f;
    float captureTime = 8.0f;                       // seconds for one player to swing a point from one team's side to the other's
    float domTickSec = 5.0f; int domTickScore = 1;  // every owned point gives domTickScore each domTickSec
    float domVertical = 3.5f;                       // |dy| allowed between a player and a capture volume's centre
    std::vector<PvpSpawn> team[2];                  // spawn candidates per team
    std::vector<PvpSpawn> ffa;                      // free-for-all candidates
    std::vector<PvpSpawn> fallback;                 // used when no primary candidate is safe
    std::vector<PvpPoint> points;                   // domination A / B / C
    std::vector<PvpPoint> sites;                    // optional authored bomb sites (default: points A and B)
    std::vector<int> hpOrder;                       // optional hardpoint rotation (indices into points)
    float sndRound = 100, sndFreeze = 5, sndPlant = 4, sndDefuse = 7, sndBomb = 40, sndInter = 5;
    float hpRotate = 60, tagLife = 30, tagRadius = 1.6f;
    // Explicitly authored homes: Castel never borrows an opposing or courtyard spawn.
    bool castleAuthored = false;
    bool huntAuthored = false;
    bool trainAuthored = false;
    bool riotAuthored = false;
    bool knockoutAuthored = false;
    bool christmasAuthored = false;
    bool deathRaceAuthored = false;
    bool hvtAuthored = false;
    bool skyfallAuthored = false;   // Phase 3: only the Skyfall platform map
    bool derbyAuthored = false;     // Phase 3: only the Knockout stadium
    bool convoyAuthored = false;    // CONVOY AMBUSH: only the dedicated route map
    std::vector<Vec3> convoyRoute;  // authored truck centreline (smoothed), start -> finish
    std::vector<Vec3> hvtPath;                  // payload waypoints (HVT escort mode)
    float riotRotate = 25.f, riotVertical = 1.8f;
    Vec3 castleFlag[2], castleHomeMin[2], castleHomeMax[2];
    float castleCaptureRadius = 1.5f, castleCaptureVertical = .8f;
    bool castleHome(int teamIndex, const Vec3& p) const {
        if (!castleAuthored || teamIndex < 0 || teamIndex > 1) return false;
        const Vec3& lo=castleHomeMin[teamIndex]; const Vec3& hi=castleHomeMax[teamIndex];
        return p.x>lo.x && p.x<hi.x && p.z>lo.z && p.z<hi.z && p.y>=lo.y-.05f && p.y<hi.y;
    }
    bool supports(int mode) const {
        if (pvpModeRemoved(mode)) return false;   // tombstoned modes are never offered, whatever the map authored
        if (mode < 0 || mode >= PVP_COUNT || !(modeMask & (1u << mode))) return false;
        if (mode == PVP_DEATH_RACE && !deathRaceAuthored) return false;
        if (mode == PVP_CHRISTMAS && !christmasAuthored) return false;
        if (mode == PVP_KNOCKOUT && (!knockoutAuthored || team[0].empty() || team[1].empty())) return false;
        if (mode == PVP_HUNT && !huntAuthored) return false;
        if (mode == PVP_TRAIN && !trainAuthored) return false;
        if (mode == PVP_JUGGERNAUT && (trainAuthored || ffa.empty())) return false;
        if (mode == PVP_ROCKET_RIOT) {
            if(!riotAuthored || ffa.empty() || points.size()<2 || points.size()>8 || !std::isfinite(riotRotate+riotVertical) || riotRotate<5 || riotRotate>300 || riotVertical<=0 || riotVertical>8) return false;
            for(const auto& p:points)if(!std::isfinite(p.pos.x+p.pos.y+p.pos.z+p.radius)||p.radius<1||p.radius>20)return false;
        }
        if (mode == PVP_CASTEL && (!castleAuthored || team[0].empty() || team[1].empty())) return false;
        if (mode == PVP_HVT && (!hvtAuthored || ffa.empty())) return false;
        if (mode == PVP_SKYFALL && (!skyfallAuthored || ffa.size() < 8)) return false;
        if (mode == PVP_DERBY && (!derbyAuthored || team[0].empty() || team[1].empty())) return false;
        if (mode == PVP_PROP && !huntAuthored) return false;
        if (mode == PVP_LOOT && (points.size() < 3 || ffa.size() < 8)) return false;
        if (mode == PVP_EVOLVE && ffa.size() < 8) return false;
        if (mode == PVP_BLACKBOX && (points.size() < 3 || ffa.size() < 8)) return false;
        if (mode == PVP_CONVOY && (!convoyAuthored || convoyRoute.size() < 8 || team[0].size() < 4 || team[1].size() < 4)) return false;
        if (mode == PVP_DOM && points.size() != 3) return false;
        if (mode == PVP_SND && sites.size() < 2 && points.size() < 2) return false;
        if (mode == PVP_HP && points.size() < 2) return false;
        return true;
    }
};
void pvpRegisterRules(int mapIndex, const PvpRules& r);
void pvpClearRules(int mapIndex);
const PvpRules* pvpRulesForMap(int mapIndex);        // nullptr = this map has no PvP data
// Authoring check for a map's rules (counts, domination placement, mirrored travel times). pathTime(a, b) returns seconds of real travel
// (default: straight line at 5 m/s); returns false and fills `err` on the first problem.
bool pvpValidateRules(const PvpRules& r, std::string& err, const std::function<float(const Vec3&, const Vec3&)>& pathTime = nullptr);

// ---- teams
const char* pvpTeamName(int team, int mode=PVP_TDM); // WWII: Allies (blue) / Axis (red)
Vec4 pvpTeamColor(int team);                         // blue / red / white

// ---- spawn selection
typedef std::function<bool(const Vec3&, const Vec3&)> PvpLosFn;   // true when the two points see each other
struct PvpSpawnHistory { std::vector<Vec3> recent; unsigned rot = 0; };   // newest last, kept at 4 entries
struct PvpSpawnResult {
    int index = -1;            // index inside the list it came from (-1 = nothing to spawn at)
    PvpSpawn spawn;
    bool safe = false;         // no enemy LOS and outside the danger radius
    bool fallback = false;     // taken from the fallback tier
    float score = 0;
    std::string note;          // non-empty when something was logged
};
PvpSpawnResult pvpPickSpawn(const PvpRules& r, int mode, int team, const std::vector<Vec3>& enemies, const std::vector<Vec3>& friends,
                            const PvpLosFn& los, PvpSpawnHistory& hist);

// ---- match
struct PvpPlayer {
    PvpTeamwork teamwork;
    int droneCharges=PVP_DRONE_CHARGES,droneRequest=0,droneAcceptedRequest=0,droneEvent=0,droneLife=0;
    int droneGrant=0;   // per-life count of kill resupplies (a drone earned with an empty stock); replayed grants never refund
    float droneStarted=0,droneUntil=0,droneYaw=0;
    Vec3 droneOrigin;
    std::vector<PvpDroneTarget> droneTargets;
    int id = 0, team = 0;
    int life = 0, vitalSeq = 0;
    int impactSeq=0,impactLife=0;
    float impactDamage=0;
    bool impactHead=false;
    Vec3 impactSource;
    float health = 100, armor = 0, lastDamage = 99;
    int lastWorldRequest = 0;
    float vitalRefresh = 0;
    int hitFeedbackSeq = 0, regenPerk = 0, perkLife = 0;
    float regenSendT = 0;
    std::string name;
    bool alive = true, present = true;
    bool connected = true; // host transport state; a reclaimable body remains present
    int kills = 0, deaths = 0, score = 0, headshots = 0, shots = 0, hits = 0, objective = 0, teamKills = 0;
    int evolutionStage = 0;
    int juggernautTurns = 0;       // host-only fair replacement ordering, reset each match
    PvpEvolutionRun evolution;
    InfectionPlayer infection;
    float damage = 0;
    // Phase 4 (#7/#8): host handicaps (1 = neutral) and superlative counters.
    float handicapHp = 1, handicapDmg = 1, handicapRespawn = 1;
    int dropkickKills = 0, meleeKills = 0, carDestructions = 0;
    float longestLife = 0, lifeStart = 0;
    bool firstBlood = false;
    float protectUntil = 0;     // match time
    bool respawnRequested = true; // Game human deaths wait for explicit input; pure match users retain automatic respawn.
    float respawnAt = -1;       // match time when dead
    Vec3 pos;
};
struct PvpPointState { int owner = -1; float progress = 0; int present[2] = { 0, 0 }; };   // progress +1 = team 0 side, -1 = team 1 side
struct PvpEvent { enum { KILL, CAPTURE, NEUTRAL, RESPAWN, END, FLAG_TAKEN, FLAG_RETURNED } type = KILL; int a = 0, b = 0; bool head = false; };
struct PvpRespawn { int id = 0; PvpSpawnResult spawn; };

struct PvpKillResult { bool valid = false, credited = false, suicide = false, teamKill = false, droneGranted = false; int killerScore = 0; std::vector<PvpMedal> medals; };

struct PvpRow {
    PvpTeamwork teamwork;
    int id = 0, team = 0, kills = 0, deaths = 0, score = 0, accuracy = -1, headshotPct = -1, damage = 0, objective = 0;
    std::string name;
    InfectionPlayer infection;
    bool mvp = false, winnerSide = false;
};
struct PvpSummary {
    int mode = 0, winnerTeam = -1, winnerPlayer = -1, mvpId = -1;
    bool draw = false;
    int teamScore[2] = { 0, 0 };
    float duration = 0;
    std::vector<PvpRow> rows;                  // sorted: winning side first, then score, kills, fewer deaths
    std::string headline;                      // "ALPHA WINS" / "DRAW" / "<name> WINS"
};

struct PvpSnapshot {                           // what the host broadcasts ("PV")
    InfectionRound infection;
    int map=-1;
    unsigned evolutionSeed=0;
    int evolutionGunsPerRotation=20;
    int epoch = 0, seq = 0;
    int mode = 0; bool over = false; int winnerTeam = -1, winnerPlayer = -1;
    float t = 0, timeLeft = 0; int teamScore[2] = { 0, 0 };
    int castleCarrier[2] = { -1, -1 }; // indexed by flag team; -1 means on its fourth-floor stand
    int juggernautId = -1, juggernautEvent = 0, juggernautHealth = 600;
    int riotZone = 0, riotEvent = 0, riotOccupant = -1;
    bool riotContested = false, riotOvertime = false, riotWaiting = true;
    float riotZoneLeft = 25.f, riotProgress = 0;
    NewModesState nm;
    P5State p5;                        // Phase 5 extension state
    P6State p6;                        // Phase 6 extension state
    P7State p7;                        // Phase 7 extension state
    float hvtProgress = 0;
    int hvtOutcome = 0, hvtWinner = -1;
    struct Pt { int owner = -1; float progress = 0; };
    std::vector<Pt> pts;
    struct Pl { int id = 0, team = 0, kills = 0, deaths = 0, score = 0; bool alive = true; float protect = 0, respawn = -1; int life = 0, evolutionStage = 0; PvpEvolutionRun evolution; InfectionPlayer infection; int damage = 0; bool connected = true;
        float handicapHp = 1, handicapDmg = 1, handicapRespawn = 1;   // Phase 4 P4 extension
        int dropkickKills = 0, meleeKills = 0, carDestructions = 0; float longestLife = 0; bool firstBlood = false; };
    std::vector<Pl> pl;
};

struct PvpMatch {
    InfectionRound infection;
    int infectionPreviousFirst = -1;
    std::vector<int> infectionStarters;
    int epoch = 0;
    unsigned evolutionSeed=0;
    int evolutionGunsPerRotation=20;
    const PvpRules* rules = nullptr;
    int mode = PVP_TDM;
    bool active = false, over = false;
    int winnerTeam = -1, winnerPlayer = -1;    // -1 = none / draw
    float t = 0, timeLeft = 0;
    int teamScore[2] = { 0, 0 };
    int castleCarrier[2] = { -1, -1 };
    int juggernautId = -1, juggernautEvent = 0, juggernautHealth = 600;
    int juggernautLast = -1;
    float juggernautSecond = 0;
    int riotZone = 0, riotEvent = 0, riotOccupant = -1;
    bool riotContested = false, riotOvertime = false, riotWaiting = true;
    float riotZoneLeft = 25.f, riotProgress = 0;
    HvtMatch hvt;
    NewModesState nm;                  // Phase 3 modes (new_modes.h)
    P5State p5;                        // Phase 5 (phase5.h): sky ring, decoys, grapples
    P6State p6;                        // Phase 6 (phase6.h): case, truck, cars, events
    bool eventsOn = true;              // host toggle dynamic_events (matchApplied)
    P7State p7;                        // Phase 7 (phase7.h): emotes, shared arena layout
    std::vector<PvpPlayer> pl;
    std::vector<PvpPointState> pts;
    PvpSpawnHistory hist[3];                   // team 0, team 1, ffa
    std::vector<PvpEvent> events;              // drained by the caller
    float domAcc = 0;
    bool friendlyFire = false;                 // match settings: teammates can hurt each other (offline matches only)
    bool evoAssistOn = true;                   // Phase 4 host toggle: assist promotion (matchApplied.evoAssist)
    bool partyOn = true;                       // Phase 4 host toggle: handicaps apply (matchApplied.partyLobby)
    int firstBloodId = -1;                     // Phase 4 superlative
    bool infiniteWarmup = false;               // match settings: no clock and no score limit, the match never ends
    ModeState ms;                              // S&D / KC / HP / streak state (modes.cpp)

    bool start(const PvpRules& r, int mode);   // false when the map does not support the mode
    PvpPlayer* find(int id);
    const PvpPlayer* find(int id) const;
    PvpPlayer& addPlayer(int id, int team, const std::string& name);   // team < 0 = balance (ignored in FFA)
    void removePlayer(int id);
    bool teamMode() const { return !pvpIndividualMode(mode); }
    bool sameSide(const PvpPlayer& a, const PvpPlayer& b) const {
        if (a.id == b.id) return true;
        if (mode == PVP_JUGGERNAUT) return a.id != juggernautId && b.id != juggernautId;
        if (mode == PVP_HVT) return a.team == b.team;
        return teamMode() && a.team == b.team;
    }
    bool isProtected(int id) const;
    bool canDamage(int attacker, int victim) const;       // alive, not friendly, victim not under spawn protection
    void noteFire(int id, bool hit, bool head);           // shots / hits / headshots; the first shot ends spawn protection
    void noteDamage(int id, float dmg) { if (PvpPlayer* p = find(id)) p->damage += dmg; }
    void setStats(int id, int shots, int hits, int headshots);   // absolute (LAN peers report running totals)
    void setPos(int id, const Vec3& p) { if (PvpPlayer* q = find(id)) q->pos = p; }
    PvpKillResult kill(int killer, int victim, bool head, int weapon = -1); // Evolution requires the assigned weapon
    PvpKillResult infectionKill(int killer, PvpPlayer& victim, int weapon);
    std::vector<PvpRespawn> infectionTick(float dt, const PvpLosFn& los);
    void infectionCheckEnd();
    void infectionFinish(int team);
    int infectionCount(int team) const;
    bool infectionScreamerLocked() const;
    float infectionHealth(int id) const;
    float infectionSpeed(int id) const;
    bool infectionStunned(int id) const;
    void infectionAward(PvpPlayer& player, int points) const;
    std::vector<PvpRespawn> tick(float dt, const PvpLosFn& los);   // time limit, domination, respawn queue
    void tickDomination(float dt);
    void tickCastel(const PvpLosFn& los);
    void castleRelease(int playerId);
    void checkEnd();
    void forceEnd();                                      // end the match now; the leader at this moment wins (draw when tied)
    PvpRespawn spawnNow(int id, const PvpLosFn& los);     // choose a spawn, grant protection, mark alive
    std::vector<PvpSpawn> infectionEntrances(int id, const PvpLosFn& los) const;
    PvpSummary summary() const;
    PvpSnapshot snapshot() const;
    void apply(const PvpSnapshot& s);                     // client side
    int leaderScore() const;
    int juggernautParticipants() const;
    int juggernautMaxHealth() const;
    // Host only. Prefer a living killer; otherwise rotate among players with the
    // fewest role acquisitions. A grant changes vitals, never life or equipment.
    bool juggernautAssign(int preferred = -1);
    void juggernautTick(float dt);
    int knockoutParticipants(int team) const;
    void knockoutTick(float dt);
    bool knockoutGoal(int team,int scorer);
    int riotParticipants() const;
    void riotTick(float dt, const PvpLosFn& los);
    int evolutionStageCount() const { return pvpEvolutionStageCount(evolutionGunsPerRotation); }
    int evolutionWeapon(int stage) const;
    int evolutionLeader() const;
    bool evolutionPulseActive() const;
    float evolutionReloadScale(int playerId) const;
    float evolutionRushScale(int playerId) const;
    // Phase 3 new modes (new_modes.cpp). Host ticks nmTick from tick();
    // kill() routes scoring through nmOnKill.
    void nmTick(float dt);
    void nmOnKill(int killer, int victim, int weapon, bool credited);
    void nmNoteKnock(int attacker, int victim, int weapon);   // SKYFALL credit
    int nmRingOutCredit(int victim) const;                    // killer id or -1 (suicide)
    bool nmSnatch(int attacker, int victim);                  // LOOT melee snatch of 1
    int nmCarry(int id) const;
    float nmSpeedScale(int id) const;                         // LOOT carry slow / EVOLVE form
    float nmMaxHealth(int id) const;                          // 0 = mode default
    bool nmBotGoal(int id, Vec3& goal) const;                 // objective goal for bots
    bool nmRevealed(int id) const;
    // Phase 6 (phase6.cpp): BLACK BOX / CONVOY AMBUSH / dynamic events.
    void p6Tick(float dt);
    void p6OnKill(int killer, int victim);
    bool p6Carrier(int id) const;
    float p6SpeedScale(int id) const;  // carrier slow / infected form / event
    bool p6BotGoal(int id, Vec3& goal) const;
};

void infectionEncode(std::ostream& out, const PvpSnapshot& snapshot);
bool infectionDecode(std::istream& in, PvpSnapshot& snapshot);
void infectionPowersEncode(std::ostream& out, const PvpSnapshot& snapshot);
bool infectionPowersDecode(std::istream& in, PvpSnapshot& snapshot);
std::string pvpEncodeState(const PvpSnapshot& s);                               // "PV ..."
bool pvpDecodeState(const char* line, PvpSnapshot& out);
std::string pvpEncodeSpawn(int playerId, const PvpSpawn& sp, float protect, int epoch=0, int life=0);
bool pvpDecodeSpawn(const char* line, int& playerId, PvpSpawn& sp, float& protect, int* epoch=nullptr, int* life=nullptr);

std::string pvpEncodeKill(int killer, int victim, bool head, int epoch=0, int event=0, bool credited=true, int weapon=-1);
bool pvpDecodeKill(const char* line, int& killer, int& victim, bool& head, int* epoch=nullptr, int* event=nullptr, bool* credited=nullptr, int* weapon=nullptr);

class Game;
int runPvpTests(Game& g);                                                // pvp_test.cpp, Breach.exe --pvptest --mute
int runPvpNetTests(Game& g);
int runPvpVisibilityTests(Game& g);
int runPvpFeedbackTests();
int runJuggernautTests();
int runRocketRiotTests();
void pvpNativeProbe(Game& g, float dt);
