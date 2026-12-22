#pragma once
// Phase 5 (finish the deferred list): pure rules shared by Game and the
// headless tests. No game.h / Windows dependency, so this module also
// compiles in the Linux harness. Items: #1 Skyfall shrinking platform,
// #2 grapple-for-all, #3 Big-Head mutator (bit in mutators.h, scale here),
// #4 Stalker/Mind infected bots (decision in phase4.h, ranges here),
// #5 Demolition Derby N-car FFA sizing/spawns, #6 Evolve! stage abilities,
// #7 Prop Panic multi-hunter / change-once / decoys, #8 Play-of-the-Match
// ghost replay moment scoring. See docs/PHASE5.md.
#include "math.h"
#include "match_settings.h"
#include <string>
#include <vector>

namespace p5 {

// ---- #1 Skyfall shrinking platform ---------------------------------------
// Staged shrink over the 4:00 match: full deck, then four shrink stages
// with a 5 s warning before each 10 s shrink, ending at r=5 (the old
// r=3.2 finale + 1 s grace executed respawns). Radius is the safe ring;
// the deck outside it is gone (host ring-out after the grace, which
// matches the 3 s respawn protection).
constexpr float SKY_FULL_RADIUS = 14.f;
constexpr float SKY_WARN_SECONDS = 5.f, SKY_SHRINK_SECONDS = 10.f;
constexpr float SKY_OUTSIDE_GRACE = 3.0f;   // seconds outside before the floor goes
struct SkyStage { float startAt; float radius; };
constexpr SkyStage SKY_STAGES[] = {
    { 60.f, 10.5f }, { 110.f, 8.0f }, { 160.f, 6.0f }, { 210.f, 5.0f },
};
constexpr int SKY_STAGE_COUNT = 4;
// Safe-ring radius at match time t (enabled=false pins the full deck).
float skyRadiusAt(float t, bool enabled);
// Stage index reached at t: 0 = full deck, 1..4 = shrink stages begun.
int skyStageAt(float t, bool enabled);
// Seconds until the next shrink starts when inside the warning window,
// else -1. Also returns the radius it will shrink to via nextRadius.
float skyWarnIn(float t, bool enabled, float* nextRadius = nullptr);
bool skyOutside(const Vec3& pos, float radius);   // flat distance from centre

// ---- #2 grapple-for-all ----------------------------------------------------
// Movement hook for everyone (ACT_GRIP / H; while grapple is enabled and
// allowed the press is consumed by phase5_game.cpp so it no longer also
// toggles the foregrip): fire at a solid surface, winch toward it.
// Stamina-gated with a hard cooldown so it cannot be spammed into flight;
// the host validates the anchor raycast and the cooldown, clients only
// request (MI GR) and pull locally once granted. Default OFF (host toggle).
constexpr float GRAPPLE_RANGE = 26.f, GRAPPLE_MIN_RANGE = 3.f;
constexpr float GRAPPLE_STAMINA = 30.f;        // 0..100 tank
constexpr float GRAPPLE_COOLDOWN = 4.f;        // seconds between fires
constexpr float GRAPPLE_DURATION = 2.2f;       // max winch time per hook
constexpr float GRAPPLE_PULL = 26.f;           // acceleration toward anchor
constexpr float GRAPPLE_MAX_SPEED = 13.f;      // under host motion caps
constexpr float GRAPPLE_RELEASE_DIST = 1.6f;   // auto-release near anchor
struct GrappleGate { bool ok = false; const char* why = ""; };
GrappleGate grappleGate(bool enabled, bool modeAllowed, float stamina,
                        float cooldownLeft, float anchorDist, bool anchorSolid);
// Velocity after one winch step: accelerate toward the anchor, cap speed
// with a soft arrival (cap shrinks near the anchor so the winch does not
// slam you into the wall it is anchored to), and never drag a grounded
// player along the floor toward a low anchor (needs an upward anchor).
Vec3 grapplePull(const Vec3& vel, const Vec3& pos, const Vec3& anchor, float dt,
                 bool grounded = false);
// Modes where grapple-for-all is sealed (own movement rules own the body):
// seated/disguise/infected modes, Convoy, and SKYFALL (a hook would undo
// every ring-out, which is the whole mode).
bool grappleModeAllowed(int pvpMode);
// Carriers are sealed even in allowed modes: Black Box case carrier and
// Loot Run loot carriers may not hook away with the objective.
bool grappleCarrierSealed(bool carryingObjective);

// ---- #3 Big-Head mutator ---------------------------------------------------
constexpr float BIG_HEAD_SCALE = 1.9f;
float bigHeadScale(bool mutatorOn);   // 1 or BIG_HEAD_SCALE

// ---- #5 Demolition Derby N-car FFA -----------------------------------------
constexpr int DERBY_FFA_MIN_CARS = 4, DERBY_FFA_MAX_CARS = 8;
// Cars on the grid: humans+bots, bot-filled up to the minimum, capped.
int derbyCarCount(int humans, int botsAvailable, bool ffaEnabled);
// Ring spawn for car i of n in the stadium (arena radius 38), facing centre.
Vec3 derbyFfaSpawn(int index, int count);
float derbyFfaYaw(int index, int count);
// Winner by credited destructions: highest score, -1 on a tie for first
// (timeout draw) unless someone reached the target (then first to it).
int derbyFfaWinner(const std::vector<int>& scores, int target);

// ---- #6 Evolve! stage abilities --------------------------------------------
// One ability per form, ACT_GRENADE (G), host-validated cooldowns:
//  Runner dash, Harpy leap, Knightmare lunge-grapple, Screamer scream,
//  Ironhide ground slam. Damage/knock values are host-applied.
enum EvolveAbility { EA_NONE = 0, EA_DASH, EA_LEAP, EA_LUNGE, EA_SCREAM, EA_SLAM };
struct EvolveAbilityDef {
    EvolveAbility kind; const char* name;
    float cooldown, radius, damage, knock;   // radius 0 = self movement only
};
const EvolveAbilityDef& evolveAbility(int stage);   // stage clamped 0..4
bool evolveAbilityReady(float now, float readyAt);

// ---- #7 Prop Panic multi-hunter / change-once / decoys ---------------------
// Hunters scale with lobby size so big lobbies stay tense; each hunter's
// health pool shrinks as their number grows (total pressure ~constant).
int propHunterCount(int players, bool multiEnabled);
int propHunterHealthEach(int props, int hunters);
int propScanChargesEach(int props, int hunters);
// Change-once: disguise changes are free while hiding, exactly one change
// is allowed once the hunt starts (charges = hunt-phase changes left).
constexpr int PROP_HUNT_CHANGES = 1;
bool propChangeAllowed(bool hidePhase, int huntChangesLeft);
// One decoy per prop per round: a static copy of your current disguise.
constexpr int PROP_DECOYS_PER_PROP = 1;
bool propDecoyAllowed(bool hidePhase, int decoysLeft, bool disguised);

// ---- #8 Play of the Match ghost replay -------------------------------------
// The host scores every credited kill as a replay moment and keeps the
// best one's killer-camera samples (existing killcam rings). Full
// multi-actor replay is deferred; this is the feasible subset.
struct MomentInput {
    bool headshot = false, melee = false, dropkick = false;
    bool ringOut = false, carWreck = false, finalForm = false;
    int combo = 1;              // kills in the chain (1 = single)
    float victimStage = 0;      // Evolve!/Evolution stage of the victim
};
int momentScore(const MomentInput& in);   // 0 = not replay-worthy
// Keep the new moment only when it strictly beats the stored best.
bool momentBeats(int score, int bestScore);

} // namespace p5

// Replicated Phase 5 state (PV snapshot "P5" extension, pvp.cpp): Skyfall
// safe-ring radius, Prop Panic decoys, live grapple anchors for rope
// rendering. Host-owned; clients render/enforce locally from it.
struct P5Decoy { int kind = -1; Vec3 pos; float yaw = 0; int owner = 0; };
struct P5Grapple { int id = 0; Vec3 anchor; float until = 0; };
struct P5State {
    float skyRadius = p5::SKY_FULL_RADIUS;
    std::vector<P5Decoy> decoys;
    std::vector<P5Grapple> grapples;
    void reset() { *this = P5State(); }
};
