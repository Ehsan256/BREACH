#pragma once
// Extra PvP modes + streaks + perks (pure logic, no GL / sockets / Game): Search & Destroy, Kill Confirmed, Hardpoint,
// killstreaks (UAV / care package / sentry) and perks. Everything is host-authoritative: the host ticks ModeState, encodes it as "PM"
// lines (full state, <= ~900 bytes) and clients apply() them. PvpMatch owns one ModeState (pvpm.ms) and calls its hooks.
#include "math.h"
#include <functional>
#include <string>
#include <vector>

struct PvpRules; struct PvpMatch; struct PvpPlayer;

// ---- perks (one per tier from the class; a player's set travels as a bit mask, bit = Perk id)
// Persisted ids: never reorder. The tier of each perk is armory::perkTier.
enum Perk { PERK_NONE = 0, PERK_QUICK_RELOAD, PERK_FAST_SPRINT, PERK_REGEN, PERK_SILENT, PERK_SCAVENGER,
    PERK_OVERKILL, PERK_GHOST, PERK_TRACKER, PERK_HARDENED, PERK_COUNT };
extern const char* const PERK_NAMES[PERK_COUNT];
extern const char* const PERK_ABOUT[PERK_COUNT];
float perkReloadScale(int perk);     // reload time multiplier (< 1 faster)
float perkSwitchScale(int perk);          // Overkill: weapon switch speed
float perkSprintScale(int perk);     // sprint speed multiplier
float perkRegenScale(int perk);      // health regen rate multiplier
float perkStepScale(int perk);       // footstep volume multiplier
float perkScavengeAmmo(int perk);    // fraction of a magazine/reserve refunded on a kill
float perkFlashScale(int perk);      // flash blind duration multiplier
inline bool perkIn(unsigned mask, int perk) { return perk > 0 && perk < PERK_COUNT && (mask >> perk & 1u); }

// ---- streaks
constexpr int SENTRY_GADGET_CHARGES = 2, SENTRY_GADGET_MAX = 2;
constexpr float SENTRY_GADGET_SECONDS = 60.0f;
// Same ids as armory::StreakId. Air support and the C130 stay "ready" until the aircraft is actually authorized.
enum Streak { STK_NONE = 0, STK_UAV, STK_CRATE, STK_SENTRY, STK_AIR, STK_GUNSHIP, STK_CUAV, STK_COUNT };
extern const char* const STREAK_NAMES[STK_COUNT];
static const int STREAK_COST[STK_COUNT] = { 0, 300, 500, 700, 800, 1100, 400 };   // score in one life
constexpr int STREAK_KILL_SCORE = 100;
enum CrateReward { CR_HEALTH = 0, CR_AMMO, CR_UAV, CR_SENTRY, CR_COUNT };
extern const char* const CRATE_NAMES[CR_COUNT];

struct ModeTag    { int id = 0, victim = 0, killer = 0, team = 0; Vec3 pos; float expire = 0; };   // Kill Confirmed dog tag (team = victim's team)
struct ModeCrate  { int id = 0, owner = 0, team = 0, reward = 0; Vec3 pos; float landT = 0, expire = 0; };
struct ModeSentry { int id = 0, owner = 0, team = 0; Vec3 pos; float hp = 150, fireCd = 0, expire = 0, yaw = 0, pitch = 0; int target = -1, ammo = 180, shots = 0; };
struct ModeHit    { int attacker = 0, victim = 0; float dmg = 0; bool sentry = false; };
struct ModeEvent  { enum { PLANT, DEFUSE, EXPLODE, ROUND_END, ROUND_START, SWAP, TAG_CONFIRM, TAG_DENY, STREAK_EARNED, STREAK_USED, CRATE_CLAIMED, SENTRY_DOWN, HP_MOVE, BOMB_DROP, BOMB_PICKUP } type = PLANT; int a = 0, b = 0; };

