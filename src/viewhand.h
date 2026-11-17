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
    // Optional anatomical index articulation. A single curl cannot reach a
    // trigger while keeping the rest of the hand around its pistol grip.
    float indexMcp=-10, indexPip=-10, indexDip=-10, indexSplay=0;
};

enum HandPreset {
    HP_OPEN = 0, HP_RELAXED, HP_PISTOL, HP_TRIGGER, HP_WRAP, HP_VGRIP, HP_PINCH, HP_PUMP, HP_BOLT, HP_KATANA, HP_GRENADE, HP_CUP, HP_COUNT
};
HandPose handPreset(int id);
HandPose handLerp(const HandPose& a, const HandPose& b, float t);
HandPose fitViewTrigger(const HandPose& rest,const Vec3& targetInHand);

// Exact joint locations produced by the same bones used to skin the visible
// glove. This is a production-pose inspection interface, not a proxy wrist.
struct HandLandmarks { Vec3 wrist; Vec3 joints[5][4]; };
HandLandmarks viewHandLandmarks(int side,const HandPose& pose,const Mat4& wrist=Mat4());
void viewHandSkinCpu(int side,const HandPose& pose,std::vector<Vertex>& vertices);
GLuint viewHandGloveNormal();
// Existing operator IDs: Ghost, Price, Soap, Farah, then neutral/WWII.
void viewHandSelect(int skin);
int viewHandSelected();
bool viewHandAssetsReady(int skin);
GLuint viewHandGloveTex();
GLuint viewHandArmTex();
GLuint viewHandArmNormal();
GLuint viewHandRoughTex();
float viewHandFingerLength(int side,int digit,int segment);

// Per-hand constants of the mesh (hand units): where a grip bar sits relative to the wrist when the fingers wrap it.
const float HAND_BAR_Y = 0.085f;    // along the fingers
const float HAND_BAR_Z = 0.026f;    // out of the palm

struct ViewArmRig;
struct ViewHands {
    bool built = false;
    void build();                        // needs a GL context
    void destroy();
    void pose(int side, const HandPose& p);   // side 0 = right hand, 1 = left hand: re-skins the glove mesh (CPU) and uploads it
    const Mesh& glove(int side) const;
    void poseArm(int side,const Mat4& hand,const ViewArmRig* rig=nullptr);
    const Mesh& sleeve(int side) const;
};
extern ViewHands g_viewHands;

struct ViewArmRig {
    Vec3 shoulder, elbow, wrist, requestedWrist;
    // The hinge comes from the shoulder/elbow/wrist plane, never the glove.
    // Pronation is bounded and smoothed by advanceViewArm for sleeve skinning.
    Vec3 hinge{1,0,0};
    float forearmTwist=0;
    float upper=.33f, forearm=.31f, reachError=0, protraction=0;
};
constexpr float VIEW_ARM_MAX_PROTRACTION=.075f;
constexpr float VIEW_ARM_REACH=.33f+.31f-.018f+VIEW_ARM_MAX_PROTRACTION;
Vec3 viewArmShoulder(int side);
ViewArmRig solveViewArm(int side,const Mat4& hand);
ViewArmRig advanceViewArm(int side,const Mat4& hand,const ViewArmRig* previous,float dt);
int viewArmSleeveRingCount();
float viewArmSleeveStation(int ring);
void buildPosedViewSleeve(MeshBuilder&,int,const Mat4&,const ViewArmRig* rig=nullptr);
