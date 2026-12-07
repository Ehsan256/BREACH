#pragma once
// Shared, weapon-space contact definitions. Gameplay owns the reload clock and
// ammunition; this layer evaluates only the physical presentation of that state.
#include "viewhand.h"
#include "handling_graph.h"
#include "weapon_roster.h"

struct HandlingSocket { Vec3 a, n0; float yaw=0, tilt=0, scale=1; int preset=HP_WRAP; float radius=.026f; };
struct HandlingPrimary { Vec3 H; HandlingSocket s; };
struct HandlingTune { Vec3 hip, ads; float scale, rotY, rotZ, rotX; };
struct HandlingGeometry {
    Vec3 gripL, muzzle, eject;
    bool leftHand=false, pistolHand=false, hasMag=false, roundsMag=false;
    Vec3 seat; float seatTilt=0;
    Vec3 grabP, grabR; float reach=1;
    Vec3 restR, chargeP; float slideTravel=0; Vec3 slideP;
    float cuffT=0; Vec3 wristLocal, sleeveLocal;
};
struct WeaponHandlingProfile {
    HandlingPrimary primary;
    HandlingSocket support;
    HandlingTune tune;
    HandlingGeometry geometry;
    HandPose primaryPose, triggerPose, supportPose, magazinePose;
    Vec3 trigger, foregrip, boltContact;
    HandlingSocket magazineSocket;
    Vec3 magazineContact;
    float mass=1;
};
const WeaponHandlingProfile& weaponHandling(int weapon);
HandlingSocket handlingSupportSocket(int weapon,bool foregrip);
Vec3 handlingSupportPoint(int weapon,bool foregrip);
Mat4 handlingMagazineHand(int weapon,const Mat4& magazine,float rootScale);
// Both renderers and hand contacts use the same moving-part transform.
Mat4 handlingActionTransform(int weapon,float slide,float bolt,float turn,float pump);
float handlingSlideTravel(int weapon);
Mat4 handlingCylinderTransform(int weapon,float open,float spin);
Vec3 handlingBoltPoint(int weapon,float bolt,float turn);
// A real mechanical contact during an empty reload. The point follows the
// rendered moving part; timings are fractions of the existing charge phase.
struct HandlingActionGrip {
    bool on=false;
    HandlingSocket socket;
    Vec3 point;
    HandPose fingers=handPreset(HP_BOLT);
    float approach=.35f,grasp=.50f,release=.70f,away=.90f;
};
HandlingActionGrip handlingChargeGrip(int weapon,float slide);
Mat4 handlingHandFrame(int side,const HandlingSocket& socket,const Vec3& contact,float rootScale=1);
Mat4 handlingRigidBlend(const Mat4& a,const Mat4& b,float amount);
Mat4 handlingRigidInverse(const Mat4& matrix);
Mat4 handlingFitRoot(const Mat4& root,const Mat4& right,const Mat4& left,float weight=1);

enum HandlingContact { WHC_WEAPON, WHC_MAGAZINE, WHC_ACTION, WHC_FREE, WHC_DEVICE };
struct HandlingHand {
    bool on=false;
    Mat4 glove, sleeve;
    HandPose pose=handPreset(HP_RELAXED);
    HandlingContact contact=WHC_WEAPON;
};
struct HandlingContext { float heavy=0, aid=0, device=0, downed=0; };
struct WeaponHandlingRuntime {
    HandlingHand hands[2], throwHand, throwHandL, knifeHand;
    Mat4 grenade, pin, drone;
    bool grenadeOn=false,pinOn=false,droneOn=false,loaderOn=false;
    Mat4 loader,crane;
    float trigger=0,bolt=0,inspect=0;
    HandPose fingers[2]={handPreset(HP_RELAXED),handPreset(HP_RELAXED)};
    bool fingersInit=false,wasReloading=false,returning=false;
    int weapon=-1;
    float returnAge=0;
    Mat4 previousSupport,returnFrom;
    HandPose returnPose=handPreset(HP_OPEN);
    float track[14]={};
    float trackReturn[14]={},trackReturnAge=0;
    HandlingContext context;
    float heavyBlend=0,deviceBlend=0,downedBlend=0;
    // Snapshot of a lowered outgoing weapon. Rendering only; no second weapon
    // state or ammunition authority is created during a switch.
    bool holster=false;
    int holsterWeapon=-1;
    float holsterAge=0;
    Mat4 holsterGun,holsterMagazine,holsterAction,holsterCrane;
    HandlingHand holsterHands[2];
    bool holsterMag=false;
    ViewArmRig arms[2];
    bool armsInit=false;
    hg::Graph graph;
};

struct HandlingPoseSample {
    Mat4 wrist[2];
    ViewArmRig arms[2];
    HandPose fingers[2];
    HandLandmarks landmarks[2];
    HandlingContact contacts[2];
    bool visible[2]={false,false};
};
HandlingPoseSample handlingSample(const WeaponHandlingRuntime& runtime);
class Game;
int runHandsTests(Game& game);
