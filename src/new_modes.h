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
// 3 (each slows you), hold the rotating extraction zone to bank. First to 6.
// Supply retune (audit): a spawn every 8 s, up to 6 live, so a 6-player lobby
// can actually reach the target inside the clock instead of timing out at 3-6.
constexpr int LOOT_CARRY_MAX = 3, LOOT_TARGET = 6, LOOT_MAX_ITEMS = 6;
constexpr float LOOT_TIME = 360.f, LOOT_EXTRACT_HOLD = 4.f, LOOT_SLOW_PER = .07f;
constexpr float LOOT_SPAWN_EVERY = 8.f, LOOT_EXPIRE = 45.f, LOOT_PICKUP_R = 1.7f;
// Extraction progress decays at half the gain rate when you leave the zone
// (never an instant reset); another living player in the zone contests it
// and pauses progress instead of wiping it.
constexpr float LOOT_EXTRACT_DECAY = .5f;
constexpr float LOOT_EXTRACT_ROTATE = 60.f, LOOT_REVEAL_EVERY = 10.f, LOOT_REVEAL_FOR = 3.f;
inline float lootSpeedScale(int carry) {
    if (carry < 0) carry = 0; if (carry > LOOT_CARRY_MAX) carry = LOOT_CARRY_MAX;
    return 1.f - LOOT_SLOW_PER * (float)carry;
}

// ---- SKYFALL: FFA ring-out on a circular platform high above a kill fog.
// Flint-Knock + dropkick only, gun damage is a token 1 so position - not
// damage - decides; melee/dropkick chip for 15. First to 6 ring-outs /
// 4 minutes (audit retune: 10 in 5:00 was unreachable solo).
constexpr float SKY_PLATFORM_Y = 14.f, SKY_RADIUS = 14.f, SKY_KILL_Y = SKY_PLATFORM_Y - 4.f;
constexpr int SKY_TARGET = 6;
constexpr float SKY_TIME = 240.f, SKY_HEALTH = 100.f, SKY_GUN_DAMAGE = 1.f;
constexpr float SKY_CHIP_DAMAGE = 15.f;   // melee / dropkick damage in-mode
constexpr float SKY_KNOCK_CREDIT = 6.f;   // seconds a knock stays credited
// In-mode Flint-Knock tuning vs the global weapon (flint_knock.h): the
// 11 m/s self-knock threw the shooter off a 14 m deck, the 8 m/s enemy
// shove could not ring anyone out. Halve the self-knock (5.5 m/s), raise
// the enemy shove to 10.5 m/s.
constexpr float SKY_SELF_KNOCK_SCALE = .5f, SKY_ENEMY_KNOCK_SCALE = 1.3125f;
constexpr float SKY_RESPAWN_GRACE = 3.f;  // spawn protection + shrink grace
inline bool skyRingOut(const Vec3& pos) { return pos.y < SKY_KILL_Y; }
// Respawn ring radius for the current safe ring: always comfortably inside
// the shrink (never the old fixed 10.5 m ring the shrink executed), and
// never so central that respawns pile onto the fight.
inline float skySpawnRadius(float safeRadius) {
    const float r = safeRadius - 2.f;
    return r < 2.5f ? 2.5f : r > 8.f ? 8.f : r;
}
// Pull a spawn point onto the dynamic respawn ring (keeps its angle/yaw).
inline Vec3 skyClampSpawn(const Vec3& pos, float safeRadius) {
    const float r = std::sqrt(pos.x * pos.x + pos.z * pos.z);
    const float want = skySpawnRadius(safeRadius);
    if (r <= want || r < .01f) return pos;
    Vec3 out = pos; out.x *= want / r; out.z *= want / r;
    return out;
}

// ---- EVOLVE!: stat/melee class ladder. Kill with the claw to promote, a
// dropkick kill demotes the victim, the final-form kill wins. Phase 5
// adds one host-validated ability per form (phase5.h evolveAbility).
constexpr int EVOLVE_STAGES = 5;
constexpr float EVOLVE_TIME = 360.f;   // 6:00 (was 8:00: final-form stall)
constexpr int EVOLVE_SLAM_WEAPON = -8; // Ironhide slam: own id, never eaten by claw cooldown
int evolveKind(int stage);              // InfectionClass id for the stage
const char* evolveName(int stage);      // RUNNER / HARPY / KNIGHTMARE / SCREAMER / IRONHIDE
float evolveHealth(int stage);
float evolveSpeed(int stage);           // move-speed multiplier vs a human
float evolveClawDamage(int stage);
float evolveClawCooldown(int stage);
float evolveClawDps(int stage);         // damage/cooldown, monotonic up the ladder

