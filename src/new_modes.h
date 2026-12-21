#pragma once
// Phase 3 new fun modes (docs/NEW_MODES.md): SKYFALL, PROP PANIC, DEMOLITION
// DERBY, LOOT RUN and EVOLVE!. Pure rules, no GL / Game / socket dependency;
// PvpMatch owns one NewModesState (pvpm.nm) and the host ticks it from
// PvpMatch::tick. Game glue lives in new_modes_game.cpp.
//
// Mode ids are appended to PvpMode (pvp.h) and never reorder: the constants
// below duplicate them as plain ints so this header stays dependency-light,
// the same pattern mutators.cpp uses. Keep in step with enum PvpMode.
#include "math.h"
#include "match_settings.h"
#include <iosfwd>
#include <string>
#include <vector>

namespace newmodes {

constexpr int SKYFALL = 19, PROP = 20, DERBY = 21, LOOT = 22, EVOLVE = 23;
constexpr int FIRST = SKYFALL, LAST = EVOLVE;
inline bool isNewMode(int mode) { return mode >= FIRST && mode <= LAST; }
// Host feature toggle per mode (host-config registry, default ON). A disabled
// mode cannot be selected, Quick-Played or started; the HC1 token syncs the
// host value to clients like every other toggle.
bool enabled(const matchset::Config& cfg, int mode);

// ---- LOOT RUN: FFA. Loot spawns at rotating domination points, carry up to
// 3 (each slows you), hold the rotating extraction zone to bank. First to 8.
constexpr int LOOT_CARRY_MAX = 3, LOOT_TARGET = 8, LOOT_MAX_ITEMS = 4;
constexpr float LOOT_TIME = 360.f, LOOT_EXTRACT_HOLD = 4.f, LOOT_SLOW_PER = .07f;
constexpr float LOOT_SPAWN_EVERY = 12.f, LOOT_EXPIRE = 45.f, LOOT_PICKUP_R = 1.7f;
constexpr float LOOT_EXTRACT_ROTATE = 60.f, LOOT_REVEAL_EVERY = 10.f, LOOT_REVEAL_FOR = 3.f;
inline float lootSpeedScale(int carry) {
    if (carry < 0) carry = 0; if (carry > LOOT_CARRY_MAX) carry = LOOT_CARRY_MAX;
    return 1.f - LOOT_SLOW_PER * (float)carry;
}

// ---- SKYFALL: FFA ring-out on a small platform high above a kill fog.
// Flint-Knock + dropkick only, gun damage is a token 1, health is high so
// position - not damage - decides. First to 10 ring-outs / 5 minutes.
constexpr float SKY_PLATFORM_Y = 14.f, SKY_RADIUS = 14.f, SKY_KILL_Y = SKY_PLATFORM_Y - 4.f;
constexpr int SKY_TARGET = 10;
constexpr float SKY_TIME = 300.f, SKY_HEALTH = 300.f, SKY_GUN_DAMAGE = 1.f;
constexpr float SKY_KNOCK_CREDIT = 6.f;   // seconds a knock stays credited
inline bool skyRingOut(const Vec3& pos) { return pos.y < SKY_KILL_Y; }

// ---- EVOLVE!: stat/melee class ladder only (v1). Kill with the claw to
// promote, a dropkick kill demotes the victim, the final-form kill wins.
// No infected abilities (spit / teleport / mind / stalker / shifter): those
// stay Infection-only and are deferred for this mode (docs/NEW_MODES.md).
constexpr int EVOLVE_STAGES = 5;
constexpr float EVOLVE_TIME = 480.f;
int evolveKind(int stage);              // InfectionClass id for the stage
const char* evolveName(int stage);      // RUNNER / HARPY / KNIGHTMARE / SCREAMER / IRONHIDE
float evolveHealth(int stage);
float evolveSpeed(int stage);           // move-speed multiplier vs a human
float evolveClawDamage(int stage);
float evolveClawCooldown(int stage);

// ---- PROP PANIC: Hunt preset. 30 s hide, 3 min hunt, unarmed props with a
// limited number of disguise changes, a taunt reveal every 20 s, and a
// wrong-shot health penalty for the hunter. HuntState has exactly one
// hunter, so the hunter scales with the prop count instead of multiplying;
// multi-hunter is deferred (docs/NEW_MODES.md).
constexpr float PROP_HIDE = 30.f, PROP_HUNT = 180.f, PROP_TAUNT_EVERY = 20.f;
constexpr float PROP_TAUNT_REVEAL = 3.f, PROP_WRONG_SHOT = 10.f;
constexpr int PROP_DISGUISE_CHARGES = 3;
inline int propHunterHealth(int props) { return 100 + 25 * (props < 1 ? 1 : props); }
inline int propScanCharges(int props) { return 2 + (props < 0 ? 0 : props) / 2; }

// ---- DEMOLITION DERBY: 2v2 team cars in the Knockout stadium (the
// DeathRaceState two-car constraint; an N-car FFA derby is deferred).
// First team to 5 destructions, or most destructions in 4 minutes.
constexpr int DERBY_TARGET = 5;
constexpr float DERBY_TIME = 240.f, DERBY_ARENA_R = 38.f, DERBY_WEAPONS_GRACE = 2.f;
constexpr int DERBY_LAUNCHERS = 2;      // per car, refilled on wreck respawn
Vec3 derbySpawn(int team);
float derbyYaw(int team);
Vec3 derbyNitro(int index);             // 4 arena nitro pickups
constexpr int DERBY_NITRO_COUNT = 4;

struct DerbyInput { float throttle = 0, steer = 0; bool nitro = false, brake = false; };
// Host-side bot driver: pursuit steering toward the target car, nitro on a
// straight run-up, reverse out when stuck (stuckFor = seconds near-stopped
// while trying to move). Pure so the test suite can drive it headless.
DerbyInput derbyBotInput(const Vec3& pos, float yaw, float speed, const Vec3& target, float stuckFor);
// Skyfall bot goal: stay off the rim first, close on the enemy second.
Vec3 skyfallBotGoal(const Vec3& pos, const Vec3& enemy, bool hasEnemy);

} // namespace newmodes

