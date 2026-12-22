#pragma once
// Phase 4 (fun fixes & features): pure rules shared by Game and the headless
// tests. No game.h / Windows dependency, so this module also compiles in the
// Linux harness. Items: #5 infection bot abilities + survivor bot gadgets,
// #6 Evolution assist promotion + bot katana dash, #7 party lobby (queue,
// shuffle, handicaps), #8 Play of the Match superlatives, #9 Hunt/Death Race
// bot fill, #13 Breach Charge + Trophy gadgets, #14 wall-run, #15 captions +
// per-player voice mute, #16 perf tiers. See docs/PHASE4.md.
#include <string>
#include <vector>

namespace p4 {

// ---- #7 handicaps -------------------------------------------------------
// Per-player multipliers set by the host in the party lobby. 1 = neutral.
struct Handicap { float hp = 1.f, dmg = 1.f, respawn = 1.f; };
constexpr float HANDICAP_MIN = 0.5f, HANDICAP_MAX = 2.0f, HANDICAP_STEP = 0.25f;
float clampHandicap(float v);                 // clamp + snap to 0.25 steps
Handicap clampHandicap(Handicap h);
bool handicapNeutral(const Handicap& h);
// Special-health modes keep their authored pools: handicaps are capped to a
// narrow band there instead of the full range (Juggernaut/Skyfall/Evolve!/
// Hunt/Prop/Infection/Death Race/Derby/Christmas pass special=true).
Handicap handicapForMode(Handicap h, bool specialHealthMode);
bool anyHandicapActive(const std::vector<Handicap>& all);
// XP / challenge progress is disabled while any handicap is non-neutral
// (same precedent as cheats).
bool progressionAllowed(bool cheats, const std::vector<Handicap>& all);
// Deterministic host-side team shuffle: returns team (0/1) per roster slot,
// sizes differ by at most one. Seed makes it reproducible in tests.
std::vector<int> shuffleTeams(int count, unsigned seed);
// Next-mode queue: votes[i] = mode id or -1. Returns winning mode id, or -1
// when nobody voted. Ties break toward the earliest mode id in `allowed`.
int queueWinner(const std::vector<int>& votes, const std::vector<int>& allowed);

// ---- #6 Evolution assist promotion + katana dash ------------------------
// Every 2nd assist promotes one stage, but never into or past the katana
// (final) stage: promotion requires stage+1 < stageCount-1.
bool assistPromotes(int assistsAfterAward, int stage, int stageCount);
struct DashDecision { bool dash = false; float impulse = 0; };
constexpr float KATANA_DASH_MIN = 3.5f, KATANA_DASH_MAX = 8.f;
constexpr float KATANA_DASH_DAMAGE = 85.f, KATANA_DASH_COOLDOWN = 2.2f;
// Bot katana dash: target 3.5-8 m away with line of sight, cooldown ready.
DashDecision katanaDash(float dist, bool los, float cooldownLeft);

// ---- #5 infection bot abilities -----------------------------------------
// kind uses the InfectionClass ids (infection.h): 0 Runner, 1 Spitter,
// 3 Screamer, 5 Teleporter, 7 Stalker, 8 Mind Controller, 9 Shape Shifter
// (Stalker/Mind completed in Phase 5).
enum BotAbility { BA_NONE = 0, BA_SPIT, BA_SCREAM, BA_TELEPORT, BA_SHAPE,
                  BA_STALK, BA_POUNCE, BA_MIND };
struct BotAbilityInput {
    int kind = 0;
    float dist = 999.f;        // to nearest survivor
    bool los = false;
    int survivorsNear = 0;     // survivors within scream radius
    float cooldownLeft = 0;    // ability recharge remaining
    bool disguised = false;    // shifter currently in human form
    bool seenBySurvivor = false;
    bool onSurface = false;    // stalker attached to a wall/ceiling (pounce ready)
};
BotAbility infectionBotAbility(const BotAbilityInput& in);
// Survivor bot gadget pick: 0 none, 1 frag, 2 flash, 3 smoke. Counts are the
// bot's own per-life counters (1-2 per life each, refilled on spawn).
int survivorBotGadget(float dist, bool los, int frags, int flashes, int smokes,
                      bool targetGrouped, bool retreating);

// ---- #9 Hunt / Death Race bot fill --------------------------------------
// Hunter bot may only engage on a real contact (undisguised, moving,
// taunt-revealed, or freshly scanned) with line of sight. No wallhack.
bool huntBotEngage(bool los, bool undisguised, bool moving, bool revealed,
                   bool scanContact, float dist);
struct RaceInput {
    float headingErr = 0;      // signed angle to lookahead point (rad)
    float curvature = 0;       // upcoming track curvature 0..1
    float speed = 0, topSpeed = 40;
    float gapToLeader = 0;     // metres behind leader (rubber-band input)
    float stuckFor = 0;        // seconds below crawl speed while racing
};
struct RaceControl { float steer = 0, throttle = 0; bool reverse = false, nitro = false; };
RaceControl raceBotControl(const RaceInput& in);
constexpr float RUBBER_BAND_CAP = 0.08f;   // max +8% top speed when trailing
float rubberBandScale(float gapToLeader);  // 1 .. 1+RUBBER_BAND_CAP

// ---- #13 gadgets ---------------------------------------------------------
constexpr float BREACH_RADIUS = 5.5f, BREACH_DAMAGE = 90.f, BREACH_STUN = 1.6f;
float breachDamageAt(float dist, bool los);   // 0 outside radius / no LOS
float breachStunAt(float dist, bool los);
constexpr float TROPHY_RADIUS = 9.f;
constexpr int TROPHY_CHARGES = 3;
// Trophy intercepts an enemy projectile (frag/rocket/knife: kind 0/1/2)
// inside radius with LOS to the device, while charges remain. Friendly
// projectiles and hitscan are never intercepted.
bool trophyIntercepts(bool enemyOwned, int projKind, float dist, bool los, int chargesLeft);

// ---- #14 wall-run ---------------------------------------------------------
struct WallRun {
    bool active = false;
    float time = 0;            // seconds on this wall (cap WALLRUN_MAX)
    int wallId = -1;           // identity of current wall (normal bucket)
    int lastWallId = -1;       // no same-wall regrab until grounded
    float side = 0;            // -1 wall on left, +1 wall on right
};
constexpr float WALLRUN_MAX = 1.8f, WALLRUN_MIN_SPEED = 5.5f;
constexpr float WALLRUN_SINK = 1.2f;         // slow sink while running (m/s), after the grip phase
constexpr float WALLRUN_GRIP = 0.45f;        // opening grip: vy eases +0.9 -> -WALLRUN_SINK over this long,
                                             // so catching the wall does not instantly kill the jump arc
constexpr float WALLRUN_STAMINA = 14.f;      // stamina per second (a full run + kick ~= 0.33 of the pool)
struct WallRunInput {
    bool airborne = false, grounded = false;
    float speed = 0;           // horizontal speed
    float stamina = 100;       // 0..100
    bool wallNear = false;     // side raycast hit
    int wallId = -1;
    float side = 0;
    bool jumpPressed = false;
    float dt = 0;
};
struct WallRunOut {
    bool active = false;
    float vy = 0;              // vertical velocity to apply while active
    float roll = 0;            // camera roll (rad, signed by side)
    bool wallKick = false;     // jump off the wall this frame
    float staminaDrain = 0;
};
WallRunOut wallRunStep(WallRun& s, const WallRunInput& in);

// ---- #8 Play of the Match -------------------------------------------------
struct PlayerStats {
    int id = 0;
    std::string name;
    int kills = 0, deaths = 0, headshots = 0, assists = 0, objective = 0;
    int dropkickKills = 0, meleeKills = 0, carDestructions = 0;
    float longestLife = 0;     // seconds
    bool firstBlood = false;
};
struct Superlative { const char* title; int playerId; std::string detail; };
// Up to `maxCards` cards, one per category, only when the stat is non-zero
// (longest life needs >= 20 s). Order is presentation order.
std::vector<Superlative> superlatives(const std::vector<PlayerStats>& rows, int maxCards = 4);

// ---- #15 captions + voice mute --------------------------------------------
struct Caption { std::string text; float until = 0; float bearing = 0; bool directional = false; };
struct CaptionQueue {
    std::vector<Caption> items;
    static constexpr size_t MAX = 3;
    void push(const std::string& text, float now, float seconds = 2.5f,
              float bearing = 0, bool directional = false);
    void prune(float now);
    // Screen arc position for a directional cue: -1 left .. +1 right,
    // from bearing relative to camera yaw (radians).
    static float arcX(float bearing, float camYaw);
};
// Per-player voice mute set, persisted as a comma list of names (names are
// stable across sessions; ids are not).
struct VoiceMutes {
    std::vector<std::string> names;
    bool muted(const std::string& name) const;
    void toggle(const std::string& name);
    std::string encode() const;
    void decode(const std::string& s);
};

// ---- #16 perf tiers ---------------------------------------------------------
// quality: 0 LOW, 1 MEDIUM, 2 HIGH, 3 ULTRA (settings gfx quality).
struct PerfTier {
    int shadowCascades;        // cascades rendered
    float shadowDistance;      // metres
    bool depthPrepass;         // skipped on LOW/MEDIUM
    bool ao;                   // screen AO off on LOW
};
PerfTier perfTier(int quality, bool scalingEnabled);

} // namespace p4