// ---- PROP PANIC: Hunt preset. 30 s hide, 3 min hunt, unarmed props, a
// taunt reveal every 20 s, and a wrong-shot health penalty for hunters.
// Phase 5: multi-hunter in big lobbies, free disguise changes while
// hiding then exactly one change in the hunt, one decoy per prop.
constexpr float PROP_HIDE = 30.f, PROP_HUNT = 180.f, PROP_TAUNT_EVERY = 20.f;
constexpr float PROP_TAUNT_REVEAL = 3.f, PROP_WRONG_SHOT = 10.f;
constexpr int PROP_WRONG_GRACE = 2;        // free settled misses per hunter per round
constexpr float PROP_WRONG_SETTLE = .75f;  // async shots/hits accounting window
constexpr int PROP_DISGUISE_CHARGES = 1;   // hunt-phase changes (hide changes are free)
inline int propHunterHealth(int props) { return 100 + 25 * (props < 1 ? 1 : props); }
inline int propScanCharges(int props) { return 2 + (props < 0 ? 0 : props) / 2; }

// ---- DEMOLITION DERBY: N-car FFA in the Knockout stadium (Phase 5;
// host toggle derby_ffa OFF restores the legacy 2v2 team cars).
// Economy retune (audit): 450 HP cars and first to 3 credited destructions
// is reachable in 4 minutes; 900 HP / 5 was not. Wreck credit goes to the
// car that dealt the most damage that life (damage ledger in death_race),
// rams hurt the victim far more than the rammer, and two repair pads heal.
constexpr int DERBY_TARGET = 3;
constexpr float DERBY_TIME = 240.f, DERBY_ARENA_R = 38.f, DERBY_WEAPONS_GRACE = 2.f;
constexpr float DERBY_HEALTH = 450.f;
constexpr int DERBY_LAUNCHERS = 2;      // per car, refilled on wreck respawn
Vec3 derbySpawn(int team);
float derbyYaw(int team);               // tangent to the arena, not head-on at centre
Vec3 derbyNitro(int index);             // 4 arena nitro pickups
constexpr int DERBY_NITRO_COUNT = 4;
Vec3 derbyRepair(int index);            // 2 arena repair pads (pickup slots 4-5)
constexpr int DERBY_REPAIR_COUNT = 2;
constexpr float DERBY_REPAIR_HEAL = 180.f;   // 40% of a derby hull
// Bot gunner (visible fire): one burst per interval per bot, capped range.
// Damage is pre-hull-scale; DeathRaceState::damage applies the 0.55 bullet
// hull factor, so 22 here is ~12 effective, down from an invisible 26/0.9 s.
constexpr float DERBY_GUNNER_DAMAGE = 22.f, DERBY_GUNNER_EVERY = 1.4f, DERBY_GUNNER_RANGE = 30.f;

struct DerbyInput { float throttle = 0, steer = 0; bool nitro = false, brake = false; };
// Host-side bot driver: pursuit steering toward the target car, nitro on a
// straight run-up, reverse out when stuck (stuckFor = seconds near-stopped
// while trying to move). Pure so the test suite can drive it headless.
DerbyInput derbyBotInput(const Vec3& pos, float yaw, float speed, const Vec3& target, float stuckFor);
// Skyfall bot goal: recover inside the ring first, then take the inside
// shoulder and push the enemy outward (never chase them off the rim).
// botId only spreads bots tangentially so they do not centre-pile.
Vec3 skyfallBotGoal(const Vec3& pos, const Vec3& enemy, bool hasEnemy,
                    float safeRadius = SKY_RADIUS, int botId = 0);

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
    int decoys = 1;             // PROP PANIC decoy drops left (Phase 5)
    int lastHurtBy = -1, prevHurtBy = -1;   // EVOLVE! assist ledger (host-only, not on wire)
    float lastHurtAt = -99.f, prevHurtAt = -99.f;
};
struct NmLoot { int id = 0; Vec3 pos; float expire = 0; };
struct NmEvent {
    enum Type { LOOT_PICKUP, LOOT_BANK, LOOT_DROP, LOOT_EXTRACT_MOVE, LOOT_SNATCH,
                SKY_RINGOUT, EVOLVE_PROMOTE, EVOLVE_DEMOTE, PROP_TAUNT, PROP_HIDE_END, EVOLVE_ASSIST } type = LOOT_PICKUP;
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
