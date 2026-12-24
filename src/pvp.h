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
#include <functional>
#include <iosfwd>
#include <map>
#include <string>
#include <vector>

enum PvpMode { PVP_TDM = 0, PVP_FFA, PVP_DOM, PVP_SND, PVP_KC, PVP_HP, PVP_EVOLUTION, PVP_WW2, PVP_CASTEL, PVP_HUNT, PVP_TRAIN, PVP_KNIVES, PVP_JUGGERNAUT, PVP_ROCKET_RIOT, PVP_KNOCKOUT, PVP_CHRISTMAS, PVP_INFECTION, PVP_DEATH_RACE, PVP_RETIRED_18, PVP_SKYFALL, PVP_COUNT };
// Withdrawn modes. Their ids stay reserved because map masks, saves and packets
// number modes by position, but no map supports them and no match can start one.
inline bool pvpModeRetired(int mode) { return mode == PVP_KC || mode == PVP_HUNT || mode == PVP_JUGGERNAUT || mode == PVP_RETIRED_18; }
constexpr unsigned PVP_RETIRED_MASK = (1u << PVP_KC) | (1u << PVP_HUNT) | (1u << PVP_JUGGERNAUT) | (1u << PVP_RETIRED_18);
inline bool pvpFixedArenaMode(int mode) { return mode == PVP_DEATH_RACE || mode == PVP_CHRISTMAS || mode == PVP_ROCKET_RIOT || mode == PVP_KNOCKOUT || mode == PVP_SKYFALL; }
inline bool pvpRocketArenaMode(int mode) { return mode == PVP_ROCKET_RIOT || mode == PVP_KNOCKOUT; }
inline bool pvpIndividualMode(int mode) { return mode == PVP_CHRISTMAS || mode == PVP_FFA || mode == PVP_EVOLUTION || mode == PVP_KNIVES || mode == PVP_ROCKET_RIOT || mode == PVP_SKYFALL; }
inline bool pvpDronesInMode(int mode) { return mode != PVP_DEATH_RACE && mode != PVP_CHRISTMAS && mode != PVP_HUNT && mode != PVP_WW2 && mode != PVP_INFECTION && mode != PVP_SKYFALL && !pvpRocketArenaMode(mode); }
extern const char* const PVP_MODE_NAMES[PVP_COUNT];
extern const char* const PVP_MODE_DESC[PVP_COUNT];
static const int PVP_MAX_PLAYERS = 16;

struct PvpSpawn { Vec3 pos; float yaw = 0; };
struct PvpPoint { Vec3 pos; float radius = 4.5f; char name = 'A'; };