struct ModeState {
    // -------- Search & Destroy
    int  round = 0;                      // rounds finished
    int  wins[2] = { 0, 0 };
    int  attackers = 0;                  // team on attack
    bool roundLive = false;              // false = intermission / not started
    float roundLeft = 0, interLeft = 0;
    int  startCount[2] = { 0, 0 };
    int  carrier = -1;                   // bomb carrier id (-1 none)
    Vec3 bombPos;                        // dropped / planted position
    bool planted = false; int site = -1; float bombLeft = 0;
    int  planter = -1; float plantProg = 0;   // 0..1
    int  defuser = -1; float defuseProg = 0;
    int  roundWinner = -1, roundReason = 0;   // reason: 1 explode 2 defuse 3 elim 4 time
    bool swapped = false;
    // -------- Kill Confirmed
    std::vector<ModeTag> tags; int nextId = 1;
    // -------- Hardpoint
    int  hpIndex = 0; float hpLeft = 0, hpAcc = 0; int hpOwner = -1; bool hpContested = false;
    // -------- streaks
    struct PlStreak {
        int id = 0; int kills = 0; std::vector<int> ready;
        int score = 0;                       // streak score this life; wraps after the most expensive pick
        unsigned perks = 0;                  // perk mask (replicated: Ghost needs it on every peer)
        int pick[3] = { STK_UAV, STK_CRATE, STK_SENTRY };   // host only
        bool picked = false;
    };
    std::vector<PlStreak> pls;
    float uavUntil[2] = { 0, 0 };        // match-time until which that team sees the enemy
    float cuavUntil[2] = { 0, 0 };       // match-time until which that team's counter-UAV jams the other radar
    std::vector<ModeCrate> crates;
    std::vector<ModeSentry> sentries;
    unsigned rng = 12345;
    // -------- output queues (drained by the glue)
    std::vector<ModeEvent> events;
    std::vector<ModeHit> hits;           // sentry damage the glue applies
    std::vector<std::pair<int,int>> rewards;   // (player, CrateReward HEALTH/AMMO) to apply locally by the glue
    // -------- per-tick inputs
    struct Use { int id = 0; bool on = false; };
    std::vector<Use> use;                // players holding the interact key

    void reset(const PvpRules& r, int mode);
    PlStreak& st(int id);
    void setUse(int id, bool on);
    bool using_(int id) const;
    // hooks called by PvpMatch
    void onKill(PvpMatch& m, int killer, int victim, bool scores = true);   // scores = false for streak weapons
    std::vector<int> tickMode(PvpMatch& m, float dt, const std::function<bool(const Vec3&, const Vec3&)>& los);   // returns ids to respawn (round start)
    // S&D
    std::vector<int> sndStartRound(PvpMatch& m);
    void sndEndRound(PvpMatch& m, int winnerTeam, int reason);
    int  sndAlive(const PvpMatch& m, int team) const;
    bool sndNearSite(const PvpMatch& m, const Vec3& p, int* siteOut = nullptr) const;
    // streaks
    bool useStreak(PvpMatch& m, int id, int type, const Vec3& pos, float yaw);
    // Sentry gadget: limited lifetime and ammunition, up to two per owner.
    bool deploySentry(PvpMatch& m, int id, const Vec3& pos, float yaw);
    bool hasStreak(int id, int type);
    void addStreak(int id, int type);
    const PlStreak* find(int id) const;
    int readyCount(int id, int type) const;
    bool consumeStreak(int id, int type);                    // removes one ready streak and announces it
    void addPoints(const PvpMatch& m, int id, int points);   // kills and objectives; awards the picks it crosses
    void setLoadout(int id, unsigned perks, const int picks[3]);
    bool teamJammed(const PvpMatch& m, int team) const;
    bool teamSeesEnemies(const PvpMatch& m, int team) const;
    float rand01() { rng = rng * 1664525u + 1013904223u; return (float)((rng >> 8) & 0xFFFF) / 65536.0f; }
    void damageSentry(int sentryId, float dmg, int attacker, const PvpMatch& m);
};

// bomb sites: rules->sites if authored, otherwise domination points A and B
std::vector<Vec3> modeBombSites(const PvpRules& r, std::vector<float>* radii = nullptr);
// Hardpoint rotation order (indices into rules.points), from rules.hpOrder or A,B,C...
std::vector<int> modeHillOrder(const PvpRules& r);
// authoring check: sites exist, are apart, each reachable by both teams (pathTime < 0 = unreachable)
bool modeValidate(const PvpRules& r, std::string& err, const std::function<float(const Vec3&, const Vec3&)>& pathTime = nullptr);

std::string modeEncode(const PvpMatch& m);                // "PM ..." (full state)
bool modeDecode(const char* line, PvpMatch& m);           // applies onto a client match; false on parse error
std::string modeEncodeEvent(const ModeEvent& e);          // "PE type a b"
bool modeDecodeEvent(const char* line, ModeEvent& e);

class Game;
int runModeTests(Game& g);                                // modes_test.cpp: --modetest
