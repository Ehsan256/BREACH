#pragma once
// Loadouts, XP / levels, weapon XP unlocks, daily / weekly challenges, cosmetics unlocks, spectate + killcam logic.
// Pure logic (no GL, no sockets, no Game): everything here is unit tested by --progtest (prog_test.cpp).
// Game glue lives in prog_game.cpp, the menu page in prog_ui.cpp, camo textures in camo_gen.cpp.
//
//  * Profile file: profile.dat next to the exe. Text, versioned ("BREACHPROF <n>"), FNV-1a checksum line, written to .tmp then renamed
//    over the old file (the previous good file is kept as .bak). A corrupt / truncated / missing file never crashes: .bak is tried, then defaults.
//    Version 1 migrates to Armory; the first save retains .v1.bak. Future versions open read-only.
//  * Perk slot API: another module calls progRegisterPerks(list); a class stores a perk id (0 = none, 1..n = list index + 1).
//    At spawn progPerkSpawnHook(perkId) is called (set it from the perk module).
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "armory.h"
#include "weapon_roster.h"

namespace prog {

// Earlier production batches must reject future roster saves read-only.
static const int VERSION = 3+(ARSENAL_WEAPON_COUNT+4)/5;
static const int MAX_LEVEL = 55;
static const int CLASS_SLOTS = 5;
static const int WPN_MAX = 32;            // profile arrays are sized for this many weapons (includes operator signature slots)
static const int CAMO_COUNT = 12, CHARM_COUNT = 8, EMBLEM_COUNT = 8, TITLE_COUNT = 10;
static const int NAME_MAX = 12;

// ---- XP ----
long xpForLevel(int level);               // total XP needed to reach `level` (level 1 = 0), strictly increasing
int  levelForXp(long xp);                 // 1..MAX_LEVEL
float levelProgress(long xp);             // 0..1 inside the current level (1 at the cap)

enum XpEvent { XPE_KILL = 0, XPE_HEADSHOT, XPE_OBJECTIVE, XPE_WAVE, XPE_PVP_KILL, XPE_MATCH_END, XPE_MATCH_WIN, XPE_COUNT };
int xpValue(int ev, int wave = 0);        // XP granted for the event (wave scales XPE_WAVE)
int weaponXpValue(int ev);                // weapon XP granted to the weapon used (kills / headshots only)

// ---- unlock rules ----
enum AttKind { ATT_OPTIC = 0, ATT_SUPP, ATT_GRIP };

struct Class {
    std::string name = "CLASS";
    int primary = 0, secondary = 1, melee = 0, grenade = 0;     // weapon indices, melee 0 knife / 1 katana, grenade = GrenadeType
    int optic[2] = {-1, -1};                                    // per gun (0 primary, 1 secondary): -1 = stock sight
    bool supp[2] = {false, false}, grip[2] = {false, false};
    int perk = 0;                                               // perk slot (0 none)
    bool used = false;
};

enum ChKind { CH_KILLS = 0, CH_HEADSHOTS, CH_WAVES, CH_OBJECTIVES, CH_WEAPON_KILLS, CH_XP, CH_COUNT };
struct ChallengeDef { int kind = 0, param = 0, target = 1, reward = 0; };
void dailyChallenges(int day, ChallengeDef out[3]);       // deterministic from the day number
void weeklyChallenges(int week, ChallengeDef out[3]);
std::string challengeText(const ChallengeDef& c);         // "GET 40 KILLS" / "GET 15 KILLS WITH M4A1 CARBINE"
int  dayNumber(long long unixSeconds, int tzOffsetSeconds = 0);   // days since 1970-01-01 in local time
int  weekNumber(int day);                                 // Monday based
int  todayDay();                                          // local time now

struct Profile {
    armory::Inventory inventory;
    bool storageReadOnly = false;                          // unsupported future file: never overwrite
    long xp = 0;
    int kills = 0, headshots = 0, deaths = 0, waves = 0, objectives = 0, matches = 0, wins = 0;
    long playSec = 0;
    long wxp[WPN_MAX] = {};
    Class cls[CLASS_SLOTS];
    int activeClass = -1;                                   // -1 = no class: deploy with the ARSENAL choice
    std::array<int, 3> arsenalGadgets{{0, 1, 2}};             // Kit used without an active Armory loadout.
    std::array<int, 10> weaponKeys{{0,1,2,3,4,5,6,7,8,20}}; // Slots 1..9,0; RPG has a normal number key.
    int camo[WPN_MAX] = {};                                 // selected camo per weapon (0 = none)
    int charm = -1, emblem = 0, title = 0;                  // -1 = no charm
    int dayStamp = -1, weekStamp = -1;
    int dprog[3] = {0, 0, 0}, wprog[3] = {0, 0, 0};
    bool ddone[3] = {false, false, false}, wdone[3] = {false, false, false};
    int level() const { return levelForXp(xp); }
};

// attachments and cosmetics
long attXpNeeded(int attKind, int value);                  // weapon XP needed (optic value = Optic enum, supp / grip value ignored)
bool attUnlocked(const Profile& p, int weapon, int attKind, int value);
long camoXpNeeded(int camo);                                // weapon XP (0 = free), 1..9; camo 10 / 11 are level gated
int  camoLevelNeeded(int camo);
bool camoUnlocked(const Profile& p, int weapon, int camo);
int  charmLevel(int i), emblemLevel(int i), titleLevel(int i);
bool charmUnlocked(const Profile& p, int i);
bool emblemUnlocked(const Profile& p, int i);
bool titleUnlocked(const Profile& p, int i);
const char* camoName(int i);
const char* charmName(int i);
const char* emblemName(int i);
const char* titleName(int i);

// ---- perk slot (leave-a-hook API) ----
struct PerkInfo { const char* name; int minLevel; };
void progRegisterPerks(const PerkInfo* list, int n);      // replaces the registered list (copy)
int  progPerkCount();
const PerkInfo* progPerk(int id);                           // id 1..count, nullptr otherwise
extern std::function<void(int perkId)> progPerkSpawnHook;   // called at spawn with the class perk (only when perk > 0)

// ---- classes ----
// Fixes a class in place so it is always playable; returns the number of fields that had to change.
// primary / secondary: firearm or launcher (never the katana), secondary != primary. Attachments must be allowed on the gun AND unlocked.
int  classValidate(Class& c, const Profile& p);
bool classIsValid(const Class& c, const Profile& p);
std::string classSanitizeName(const std::string& s);
Class classDefault(int slot);

// ---- awards ----
struct AwardResult { int xp = 0, levelBefore = 1, levelAfter = 1, challengesDone = 0, bonusXp = 0; };
void rollover(Profile& p, int day);                          // resets challenge progress when the day / week changed
// weapon < 0 = no weapon. Updates XP, weapon XP, stats and the challenge progress (rollover(day) first).
AwardResult award(Profile& p, int ev, int weapon, int wave, int day);
void noteDeath(Profile& p);

// ---- save / load ----
enum LoadStatus { PL_OK = 0, PL_MISSING, PL_CORRUPT_DEFAULTS, PL_RECOVERED_BAK, PL_UNSUPPORTED_VERSION };
std::string serialize(const Profile& p);
bool parse(const std::string& text, Profile& out);           // false = malformed / unsupported version (out untouched)
void sanitize(Profile& p);                                   // clamp everything, validate classes
bool saveTo(const Profile& p, const std::string& path);      // atomic (tmp + rename), keeps path.bak
int  loadFrom(const std::string& path, Profile& out);        // LoadStatus, never throws, out is always valid afterwards
std::string profilePath();                                   // <exe folder>\profile.dat

extern Profile g_prof;
extern bool g_profDirty;
extern bool g_profReadOnly;      // true until Game::progInit(false) runs: headless tests / screenshot runs never write profile.dat
void profileLoad();
void profileSave();

// ---- LAN identity: shared as "LV id level title emblem charm" ----
std::string encodeIdent(int id, const Profile& p);
bool decodeIdent(const char* line, int& id, int& level, int& title, int& emblem, int& charm);

// ---- spectating (pure rules) ----
enum SpecMode { SPM_COOP = 0, SPM_TEAM, SPM_FFA };
struct SpecPlayer { int id = 0, team = 0; bool alive = true; };
struct SpecRules { bool follow = false, freecam = false; };
// Derived only from host-owned state (mode, alive flags, match over): same answer on every peer.
SpecRules specRules(int mode, bool matchOver, bool anyTarget);
std::vector<int> specTargets(int mode, int myId, int myTeam, const std::vector<SpecPlayer>& all);   // sorted by id, living, not me, same team in coop / team modes
int  specCycle(const std::vector<int>& targets, int current, int dir);   // next id (wraps); current missing -> first / last; -1 when empty
struct SpecState { int target = -1; bool free = false; };
void specUpdate(SpecState& s, int mode, bool matchOver, const std::vector<int>& targets);   // drops a dead / invalid target, enforces the rules
void specToggleFree(SpecState& s, int mode, bool matchOver, const std::vector<int>& targets);

// ---- killcam ----
struct KcSample { float t = 0, x = 0, y = 0, z = 0, yaw = 0, pitch = 0; };
struct KcRing {
    static const int CAP = 64;                                 // 0.1 s spacing = 6.4 s of history
    KcSample s[CAP];
    int n = 0, head = 0;
    float last = -1000.0f;
    void push(const KcSample& k);                              // ignored when closer than 0.1 s to the previous one
    std::vector<KcSample> extract(float tEnd, float dur) const; // chronological samples with tEnd-dur <= t <= tEnd
    void clear() { n = head = 0; last = -1000.0f; }
};
static const float KC_DURATION = 4.0f;
std::string kcEncode(int killer, int victim, const std::vector<KcSample>& s);       // "CAM killer victim n <packed>"
bool kcDecode(const char* line, int& killer, int& victim, std::vector<KcSample>& out);   // t is relative to the first sample (0..)
struct KcPlayer {
    std::vector<KcSample> s;
    float t = 0;
    bool active = false, skipped = false;
    void start(const std::vector<KcSample>& samples);
    void advance(float dt);
    bool done() const { return !active; }
    void skip() { active = false; skipped = true; }
    bool pose(KcSample& out) const;                            // interpolated at t
    float duration() const { return s.empty() ? 0.0f : s.back().t - s.front().t; }
};


// ---- per-run runtime state owned by Game (prog_game.cpp); plain data so game.h only needs this header
struct Runtime {
    bool camOn = false;                                        // camera override (spectate / killcam), read by Game::cameraPos / Forward / Right
    float camX = 0, camY = 0, camZ = 0, camYaw = 0, camPitch = 0;
    SpecState spec;                                            // dead player's follow target / free cam
    float freeX = 0, freeY = 0, freeZ = 0, freeYaw = 0, freePitch = 0;
    bool freeInit = false, wasDead = false;
    float deadT = 0;
    KcPlayer kc;                                               // killcam playback (client side, also the host when it is the victim)
    int kcKiller = -1;
    std::string kcKillerName;
    bool kcOffered = false;
    std::map<int, KcRing> rings;                               // host: recent positions / aim per player id
    float clock = 0;
    float saveT = 0;
    std::string toast; float toastT = 0;                       // "LEVEL UP" style notices
    int lastWave = -1; bool lastClear = false;
    bool spawnApplied = false;
    std::vector<KcSample> kcPending; float kcRecvT = -100.0f;   // killcam received from the host, waiting for the death
    bool matchAwarded = false;
    float playAcc = 0, identT = 0;
    // menu page
    int uiTab = 0, uiSlot = 0, uiRow = 0;
    std::string uiNotice; float uiNoticeT = 0;
    int uiWeapon = 0;
    int browse[6] = {0, 0, 0, 0, 0, 0};                       // cosmetics tab: browsed camo / operator / charm / emblem / title
    bool editName = false;
};

} // namespace prog

int runProgTests();     // prog_test.cpp: Breach.exe --progtest --mute
