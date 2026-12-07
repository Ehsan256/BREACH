#pragma once
// ---------------------------------------------------------------------------
// locomotion.h / locomotion.cpp - the single movement truth.
//
//   input -> movement controller (game_update.cpp) -> LocoState
//                |-> first-person handling / camera
//                |-> network snapshot (locoWrite)
//   remote snapshot (locoRead -> locoApplySnapshot, locoAdvance) -> third-person body
//
// LocoState is presentation only: it never grants movement, ammo or damage.
// Tuning lives in assets/tuning/movement.json (Ctrl+F5 reloads it).
// ---------------------------------------------------------------------------
#include "math.h"
#include "weapon_roster.h"
#include <cstdint>
#include <iosfwd>
#include <string>
#include <utility>
#include <vector>

// Appended only: the value is what a snapshot carries.
enum class Loco : uint8_t { Idle, Walk, Run, Sprint, TacSprint, Slide, Air, Land,
                            Mantle, Ladder, Swim, Crouch, CrouchWalk, Down, Count };
const char* locoName(Loco s);
bool refinedMotionEnabled();     // false with MW4_LEGACY_MOTION=1 (game_update.cpp)

struct LocoState {
    Loco state = Loco::Idle, prev = Loco::Idle;
    float stateT = 0;          // seconds since `state` was entered
    Vec3 vel;                  // world m/s
    float speed01 = 0;         // horizontal speed / the held weapon's fastest speed, 0..1
    float moveDir = 0;         // velocity relative to facing: radians, 0 forward, +pi/2 right
    float stance = 0;          // 0 standing .. 1 crouched / sliding
    float tacCharge = 1;       // 0..1
    float gaitPhase = 0;       // 0..2pi, footfalls at 3pi/4 + k*pi
    float lean = 0;            // reserved (no lean mechanic), -1..1
    bool grounded = true;
    float actionDur = 0;       // Mantle / Slide: planned duration of the action
    Vec3 from, to;             // Mantle: start / end of the climb. Slide: start point / entry velocity
};

// What the controller knows this frame. locoSelect() is the transition table.
struct LocoFacts {
    bool down = false, mantle = false, ladder = false, swim = false, slide = false, grounded = true,
         tacSprint = false, sprint = false, crouched = false, walking = false, aiming = false;
    Vec3 vel;
    float yaw = 0, stance = 0, tacCharge = 1, gaitPhase = 0, topSpeed = 7.6f, actionDur = 0;
    Vec3 from, to;
};
static const float LOCO_LAND_TIME = 0.18f;   // how long Land is held after a hard touchdown
static const float LOCO_LAND_SPEED = 2.5f;   // downward speed that counts as a landing
// Priority: down > traversal > slide > air > tactical sprint > sprint > land > crouch / aim / walk / run / idle.
Loco locoSelect(const LocoFacts& f, const LocoState& current);
void locoStep(LocoState& s, const LocoFacts& f, float dt);

// ---- replication (a later protocol bump carries this block; nothing sends it yet) ----
void locoWrite(std::ostream& out, const LocoState& s);          // space separated integers
bool locoRead(std::istream& in, LocoState& s);                  // false: malformed, s untouched
// Receiver: adopt a snapshot (keeps prev / stateT coherent), then advance between snapshots.
void locoApplySnapshot(LocoState& live, const LocoState& snapshot);
void locoAdvance(LocoState& live, float dt);

// ---- controller memory (not replicated) ----
struct LocoControl {
    bool jumpWas = false, sprintWas = false;
    float jumpBuffer = 0;
    float sprintBlockT = 0;      // sprint stays cancelled for this long after fire / ADS intent
    float sprintPressAge = 10;   // double tap detection
    bool tacWanted = false, tacActive = false;
    float tacCharge = 1, tacRestT = 0;
    float slideAge = 0, slideHold = 0;
    bool slideKeyHeld = false, slideJump = false;
    float landPenalty = 0, landSlowT = 0;      // speed lost on touchdown, fading over tuning landTime
    float eyeFrom = 1.70f, eyeGoal = 1.70f, eyeAge = 10;   // timed stance transition
    int mantleKind = 0;          // MantleKind of the current traversal
    float mantleTop = 0;         // ledge height of the current traversal
};

