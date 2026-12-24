#pragma once
// ---------------------------------------------------------------------------
// body_graph.h / body_graph.cpp - the third-person operator body.
//
//   LocoState (network snapshot, or derived from motion) -> bodyUpdate -> BodyAnim
//   BodyAnim -> bodySample -> BodyPose (feet, pelvis, spine, gun, hands) -> models.cpp
//
// Nothing here moves an actor, spends ammo or deals damage. Hit tests read the same pose (bodyHit).
// Model space: +X right, +Y up, -Z forward, origin between the feet.
// ---------------------------------------------------------------------------
#include "locomotion.h"
#include <cstdint>

struct BodyInput {
    Vec3 pos;
    float yaw = 0, verticalSpeed = 0, aimPitch = 0;
    int weapon = 0, flags = 0, actionU = 0;      // WeaponPresentation
};

struct BodyAnim {
    LocoState loco;
    bool init = false;
    bool driven = false;             // loco comes from network snapshots; otherwise it is derived from motion
    uint32_t seq = 0;                // last snapshot adopted
    Vec3 lastPos;
    bool turning = false;            // stepping the feet round after a large turn
    float speed = 0, dir = 0;        // smoothed flat speed (m/s) and direction relative to facing (0 forward, +pi/2 right)
    float velF = 0, velR = 0;        // smoothed velocity, used for acceleration lean
    float phase = PI * .5f;          // gait cycle: left foot plants at pi/2, right at 3pi/2
    float cycle = 2.17f;             // metres travelled per full cycle
    float senderPhase = 0;           // gaitPhase seen last frame (footfall detection)
    // blend weights, 0..1
    float move = 0, run = 0, sprint = 0, tac = 0, crouch = 0, slide = 0, air = 0, mantle = 0, ladder = 0, swim = 0, ads = 0, fire = 0;
    float footYaw = 0;               // world yaw the feet are planted at (turn in place)
    float hipYaw = 0;                // lower body yaw relative to facing
    float stepping = 0;              // turn-in-place foot lift
    float leanF = 0, leanR = 0;      // start / stop / pivot
    float landT = 1, landAmp = 0;
    float fallSpeed = 0, vy = 0;
    float draw = 0;                  // seconds left of the visible holster / draw
    int weapon = -1;
    float ground[2] = {0, 0};        // ground height under the right / left foot relative to the root
};

struct BodyFoot { Vec3 pos; float pitch = 0; };   // ankle, model space
struct BodyPose {
    BodyFoot foot[2];                // 0 right, 1 left
    float pelvisY = .9f, pelvisX = 0, pelvisZ = 0, pelvisPitch = 0, pelvisRoll = 0, hipYaw = 0;
    float torsoYaw = 0, torsoPitch = 0, torsoRoll = 0;   // relative to facing / upright
    float spineAim = 0, neckAim = 0, gunAim = 0;         // aim pitch split between spine, neck and the gun
    float headPitch = 0, headYaw = 0, headRoll = 0;
    Vec3 gunPos;                     // torso space
    float gunYaw = 0, gunPitch = 0, gunRoll = 0, gunW = 0;   // override weight over the standard hold
    Vec3 hand[2];                    // model space targets, 0 right, 1 left
    float handW[2] = {0, 0};
};

static const float BODY_ANKLE = .085f, BODY_LEG = .845f, BODY_HIP_X = .105f;
static const float BODY_DRAW_TIME = .42f;
static const float BODY_FOOTFALL = 2.35619449f;   // 3pi/4: LocoState::gaitPhase of a footfall

void bodyUpdate(BodyAnim& b, const BodyInput& in, float dt);
int bodyFootfalls(float before, float after);     // footfalls passed between two gait phases
BodyPose bodySample(const BodyAnim& b, const BodyInput& in, float bulk);

// ---- hit volumes of the posed body (model space) ----
struct BodyFrame {
    Vec3 o, x, y, z;
    Vec3 at(const Vec3& p) const { return o + x * p.x + y * p.y + z * p.z; }
};
struct BodyHit {
    BodyFrame pelvis, torso;
    Vec3 head;                           // centre of the head sphere
    float headR = .19f;                  // BODY_HEAD_R unless a match rule swells the head
    Vec3 hip[2], knee[2], ankle[2];      // 0 right, 1 left
    // aim / line-of-sight points
    Vec3 chest() const { return torso.at({0, .40f, 0}); }
    Vec3 centre() const { return torso.at({0, .10f, 0}); }
    Vec3 legs() const { return (knee[0] + knee[1] + ankle[0] + ankle[1]) * .25f; }
};
static const float BODY_HEAD_R = .19f;
BodyHit bodyHit(const BodyAnim& b, const BodyInput& in);
// For an actor without a live animation (not drawn yet, or stale): the graph run to rest on `loco`
// (null: movement derived from the presentation flags).
BodyAnim bodySettled(const BodyInput& in, const LocoState* loco);

// Model space point under foot `side` where the ground should be probed.
Vec3 bodyFootProbe(const BodyAnim& b, int side);
template <class Height>   // height(world x, world z) -> world y of the ground
void bodyGroundFeet(BodyAnim& b, const Vec3& pos, float yaw, Height height, float dt) {
    const float c = std::cos(yaw), s = std::sin(yaw), k = clampf(dt * 14.f, 0.f, 1.f);
    for (int side = 0; side < 2; ++side) {
        const Vec3 p = bodyFootProbe(b, side);
        float h = height(pos.x + c * p.x + s * p.z, pos.z - s * p.x + c * p.z) - pos.y;
        if (!(std::fabs(h) < .45f)) h = 0;       // a ledge or a drop is not a footing
        b.ground[side] += (h - b.ground[side]) * k;
    }
}