struct PvpRules {
    unsigned modeMask = 127;                        // bit per PvpMode this map supports
    int   scoreLimit[PVP_COUNT] = { 75, 30, 200, 6, 65, 250, PVP_EVOLUTION_STAGES, 75, 1, 1, 1, 20, 0, 0, 0, 0, 0, 0, 0, 6 };
    float timeLimit[PVP_COUNT] = { 600, 600, 600, 0, 600, 600, 0, 600, 0, 600, 600, 480, 300, 300, 300, 300, 0, 0, 480, 240 }; // Evolution ends only with the final katana kill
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
    float hpRotate = 60;
    // Explicitly authored homes: Castel never borrows an opposing or courtyard spawn.
    bool castleAuthored = false;
    bool huntAuthored = false;
    bool trainAuthored = false;
    bool riotAuthored = false;
    bool knockoutAuthored = false;
    bool christmasAuthored = false;
    bool deathRaceAuthored = false;
    bool skyfallAuthored = false;
    float riotRotate = 25.f, riotVertical = 1.8f;
    Vec3 castleFlag[2], castleHomeMin[2], castleHomeMax[2];
    float castleCaptureRadius = 1.5f, castleCaptureVertical = .8f;
    bool castleHome(int teamIndex, const Vec3& p) const {
        if (!castleAuthored || teamIndex < 0 || teamIndex > 1) return false;
        const Vec3& lo=castleHomeMin[teamIndex]; const Vec3& hi=castleHomeMax[teamIndex];
        return p.x>lo.x && p.x<hi.x && p.z>lo.z && p.z<hi.z && p.y>=lo.y-.05f && p.y<hi.y;
    }
    bool supports(int mode) const {
        if (mode < 0 || mode >= PVP_COUNT || pvpModeRetired(mode) || !(modeMask & (1u << mode))) return false;
        if (mode == PVP_DEATH_RACE && !deathRaceAuthored) return false;
        if (mode == PVP_CHRISTMAS && !christmasAuthored) return false;
        if (mode == PVP_SKYFALL && (!skyfallAuthored || ffa.empty())) return false;
        if (mode == PVP_KNOCKOUT && (!knockoutAuthored || team[0].empty() || team[1].empty())) return false;
        if (mode == PVP_HUNT && !huntAuthored) return false;
        if (mode == PVP_TRAIN && !trainAuthored) return false;
        if (mode == PVP_ROCKET_RIOT) {
            if(!riotAuthored || ffa.empty() || points.size()<2 || points.size()>8 || !std::isfinite(riotRotate+riotVertical) || riotRotate<5 || riotRotate>300 || riotVertical<=0 || riotVertical>8) return false;
            for(const auto& p:points)if(!std::isfinite(p.pos.x+p.pos.y+p.pos.z+p.radius)||p.radius<1||p.radius>20)return false;
        }
        if (mode == PVP_CASTEL && (!castleAuthored || team[0].empty() || team[1].empty())) return false;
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
    PvpEvolutionRun evolution;
    InfectionPlayer infection;
    float damage = 0;
    float protectUntil = 0;     // match time
    float firedAt = -100;       // match time of the last shot (host only): bots hear it
    bool respawnRequested = true; // Game human deaths wait for explicit input; pure match users retain automatic respawn.
    float respawnAt = -1;       // match time when dead
    int knockBy = -1, knockWeapon = -1; float knockAt = 0;   // SKYFALL: last shove this life, credits the ring-out
    Vec3 pos;
};
struct PvpPointState { int owner = -1; float progress = 0; int present[2] = { 0, 0 }; };   // progress +1 = team 0 side, -1 = team 1 side
struct PvpEvent { enum { KILL, CAPTURE, NEUTRAL, RESPAWN, END, FLAG_TAKEN, FLAG_RETURNED } type = KILL; int a = 0, b = 0; bool head = false; };
struct PvpRespawn { int id = 0; PvpSpawnResult spawn; };

struct PvpKillResult { bool valid = false, credited = false, suicide = false, teamKill = false, droneGranted = false; int killerScore = 0;
    bool slap = false, gunLost = false, bounty = false, skipped = false, holder = false;   // Evolution: melee kill, victim lost a gun, leader killed, two guns earned, victim held the katana
    std::vector<PvpMedal> medals; };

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
    std::string reason;                        // "TIME IS UP"; empty when the mode explains its own ending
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
    int riotZone = 0, riotEvent = 0, riotOccupant = -1;
    bool riotContested = false, riotOvertime = false, riotWaiting = true;
    float riotZoneLeft = 25.f, riotProgress = 0;
    struct Pt { int owner = -1; float progress = 0; };
    std::vector<Pt> pts;
    struct Pl { int id = 0, team = 0, kills = 0, deaths = 0, score = 0; bool alive = true; float protect = 0, respawn = -1; int life = 0, evolutionStage = 0; PvpEvolutionRun evolution; InfectionPlayer infection; int damage = 0; bool connected = true; };
    std::vector<Pl> pl;
};

struct PvpMatch {
    InfectionRound infection;
    int infectionPreviousFirst = -1;
    std::vector<int> infectionStarters;
    int epoch = 0;
    unsigned evolutionSeed=0;
    int evolutionGunsPerRotation=20;
    int evolutionFun=0;                                    // EvoFunRule bits
    int evolutionShuffle=0;                                // serial of the running gun shuffle, 0 = none
    float evolutionShuffleFrom=0,evolutionShuffleUntil=0;
    std::map<std::pair<int,int>,float> evolutionSlaps;     // host: when a killer last took a gun from a victim
    const PvpRules* rules = nullptr;
    int mode = PVP_TDM;
    bool active = false, over = false;
    int winnerTeam = -1, winnerPlayer = -1;    // -1 = none / draw
    float t = 0, timeLeft = 0;
    int teamScore[2] = { 0, 0 };
    int castleCarrier[2] = { -1, -1 };
    int riotZone = 0, riotEvent = 0, riotOccupant = -1;
    bool riotContested = false, riotOvertime = false, riotWaiting = true;
    float riotZoneLeft = 25.f, riotProgress = 0;
    std::vector<PvpPlayer> pl;
    std::vector<PvpPointState> pts;
    PvpSpawnHistory hist[3];                   // team 0, team 1, ffa
    std::vector<PvpEvent> events;              // drained by the caller
    float domAcc = 0;
    bool friendlyFire = false;                 // match settings: teammates can hurt each other (offline matches only)
    bool infiniteWarmup = false;               // match settings: no clock and no score limit, the match never ends
    ModeState ms;                              // S&D / KC / HP / streak state (modes.cpp)