// ---- tuning ----
// Nested objects of numbers and strings, flattened to ("a/b/c", text). Shared by every tuning file.
bool tuningReadJson(const std::string& json, std::vector<std::pair<std::string, std::string>>& out, std::string* error = nullptr);
enum LocoClass { LC_PISTOL = 0, LC_SMG, LC_SHOTGUN, LC_AR, LC_BR, LC_LMG, LC_SNIPER, LC_COUNT };
struct LocoProfile {
    int cls = LC_AR;
    float walk = 5.3f, sprint = 6.3f, tac = 7.6f, ads = 2.8f, crouch = 2.6f;   // m/s; walk = the default (not slow) pace
    float tacTime = 4.0f;          // seconds of tactical sprint on a full charge
    float sprintOutScale = 1.0f;   // multiplies the weapon's sprint-to-fire delay
};
struct LocoTuning {
    LocoProfile cls[LC_COUNT];
    LocoProfile weapon[WEAPON_COUNT];
    float strafe = .90f, back = .70f, slowWalk = .55f;
    float accel = 12.f, friction = 9.f, stopSpeed = 2.4f;
    float airAccel = 6.f, airMinSpeed = 2.0f;
    float jumpSpeed = 6.55f, jumpBuffer = .10f;
    float sprintResume = .25f;
    float tacRecharge = 4.f, tacRechargeDelay = .75f, tacMinStart = .15f, tacDoubleTap = .30f, tacSprintOutMul = 1.4f;
    float slideBoost = 1.75f, slideMax = 11.f, slideTime = .90f, slideMaxTime = 2.0f, slideBrake = 2.5f,
          slideDrag = .35f, slideSlope = 10.f, slideCooldown = 1.1f, slideMinSpeed = .90f, slideCancelHold = .25f;
    float crouchTime = .20f;
    float landMinSpeed = 5.f, landFullSpeed = 14.f, landMaxPenalty = .55f, landTime = .45f;
    float mantleHighTime = .95f, vaultMinTime = .30f, vaultMaxTime = .50f;
    // Infected bodies keep their own (classic) controller and mode multipliers.
    float infectedWalk = 5.3f, infectedSprint = 7.9f, infectedAds = 3.2f, infectedCrouch = 2.6f, infectedSlowWalk = 2.9f;
};
LocoTuning locoDefaultTuning();
// Applies the JSON text over `t`. On a syntax error returns false and leaves `t` untouched.
bool locoParseTuning(const std::string& json, LocoTuning& t, std::string* error = nullptr);
std::string locoTuningPath();                       // <exe folder>\assets\tuning\movement.json
const LocoTuning& locoTuning();                     // loaded on first use
bool locoReloadTuning();                            // keeps the previous values when the file is bad
int locoClassOf(int weapon);
const LocoProfile& locoProfile(int weapon);

// ---- pure movement rules ----
enum MantleKind { MK_CLIMB = 0, MK_HIGH, MK_VAULT };
// Share of the rise (yv) and of the horizontal travel (hv) done at t = 0..1 of a climb.
void locoMantleCurve(int kind, float t, float& yv, float& hv);
float locoLandPenalty(float impact, const LocoTuning& t);                      // 0..landMaxPenalty of top speed
float locoDirScale(float ix, float iz, const LocoTuning& t);                  // strafe / backpedal multiplier
void locoAirControl(Vec3& vel, const Vec3& wishDir, float wishSpeed, float dt, const LocoTuning& t);   // steer, never gain speed
float locoSlideSpeed(float speed, float slope, float dt, const LocoTuning& t); // slope: rise per metre, negative downhill
// Advances the tactical sprint charge; returns true while tactical sprinting.
bool locoTacStep(LocoControl& c, bool allowed, float tacTime, float dt, const LocoTuning& t);