struct NmPlayer {
    int id = 0;
    int carry = 0;              // LOOT RUN: loot carried (0..LOOT_CARRY_MAX)
    int charges = newmodes::PROP_DISGUISE_CHARGES;   // PROP PANIC disguise changes left
    int lastKnockBy = -1, lastKnockWeapon = -1;      // SKYFALL ring-out credit
    float lastKnockAt = -99.f;
    float extractProg = 0;      // LOOT RUN extraction hold progress (seconds)
    float nextRevealAt = 0;     // LOOT carrier reveal / PROP taunt schedule
    float revealUntil = 0;      // revealed to everyone until this match time
    float snatchReadyAt = 0;    // LOOT melee-snatch cooldown
};
struct NmLoot { int id = 0; Vec3 pos; float expire = 0; };
struct NmEvent {
    enum Type { LOOT_PICKUP, LOOT_BANK, LOOT_DROP, LOOT_EXTRACT_MOVE, LOOT_SNATCH,
                SKY_RINGOUT, EVOLVE_PROMOTE, EVOLVE_DEMOTE, PROP_TAUNT, PROP_HIDE_END } type = LOOT_PICKUP;
    int a = 0, b = 0;           // actor id, amount / other id
};
struct NewModesState {
    int mode = 0;
    float phaseLeft = 0;        // PROP PANIC hide countdown (then hunt clock is pvpm.timeLeft)
    bool hidePhase = false;
    std::vector<NmPlayer> players;
    std::vector<NmLoot> loot;
    std::vector<NmEvent> events;    // drained by the glue (feed / audio)
    int nextLootId = 1, lootPoint = 0, extractPoint = 0;
    float nextLootAt = 0, extractRotateAt = 0;
    int destructions[2] = { 0, 0 }; // DERBY, mirrored from the race state
    NmPlayer* find(int id);
    const NmPlayer* find(int id) const;
    NmPlayer& ensure(int id);
    void reset(int mode_);
};

// PV snapshot extension ("NM 1 ...", pvp.cpp). Strict decode: unknown or
// duplicate player ids, out-of-range carries/charges and non-finite loot
// positions reject the whole snapshot.
void nmEncode(std::ostream& out, const NewModesState& nm);
bool nmDecode(std::istream& in, int mode, NewModesState& nm, const std::vector<int>& playerIds);