    bool start(const PvpRules& r, int mode);   // false when the map does not support the mode
    PvpPlayer* find(int id);
    const PvpPlayer* find(int id) const;
    PvpPlayer& addPlayer(int id, int team, const std::string& name);   // team < 0 = balance (ignored in FFA)
    void removePlayer(int id);
    bool raceSolo = false;                     // Death Race with three solo cars: every player for themselves
    bool teamMode() const { return !pvpIndividualMode(mode) && !(raceSolo && mode == PVP_DEATH_RACE); }
    bool sameSide(const PvpPlayer& a, const PvpPlayer& b) const {
        if (a.id == b.id) return true;
        return teamMode() && a.team == b.team;
    }
    bool isProtected(int id) const;
    float skyfallRadius() const;                          // current safe ring (skyfall.cpp)
    void skyfallKnock(int attacker, int victim, int weapon);
    int skyfallCredit(int victim) const;                  // who shoved this player last, -1 = own fault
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
    bool infectionMindLocked() const;              // no Mind Controller while two or more infected face the last survivor
    bool infectionFormLocked(int kind) const;
    bool infectionBoosted(int id) const;           // the last survivor's protected light, endless stamina and flares
    const PvpPlayer* infectionCarriedBox(int id) const;   // owner of the Music Box this human carries
    const PvpPlayer* infectionChainOn(int id) const;      // the Leash whose chain holds this human
    float infectionCampTime(int id) const;         // seconds spent inside one 10 m circle
    bool infectionParanoid(int id) const;
    float infectionHealth(int id) const;
    float infectionSpeed(int id) const;
    bool infectionStunned(int id) const;
    bool infectionBellOn() const;                  // the Bell has tolled: no infected has a power
    bool infectionSilenced(int id) const;          // ... and this player is one of them
    bool infectionHourOn() const;                  // Hunter's Hour: the infected glow, slow down and lose two lives a death
    float infectionHourIn() const;                 // seconds until it starts if no human is lost; -1 = not coming
    bool infectionLit(int id) const;               // an infected everybody sees through walls
    void infectionAward(PvpPlayer& player, int points) const;
    std::vector<PvpRespawn> tick(float dt, const PvpLosFn& los);   // time limit, domination, respawn queue
    void tickDomination(float dt);
    void tickCastel(const PvpLosFn& los);
    void castleRelease(int playerId);
    void checkEnd();
    void decideWinner();                                  // winnerTeam / winnerPlayer from the current standings
    void forceEnd();                                      // end the match now; the leader at this moment wins (draw when tied)
    PvpRespawn spawnNow(int id, const PvpLosFn& los);     // choose a spawn, grant protection, mark alive
    std::vector<PvpSpawn> infectionEntrances(int id, const PvpLosFn& los) const;
    PvpSummary summary() const;
    PvpSnapshot snapshot() const;
    void apply(const PvpSnapshot& s);                     // client side
    int leaderScore() const;
    int knockoutParticipants(int team) const;
    void knockoutTick(float dt);
    bool knockoutGoal(int team,int scorer);
    int riotParticipants() const;
    void riotTick(float dt, const PvpLosFn& los);
    int evolutionStageCount() const { return pvpEvolutionStageCount(evolutionGunsPerRotation); }
    int evolutionWeapon(int stage) const;
    int evolutionGun(const PvpPlayer& p) const;           // what this player must hold now (shuffles included)
    bool evolutionSetStage(PvpPlayer& p,int stage);       // the only way to move somebody on the ladder outside a kill
    int evolutionLeader() const;
    bool evolutionPulseActive() const;
    float evolutionReloadScale(int playerId) const;
    float evolutionRushScale(int playerId) const;
};

void infectionEncode(std::ostream& out, const PvpSnapshot& snapshot);
bool infectionDecode(std::istream& in, PvpSnapshot& snapshot);
void infectionPowersEncode(std::ostream& out, const PvpSnapshot& snapshot);
bool infectionPowersDecode(std::istream& in, PvpSnapshot& snapshot);
void infectionExtrasEncode(std::ostream& out, const PvpSnapshot& snapshot);
bool infectionExtrasDecode(std::istream& in, PvpSnapshot& snapshot);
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
int runRocketRiotTests();
void pvpNativeProbe(Game& g, float dt);
