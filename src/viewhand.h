#pragma once
// Articulated first-person hands: one CPU-skinned glove mesh per hand (palm + thumb + index + middle + ring + pinky,
// 3 joints per digit), plus a continuous skinned wrist/elbow/upper-arm sleeve per side. Two draw calls per hand.
// Hand frame: origin = wrist, +Y = fingers, +X = thumb side, palm normal = +Z (right hand) / -Z (left hand).
#include "render.h"
#include "math.h"

struct HandPose {
    float thumb, index, middle, ring, pinky;   // curl 0 (straight) .. 1 (closed fist)
    float spread;                              // finger splay 0..1
    float thumbOut;                            // thumb abduction 0 (against the palm) .. 1 (wide open)
};

enum HandPreset {
    HP_OPEN = 0, HP_RELAXED, HP_PISTOL, HP_TRIGGER, HP_WRAP, HP_VGRIP, HP_PINCH, HP_PUMP, HP_BOLT, HP_KATANA, HP_GRENADE, HP_CUP, HP_COUNT
};
HandPose handPreset(int id);
HandPose handLerp(const HandPose& a, const HandPose& b, float t);

// Per-hand constants of the mesh (hand units): where a grip bar sits relative to the wrist when the fingers wrap it.
const float HAND_BAR_Y = 0.085f;    // along the fingers
const float HAND_BAR_Z = 0.026f;    // out of the palm

struct ViewHands {
    bool built = false;
    void build();                        // needs a GL context
    void destroy();
    void pose(int side, const HandPose& p);   // side 0 = right hand, 1 = left hand: re-skins the glove mesh (CPU) and uploads it
    const Mesh& glove(int side) const;
    void poseArm(int side,const Mat4& hand);
    const Mesh& sleeve(int side) const;
};
extern ViewHands g_viewHands;

struct ViewArmRig { Vec3 shoulder, elbow, wrist; float upper, forearm; };
ViewArmRig solveViewArm(int side,const Mat4& hand);
