#pragma once
// ---------------------------------------------------------------------------
// handling_graph.h / handling_graph.cpp - first-person weapon handling.
//
//   LocoState + actions -> handling state -> per-class pose (data) + inertialization
//                       -> procedural layers (breathing, footsteps, inertia, sway, landing, recoil)
//
// Presentation only. Poses are offsets on top of the weapon's authored hip pose.
// Data: assets/tuning/handling/<class>.json (Ctrl+F5 reloads it).
// MW4_LEGACY_HANDLING=1 restores the previous composition.
// ---------------------------------------------------------------------------
#include "locomotion.h"
#include "math.h"
#include <cstdint>
#include <string>

namespace hg {

bool enabled();

struct Quat { float w = 1, x = 0, y = 0, z = 0; };
Quat fromRotationVector(const Vec3& v);
Mat4 toMatrix(const Quat& q);
struct Pose { Vec3 pos; Quat rot; };

// The first values mirror Loco one to one; the rest are actions.
enum State : uint8_t { IDLE, WALK, RUN, SPRINT, TAC_SPRINT, SLIDE, AIR, LAND, MANTLE, LADDER, SWIM, CROUCH, CROUCH_WALK, DOWN,
                       READY, BASH, STATE_COUNT };
static_assert(int(DOWN) == int(Loco::Down), "handling states mirror Loco");

// pos, rotation vector, support hand release (0 on the gun .. 1 free), free hand target (view space).
enum Channel { CX, CY, CZ, CRX, CRY, CRZ, RELEASE, HX, HY, HZ, CHANNELS };

enum Class { PISTOL, SMG, SHOTGUN, AR, BR, LMG, SNIPER, LAUNCHER, MELEE, CLASS_COUNT };
extern const char* const CLASS_NAMES[CLASS_COUNT];

struct Entry {
    float v[CHANNELS] = {0, 0, 0, 0, 0, 0, 0, -.24f, -.32f, -.34f};
    float blend = .20f;      // inertialization time into this state
    float swing = 0;         // gait pumping (tactical sprint)
    float flip = 0;          // one-shot roll on entry, radians (tactical sprint gun flip)
};
struct Motion { float x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0; };

struct PoseSet {
    Entry state[STATE_COUNT];
    Entry mantleHigh, vault;
    Motion draw, holster, bashWind, bashStrike;
    float gunBash = 0;       // > 0: melee is shown as a gun bash instead of the knife
};

int classOf(int weapon);
const PoseSet& poses(int weapon);
bool reload();               // false when a file is bad or missing (built-in values stay for it)
// Applies one class file over `set`; `weapon` >= 0 also applies its "weapons/<name>" overrides.
bool parse(const std::string& json, PoseSet& set, int weapon, std::string* error = nullptr, int* unknown = nullptr);

struct Facts {
    Loco loco = Loco::Idle;
    bool action = false;         // firing / aiming / reloading / throwing: carry poses give way
    bool reloading = false;
    bool bash = false;
    float locoTime = 0;          // seconds in `loco`
    float actionU = 0;           // 0..1 progress of mantle / gun bash
    int mantleKind = 0;          // 0 climb, 1 high, 2 vault
    float gaitPhase = 0;
    float speed = 1;             // 0..1 how much of a moving carry pose applies
    float climb = 0;             // ladder height, drives the rung hand
    float readyTime = .18f;      // the weapon must be back by then (sprint-out)
    bool hasLedge = false;
    Vec3 ledge;                  // support hand target on the ledge, view space
};

// Quintic inertialization of one channel's offset down to zero (position and velocity continuous).
struct Decay {
    float a = 0, b = 0, c = 0, halfAccel = 0, v0 = 0, x0 = 0, duration = 0;
    void start(float offset, float velocity, float time);
    float at(float t) const;
};

struct Graph {
    bool valid = false;
    State state = IDLE;
    int kind = 0;
    float age = 0;               // seconds in `state`
    float decayAge = 0;
    float out[CHANNELS] = {};
    float rate[CHANNELS] = {};
    Decay decay[CHANNELS];
    void reset() { valid = false; }
};

struct Output { Pose pose; float release = 0; Vec3 hand; };

State select(const Facts& f);
Output step(Graph& graph, const PoseSet& set, const Facts& f, float dt);

// ---- procedural layers (H3) ----
struct LayerInput {
    float time = 0, ads = 0, strength = 1, reload = 0, sprint = 0, mass = 1;
    float stance = 0, exertion = 0;                        // crouch steadies, low stamina breathes harder
    float bobPhase = 0, bobAmp = 0;                        // footfalls at 3pi/4 + k*pi, shared with the footstep sounds
    float moveForward = 0, moveForwardRate = 0, moveSide = 0;
    float swayX = 0, swayY = 0, swayRX = 0, swayRY = 0;
    float landY = 0, landRate = 0;
    float kickZ = 0, kickRX = 0, kickRY = 0, kickRZ = 0, recoilPitch = 0;
    bool refined = true, pivotSway = true;
};
struct LayerOutput {
    Vec3 pos;
    Vec3 rot;                    // added to the gun's own pitch / yaw / roll
    Vec3 pivot;                  // rotation vector applied about the firing grip
};
LayerOutput layers(const LayerInput& in);

}
