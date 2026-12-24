// First-person weapon handling: reload animation (hand / magazine keyframe tracks driven by the reload phase
// machine in weapon_logic.cpp), critically-damped viewmodel springs (sway, kick, bob, sprint, landing, wall),
// muzzle / ejection port transforms, dropped magazines and the viewmodel draw call.
#include "game.h"
#include "death_race_cockpit.h"
#include "hunt_props.h"
#include "models.h"
#include "arsenal_model.h"
#include "environment_probe.h"
#include "models_arsenal.h"
#include "weapon_logic.h"
#include "viewhand.h"
#include "weapon_handling.h"
#include "pvp_drone_model.h"
#include "armory_preview.h"
#include "armory_game.h"
#include "classic_ak.h"
GLuint camoTextureId(int);
void buildM134Glass(MeshBuilder&);
void stepHandlingSpring(float&,float&,float,float,float,float);
bool refinedMotionEnabled();

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>

namespace {

const float INSPECT_TIME = 2.8f;   // weapon inspect (I) length in seconds
// Reduce first-person screen occupancy by 1.5x, without resizing world weapons
// or disturbing the authored hand contacts and reload tracks. Projection and
// world-space muzzle/casing conversion must use the same focal-length factor.
constexpr float VM_SCREEN_SCALE = 1.0f / 1.5f;
// Katana hands (gun space, handle axis = Z, tsuba at z -0.15, kashira cap at z +0.09..+0.11). Fist width along the handle is ~5 cm.
const float KATANA_LEFT_Z = 0.062f;      // pommel hand: covers z 0.035..0.09, flush with the cap
const float KATANA_RIGHT_Z = -0.112f;    // guard hand: covers z -0.14..-0.085, a finger-width behind the tsuba
const float KATANA_HAND_S = 0.82f;       // finger ring sized for the ~4 cm tsuka (rifle hands are 1.22)
const float KATANA_LEFT_SCALE = 0.82f / 1.22f;   // the shared left-hand mesh is built at 1.22
// ------------------------------------------------------------------ math helpers
inline float sm01(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// The AK carrier opens decisively and closes before the next 600 RPM shot.
// Its action never locks open merely because the magazine is empty.
float classicAkBoltCycle(float seconds) {
    return sm01(seconds/.018f)*(1-sm01((seconds-.018f)/.055f));
}

// exact critically damped spring step
void spring(float& x, float& v, float target, float omega, float dt) {
    stepHandlingSpring(x,v,target,omega,dt,1.f);
}

Mat4 rotAxisAngle(const Vec3& ax, float a) {
    Vec3 n = normalize(ax);
    float c = std::cos(a), s = std::sin(a), t = 1.0f - c;
    Mat4 r;
    r.m[0] = t * n.x * n.x + c;       r.m[4] = t * n.x * n.y - s * n.z; r.m[8]  = t * n.x * n.z + s * n.y;
    r.m[1] = t * n.x * n.y + s * n.z; r.m[5] = t * n.y * n.y + c;       r.m[9]  = t * n.y * n.z - s * n.x;
    r.m[2] = t * n.x * n.z - s * n.y; r.m[6] = t * n.y * n.z + s * n.x; r.m[10] = t * n.z * n.z + c;
    return r;
}

// inverse of a rotation + translation matrix
Mat4 rigidInv(const Mat4& a) {
    Mat4 r;
    r.m[0] = a.m[0]; r.m[1] = a.m[4]; r.m[2] = a.m[8];
    r.m[4] = a.m[1]; r.m[5] = a.m[5]; r.m[6] = a.m[9];
    r.m[8] = a.m[2]; r.m[9] = a.m[6]; r.m[10] = a.m[10];
    float tx = a.m[12], ty = a.m[13], tz = a.m[14];
    r.m[12] = -(a.m[0] * tx + a.m[1] * ty + a.m[2] * tz);
    r.m[13] = -(a.m[4] * tx + a.m[5] * ty + a.m[6] * tz);
    r.m[14] = -(a.m[8] * tx + a.m[9] * ty + a.m[10] * tz);
    return r;
}

Mat4 handMat(const Vec3& p, const Vec3& r) {
    return Mat4::translation(p) * Mat4::rotationZ(r.z) * Mat4::rotationY(r.y) * Mat4::rotationX(r.x);
}

Mat4 stripTranslationScale(const Mat4& a) {
    Mat4 r;
    for (int c = 0; c < 3; c++) {
        Vec3 col(a.m[c * 4], a.m[c * 4 + 1], a.m[c * 4 + 2]);
        col = normalize(col);
        r.m[c * 4] = col.x; r.m[c * 4 + 1] = col.y; r.m[c * 4 + 2] = col.z;
    }
    return r;
}

float easeOutBack(float u) {
    const float c1 = 1.05f, c3 = c1 + 1.0f;
    float x = u - 1.0f;
    return 1.0f + c3 * x * x * x + c1 * x * x;
}

// keyframed view pose (position + euler rotation), used by the melee knife animation
struct VmPose { Vec3 p; float rx, ry, rz; };
VmPose lerpPose(const VmPose& a, const VmPose& b, float t) {
    VmPose r;
    r.p = lerp(a.p, b.p, t);
    r.rx = lerpf(a.rx, b.rx, t);
    r.ry = lerpf(a.ry, b.ry, t);
    r.rz = lerpf(a.rz, b.rz, t);
    return r;
}

// ------------------------------------------------------------------ articulated hands: sockets + IK
Mat4 axesMat(const Vec3& x, const Vec3& y, const Vec3& z, const Vec3& p) {
    Mat4 r;
    r.m[0] = x.x; r.m[1] = x.y; r.m[2] = x.z;
    r.m[4] = y.x; r.m[5] = y.y; r.m[6] = y.z;
    r.m[8] = z.x; r.m[9] = z.y; r.m[10] = z.z;
    r.m[12] = p.x; r.m[13] = p.y; r.m[14] = p.z;
    return r;
}

// A hand socket: the grip bar axis `a` (= thumb direction, gun space), the palm normal hint `n0` (points from the palm to the bar),
// a yaw of the palm about the bar, a wrist tilt about the palm normal and the hand scale. The finger direction follows from the
// handedness (right: f = n x a, left: f = a x n) so palms always face the bar and fingers wrap around it.
using HandSock=HandlingSocket;
using RightSock=HandlingPrimary;
const RightSock& rightSock(int w) { return weaponHandling(w).primary; }
const HandSock& leftSock(int w) { return weaponHandling(w).support; }

// hand frame (mesh space -> gun space) with the grip-bar point `ring` mapped to the wrist-relative bar position; ring = origin when called with 0
Mat4 handFrame(int side,const HandSock& socket,const Vec3& ring,float rootScale=1) {
    return handlingHandFrame(side,socket,ring,rootScale);
}

using HandDraw=HandlingHand;
float g_dbgInspect = -2.0f, g_dbgThrow = -2.0f;   // MW4_VMDBG=inspect:0..1 / throw:0..1 freeze these states for screenshots

// Arm skinning is evaluated from the final weapon-anchored wrist transform.
// ------------------------------------------------------------------ per weapon geometry
using Tune=HandlingTune;
using Geo=HandlingGeometry;
Tune tuneFor(int w) { return weaponHandling(w).tune; }
const Geo& geoFor(int w) { return weaponHandling(w).geometry; }

// ------------------------------------------------------------------ reload tracks
enum { GPX = 0, GPY, GPZ, GRX, GRY, GRZ, HPX, HPY, HPZ, HRX, HRY, HRZ, B0, B1, NP };
struct Pose { float v[NP]; };
struct Key { int phase; float u; Pose p; };
typedef std::vector<Key> Track;

Pose restPose(int wi) {
    Pose p;
    for (int i = 0; i < NP; i++) p.v[i] = 0;
    const Geo& g = geoFor(wi);
    p.v[HPX] = g.gripL.x; p.v[HPY] = g.gripL.y; p.v[HPZ] = g.gripL.z;
    p.v[HRX] = g.restR.x; p.v[HRY] = g.restR.y; p.v[HRZ] = g.restR.z;
    return p;
}

struct KB {
    Key k;
    KB(int ph, float u, const Pose& rest) { k.phase = ph; k.u = u; k.p = rest; }
    KB& g(float x, float y, float z) { k.p.v[GPX] = x; k.p.v[GPY] = y; k.p.v[GPZ] = z; return *this; }
    KB& gr(float x, float y, float z) { k.p.v[GRX] = x; k.p.v[GRY] = y; k.p.v[GRZ] = z; return *this; }
    KB& h(float x, float y, float z) { k.p.v[HPX] = x; k.p.v[HPY] = y; k.p.v[HPZ] = z; return *this; }
    KB& h(const Vec3& v) { return h(v.x, v.y, v.z); }
    KB& hr(float x, float y, float z) { k.p.v[HRX] = x; k.p.v[HRY] = y; k.p.v[HRZ] = z; return *this; }
    KB& hr(const Vec3& v) { return hr(v.x, v.y, v.z); }
    KB& b(float b0, float b1) { k.p.v[B0] = b0; k.p.v[B1] = b1; return *this; }
};

const float GRAB_U = 0.58f;   // fraction of MAG_OUT at which the hand closes on the magazine

Track buildTrack(int wi, bool empty) {
    Track T;
    Pose R = restPose(wi);
    const Geo& G = geoFor(wi);
    auto add = [&](const KB& k) { T.push_back(k.k); };
    auto K = [&](int ph, float u) { return KB(ph, u, R); };

    if(isArsenalBoltAction(wi)) {
        // The support hand carries the stock while the firing hand opens
        // the bolt, then exchanges the short box while the bolt stays open.
        const auto& profile=reloadProfile(wi);
        const Vec3 grab=G.grabP,hold=G.grabR,pull=grab+Vec3(-.025f,-.16f,.02f),pouch(-.24f,-.38f,-.31f);
        auto M=[&](int ph,float u){return K(ph,u).g(-.055f,.025f,-.18f).gr(.06f,-.32f,-.28f).b(1,1);};
        add(K(RP_MAG_OUT,0));
        add(M(RP_MAG_OUT,.20f).h(G.gripL).b(0,1));
        add(M(RP_MAG_OUT,.42f).h(G.gripL));
        add(M(RP_MAG_OUT,GRAB_U).h(grab).hr(hold));
        add(M(RP_MAG_OUT,1).h(pull).hr(hold));
        add(M(RP_MAG_SWAP,profile.dropAt).h(pull+Vec3(-.05f,-.08f,.04f)).hr(hold));
        add(M(RP_MAG_SWAP,profile.grabAt).h(pouch).hr(-1.35f,.1f,0));
        add(M(RP_MAG_SWAP,1).h(pull).hr(hold));
        add(M(RP_MAG_IN,.88f).h(grab).hr(hold));
        add(M(RP_MAG_IN,1).h(grab).hr(hold));
        add(M(RP_CHARGE,0).h(G.gripL));
        add(M(RP_CHARGE,.30f).h(G.gripL));
        add(M(RP_CHARGE,.60f).h(G.gripL).b(0,1));
        add(M(RP_CHARGE,.84f).h(G.gripL).b(0,0));
        add(M(RP_CHARGE,1).h(G.gripL).b(0,0));
        add(K(RP_RETURN,1));
    } else if(isSingleLoadLauncher(wi)) {
        const Vec3 mouth=G.seat+Vec3(0,0,-.32f),pouch(-.24f,-.35f,-.32f);
        auto M=[&](int phase,float u){return K(phase,u).g(.08f,.04f,-.12f).gr(.18f,.95f,-.45f);};
        add(K(RP_MAG_OUT,0));add(M(RP_MAG_OUT,.60f).h(G.gripL));add(M(RP_MAG_OUT,1).h(pouch));
        add(M(RP_MAG_SWAP,.55f).h(pouch));add(M(RP_MAG_SWAP,1).h(mouth));
        add(M(RP_MAG_IN,.70f).h(G.seat));add(M(RP_MAG_IN,1).h(G.seat));
        add(M(RP_CHARGE,.45f).h(G.chargeP).b(.2f,0));add(M(RP_CHARGE,1).h(G.gripL));add(K(RP_RETURN,1));
    } else if(isArsenalRevolver(wi)) {
        const Vec3 seat=G.seat,release=seat+Vec3(-.045f,.025f,.055f),cylinder=handlingCylinderTransform(wi,1,0).transformPoint({});
        const Vec3 loader=cylinder+Vec3(0,0,wi==W_ARSENAL_RV_03?.105f:.087f);
        auto M=[&](int phase,float u){return K(phase,u).g(-.06f,.025f,-.10f).gr(.12f,-.40f,.26f).b(0,1);};
        add(K(RP_MAG_OUT,0));
        add(K(RP_MAG_OUT,.30f).gr(.04f,-.12f,.10f).h(release).b(0,0));
        add(M(RP_MAG_OUT,.68f).h(cylinder+Vec3(-.015f,0,.055f)));
        add(M(RP_MAG_OUT,1).h(cylinder+Vec3(0,0,-.065f)));
        add(M(RP_MAG_SWAP,.22f).h(cylinder+Vec3(0,0,-.065f)));
        add(M(RP_MAG_SWAP,.54f).h(-.22f,-.36f,-.15f));
        add(M(RP_MAG_SWAP,1).h(loader+Vec3(-.025f,0,.13f)));
        add(M(RP_MAG_IN,.65f).h(loader));add(M(RP_MAG_IN,1).h(loader));
        add(M(RP_CHARGE,.26f).h(loader+Vec3(-.02f,0,.12f)));
        add(M(RP_CHARGE,.46f).h(cylinder+Vec3(-.035f,0,.025f)));
        add(K(RP_CHARGE,.84f).gr(.04f,-.12f,.06f).h(G.gripL).b(0,0));
        add(K(RP_CHARGE,1));add(K(RP_RETURN,1));
    } else if(wi==W_KESTREL||wi==W_TRIDENT||wi==W_ATLAS||(isArsenalWeapon(wi)&&!isArsenalHandgun(wi))) {
        // Rear-loading bullpup and two forward magwells share the event
        // machine, but their paths and charging contacts are gun-local.
        const ReloadProfile& profile=reloadProfile(wi);
        const bool rear=wi==W_TRIDENT||(isArsenalWeapon(wi)&&arsenalGeometry(arsenalWeaponSpec(wi)).bullpup);
        const bool topFeed=isTopFedWeapon(wi);
        const bool heavy=wi==W_ATLAS||wi==W_ARSENAL_AR_03||(isArsenalLmg(wi)&&wi!=W_ARSENAL_LMG_05);
        const Vec3 grab=G.grabP,hold=G.grabR,charge=G.chargeP;
        const bool sideFeed=wi==W_ARSENAL_SP_02||wi==W_ARSENAL_SP_04;
        const Vec3 withdrawal=wi==W_EXP_LONGHORN?Vec3(.158f,.180f,0):sideFeed?Vec3(wi==W_ARSENAL_SP_02?.23f:-.22f,-.015f,.02f):Vec3(rear?-.055f:-.018f,topFeed?.24f:isArsenalLmg(wi)&&heavy?-.24f:heavy?-.20f:-.17f,.025f);
        const Vec3 pull=grab+withdrawal;
        const Vec3 pouch(-.25f,-.46f,rear?-.38f:heavy?-.35f:-.25f);
        // Present the receiver and the underside to the eye. Rotating toward
        // the shoulder made the nearby butt pad hide the entire loading hand.
        const float individuality=isExpansionWeapon(wi)?float((wi-W_EXP_HARRIER)%5)*.018f:0.f;
        const float roll=(topFeed&&isExpansionWeapon(wi)?.24f:rear?-.42f:heavy?-.30f:-.24f)-individuality;
        const bool arsenal=isArsenalWeapon(wi);
        auto M=[&](int phase,float u){return K(phase,u).g(arsenal?-.055f:.035f,arsenal?-.005f:.018f,arsenal?-.18f:.035f).gr(.05f,wi==W_ARSENAL_SP_04?.55f:arsenal?-.32f:.38f,roll).b(empty?1.f:0.f,0);};
        add(K(RP_MAG_OUT,0).b(empty?1.f:0.f,0));
        add(M(RP_MAG_OUT,.28f).h(grab+Vec3(-.08f,-.03f,.04f)).hr(hold));
        add(M(RP_MAG_OUT,GRAB_U).h(grab).hr(hold));
        add(M(RP_MAG_OUT,1).h(pull).hr(hold));
        add(M(RP_MAG_SWAP,profile.dropAt).h(pull+Vec3(-.05f,-.10f,.04f)).hr(hold));
        add(M(RP_MAG_SWAP,profile.grabAt).h(pouch).hr(-1.35f,.10f,0));
        add(M(RP_MAG_SWAP,1).h(pull).hr(hold));
        add(M(RP_MAG_IN,.65f).h(grab+((sideFeed||wi==W_EXP_LONGHORN)?withdrawal*.32f:Vec3(0,topFeed?.075f:-.075f,0))).hr(hold));
        add(M(RP_MAG_IN,.88f).h(grab).hr(hold));
        add(M(RP_MAG_IN,1).h(grab).hr(hold));
        if(empty||profile.chargeAlways) {
            add(M(RP_CHARGE,0).h(grab).hr(hold));
            add(M(RP_CHARGE,.38f).h(charge).hr(-.10f,0,-.3f).b(1,0));
            add(M(RP_CHARGE,.64f).h(charge+Vec3(0,0,heavy?.075f:rear?.065f:.055f)).hr(-.10f,0,-.3f).b(1.15f,0));
            add(M(RP_CHARGE,.80f).h(charge).hr(-.10f,0,-.3f).b(0,0));
            add(M(RP_CHARGE,1).h(G.gripL+Vec3(-.05f,-.04f,.07f)).b(0,0));
        }
        add(K(RP_RETURN,.55f).g(.012f,.01f,.02f).gr(.02f,.13f,roll*.35f).h(G.gripL+Vec3(-.025f,-.025f,.04f)));
        add(K(RP_RETURN,1));
    } else if(wi==W_COACH) {
        const Vec3 openGrip=handlingActionTransform(wi,0,0,1,0).transformPoint(G.gripL);
        const Vec3 chamber=handlingActionTransform(wi,0,0,1,0).transformPoint({0,.012f,-.522f});
        auto M=[&](int phase,float u){return K(phase,u).g(.035f,.020f,.015f).gr(.08f,.40f,-.16f).b(0,1);};
        add(K(RP_MAG_OUT,0));
        add(K(RP_MAG_OUT,.24f).gr(.04f,.18f,-.07f).h(G.gripL).b(0,0));
        add(M(RP_MAG_OUT,1).h(openGrip));
        add(M(RP_MAG_SWAP,.25f).h(openGrip+Vec3(-.06f,-.03f,.10f)));
        add(M(RP_MAG_SWAP,.58f).h(-.27f,-.43f,-.28f).hr(-.72f,0,0));
        add(M(RP_MAG_SWAP,1).h(chamber+Vec3(-.035f,.10f,.13f)).hr(-.72f,0,0));
        add(M(RP_MAG_IN,.60f).h(chamber+Vec3(0,.04f,.055f)).hr(-.72f,0,0));
        add(M(RP_MAG_IN,.90f).h(chamber).hr(-.72f,0,0));
        add(M(RP_MAG_IN,1).h(chamber).hr(-.72f,0,0));
        // Allow the loading hand to travel back under the barrels before
        // snapping the action shut; a55ms reach looked like a wrist teleport.
        add(M(RP_CHARGE,.48f).h(openGrip));
        add(K(RP_CHARGE,.95f).gr(.04f,.12f,-.06f).h(G.gripL).b(0,0));
        add(K(RP_CHARGE,1));add(K(RP_RETURN,1));
    } else if(wi==W_FLINTKNOCK) {
        // Muzzle up: horn and ball from the pouch, seat them, ram twice, cock the hammer.
        const Vec3 mouth=G.grabP,pouch(-.22f,-.34f,-.28f),above=mouth+Vec3(-.02f,.05f,-.12f);
        auto M=[&](int phase,float u){return K(phase,u).g(-.03f,.02f,-.06f).gr(.42f,-.22f,.10f);};
        add(K(RP_MAG_OUT,0));
        add(M(RP_MAG_OUT,.45f).h(G.gripL));
        add(M(RP_MAG_OUT,1).h(pouch));
        add(M(RP_MAG_SWAP,.55f).h(pouch));
        add(M(RP_MAG_SWAP,1).h(above));
        add(M(RP_MAG_IN,.25f).h(mouth));
        add(M(RP_MAG_IN,.45f).h(above));
        add(M(RP_MAG_IN,.65f).h(mouth));
        add(M(RP_MAG_IN,.82f).h(above));
        add(M(RP_MAG_IN,1).h(mouth));
        add(M(RP_CHARGE,.55f).h(G.chargeP));
        add(M(RP_CHARGE,1).h(G.chargeP));
        add(K(RP_RETURN,1));
    } else if(wi==W_MARSHAL) {
        const Vec3 cylinder(-.069f,-.028f,-.245f),release(-.032f,.015f,-.235f);
        auto M=[&](int phase,float u){return K(phase,u).g(-.04f,.035f,.035f).gr(.17f,-.23f,.42f).b(0,1);};
        add(K(RP_MAG_OUT,0));
        add(K(RP_MAG_OUT,.30f).gr(.05f,-.08f,.16f).h(release).b(0,0));
        add(M(RP_MAG_OUT,1).h(cylinder).hr(0,0,.25f));
        add(M(RP_MAG_SWAP,.22f).h(cylinder+Vec3(0,0,-.07f)).hr(0,0,.25f));
        // Turn the speedloader with the reaching wrist at the pouch, then
        // square it to the cylinder on approach. Its rounds and glove share
        // this frame; the hand need not bend sideways to retain the loader.
        add(M(RP_MAG_SWAP,.58f).h(-.27f,-.38f,-.12f).hr(0,.90f,0));
        add(M(RP_MAG_SWAP,1).h(cylinder+Vec3(-.03f,0,.14f)));
        add(M(RP_MAG_IN,.65f).h(cylinder+Vec3(0,0,.055f)));
        add(M(RP_MAG_IN,.90f).h(cylinder));
        add(M(RP_MAG_IN,1).h(cylinder));
        add(M(RP_CHARGE,.23f).h(cylinder+Vec3(-.06f,0,.04f)));
        add(K(RP_CHARGE,.85f).gr(.10f,-.07f,.15f).h(release).b(0,0));
        add(K(RP_CHARGE,1).h(G.gripL+Vec3(-.03f,0,.04f)));
        add(K(RP_RETURN,1));
    } else if(wi==W_GARAND||wi==W_KAR98) {
        // Clip held above the open receiver, rounds pressed down, bolt returned.
        Vec3 feed=G.grabP,bolt=wi==W_GARAND?G.chargeP:Vec3(.075f,-.016f,-.49f);
        const Vec3 openHand=wi==W_KAR98?G.gripL:bolt;
        // The Kar98k sits lower while loading so both hands stay under the crosshair.
        const float drop=wi==W_KAR98?-.075f:0;
        add(K(RP_MAG_OUT,0));
        add(K(RP_MAG_OUT,.45f).g(0,drop,0).gr(.05f,-.08f,.12f).h(openHand).b(0,1));
        add(K(RP_MAG_OUT,1).g(0,drop,0).gr(.06f,-.10f,.16f).h(wi==W_KAR98?G.gripL:bolt+Vec3(0,0,.10f)).b(1,1));
        add(K(RP_MAG_SWAP,.55f).g(0,drop,0).gr(.06f,-.10f,.16f).h(-.25f,-.42f,-.25f).b(1,1));
        // The feed socket is already9cm above the receiver. Keep the clip
        // approach close to it so the forearm does not sweep across the eye.
        add(K(RP_MAG_SWAP,1).g(0,drop,0).gr(.06f,-.10f,.16f).h(feed+Vec3(0,.07f,0)).b(1,1));
        add(K(RP_MAG_IN,.5f).g(0,drop,0).gr(.06f,-.10f,.16f).h(feed+Vec3(0,.025f,0)).b(1,1));
        add(K(RP_MAG_IN,1).g(0,drop,0).gr(.06f,-.10f,.16f).h(feed).b(1,1));
        add(K(RP_CHARGE,.35f).g(0,drop,0).h(wi==W_KAR98?G.gripL:bolt+Vec3(0,0,.08f)).b(1,1));
        add(K(RP_CHARGE,.8f).g(0,drop*.5f,0).h(openHand).b(0,0));
        add(K(RP_RETURN,1));
    } else if (wi == W_M4) {
        // M4: cant the magwell into view, strip the STANAG, seat it firmly, then tap the bolt catch only when empty.
        const float locked = empty ? 1.0f : 0.0f;
        const ReloadProfile& profile = reloadProfile(wi);
        auto M = [&](int ph, float u) { KB k(ph, u, R); k.b(locked, 0); return k; };
        const Vec3 grab = G.grabP, hold = G.grabR;
        const Vec3 belt(-.18f, -.58f, -.35f);
        add(M(RP_MAG_OUT, 0));
        add(M(RP_MAG_OUT, .28f).g(-.015f, .012f, .025f).gr(.02f, -.06f, .10f)
            .h(lerp(G.gripL, grab, .40f)).hr(-.62f, 0, 0));
        add(M(RP_MAG_OUT, GRAB_U).g(-.040f, .025f, .060f).gr(.05f, -.15f, .25f).h(grab).hr(hold));
        add(M(RP_MAG_OUT, 1).g(-.055f, .030f, .080f).gr(.07f, -.21f, .34f).h(grab + Vec3(-.012f, -.17f, .015f)).hr(hold));
        add(M(RP_MAG_SWAP, profile.dropAt).g(-.060f, .025f, .090f).gr(.08f, -.23f, .37f)
            .h(grab + Vec3(-.055f, -.25f, .035f)).hr(-1.48f, .12f, -.08f));
        add(M(RP_MAG_SWAP, profile.grabAt).g(-.060f, .025f, .090f).gr(.08f, -.23f, .37f).h(belt).hr(-1.25f, .22f, -.10f));
        add(M(RP_MAG_SWAP, 1).g(-.055f, .030f, .080f).gr(.07f, -.21f, .34f)
            .h(grab + Vec3(-.018f, -.21f, .025f)).hr(hold));
        add(M(RP_MAG_IN, .56f).g(-.050f, .032f, .075f).gr(.06f, -.20f, .32f)
            .h(grab + Vec3(0, -.09f, 0)).hr(hold));
        add(M(RP_MAG_IN, .88f).g(-.045f, .040f, .070f).gr(.055f, -.18f, .30f).h(grab).hr(hold));
        add(M(RP_MAG_IN, 1).g(-.045f, .032f, .070f).gr(.055f, -.18f, .30f).h(grab).hr(hold));
        if (empty) {
            add(M(RP_CHARGE, 0).g(-.045f, .032f, .070f).gr(.055f, -.18f, .30f).h(grab).hr(hold));
            add(M(RP_CHARGE, .48f).g(-.040f, .025f, .065f).gr(.05f, -.17f, .28f)
                .h(G.chargeP + Vec3(-.040f, -.015f, .005f)).hr(-.62f, -.08f, .18f));
            add(M(RP_CHARGE, .60f).g(-.040f, .025f, .065f).gr(.05f, -.17f, .28f)
                .h(G.chargeP).hr(-.55f, -.08f, .18f));
            add(M(RP_CHARGE, .76f).g(-.038f, .022f, .060f).gr(.045f, -.16f, .26f)
                .h(G.chargeP + Vec3(.008f, 0, 0)).hr(-.55f, -.08f, .18f).b(0, 0));
            add(M(RP_CHARGE, 1).g(-.030f, .018f, .045f).gr(.035f, -.12f, .20f)
                .h(G.chargeP + Vec3(-.025f, -.018f, -.020f)).hr(-.45f, 0, .10f).b(0, 0));
        }
        // A tactical reload returns directly from the near-vertical magazine
        // grip, a longer wrist turn than the empty reload's bolt-catch pose.
        // Give that regrip most of the existing return phase, without moving
        // the ammunition commit or the final ready deadline.
        add(K(RP_RETURN, empty?.50f:.65f).g(-.012f, .008f, .018f).gr(.015f, -.05f, .08f)
            .h(G.gripL + Vec3(-.025f, -.015f, .075f)).hr(-.14f, 0, .035f));
        add(K(RP_RETURN, 1));
    } else if(wi==W_AK&&classicAkAvailable()) {
        const ReloadProfile& profile=reloadProfile(wi);
        const Vec3 grab=G.grabP,hold=G.grabR,lip=G.seat+Vec3(0,.125f,-.015f);
        auto rock=[&](float angle,Vec3 offset=Vec3()){return lip+Mat4::rotationX(angle).transformDir(grab-lip)+offset;};
        // Present the receiver, release the rear catch, then hinge the curved
        // magazine off its front lug. The same contact drives hand and mesh.
        // Keep the stock beside the firing shoulder and present the magazine
        // with a small inward turn. One coherent pose leaves both elbows below
        // their own shoulders instead of crossing the firing arm over the body.
        auto A=[&](int phase,float u){return K(phase,u).g(.02f,-.085f,.025f).gr(.04f,.40f,.20f);};
        add(K(RP_MAG_OUT,0));
        add(K(RP_MAG_OUT,.30f).g(.008f,-.034f,.010f).gr(.016f,.16f,.08f)
            .h(lerp(G.gripL,grab,.55f)+Vec3(-.025f,-.025f,.015f)).hr(-.85f,0,0));
        add(A(RP_MAG_OUT,GRAB_U).h(grab).hr(hold));
        add(A(RP_MAG_OUT,.80f).h(rock(.30f)).hr(hold+Vec3(.30f,0,0)));
        add(A(RP_MAG_OUT,1).h(rock(.38f,{-.018f,-.12f,.025f})).hr(hold+Vec3(.38f,0,0)));
        add(A(RP_MAG_SWAP,profile.dropAt).h(rock(.38f,{-.055f,-.21f,.055f})).hr(hold+Vec3(.38f,.10f,0)));
        add(A(RP_MAG_SWAP,profile.grabAt).h(-.24f,-.46f,-.25f).hr(-1.13f,.12f,.10f));
        add(A(RP_MAG_SWAP,1).h(rock(.42f,{-.025f,-.15f,.03f})).hr(hold+Vec3(.42f,0,0)));
        add(A(RP_MAG_IN,.48f).h(rock(.36f,{0,-.035f,.012f})).hr(hold+Vec3(.36f,0,0)));
        add(A(RP_MAG_IN,.65f).h(rock(.30f)).hr(hold+Vec3(.30f,0,0)));
        add(A(RP_MAG_IN,.88f).h(grab).hr(hold));
        add(A(RP_MAG_IN,1).h(grab).hr(hold));
        if(empty) {
            add(A(RP_CHARGE,0).h(grab).hr(hold));
            add(A(RP_CHARGE,.36f).h(G.chargeP+Vec3(.045f,-.02f,0)).hr(-.20f,0,-.40f));
            add(A(RP_CHARGE,.46f).h(G.chargeP).hr(-.12f,0,-.40f));
            add(A(RP_CHARGE,.66f).h(G.chargeP+Vec3(0,0,G.slideTravel)).hr(-.12f,0,-.40f).b(1,0));
            add(A(RP_CHARGE,.80f).h(G.chargeP+Vec3(.025f,0,0)).hr(-.12f,0,-.40f).b(0,0));
            add(K(RP_CHARGE,1).g(.014f,-.060f,.018f).gr(.028f,.28f,.14f)
                .h(G.gripL+Vec3(.055f,-.055f,.08f)).hr(-.10f,0,-.15f));
        }
        add(K(RP_RETURN,.55f).g(.006f,-.025f,.008f).gr(.012f,.12f,.06f)
            .h(G.gripL+Vec3(-.015f,-.015f,.035f)).hr(-.05f,0,0));
        add(K(RP_RETURN,1));
    } else if (wi == W_THOMPSON || wi == W_MP40 || wi == W_MP7 || wi == W_AK || wi == W_SPECTRE || wi == W_THUNDER || wi == W_SANDSTORM) {
        // ---------------- magazine rifles / SMG: mag out of the well, swap from the belt, charging handle on empty
        // Keep the rendered empty action back while exchanging magazines.
        // Previously these tracks moved only the wrist: the bolt stayed still
        // during the visible rack, so the hand pulled away from its handle.
        auto C=[&](int phase,float u){return K(phase,u).b(empty?1.f:0.f,0);};
        Vec3 grabP = G.grabP, grabR = G.grabR;
        Vec3 pulled = grabP + Vec3(0.0f, -0.17f, 0.0f);
        Vec3 appr = lerp(G.gripL, grabP, 0.45f) + Vec3(0.01f, 0.0f, -0.03f);
        Vec3 chP = G.chargeP;
        add(C(RP_MAG_OUT, 0.0f));
        add(C(RP_MAG_OUT, 0.30f).g(-0.02f, -0.04f, 0.02f).gr(0.03f, -0.06f, -0.12f).h(appr).hr(-0.75f, 0, 0));
        add(C(RP_MAG_OUT, GRAB_U).g(-0.04f, -0.07f, 0.03f).gr(0.05f, -0.10f, -0.20f).h(grabP).hr(grabR));
        add(C(RP_MAG_OUT, 1.0f).g(-0.05f, -0.09f, 0.04f).gr(0.07f, -0.14f, -0.25f).h(pulled).hr(grabR));
        add(C(RP_MAG_SWAP, 0.22f).g(-0.055f, -0.10f, 0.045f).gr(0.08f, -0.17f, -0.28f).h(grabP + Vec3(-0.05f, -0.255f, 0.05f)).hr(-1.50f, 0.2f, 0));
        add(C(RP_MAG_SWAP, 0.62f).g(-0.06f, -0.11f, 0.05f).gr(0.09f, -0.18f, -0.30f).h(Vec3(-0.20f, grabP.y - 0.445f, grabP.z + 0.30f)).hr(-1.30f, 0.5f, 0.2f));
        add(C(RP_MAG_SWAP, 1.0f).g(-0.055f, -0.10f, 0.045f).gr(0.08f, -0.16f, -0.28f).h(grabP + Vec3(-0.01f, -0.245f, 0.0f)).hr(grabR.x, 0.05f, 0));
        add(C(RP_MAG_IN, 0.55f).g(-0.05f, -0.095f, 0.04f).gr(0.075f, -0.15f, -0.26f).h(grabP + Vec3(0.0f, -0.125f, 0.0f)).hr(grabR));
        add(C(RP_MAG_IN, 0.88f).g(-0.05f, -0.09f, 0.045f).gr(0.07f, -0.14f, -0.25f).h(grabP).hr(grabR));
        add(C(RP_MAG_IN, 1.0f).g(-0.05f, -0.09f, 0.045f).gr(0.07f, -0.14f, -0.25f).h(grabP).hr(grabR));
        if (empty) {
            add(C(RP_CHARGE, 0.0f).g(-0.05f, -0.09f, 0.045f).gr(0.07f, -0.14f, -0.25f).h(grabP).hr(grabR));
            add(C(RP_CHARGE, 0.40f).g(-0.03f, -0.05f, 0.03f).gr(0.08f, -0.08f, -0.12f).h(chP + Vec3(0.02f, -0.045f, -0.14f)).hr(-0.5f, 0, 0));
            add(C(RP_CHARGE, 0.58f).g(-0.02f, -0.04f, 0.03f).gr(0.08f, -0.06f, -0.08f).h(chP).hr(-0.15f, 0, 0));
            add(C(RP_CHARGE, 0.74f).g(-0.02f, -0.04f, 0.045f).gr(0.09f, -0.06f, -0.08f).h(chP + Vec3(0.0f, 0.0f, 0.09f)).hr(-0.15f, 0, 0).b(1.2f,0));
            add(K(RP_CHARGE, 0.88f).g(-0.02f, -0.04f, 0.02f).gr(0.06f, -0.06f, -0.08f).h(chP + Vec3(0.0f, 0.0f, 0.02f)).hr(-0.15f, 0, 0).b(0,0));
            add(K(RP_CHARGE, 1.0f).g(-0.015f, -0.03f, 0.015f).gr(0.04f, -0.05f, -0.06f).h(chP + Vec3(0.0f, -0.03f, -0.09f)).hr(-0.25f, 0, 0).b(0,0));
        }
        add(K(RP_RETURN, 0.5f).g(-0.01f, -0.02f, 0.01f).gr(0.02f, -0.03f, -0.04f).h(G.gripL + Vec3(0.0f, 0.02f, 0.14f)).hr(-0.12f, 0, 0));
        add(K(RP_RETURN, 1.0f));
    } else if (wi == W_DEAGLE || wi == W_VIPER9) {
        // The barrel stays fixed while the heavy rear action locks open.
        // Strip the seven-round magazine, seat it firmly, then thumb the slide
        // stop on an empty reload instead of recycling the service-pistol rack.
        const Vec3 down(0,-.943f,.333f), grab=G.grabP, hold=G.grabR;
        const ReloadProfile& profile=reloadProfile(wi);
        auto D=[&](int ph,float u){KB k(ph,u,R);k.b(empty?1.f:0.f,0);return k;};
        add(D(RP_MAG_OUT,0));
        add(D(RP_MAG_OUT,.30f).g(-.008f,.025f,.020f).gr(.08f,-.10f,-.10f).h(G.gripL+down*.025f));
        add(D(RP_MAG_OUT,GRAB_U).g(-.016f,.042f,.035f).gr(.16f,-.20f,-.22f).h(grab).hr(hold));
        add(D(RP_MAG_OUT,1).g(-.020f,.050f,.045f).gr(.18f,-.24f,-.26f).h(grab+down*.145f).hr(hold));
        add(D(RP_MAG_SWAP,profile.dropAt).g(-.020f,.048f,.045f).gr(.18f,-.24f,-.26f)
            .h(grab+down*.205f+Vec3(-.050f,0,.010f)).hr(.04f,.18f,.14f));
        add(D(RP_MAG_SWAP,profile.grabAt).g(-.020f,.045f,.040f).gr(.18f,-.22f,-.25f)
            .h(-.205f,-.47f,-.085f).hr(.04f,.28f,.22f));
        add(D(RP_MAG_SWAP,1).g(-.018f,.045f,.038f).gr(.17f,-.21f,-.24f).h(grab+down*.16f).hr(hold));
        add(D(RP_MAG_IN,.60f).g(-.018f,.045f,.038f).gr(.17f,-.21f,-.24f).h(grab+down*.055f).hr(hold));
        add(D(RP_MAG_IN,.88f).g(-.018f,.055f,.033f).gr(.155f,-.20f,-.23f).h(grab).hr(hold));
        add(D(RP_MAG_IN,1).g(-.018f,.043f,.037f).gr(.16f,-.20f,-.23f).h(grab).hr(hold));
        if(empty) {
            add(D(RP_CHARGE,0).g(-.018f,.043f,.037f).gr(.16f,-.20f,-.23f).h(grab).hr(hold));
            add(D(RP_CHARGE,.52f).g(-.016f,.041f,.033f).gr(.14f,-.18f,-.21f)
                .h(G.chargeP+Vec3(-.030f,-.015f,.020f)).hr(.18f,-.12f,.18f));
            add(D(RP_CHARGE,.64f).g(-.016f,.041f,.033f).gr(.14f,-.18f,-.21f).h(G.chargeP).hr(.18f,-.12f,.18f));
            add(D(RP_CHARGE,.74f).g(-.014f,.040f,.027f).gr(.13f,-.17f,-.20f)
                .h(G.chargeP+Vec3(.005f,-.005f,0)).hr(.18f,-.12f,.18f).b(0,0));
            add(D(RP_CHARGE,1).g(-.012f,.032f,.025f).gr(.11f,-.14f,-.17f)
                .h(G.gripL+Vec3(-.025f,.015f,.035f)).hr(.08f,-.06f,.08f).b(0,0));
        }
        add(K(RP_RETURN,.50f).g(-.005f,.012f,.010f).gr(.04f,-.05f,-.055f)
            .h(G.gripL+Vec3(-.008f,0,.012f)).hr(.02f,0,0));
        add(K(RP_RETURN,1));
    } else if (wi == W_BASTION) {
        // Support gun: unlatch cover, lower the box, feed a fresh belt, shut cover and rack the action.
        Vec3 grab=G.grabP, top(-.055f,.12f,-.58f);
        add(K(RP_MAG_OUT,0));
        add(K(RP_MAG_OUT,.22f).g(-.025f,-.025f,.04f).gr(.08f,-.12f,.20f).h(top).hr(-.3f,.2f,0));
        add(K(RP_MAG_OUT,.42f).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(top+Vec3(0,.08f,0)).b(0,1));
        add(K(RP_MAG_OUT,GRAB_U).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(grab).hr(G.grabR).b(0,1));
        add(K(RP_MAG_OUT,1).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(grab+Vec3(-.03f,-.20f,.03f)).hr(G.grabR).b(0,1));
        add(K(RP_MAG_SWAP,.20f).g(-.05f,-.04f,.06f).gr(.12f,-.15f,.28f).h(grab+Vec3(-.10f,-.32f,.08f)).hr(G.grabR).b(0,1));
        add(K(RP_MAG_SWAP,.62f).g(-.05f,-.04f,.06f).gr(.12f,-.15f,.28f).h(-.32f,-.65f,-.28f).hr(G.grabR).b(0,1));
        add(K(RP_MAG_SWAP,1).g(-.05f,-.04f,.06f).gr(.12f,-.15f,.28f).h(grab+Vec3(0,-.22f,0)).hr(G.grabR).b(0,1));
        add(K(RP_MAG_IN,.55f).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(grab+Vec3(0,-.10f,0)).hr(G.grabR).b(0,1));
        add(K(RP_MAG_IN,.88f).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(grab).hr(G.grabR).b(0,1));
        add(K(RP_MAG_IN,1).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(top).hr(-.3f,0,0).b(0,1));
        add(K(RP_CHARGE,.20f).h(top).b(0,0));
        add(K(RP_CHARGE,.45f).h(G.chargeP).b(0,0));
        add(K(RP_CHARGE,.65f).h(G.chargeP+Vec3(0,0,.09f)).b(1,0));
        add(K(RP_CHARGE,1).h(G.chargeP).b(0,0));
        add(K(RP_RETURN,.50f).h(G.gripL+Vec3(0,-.04f,.08f)));
        add(K(RP_RETURN,1));
    } else if (wi == W_M134) {
        // ---------------- M134: ammo box with a side handle is swapped
        Vec3 grabP = G.grabP;
        add(K(RP_MAG_OUT, 0.0f));
        add(K(RP_MAG_OUT, 0.30f).g(-0.015f, -0.03f, 0.02f).gr(0.02f, -0.04f, -0.06f).h(-0.07f, -0.16f, -0.58f));
        add(K(RP_MAG_OUT, GRAB_U).g(-0.025f, -0.05f, 0.03f).gr(0.03f, -0.07f, -0.10f).h(grabP));
        add(K(RP_MAG_OUT, 1.0f).g(-0.03f, -0.07f, 0.04f).gr(0.04f, -0.09f, -0.12f).h(-0.117f, -0.42f, -0.43f));
        add(K(RP_MAG_SWAP, 0.20f).g(-0.03f, -0.08f, 0.045f).gr(0.04f, -0.10f, -0.14f).h(-0.20f, -0.62f, -0.40f));
        add(K(RP_MAG_SWAP, 0.64f).g(-0.03f, -0.08f, 0.045f).gr(0.04f, -0.10f, -0.14f).h(-0.34f, -0.82f, -0.20f));
        add(K(RP_MAG_SWAP, 1.0f).g(-0.03f, -0.07f, 0.04f).gr(0.04f, -0.09f, -0.12f).h(-0.15f, -0.55f, -0.43f));
        add(K(RP_MAG_IN, 0.55f).g(-0.03f, -0.07f, 0.04f).gr(0.04f, -0.09f, -0.12f).h(-0.117f, -0.38f, -0.43f));
        add(K(RP_MAG_IN, 0.88f).g(-0.025f, -0.05f, 0.03f).gr(0.03f, -0.07f, -0.10f).h(grabP));
        add(K(RP_MAG_IN, 1.0f).g(-0.025f, -0.05f, 0.03f).gr(0.03f, -0.07f, -0.10f).h(grabP));
        add(K(RP_RETURN, 0.5f).g(-0.01f, -0.02f, 0.01f).gr(0.01f, -0.03f, -0.04f).h(-0.05f, -0.15f, -0.60f));
        add(K(RP_RETURN, 1.0f));
    } else if (wi == W_M24) {
        // ---------------- M24: open bolt, take rounds from the pouch, load from the left, close bolt
        Vec3 grabP = G.grabP, grabR = G.grabR;
        add(K(RP_MAG_OUT, 0.0f).b(0, 0));
        add(K(RP_MAG_OUT, 0.35f).g(0.0f, -0.02f, 0.015f).gr(0.02f, -0.04f, -0.10f).h(0.0f, -0.05f, -0.76f).b(0, 1));
        add(K(RP_MAG_OUT, 1.0f).g(-0.01f, -0.03f, 0.02f).gr(0.03f, -0.06f, -0.14f).h(-0.03f, -0.10f, -0.72f).b(1, 1));
        add(K(RP_MAG_SWAP, 0.25f).g(-0.015f, -0.04f, 0.025f).gr(0.04f, -0.08f, -0.18f).h(-0.15f, -0.30f, -0.60f).hr(-0.4f, 0.4f, 0).b(1, 1));
        add(K(RP_MAG_SWAP, 0.62f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(-0.30f, -0.52f, -0.35f).hr(-0.6f, 0.8f, 0).b(1, 1));
        add(K(RP_MAG_SWAP, 1.0f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(-0.18f, -0.14f, -0.56f).hr(-0.3f, 1.2f, 0).b(1, 1));
        add(K(RP_MAG_IN, 0.5f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(-0.115f, 0.0f, -0.55f).hr(0, 1.5708f, 0).b(1, 1));
        add(K(RP_MAG_IN, 0.88f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(grabP).hr(grabR).b(1, 1));
        add(K(RP_MAG_IN, 1.0f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(grabP).hr(grabR).b(1, 1));
        add(K(RP_CHARGE, 0.0f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(grabP).hr(grabR).b(1, 1));
        add(K(RP_CHARGE, 0.40f).g(-0.015f, -0.04f, 0.025f).gr(0.03f, -0.07f, -0.14f).h(-0.15f, -0.04f, -0.64f).hr(-0.2f, 0.8f, 0).b(0.6f, 1));
        add(K(RP_CHARGE, 1.0f).g(-0.01f, -0.03f, 0.02f).gr(0.02f, -0.05f, -0.08f).h(-0.04f, -0.05f, -0.74f).hr(0, 0.2f, 0).b(0, 0));
        add(K(RP_RETURN, 1.0f));
    } else if (wi == W_RPG) {
        // Front-loaded rocket: support hand fetches a round, seats it in the tube, returns to the grip.
        add(K(RP_MAG_OUT,0));
        add(K(RP_MAG_OUT,1).g(-.02f,-.03f,.02f).gr(.04f,-.08f,-.12f).h(-.13f,-.24f,-.62f));
        add(K(RP_MAG_SWAP,.55f).g(-.03f,-.04f,.025f).gr(.05f,-.10f,-.14f).h(-.25f,-.46f,-.42f));
        add(K(RP_MAG_SWAP,1).g(-.03f,-.04f,.025f).gr(.05f,-.10f,-.14f).h(-.05f,-.04f,-1.08f));
        add(K(RP_MAG_IN,1).g(-.03f,-.04f,.025f).gr(.05f,-.10f,-.14f).h(-.03f,-.04f,-.70f));
        add(K(RP_CHARGE,1).h(G.gripL).hr(G.restR));
        add(K(RP_RETURN,1));
    } else if (wi == W_M320) {
        // ---------------- M320: break the barrel open (hand on the foregrip rides down with it), take a round, load, close
        Vec3 grabP = G.grabP, grabR = G.grabR;
        add(K(RP_MAG_OUT, 0.0f).b(0, 0));
        add(K(RP_MAG_OUT, 0.55f).g(-0.01f, -0.02f, 0.015f).gr(0.03f, -0.04f, -0.10f).h(0.0f, -0.15f, -0.72f).b(0, 0.55f));
        add(K(RP_MAG_OUT, 1.0f).g(-0.02f, -0.03f, 0.02f).gr(0.04f, -0.06f, -0.14f).h(0.0f, -0.205f, -0.71f).b(0, 1));
        add(K(RP_MAG_SWAP, 0.30f).g(-0.03f, -0.05f, 0.025f).gr(0.05f, -0.08f, -0.18f).h(-0.12f, -0.34f, -0.55f).hr(-0.9f, 0.3f, 0).b(0, 1));
        add(K(RP_MAG_SWAP, 0.60f).g(-0.03f, -0.06f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(-0.24f, -0.50f, -0.30f).hr(-0.5f, 0.5f, 0.2f).b(0, 1));
        add(K(RP_MAG_SWAP, 1.0f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP + Vec3(0.01f, -0.14f, 0.12f)).hr(-0.15f, 0, 0).b(0, 1));
        add(K(RP_MAG_IN, 0.60f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP + Vec3(0.0f, -0.04f, 0.07f)).hr(0, 0, 0).b(0, 1));
        add(K(RP_MAG_IN, 0.90f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP).hr(grabR).b(0, 1));
        add(K(RP_MAG_IN, 1.0f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP).hr(grabR).b(0, 1));
        add(K(RP_CHARGE, 0.0f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP).hr(grabR).b(0, 1));
        add(K(RP_CHARGE, 0.45f).g(-0.02f, -0.04f, 0.025f).gr(0.04f, -0.07f, -0.14f).h(0.0f, -0.17f, -0.66f).hr(-0.9f, 0, 0).b(0, 0.6f));
        add(K(RP_CHARGE, 0.80f).g(-0.01f, -0.02f, 0.01f).gr(0.02f, -0.03f, -0.06f).h(0.0f, -0.10f, -0.72f).hr(G.restR).b(0, 0));
        add(K(RP_CHARGE, 1.0f).h(G.gripL).hr(G.restR).b(0, 0));
        add(K(RP_RETURN, 1.0f));
    } else {
        add(K(RP_MAG_OUT, 0.0f));
        add(K(RP_RETURN, 1.0f));
    }
    return T;
}

const Track& trackFor(int wi, bool empty) {
    static Track tr[WEAPON_COUNT][2];
    static bool built[WEAPON_COUNT][2] = {};
    int w = clampInt(wi, 0, WEAPON_COUNT - 1), e = empty ? 1 : 0;
    if (!built[w][e]) { tr[w][e] = buildTrack(w, empty); built[w][e] = true; }
    return tr[w][e];
}

Pose evalTrack(const Track& tr, const ReloadState& r, int wi) {
    float tt[64]; const Pose* pp[64]; int n = 0;
    for (const Key& k : tr) {
        float d = r.dur[k.phase];
        if (d <= 0.0f || n >= 64) continue;
        float t = reloadPhaseStart(r, k.phase) + k.u * d;
        if (n > 0 && t < tt[n - 1] + 1e-4f) t = tt[n - 1] + 1e-4f;
        tt[n] = t; pp[n] = &k.p; n++;
    }
    if (n == 0) return restPose(wi);
    if (r.t <= tt[0]) return *pp[0];
    if (r.t >= tt[n - 1]) return *pp[n - 1];
    int i = 0;
    while (i < n - 2 && r.t >= tt[i + 1]) i++;
    float h = tt[i + 1] - tt[i];
    float s = clampf((r.t - tt[i]) / h, 0.0f, 1.0f);
    float s2 = s * s, s3 = s2 * s;
    float h00 = 2 * s3 - 3 * s2 + 1, h10 = s3 - 2 * s2 + s, h01 = -2 * s3 + 3 * s2, h11 = s3 - s2;
    Pose out;
    for (int c = 0; c < NP; c++) {
        auto tangent = [&](int k) {
            if (k <= 0 || k >= n - 1) return 0.0f;
            const float before=tt[k]-tt[k-1],after=tt[k+1]-tt[k];
            const float a=(pp[k]->v[c]-pp[k-1]->v[c])/before;
            const float b=(pp[k+1]->v[c]-pp[k]->v[c])/after;
            if(a*b<=0.f)return 0.f;
            // Unequal reload-phase lengths need a monotone tangent, not a
            // secant across both neighbours. Otherwise a short seating beat
            // can push the support hand past the catch between authored keys.
            const float wa=2*after+before,wb=after+2*before;
            return .90f*(wa+wb)/(wa/a+wb/b);
        };
        float m0 = tangent(i), m1 = tangent(i + 1);
        out.v[c] = h00 * pp[i]->v[c] + h10 * h * m0 + h01 * pp[i + 1]->v[c] + h11 * h * m1;
    }
    return out;
}

// Shell loading uses the same per-reload cadence as its ammunition commits.
bool shellCycle(const ReloadState& r, float& c) {
    float t0 = r.dur[RP_MAG_OUT], t1 = t0 + r.dur[RP_MAG_SWAP];
    if (r.t < t0 || r.t >= t1) return false;
    c = (r.t - t0) / std::max(r.shellTime,.001f);
    c -= std::floor(c);
    return true;
}

Pose evalShell(const ReloadState& r, int wi) {
    Pose p = restPose(wi);
    const Geo& G = geoFor(wi);
    if(wi==W_FRONTIER) {
        // Feed individual .45-70 cartridges through the receiver's loading
        // gate. Only an empty tube needs a lever stroke after the last round.
        const Vec3 gate=G.grabP,pouch(-.24f,-.39f,-.27f);
        const float out=r.dur[RP_MAG_OUT],loaded=out+r.dur[RP_MAG_SWAP];
        const float closed=loaded+r.dur[RP_CHARGE];
        Vec3 hp=G.gripL;float weight=0,lever=0;
        if(r.t<out){weight=sm01(r.t/std::max(.001f,out));hp=lerp(G.gripL,gate,weight);}
        else if(r.t<loaded){float cycle=0;shellCycle(r,cycle);float reach=.5f-.5f*std::cos(2*PI*cycle);weight=1;hp=lerp(gate,pouch,reach);}
        else if(r.t<closed){float u=(r.t-loaded)/std::max(.001f,r.dur[RP_CHARGE]);weight=1-.4f*sm01(u);hp=lerp(gate,G.gripL,sm01(u/.25f));lever=smoothstepf(.2f,.43f,u)*(1-smoothstepf(.55f,.90f,u));}
        else {float u=sm01((r.t-closed)/std::max(.001f,r.total-closed));weight=(r.dur[RP_CHARGE]>0?.6f:1.f)*(1-u);hp=lerp(r.dur[RP_CHARGE]>0?G.gripL:gate,G.gripL,u);}
        p.v[GPX]=.035f*weight;p.v[GPY]=.015f*weight;p.v[GPZ]=.025f*weight;
        p.v[GRX]=.06f*weight;p.v[GRY]=.38f*weight;p.v[GRZ]=-.40f*weight;
        p.v[HPX]=hp.x;p.v[HPY]=hp.y;p.v[HPZ]=hp.z;p.v[HRY]=-.22f*weight;p.v[B1]=lever;
        return p;
    }
    const bool arsenal=isArsenalWeapon(wi);
    Vec3 port=arsenal?G.grabP:Vec3(0.01f, -0.10f, -0.42f), pouch(wi==W_ARSENAL_SG_03?.20f:-.22f,arsenal?-.30f:-.46f,arsenal?-.38f:-.25f), foreEnd = G.gripL;
    float tOut = r.dur[RP_MAG_OUT], tSw = tOut + r.dur[RP_MAG_SWAP], tCh = tSw + r.dur[RP_CHARGE];
    float k = 0;                       // 0 = rest pose, 1 = full loading pose (gun tilt)
    Vec3 hp = foreEnd, hr(0, 0, 0);
    float pump = 0;
    if (r.t < tOut) {
        float u = sm01(r.t / std::max(tOut, 1e-4f));
        k = u; hp = lerp(foreEnd, port, u); hr = Vec3(-1.2f * u, 0, 0);
    } else if (r.t < tSw) {
        k = 1;
        float c; shellCycle(r, c);
        float d = 0.5f - 0.5f * std::cos(2.0f * PI * c);                   // 0 at the port, 1 at the pouch
        hp = lerp(port, pouch, d); hr = Vec3(-1.2f + 0.6f * d, 0.4f * d, 0.2f * d);
    } else if (r.t < tCh) {            // rack the pump (empty reloads)
        float u = clampf((r.t - tSw) / std::max(r.dur[RP_CHARGE], 1e-4f), 0.0f, 1.0f);
        float mv = sm01(u / 0.35f);                                         // hand travels from the port to the fore-end
        k = 1.0f - 0.6f * mv;
        pump = sm01((u - 0.35f) / 0.25f) * (1.0f - sm01((u - 0.65f) / 0.25f));
        const Vec3 chargeGrip=isPumpWeapon(wi)?foreEnd:G.chargeP;
        hp = lerp(port, chargeGrip, mv); hp.z += pump * (isPumpWeapon(wi)?.14f:.066f); hr = Vec3(-1.2f * (1.0f - mv), 0, 0);
    } else {
        float tot = r.total;
        float u = clampf((r.t - tCh) / std::max(tot - tCh, 1e-4f), 0.0f, 1.0f);
        float e = sm01(u);
        bool afterRack = r.dur[RP_CHARGE] > 0;
        Vec3 from = afterRack ? (isPumpWeapon(wi)?foreEnd:G.chargeP) : port;
        k = afterRack ? 0.4f * (1.0f - e) : 1.0f - e;
        hp = lerp(from, foreEnd, e); hr = Vec3(afterRack ? 0.0f : -1.2f * (1.0f - e), 0, 0);
    }
    float kk = sm01(k);
    p.v[GPX] = (wi==W_ARSENAL_SG_03?-.20f:-.05f) * kk; p.v[GPY] = (arsenal?.045f:-.07f) * kk; p.v[GPZ] = (wi==W_ARSENAL_SG_03?-.28f:arsenal?-.18f:.04f) * kk;
    // The bullpup port is on the right of the rear housing. A nearly axial
    // view shows only the butt pad; turn that side toward the loading hand.
    p.v[GRX] = 0.12f * kk; p.v[GRY] = (wi==W_ARSENAL_SG_03?-1.55f:arsenal?-.32f:-.12f) * kk; p.v[GRZ] = -0.42f * kk;
    p.v[HPX] = hp.x; p.v[HPY] = hp.y; p.v[HPZ] = hp.z;
    p.v[HRX] = hr.x; p.v[HRY] = hr.y; p.v[HRZ] = hr.z;
    p.v[B0] = pump;
    return p;
}

enum { MM_SEATED = 0, MM_HAND, MM_HIDDEN };

int magMode(int wi, const WeaponState& w) {
    const Geo& g = geoFor(wi);
    if(isArsenalRevolver(wi))return MM_SEATED;
    int seated = g.roundsMag ? MM_HIDDEN : MM_SEATED;
    if (!w.reloading) return seated;
    const ReloadProfile& p = reloadProfile(wi);
    const ReloadState& r = w.rl;
    if (p.shell) {                      // a shell is in the hand on the way from the pouch to the port
        float c;
        return (shellCycle(r, c) && shellInHandPhase(c) == 1) ? MM_HAND : MM_HIDDEN;
    }
    switch (r.phase) {
        case RP_MAG_OUT: {
            if (g.roundsMag) return MM_HIDDEN;
            float u = r.dur[RP_MAG_OUT] > 0 ? r.t / r.dur[RP_MAG_OUT] : 1.0f;
            return u >= GRAB_U ? MM_HAND : MM_SEATED;
        }
        case RP_MAG_SWAP: {
            float u = (r.t - reloadPhaseStart(r, RP_MAG_SWAP)) / std::max(r.dur[RP_MAG_SWAP], 1e-4f);
            if (g.roundsMag) return u >= p.grabAt ? MM_HAND : MM_HIDDEN;
            if (u < p.dropAt) return MM_HAND;
            return u < p.grabAt ? MM_HIDDEN : MM_HAND;
        }
        case RP_MAG_IN:
            // The belt box is seated before the support hand leaves it for
            // the cover. Keep the box in the receiver during that reach.
            if(wi==W_BASTION) {
                float u=(r.t-reloadPhaseStart(r,RP_MAG_IN))/std::max(r.dur[RP_MAG_IN],1e-4f);
                if(u>=.88f)return MM_SEATED;
            }
            return MM_HAND;
        default: return seated;
    }
}


// finger pose of the support (left) hand: the weapon's grip preset, opened / pinched / released per reload phase
HandPose leftFingerPose(int wi, const WeaponState& w, bool trackOn, float relax) {
    const HandPose base = weaponHandling(wi).supportPose;
    const HandPose open = handPreset(HP_OPEN), pinch = weaponHandling(wi).magazinePose, bolt = handPreset(HP_BOLT);
    if (!trackOn || w.rl.phase == RP_NONE) return base;
    const ReloadProfile& pr = reloadProfile(wi);
    const ReloadState& r = w.rl;
    float u = (r.t - reloadPhaseStart(r, r.phase)) / std::max(r.dur[r.phase], 1e-4f);
    u = clampf(u, 0.0f, 1.0f);
    const int mm = magMode(wi, w);
    if(isArsenalBoltAction(wi)) {
        if(r.phase==RP_CHARGE||r.phase==RP_RETURN||(r.phase==RP_MAG_OUT&&u<.42f))return base;
    }
    if(wi==W_KAR98) {
        // The right hand owns this bolt; the left supports the stock except
        // while feeding the clip. Do not reuse a left-hand charging gesture.
        if(r.phase==RP_MAG_OUT||r.phase==RP_RETURN)return base;
        if(r.phase==RP_CHARGE)return handLerp(open,base,sm01(u/.35f));
    }
    if (pr.shell) return handLerp(mm == MM_HAND ? pinch : open, base, mm == MM_HAND ? 0.0f : 0.25f);
    switch (r.phase) {
        case RP_MAG_OUT:
            if (u < 0.30f) return handLerp(base, open, sm01(u / 0.30f));
            return handLerp(open, pinch, sm01((u - 0.30f) / std::max(GRAB_U - 0.30f, 0.05f)));
        case RP_MAG_SWAP: return mm == MM_HAND ? pinch : open;
        case RP_MAG_IN: return handLerp(pinch, open, sm01((u - 0.82f) / 0.18f));
        case RP_CHARGE: return u < 0.55f ? handLerp(open, bolt, sm01((u - 0.35f) / 0.20f)) : handLerp(bolt, open, sm01((u - 0.78f) / 0.22f));
        case RP_RETURN: return handLerp(open, base, sm01(u));
        default: return base;
    }
}

} // namespace

ArmorySockets armoryWeaponSockets(int w) {
    w=clampInt(w,0,WEAPON_COUNT-1);
    const Geo& g=geoFor(w);ArmorySockets s;
    s.muzzle=g.muzzle;s.grip={0,-.035f,g.gripL.z};
    // The mount is the receiver rail, not the top of the baked optic housing.
    s.optic={0,.077f,-.46f};
    if(w==W_M4)s.optic={0,.092f,-.49f};
    if(w==W_MP7)s.optic={0,.059f,-.30f};
    if(w==W_DEAGLE)s.optic={0,.0935f,-.20f};
    if(w==W_SPAS)s.optic={0,.069f,-.40f};
    if(w==W_AK)s.optic={0,.085f,-.47f};
    if(isEvolutionWeapon(w)) {
        const Vec3 rails[]={{0,.068f,-.44f},{0,.09f,-.40f},{0,.071f,-.45f},{0,.035f,-.53f},{0,.042f,-.45f},{0,.058f,-.24f}};
        s.optic=rails[w-W_KESTREL];
    }
    if(isArsenalWeapon(w)) {
        const auto& d=arsenalGeometry(arsenalWeaponSpec(w));s.optic=d.opticRail;s.stockZ=d.stockJoint;s.barrelZ=d.barrelJoint;
        s.charm=arsenalSideSocket(arsenalWeaponSpec(w));return s;
    }
    s.stockZ=w==W_MP7?-.19f:isSignatureWeapon(w)?-.38f:-.30f;
    s.barrelZ=g.muzzle.z+(w==W_DEAGLE?.10f:w==W_MP7?.17f:.28f);
    s.charm={isSignatureWeapon(w)?-.061f:-.046f,-.012f,(w==W_DEAGLE)?-.26f:w==W_MP7?-.36f:-.53f};
    if(w==W_AK)if(const auto* imported=classicAkGeometry()) {
        s.optic=imported->optic;s.grip=imported->support+Vec3(0,-.025f,0);
        s.stockZ=imported->primary.z+.09f;
        s.charm={-.028f,imported->primary.y+.075f,imported->primary.z-.075f};
    }
    return s;
}

WorldWeaponPose worldWeaponPose(int wi,const WeaponPresentation& state) {
    wi=clampInt(wi,0,WEAPON_COUNT-1);
    const Geo& g=geoFor(wi);WorldWeaponPose out;
    WeaponState w;Pose p=restPose(wi);
    if(state.armoryConfigured&&state.configuration.weapon==wi){w.configuration=state.configuration;w.armoryConfigured=true;}
    if((state.flags&WP_RELOAD)&&state.phase>RP_NONE) {
        w.mag=(state.flags&WP_EMPTY)?0:1;w.reserve=100;
        auto config=state.armoryConfigured?w.configuration:armory::WeaponConfig();config.weapon=wi;
        w.rl=weaponBuildReloadState(config,w.mag==0);w.reloading=true;
        if(reloadProfile(wi).shell&&state.shellCount>0){
            w.rl.shellN=state.shellCount;w.rl.dur[RP_MAG_SWAP]=w.rl.shellTime*state.shellCount;
            w.rl.total=0;for(float duration:w.rl.dur)w.rl.total+=duration;
        }
        w.rl.phase=state.phase;w.rl.empty=(state.flags&WP_EMPTY)!=0;
        w.rl.t=reloadPhaseStart(w.rl,state.phase)+w.rl.dur[state.phase]*clampf(state.phaseU/1000.f,0,1);
        p=reloadProfile(wi).shell?evalShell(w.rl,wi):evalTrack(trackFor(wi,w.rl.empty),w.rl,wi);
    }
    if(!(state.flags&WP_RELOAD)&&(state.flags&WP_FIRE)) {
        float u=clampf(state.actionU/1000.f,0,1);
        p.v[B0]=std::sin(PI*clampf(u/.6f,0,1));
        if(wi==W_DEAGLE) {
            const float since=u*60.f/WEAPONS[wi].rpm;
            p.v[B0]=sm01(since/.022f)*(1-sm01((since-.022f)/.078f));
        }
        if(wi==W_AK&&classicAkAvailable()) {
            const float rpm=state.armoryConfigured?armory::resolve(state.configuration).rpm:WEAPONS[wi].rpm;
            p.v[B0]=classicAkBoltCycle(u*60.f/std::max(1.f,rpm));
        }
        if(isPumpWeapon(wi)){p.v[B0]=smoothstepf(.12f,.32f,u)*(1-smoothstepf(.4f,.62f,u));p.v[HPZ]+=p.v[B0]*.14f;}
        if(isBoltActionWeapon(wi)){p.v[B0]=smoothstepf(.22f,.4f,u)*(1-smoothstepf(.46f,.64f,u));p.v[B1]=smoothstepf(.1f,.22f,u)*(1-smoothstepf(.64f,.78f,u));}
        if(wi==W_FRONTIER)p.v[B1]=smoothstepf(.16f,.37f,u)*(1-smoothstepf(.48f,.76f,u));
        if(wi==W_MARSHAL)p.v[B0]=sm01(u/.38f);
        if(wi==W_ARSENAL_SP_02)p.v[B0]=(state.shot-1.f+sm01(u))*PI/3;
        if(isArsenalRevolver(wi)){p.v[B0]=std::sin(PI*u);p.v[B1]=0;}
    }
    if(wi==W_DEAGLE&&!(state.flags&WP_RELOAD)&&(state.flags&WP_EMPTY))p.v[B0]=1;
    if(!(state.flags&WP_RELOAD)&&state.armoryConfigured&&state.configuration.attachments[armory::UNDERBARREL]==armory::FOREGRIP) {
        Vec3 grip=handlingSupportPoint(wi,true);p.v[HPX]=grip.x;p.v[HPY]=grip.y;p.v[HPZ]=grip.z;
    }
    Vec3 grip=rightSock(wi).H;
    out.gun=Mat4::translation(Vec3(p.v[GPX],p.v[GPY],p.v[GPZ]))*
        Mat4::rotationX(p.v[GRX])*Mat4::rotationY(p.v[GRY])*Mat4::rotationZ(p.v[GRZ])*Mat4::translation(-grip+Vec3(0,-.05f,0));
    out.right=out.gun.transformPoint(grip);out.left=out.gun.transformPoint({p.v[HPX],p.v[HPY],p.v[HPZ]});
    if(wi==W_FRONTIER)out.right=out.gun.transformPoint(handlingActionTransform(wi,0,0,p.v[B1],0).transformPoint(grip));
    if(isArsenalBoltAction(wi)) {
        bool handOnBolt=p.v[B0]>.02f||p.v[B1]>.02f;
        if(w.reloading){const auto& r=w.rl;const float u=(r.t-reloadPhaseStart(r,r.phase))/std::max(.001f,r.dur[r.phase]);
            handOnBolt=handOnBolt&&(r.phase==RP_CHARGE||(r.phase==RP_MAG_OUT&&u<.5f));}
        if(handOnBolt)out.right=out.gun.transformPoint(handlingBoltPoint(wi,p.v[B0],p.v[B1]));
    }
    out.muzzle=out.gun.transformPoint(state.armoryConfigured&&state.configuration.weapon==wi?armoryMuzzle(state.configuration):g.muzzle);
    int mode=magMode(wi,w);out.drawMagazine=g.hasMag&&mode!=MM_HIDDEN;
    Mat4 seat=Mat4::translation(g.seat)*Mat4::rotationX(g.seatTilt);
    Mat4 link=g.roundsMag?Mat4():rigidInv(handMat(g.grabP,g.grabR))*seat;
    out.magazine=out.gun*(mode==MM_HAND?handMat({p.v[HPX],p.v[HPY],p.v[HPZ]},{p.v[HRX],p.v[HRY],p.v[HRZ]})*link:seat);
    if(isArsenalRevolver(wi)) {
        const float spin=(state.shot-((state.flags&WP_FIRE)?1.f-smoothstepf(.10f,.38f,state.actionU/1000.f):0.f))*PI/3;
        out.magazine=out.gun*handlingCylinderTransform(wi,p.v[B1],spin);
        out.crane=out.gun*handlingCylinderTransform(wi,p.v[B1],0);
        const float u=(w.rl.t-reloadPhaseStart(w.rl,w.rl.phase))/std::max(.001f,w.rl.dur[w.rl.phase]);
        out.drawLoader=w.reloading&&((w.rl.phase==RP_MAG_SWAP&&u>=reloadProfile(wi).grabAt)||w.rl.phase==RP_MAG_IN||(w.rl.phase==RP_CHARGE&&u<.32f));
        out.loader=out.gun*handMat({p.v[HPX],p.v[HPY],p.v[HPZ]},{p.v[HRX],p.v[HRY],p.v[HRZ]});
        if(out.drawLoader)out.left=out.loader.transformPoint(weaponHandling(wi).magazineContact);
    }
    if(wi==W_ARSENAL_SP_02&&!(state.flags&WP_FIRE))p.v[B0]=state.shot*PI/3;
    float slide=p.v[B0]*handlingSlideTravel(wi);
    out.action=out.gun*Mat4::translation({0,0,slide});
    out.cover=out.gun*Mat4::translation({0,.062f,-.47f})*Mat4::rotationX(p.v[B1]*1.25f);
    if(wi==W_SPAS)out.action=out.gun*Mat4::translation({0,0,-.62f+p.v[B0]*.14f});
    if(wi==W_M320)out.action=out.gun*Mat4::translation({0,.004f,-.52f})*Mat4::rotationX(-p.v[B1]*.55f);
    if(wi==W_M24)out.action=out.gun*Mat4::translation({0,.022f,-.50f+p.v[B0]*.10f})*Mat4::rotationZ(p.v[B1]*1.25f);
    if(wi==W_KAR98)out.action=out.gun*Mat4::translation({0,0,p.v[B0]*.10f})*Mat4::translation({0,.03f,-.49f})*Mat4::rotationZ(p.v[B1]*1.25f)*Mat4::translation({0,-.03f,.49f});
    if(wi==W_M134)out.action=out.gun*Mat4::translation({0,0,-.70f})*Mat4::rotationZ(state.shot*.6f);
    else out.action=out.gun*handlingActionTransform(wi,slide,p.v[B0],p.v[B1],p.v[B0]);
    return out;
}

// ====================================================================================================
//  Game methods
// ====================================================================================================

#define VM_FOV (g_set.vmFov)   // separate viewmodel FOV (settings): zooming the world must not stretch the gun

namespace {
struct ViewmodelFraming { float scale=1, x=0, y=0; };

ViewmodelFraming viewmodelFraming(int weapon,float ads) {
    const float hip=1-adsCurve(ads);
    // Shift the viewmodel projection so the gun and hands retain their
    // authored geometry and the frame returns to center along the sight axis.
    if(weapon==W_SANDSTORM||weapon==W_RPG||weapon==W_ARSENAL_SP_01)
        return {1-.19f*hip,.072f*hip,-.28f*hip};
    if(weapon==W_M134||weapon==W_M24||weapon==W_M320||weapon==W_BASTION||isArsenalLmg(weapon)||isArsenalPrecision(weapon))
        return {1-.10f*hip,.047f*hip,-.15f*hip};
    return {};
}
}

Vec3 Game::vmToWorld(const Vec3& p) const {
    return cameraPos()+vmDirToWorld(p);
}

Vec3 Game::vmDirToWorld(const Vec3& d) const {
    Vec3 f = cameraForward();
    Vec3 s = normalize(cross(f, Vec3(0, 1, 0)));
    Vec3 u = cross(s, f);
    const auto framing=viewmodelFraming(curWeapon,adsT);
    const float worldTan=std::tan(deg2rad(fovNow)*.5f);
    const float r=VM_SCREEN_SCALE*framing.scale*worldTan/std::tan(deg2rad(VM_FOV)*.5f);
    const float aspect=height>0?float(width)/height:16.f/9.f;
    const Vec3 shift=(s*(framing.x*aspect)+u*framing.y)*worldTan;
    return (s*d.x+u*d.y)*r-(f+shift)*d.z;
}

void Game::buildViewmodelExtras() {
    if (vm.extrasBuilt) return;
    vm.extrasBuilt = true;
    for (int w = 0; w < WEAPON_COUNT; w++) {
        MeshBuilder m;
        buildViewMagazine(m, w);
        vmMag[w] = m.build();
    }
    for(int w=W_SPECTRE;w<MODERN_WEAPON_COUNT;w++) { MeshBuilder b; buildSignatureGlass(b,w); vmSignatureGlass[w-W_SPECTRE]=b.build(); }
    { MeshBuilder lid; lid.addRoundedBox(Vec3(0,.012f,-.09f),Vec3(.105f,.022f,.19f),.006f,Vec3(.20f,.22f,.23f),3); vmBastionCover=lid.build(); }
    MeshBuilder glass;
    glass.addDisc(Vec3(0,.150f,-.362f),Vec3(0,0,1),Vec3(1,0,0),Vec3(0,1,0),.0259f,48,Vec3(1,1,1),.05f);
    vmM4Glass = glass.build();
    MeshBuilder g, s;
    buildViewHandPistol(g, s);
    vmHandG22 = g.build();
    vmHandG22Sleeve = s.build();
    MeshBuilder kg, ks;
    buildViewHandKatanaR(kg, ks);
    vmHandKR = kg.build();
    vmHandKRSleeve = ks.build();
    {
        MeshBuilder kb[VMM_COUNT];
        buildViewKnife(kb);              // models_weapons.cpp: commando knife + baked right fist
        for (int i = 0; i < VMM_COUNT; i++) vmKnife[i] = kb[i].build();
    }
}

// ---------------------------------------------------------------- reload control
// B2: the pump "chunk": the fore-end slamming back / forward is a layered knock (bolt clack + low thud + a short body rattle)
static void pumpChunkSnd(Audio& a, bool forward) {
    if (!forward) {                                         // draw back: lighter clack
        a.play(SND_BOLT, 0.60f, 0.0f, 0.72f);
        a.play(SND_MAG_IN, 0.30f, 0.0f, 0.55f);
    } else {                                                // push forward: the heavy "chunk"
        a.play(SND_SLIDE, 0.62f, 0.0f, 0.74f);
        a.play(SND_MAG_IN, 0.55f, 0.0f, 0.50f);
        a.play(SND_BOUNCE, 0.22f, 0.0f, 0.45f);
    }
}

void Game::cancelReload() {
    if(huntOn()&&weapons[curWeapon].reloading)huntWeaponIntent(2,curWeapon);
    for (int i = 0; i < WEAPON_COUNT; i++)
        if (weapons[i].reloading || weapons[i].rl.phase != RP_NONE) reloadCancel(weapons[i]);
}

void Game::ejectCasing() {
    if (!vm.poseValid) return;
    Vec3 gr = normalize(vmDirToWorld(vm.model.transformDir(Vec3(1, 0, 0))));
    Vec3 gu = normalize(vmDirToWorld(vm.model.transformDir(Vec3(0, 1, 0))));
    const EjectProfile ep = weaponEjectProfile(curWeapon);          // B23: per-weapon direction (weapon_logic.cpp)
    Vec3 gf = normalize(cross(gu, gr));
    spawnCasing(vmToWorld(vm.ejectV), gr * (ep.right * rndRange(0.75f, 1.25f)) + gu * (ep.up * rndRange(0.7f, 1.3f)) + gf * ep.fwd + player.vel * 0.5f, curWeapon);   // fx code, game_update.cpp
}

void Game::handleReloadEvents(int ev) {
    if (!ev) return;
    int wi = curWeapon;
    bool shell = reloadProfile(wi).shell;
    if (ev & RE_BOLT_OPEN) audio.play(SND_BOLT, 0.55f, 0.0f, 0.95f);
    if (ev & RE_MAG_CLEAR) {
        audio.play(SND_MAG_OUT, wi == W_M134 ? 0.70f : 0.55f, 0.0f, (wi == W_M134 || (wi == W_M320 || wi == W_RPG)) ? 0.8f : (shell ? 1.2f : 1.0f));
        if (wi == W_M320||isSingleLoadLauncher(wi)) ejectCasing();            // RPG rockets leave no ejected 40 mm case.
        if(wi==W_COACH||wi==W_MARSHAL||isArsenalRevolver(wi)) {
            const int spent=clampInt(weaponMagSize(weapons[wi],wi)-weapons[wi].mag,0,WEAPONS[wi].magSize);
            for(int n=0;n<spent;n++)ejectCasing();
            audio.play(SND_BOLT,.42f,0,wi==W_COACH?.72f:1.18f);
        }
    }
    if (ev & RE_DROP_MAG) spawnDroppedMag();
    if (ev & RE_SHELL) audio.play(SND_MAG_IN, 0.45f, 0.0f, 1.35f);
    if (ev & RE_COMMIT) {
        if (shell) {}
        else if (reloadProfile(wi).magKind == 1) audio.play(SND_MAG_IN, 0.5f, 0.0f, (wi == W_M320 || wi == W_RPG) ? 0.8f : 1.25f);
        else audio.play(SND_MAG_IN, wi == W_M134 ? 0.70f : 0.60f, 0.0f, wi == W_M134 ? 0.8f : wi == W_DEAGLE ? .84f : (wi == W_MP7 ? 1.15f : 1.0f));
    }
    if (ev & RE_CHARGE) {
        if (wi == W_DEAGLE || (wi == W_M320 || wi == W_RPG)) audio.play(SND_SLIDE, 0.55f, 0.0f, wi == W_DEAGLE ? 0.8f : ((wi == W_M320 || wi == W_RPG) ? 0.7f : 1.0f));
        else audio.play(SND_BOLT, 0.55f, 0.0f, wi == W_M24 ? 1.0f : (shell ? 0.75f : 1.05f));
        if (shell&&wi!=W_FRONTIER) { pumpChunkSnd(audio, true); ejectCasing(); }
    }
}

void Game::startReload() {
    if(huntOn()&&(!huntCanAct(pvpLocalId())||huntPlayerDisguised(hunt,pvpLocalId())))return;
    WeaponState& w = weapons[curWeapon];
    if (state != ST_PLAY || knifeModeOn() || knifeBusy()) return;
    if(rocketArenaOn()&&curWeapon==RIOT_WEAPON&&rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD)) {
        reloadCancel(w);w.mag=1;w.reserve=32;return;
    }
    if (w.switchTimer > 0.2f || throwTimer > 0.0f || meleeTimer > 0.0f) {         // hands are busy: B6 buffers the request
        const WeaponDef& d = WEAPONS[curWeapon];
        if ((d.kind == 0 || d.kind == 2) && d.magSize > 0 && !w.reloading && w.mag < weaponMagSize(w,curWeapon) && w.reserve > 0) queuePush(actQueue, QA_RELOAD);
        return;
    }
    int ev = reloadStart(w, curWeapon);
    if (!ev) return;                    // refused: already reloading, full mag, no reserve, melee/launcher
    aiming = false;
    fireBufT = 0.0f;                    // an older remembered click must not interrupt this reload
    if(huntOn())huntWeaponIntent(1,curWeapon);
    handleReloadEvents(ev);
}

void Game::finishReload() {
    // forced completion (not used by the game loop; kept for API compatibility)
    WeaponState& w = weapons[curWeapon];
    int guard = 0;
    while (w.reloading && guard++ < 8) handleReloadEvents(reloadAdvance(w, curWeapon, 10.0f));
}

void Game::switchWeapon(int idx) {
    if(huntOn()&&(!huntWeaponAllowed(pvpLocalId(),idx)||huntPlayerDisguised(hunt,pvpLocalId())))return;
    if (pvpEvolutionOn()) return; // Only an authoritative promotion can change the assigned weapon.
    if (!pvpEvolutionAllowedWeapon(idx) || !loadoutCarries(idx) || idx == curWeapon) return;
    if (meleeTimer > 0 || weapons[curWeapon].switchTimer > 0.28f) {      // B6: hands busy - remember the request for a moment
        if (state == ST_PLAY) queuePush(actQueue, QA_SWITCH, idx);
        return;
    }
    if(vm.poseValid) {
        auto& h=vm.handling;h.holster=true;h.holsterAge=0;h.holsterWeapon=curWeapon;
        h.holsterGun=vm.model;h.holsterMagazine=vm.magM;h.holsterMag=vm.drawMag;
        h.holsterCrane=h.crane;
        h.holsterAction=vm.model*handlingActionTransform(curWeapon,vm.slideBack,vm.boltBack,vm.boltRot,vm.pumpBack);
        if(curWeapon==W_M134)h.holsterAction=vm.model*Mat4::translation({0,0,-.70f})*Mat4::rotationZ(recoilShot*.6f);
        h.holsterHands[0]=h.hands[0];h.holsterHands[1]=h.hands[1];
    }
    bloom = 0.0f;
    weaponBurstCancel(weapons[curWeapon]);weaponBurstCancel(weapons[idx]);
    cancelReload();                     // ammo stays exactly as it was (or as committed)
    lastWeapon = curWeapon;
    curWeapon = idx;
    if(huntOn())huntWeaponIntent(3,idx);
    katanaChain = 0;                    // a weapon change drops the katana chain
    katanaChainT = 0.0f;
    weapons[curWeapon].switchTimer = 0.42f;      // aiming turns false (switchTimer > 0): ADS and the scope ease out on their own
    vm.tailT = 0;
    vm.inspectT = 0.0f;                          // an inspect ends with the gun
    vm.inspectBlend = vm.inspectBlendV = vm.inspectPoseT = 0.0f;
    vm.reloadBlend = 0.0f;
    recoilShot = 0;                              // every gun starts its own pattern at shot 0
    sprintOutT = 0.0f; fireBufT = 0.0f;
    wpnSlotFlash = 0.6f;                         // slot bar highlight flash after any switch
    audio.play(SND_EQUIP, 0.5f);
}

// ---------------------------------------------------------------- recoil
void Game::vmFire(float strength) {
    float k = 0.55f + 0.45f * strength;
    float adsK = 1.0f - 0.45f * adsT;
    const bool m4 = curWeapon == W_M4;
    if(curWeapon==W_AK&&classicAkAvailable()) {
        vm.kickZv+=2.15f*k*adsK;vm.kickRXv+=1.45f*k*adsK;
        vm.kickRYv+=rndRange(-.12f,.12f)*k;vm.kickRZv-=.18f*k*adsK;
        if(!(weapons[W_AK].suppressor&&weaponCanSuppress(W_AK)))vm.tailT=.095f;
        return;
    }
    if(curWeapon==W_DEAGLE) {
        vm.kickZv+=2.70f*k*adsK;
        vm.kickRXv+=2.75f*k*adsK;
        vm.kickRZv-=.28f*k*adsK;
        if(!(weapons[W_DEAGLE].suppressor&&weaponCanSuppress(W_DEAGLE)))vm.tailT=.13f;
        return;
    }
    if(isExpansionWeapon(curWeapon)) {
        const float back[]={1.65f,2.65f,1.80f,1.45f,2.05f,1.05f,1.40f,1.20f,1.65f,2.85f,2.25f,3.10f,2.45f,3.25f,2.90f,2.15f,1.95f,2.40f,3.30f,2.70f};
        const float rise[]={1.05f,1.75f,1.15f,.95f,1.35f,.65f,.90f,.78f,1.05f,2.35f,1.75f,2.65f,1.85f,2.70f,2.45f,1.35f,1.20f,1.70f,2.50f,2.15f};
        const int i=curWeapon-W_EXP_HARRIER;const float side=.10f+.025f*(i%4);
        vm.kickZv+=back[i]*k*adsK;vm.kickRXv+=rise[i]*k*adsK;
        vm.kickRYv+=rndRange(-1.f,1.f)*side*k;vm.kickRZv+=(i%2?-1:1)*side*k;
        if(!isArsenalSmg(curWeapon))vm.tailT=.09f+.01f*(i%4);
        return;
    }
    if(isNewWeapon(curWeapon)) {
        // Snappy slide, a tight burst, an electric shove that follows the charge, and a heavy push.
        const float back[]={1.05f,1.25f,2.60f,2.90f},rise[]={1.25f,.78f,1.80f,2.30f},side[]={.22f,.12f,.10f,.20f};
        const int i=curWeapon-W_VIPER9;const float power=isChargeWeapon(curWeapon)?lerpf(.35f,1.f,chargeFired/CHARGE_FULL_TIME):1.f;
        vm.kickZv+=back[i]*k*adsK*power;vm.kickRXv+=rise[i]*k*adsK*power;
        vm.kickRYv+=rndRange(-1.f,1.f)*side[i]*k;vm.kickRZv+=rndRange(-1.f,1.f)*side[i]*k;
        if(curWeapon==W_SKIPJACK)vm.tailT=.12f;
        return;
    }
    if(isEvolutionWeapon(curWeapon)) {
        // Compact fast return, controlled bullpup, a heavy rifle shove, then
        // three deliberate hand-operated weapons with stronger muzzle lift.
        const float back[]={1.30f,1.50f,2.60f,2.35f,3.20f,1.85f};
        const float rise[]={.80f,.92f,1.75f,2.10f,2.45f,2.85f};
        const float side[]={.18f,.13f,.28f,.20f,.26f,.18f};
        int i=curWeapon-W_KESTREL;
        vm.kickZv+=back[i]*k*adsK;vm.kickRXv+=rise[i]*k*adsK;
        vm.kickRYv+=rndRange(-1.f,1.f)*side[i]*k;
        vm.kickRZv+=(curWeapon==W_COACH?-.45f:rndRange(-1.f,1.f)*side[i]*1.4f)*k;
        if(curWeapon==W_ATLAS||curWeapon==W_FRONTIER||curWeapon==W_COACH)vm.tailT=.13f;
        return;
    }
    vm.kickZv += (m4 ? 2.15f : 1.9f) * k * adsK;
    vm.kickRXv += (m4 ? 1.10f : 1.5f) * k * adsK;
    vm.kickRYv += rndRange(-1.0f, 1.0f) * (m4 ? .20f : .55f) * k;
    vm.kickRZv += rndRange(-1.0f, 1.0f) * (m4 ? .30f : .9f) * k;
    if ((curWeapon == W_M4 || curWeapon == W_M24) && !(weapons[curWeapon].suppressor && weaponCanSuppress(curWeapon))) vm.tailT = 0.11f;
}

// ---------------------------------------------------------------- dropped magazines
void Game::spawnDroppedMag() {
    int wi = curWeapon;
    if (!geoFor(wi).hasMag || geoFor(wi).roundsMag||isArsenalRevolver(wi)) return;
    DropMag d;
    d.weapon = wi;
    d.pos = vmToWorld(vm.magPosV);
    Vec3 f = cameraForward();
    Vec3 s = normalize(cross(f, Vec3(0, 1, 0)));
    // orientation: view-space rotation of the mag in the hand -> world
    Mat4 R = stripTranslationScale(vm.magM);
    Mat4 B;   // view -> world basis (columns s, u, -f)
    Vec3 u = cross(s, f);
    B.m[0] = s.x; B.m[1] = s.y; B.m[2] = s.z;
    B.m[4] = u.x; B.m[5] = u.y; B.m[6] = u.z;
    B.m[8] = -f.x; B.m[9] = -f.y; B.m[10] = -f.z;
    d.orient = B * R;
    d.vel = vmDirToWorld(vm.magVelV) * 0.7f + player.vel * 0.8f + Vec3(0, 0.4f, 0) - s * 0.5f;
    d.spin = Vec3(rndRange(-4.0f, 4.0f), rndRange(-3.0f, 3.0f), rndRange(-4.0f, 4.0f));
    d.life = 7.0f;
    if (droppedMags.size() > 5) droppedMags.erase(droppedMags.begin());
    droppedMags.push_back(d);
}

void Game::updateDroppedMags(float dt) {
    for (auto& d : droppedMags) {
        d.life -= dt;
        if (d.still) continue;
        d.vel.y -= 14.0f * dt;
        d.pos += d.vel * dt;
        float sp = length(d.spin);
        if (sp > 1e-3f) d.orient = rotAxisAngle(d.spin, sp * dt) * d.orient;
        float gy = groundHeightAt(d.pos.x, d.pos.z, 0.05f, d.pos.y + 0.3f, 0.6f);
        float rest = gy + 0.045f;
        if(d.weapon==W_AK&&classicAkAvailable()) {
            // This curved magazine is taller than the generic dropped prop.
            // Its rotated lower surface, not its centre, rests on the floor.
            static const MeshBuilder magazine=[] {MeshBuilder m;classicAkBuildPart(3,m);return m;}();
            float lowest=0;
            for(const auto& vertex:magazine.vertices)lowest=std::min(lowest,d.orient.transformDir(vertex.pos).y*.80f);
            rest=gy-lowest+.004f;
        }
        if (d.pos.y < rest) {
            d.pos.y = rest;
            if (d.vel.y < -1.2f) {
                audio.playAt(SND_BOUNCE, d.pos, cameraPos(), cameraRight(), 0.30f, 0.8f);
                d.vel.y *= -0.28f;
                d.vel.x *= 0.55f; d.vel.z *= 0.55f;
                d.spin = d.spin * 0.45f + Vec3(rndRange(-2, 2), 0, rndRange(-2, 2));
            } else {
                d.vel = Vec3(0, 0, 0);
                d.spin = Vec3(0, 0, 0);
                d.still = true;
            }
        }
    }
    droppedMags.erase(std::remove_if(droppedMags.begin(), droppedMags.end(), [](const DropMag& d) { return d.life <= 0; }),
                      droppedMags.end());
}

void Game::drawDroppedMags() {
    if (droppedMags.empty()) return;
    sceneShader.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texMetal.id);
    sceneShader.set1i("uUseTex", 1);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set3f("uBaseColor", Vec3(1, 1, 1));
    for (auto& d : droppedMags) {
        const Mesh& mesh = vmMag[clampInt(d.weapon, 0, WEAPON_COUNT - 1)];
        if (!mesh.indexCount) continue;
        float sc = 0.80f * sm01(d.life / 0.8f);          // shrinks away over the last 0.8 s
        const Mat4 model=Mat4::translation(d.pos)*d.orient*Mat4::scaling(Vec3(sc,sc,sc));
        if(d.weapon==W_DEAGLE||(d.weapon==W_AK&&classicAkAvailable())) {
            armory::WeaponConfig steel;steel.weapon=d.weapon;
            drawArmoryWeaponPart(*this,sceneShader,model,steel,3,true);
            // The world renderer continues with untextured lamps and other
            // dropped props; do not leak the steel normal map or highlights.
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texMetal.id);
            sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);
            sceneShader.set1f("uRoughness",1);sceneShader.set1f("uSpecular",.02f);
            continue;
        }
        sceneShader.setMat4("uModel", model);
        mesh.draw();
    }
}

// ---------------------------------------------------------------- main viewmodel update
void Game::updateViewmodel(float dtIn) {
    const bool refined=refinedMotionEnabled();
    float dt = clampf(dtIn, 0.0f, refined?.1f:.05f);
    const float motionStrength=refined?clampf(g_set.fxScale,0.f,1.f):1.f;
    const int wi = curWeapon;
    setGunMaterialQuality(gfxQuality);
    const ClassicAkGeometry* classic=wi==W_AK?classicAkGeometry():nullptr;
    auto& handling=vm.handling;
    if(handling.weapon!=wi) {
        handling.weapon=wi;handling.trigger=handling.bolt=0;
        handling.wasReloading=handling.returning=false;handling.trackReturnAge=0;handling.fingersInit=false;
        handling.graph.reset();
    }
    if(handling.holster){handling.holsterAge+=dt*modesSwitchMul();if(handling.holsterAge>.45f)handling.holster=false;}
    const WeaponDef def = armoryWeaponDef(weapons[wi],wi);
    const float carriedMass=clampf(weaponHandling(wi).mass,.60f,1.35f);
    WeaponState& w = weapons[wi];
    const Geo& geo = geoFor(wi);
    Tune tune = tuneFor(wi);
    const auto appearance=armoryAppearance(w,wi);
    const bool foregrip=appearance.attachments[armory::UNDERBARREL]==armory::FOREGRIP;
    const auto* optic=armory::attachmentDef(appearance.attachments[armory::OPTIC]);
    if(optic&&optic->optic!=weaponStockOptic(wi)) {
        ArmorySockets sockets=armoryWeaponSockets(wi);
        tune.ads.y=-(optic->optic==OPT_IRON?sockets.optic.y:sockets.optic.y+.044f)*tune.scale;
        // The attached sight sits elsewhere on the rail than the stock one: keep its lens at a normal distance from the eye.
        tune.ads.z=-.30f-sockets.optic.z*tune.scale;
        if(isArsenalWeapon(wi)&&optic->optic==OPT_IRON) {
            const auto& d=arsenalGeometry(arsenalWeaponSpec(wi));tune.ads.y=-d.ironHeight*tune.scale;tune.ads.z=-.25f-d.ironRearZ*tune.scale;
        }
    }
    {   // MW4_VMTUNE="dx,dy,dz,scaleMul": global hip-pose experiment for composing the framing (screenshots only)
        static float tv[4] = {0, 0, 0, 1}; static bool tin = false;
        if (!tin) { tin = true; const char* e = getenv("MW4_VMTUNE"); if (e) sscanf(e, "%f,%f,%f,%f", &tv[0], &tv[1], &tv[2], &tv[3]); }
        tune.hip.x += tv[0]; tune.hip.y += tv[1]; tune.hip.z += tv[2]; tune.scale *= tv[3];
    }
    {   // settings: framing preset + X/Y/Z offsets (hip pose only: the ADS sight line stays on the view axis)
        const VmPresetDef& pr = vmPresetDef(g_set.vmPreset);
        tune.hip += Vec3(pr.dx + g_set.vmOffX, pr.dy + g_set.vmOffY, pr.dz + g_set.vmOffZ);
        tune.scale *= pr.scale;
        // Larger framing presets must not push the RPG's front hand outside
        // the arm span while its long rear exhaust stays ahead of the camera.
        if(wi==W_RPG)tune.scale=std::min(tune.scale,.55f);
        // These sights retain their authored eye relief. Cap the larger
        // preset at the scale supported by their real rearward grip sockets.
        if(wi==W_M134)tune.scale=std::min(tune.scale,1.f);
        if(wi==W_THOMPSON)tune.scale=std::min(tune.scale,.71f);
        if(classic) {
            // Recompute after every framing scale. Actual rear notch and front
            // post share the imported sight axis; RMB has no full-screen mask.
            Vec3 sight=classic->ironRear;
            if(optic&&optic->optic!=weaponStockOptic(wi))sight=classic->optic+Vec3(0,optic->optic==OPT_IRON?0:.044f,0);
            tune.ads={-sight.x*tune.scale,-sight.y*tune.scale,-.36f-sight.z*tune.scale};
        } else if(isWorldWarWeapon(wi)) {
            const auto sight=worldWarSight(wi);
            tune.ads.y=-sight.height*tune.scale;
            tune.ads.z=-sight.eyeRelief-sight.rearZ*tune.scale;
        } else if(wi==W_M134) {
            // Preset size changes must preserve the factory reflex sight axis
            // and its 30 cm eye relief, including the CLOSE preset.
            tune.ads.y=-.225f*tune.scale;
            tune.ads.z=-.30f+.330f*tune.scale;
        } else if(wi==W_RPG) {
            // Align the real front post. The flared exhaust starts at model z .17:
            // keep all of it behind the near plane, or it fills the screen as a ring.
            tune.ads.y=-.1315f*tune.scale;
            tune.ads.z=-.011f-.17f*tune.scale;
        }
        // the projection keeps a fixed vertical FOV, so the same view-space x lands at a different screen fraction per aspect ratio:
        // scale the hip x with the aspect (16:9 = 1) and keep the gun at the same place across 4:3, 16:10 and 21:9
        float asp = height > 0 ? (float)width / (float)height : 16.0f / 9.0f;
        tune.hip.x *= clampf(asp / (16.0f / 9.0f), 0.6f, 1.6f);
    }

    if((def.kind==0||def.kind==2)&&wi!=W_M134&&!isWorldWarWeapon(wi)) {
        // Solve eye relief along the sight axis. This leaves the front/rear
        // alignment and both grip contacts intact while accommodating the
        // real arm span instead of stretching a shoulder during full ADS.
        const Mat4 root=Mat4::translation(tune.ads)*Mat4::scaling(Vec3(tune.scale));
        const Mat4 grips[]={handFrame(0,rightSock(wi).s,rightSock(wi).H,tune.scale),
            handFrame(1,handlingSupportSocket(wi,foregrip),handlingSupportPoint(wi,foregrip),tune.scale)};
        float pull=0;constexpr float reach=VIEW_ARM_REACH-.012f;
        for(int side=0;side<2;++side) {
            const Vec3 wrist=(root*grips[side]).transformPoint({}),shoulder=viewArmShoulder(side);
            const Vec3 d=wrist-shoulder;
            const float forward=std::sqrt(std::max(.01f,reach*reach-d.x*d.x-d.y*d.y));
            pull=std::max(pull,shoulder.z-forward-wrist.z);
        }
        tune.ads.z+=pull;
    }

    if (!vm.lastInit) {
        vm.lastInit = true;
        vm.lastYaw = player.yaw; vm.lastPitch = player.pitch;
        vm.prevLandDip = player.landDip;
    }

    // ---- view rotation -> weapon lag (springs recover; the aim itself is untouched)
    float dYaw = player.yaw - vm.lastYaw;
    if (dYaw > PI) dYaw -= 2 * PI; else if (dYaw < -PI) dYaw += 2 * PI;
    float dPitch = player.pitch - vm.lastPitch;
    vm.lastYaw = player.yaw; vm.lastPitch = player.pitch;
    float adsE = adsCurve(adsT);
    float lagK = 1.0f - (refined?.90f:.65f) * adsE;
    if(refined) {
        // Follow angular velocity, rather than adding one pose impulse per
        // rendered frame. The shared gun root carries both contact-bound hands.
        const float rate=dt>0?1.f/dt:0.f;
        spring(vm.swayX,vm.swayXv,clampf(dYaw*rate*.12f*lagK,-.045f,.045f),14.f,dt);
        spring(vm.swayY,vm.swayYv,clampf(-dPitch*rate*.10f*lagK,-.035f,.035f),14.f,dt);
        spring(vm.swayRY,vm.swayRYv,clampf(-dYaw*rate*.17f*lagK,-.06f,.06f),14.f,dt);
        spring(vm.swayRX,vm.swayRXv,clampf(-dPitch*rate*.15f*lagK,-.05f,.05f),14.f,dt);
    } else {
    vm.swayX = clampf(vm.swayX + dYaw * 0.75f * lagK, -0.045f, 0.045f);
    vm.swayY = clampf(vm.swayY - dPitch * 0.60f * lagK, -0.035f, 0.035f);
    vm.swayRY = clampf(vm.swayRY - dYaw * 0.90f * lagK, -0.06f, 0.06f);
    vm.swayRX = clampf(vm.swayRX - dPitch * 0.80f * lagK, -0.05f, 0.05f);
    spring(vm.swayX, vm.swayXv, 0.0f, 11.0f, dt);
    spring(vm.swayY, vm.swayYv, 0.0f, 11.0f, dt);
    spring(vm.swayRY, vm.swayRYv, 0.0f, 9.0f, dt);
    spring(vm.swayRX, vm.swayRXv, 0.0f, 9.0f, dt);
    }

    // ---- recoil springs
    spring(vm.kickZ, vm.kickZv, 0.0f, wi == W_M4 ? 28.0f : wi==W_DEAGLE ? 21.0f : 22.0f, dt);
    spring(vm.kickRX, vm.kickRXv, 0.0f, wi == W_M4 ? 24.0f : wi==W_DEAGLE ? 19.0f : 20.0f, dt);
    spring(vm.kickRY, vm.kickRYv, 0.0f, 16.0f, dt);
    spring(vm.kickRZ, vm.kickRZv, 0.0f, 16.0f, dt);
    vm.kickZ = clampf(vm.kickZ, -0.02f, 0.07f);
    vm.kickRX = clampf(vm.kickRX, -0.03f, wi==W_DEAGLE ? .125f : .08f);

    // ---- landing impact: player.landDip jumps on touch-down
    if (player.landDip > vm.prevLandDip + 0.02f) vm.landYv -= player.landDip * 7.0f;
    vm.prevLandDip = player.landDip;
    spring(vm.landY, vm.landYv, 0.0f, 13.0f, dt);

    // ---- smoothed, phase-continuous walk bob
    float hspeed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    bool moving = player.onGround && hspeed > 0.6f && player.slideT<=0;
    float ampT = moving ? smoothstepf(.15f,1.0f,hspeed)*clampf(hspeed / 5.3f, 0.0f, 1.5f) : 0.0f;
    spring(vm.bobAmp, vm.bobAmpV, ampT, 7.0f, dt);
    vm.bobPhase = player.bobPhase;   // camera, arms and footsteps share one distance-driven stride
    Vec3 forward(-std::sin(player.yaw), 0, -std::cos(player.yaw));
    Vec3 right(std::cos(player.yaw), 0, -std::sin(player.yaw));
    const float inertia=refined?std::sqrt(clampf(weaponHandling(wi).mass,.65f,1.5f)):1.f;
    spring(vm.moveForward, vm.moveForwardV, clampf(dot(player.vel, forward) / 7.9f, -1.0f, 1.0f), 10.0f/inertia, dt);
    spring(vm.moveSide, vm.moveSideV, clampf(dot(player.vel, right) / 5.3f, -1.0f, 1.0f), 10.0f/inertia, dt);

    // ---- sprint blend
    bool sprintNow = player.sprinting && !mouseDown[0] && fireBufT<=0 && w.burstLeft<=0 && !w.reloading && !aiming && throwTimer <= 0 && meleeTimer <= 0;
    float sprintTarget = sprintNow ? smoothstepf(.6f, 4.5f, hspeed) * (player.onGround ? 1.0f : .25f) : 0.0f;
    if ((vm.dbgFlags & 2) && !w.reloading && !aiming) sprintTarget = 1.0f;     // MW4_VMDBG=sprint: hold the full sprint pose without moving
    spring(vm.sprint, vm.sprintV, sprintTarget, (sprintTarget > vm.sprint ? 9.0f : 14.0f)/std::sqrt(carriedMass), dt);
    vm.sprint = clampf(vm.sprint, -0.05f, 1.05f);
    float sp = sm01(vm.sprint) * (1.0f - adsE) * (1.0f-sm01(vm.reloadBlend));
    float reloadTarget=(w.reloading&&(def.kind==0||def.kind==2)&&wi!=W_KATANA)?1.f:0.f;
    vm.reloadBlend+=(reloadTarget-vm.reloadBlend)*(1-std::exp(-dt*7));

    // ---- wall avoidance: probe along the view direction, pull the gun back / down smoothly
    {
        float target = 0.0f;
        if (!freecam && state == ST_PLAY) {
            float tHit; Vec3 n;
            Vec3 ro = cameraPos(), rd = cameraForward(false);
            if (rayBallistic(ro, rd, geo.reach, tHit, n))
                target = sm01(1.0f - clampf((tHit - 0.30f) / (geo.reach - 0.30f), 0.0f, 1.0f));
        }
        if (vm.dbgFlags & 4) target = 0.85f;      // MW4_VMDBG=wall : preview the pull-back pose
        spring(vm.wall, vm.wallV, target, 13.0f, dt);
        vm.wall = clampf(vm.wall, 0.0f, 1.0f);
    }

    // ---- compose
    Vec3 pos = lerp(tune.hip, tune.ads, adsE);
    float rotX = tune.rotX, rotY = lerpf(tune.rotY, 0.0f, adsE), rotZ = lerpf(tune.rotZ, 0.0f, adsE);

    // A small shoulder arc lets the elbows bring the weapon into the cheek
    // instead of sliding it on a straight rail. It is zero at both endpoints:
    // the existing ADS clock, final sight line and ballistic aim stay intact.
    const float aimArc=16*adsE*adsE*(1-adsE)*(1-adsE)*(1-sm01(vm.reloadBlend));
    pos.y-=.008f*aimArc;pos.z-=.012f*aimArc;
    rotZ+=.025f*aimArc/std::sqrt(carriedMass);

    const bool graphOn=hg::enabled();
    // A stable low ready retains both weapon contacts through the ground slide.
    // (The handling graph owns this pose; this is the legacy path.)
    const float lowSlide=graphOn?0.f:player.slidePose*(1-adsE);
    pos.y-=.045f*lowSlide;pos.z+=.025f*lowSlide;
    rotZ-=.055f*lowSlide*motionStrength;
    // ---- procedural layers (handling_graph.cpp): breathing, footstep bob, inertia, look sway, landing, recoil
    hg::LayerInput li;
    li.time=gameTime;li.ads=adsE;li.strength=motionStrength;li.reload=sm01(vm.reloadBlend);li.sprint=sp;
    li.mass=std::max(.1f,weaponHandling(wi).mass);
    li.stance=graphOn?clampf((1.70f-player.eye)/.58f,0.f,1.f):0.f;li.exertion=graphOn?clampf(1-player.stamina,0.f,1.f):0.f;
    li.bobPhase=vm.bobPhase;li.bobAmp=vm.bobAmp;
    li.moveForward=vm.moveForward;li.moveForwardRate=vm.moveForwardV;li.moveSide=vm.moveSide;
    li.swayX=vm.swayX;li.swayY=vm.swayY;li.swayRX=vm.swayRX;li.swayRY=vm.swayRY;li.landY=vm.landY;li.landRate=vm.landYv;
    li.kickZ=vm.kickZ;li.kickRX=vm.kickRX;li.kickRY=vm.kickRY;li.kickRZ=vm.kickRZ;li.recoilPitch=player.recoilPitch;
    li.refined=refined;li.pivotSway=graphOn;
    const hg::LayerOutput layer=hg::layers(li);
    pos+=layer.pos;rotX+=layer.rot.x;rotY+=layer.rot.y;rotZ+=layer.rot.z;

    // ---- handling graph: LocoState + actions -> per-class pose, inertialized on every change
    const hg::PoseSet& poseSet=hg::poses(wi);
    const bool gunBash=meleeTimer>0&&gunBashWeapon();
    hg::Output carry;
    if(graphOn) {
        const LocoState& loco=player.loco;
        Loco now=loco.state;
        if(state==ST_DEAD||player.health<=0)now=Loco::Down;
        else if(player.mantleT>0)now=Loco::Mantle;
        else if(trav.onLadder>=0)now=Loco::Ladder;
        else if(now!=Loco::Down&&now!=Loco::Swim) {
            if(player.slideT>0)now=Loco::Slide;
            else if(!player.onGround)now=Loco::Air;
            else {
                if(now==Loco::Slide||now==Loco::Air||now==Loco::Mantle||now==Loco::Ladder)now=Loco::Idle;
                if(player.sprinting||(vm.dbgFlags&2))now=player.motion.tacActive?Loco::TacSprint:Loco::Sprint;
                else if(now==Loco::Sprint||now==Loco::TacSprint)now=Loco::Run;
                if(player.crouched&&(now==Loco::Idle||now==Loco::Walk||now==Loco::Run))now=hspeed>.3f?Loco::CrouchWalk:Loco::Crouch;
            }
        }
        hg::Facts f;
        f.loco=now;
        f.action=mouseDown[0]||fireBufT>0||w.burstLeft>0||w.reloading||aiming||throwTimer>0||meleeTimer>0||
                 handling.context.aid>0||handling.context.device>0;
        f.reloading=w.reloading;
        f.bash=gunBash;
        f.locoTime=loco.state==now?loco.stateT:handling.graph.age;
        f.gaitPhase=player.bobPhase;
        f.speed=(vm.dbgFlags&2)?1.f:smoothstepf(.6f,4.5f,hspeed);
        f.climb=player.pos.y;
        f.readyTime=sprintOutDelay(w,wi,handling.graph.state==hg::TAC_SPRINT);
        if(now==Loco::Mantle) {
            f.actionU=clampf(1-player.mantleT/std::max(.01f,player.mantleDur),0.f,1.f);
            f.mantleKind=player.motion.mantleKind;
            // The support hand plants on the real ledge: its lip in camera space.
            Vec3 into(player.mantleTo.x-player.mantleFrom.x,0,player.mantleTo.z-player.mantleFrom.z);
            into=length2(into)>.0001f?normalize(into):forward;
            Vec3 lip=player.mantleFrom+into*.50f;lip.y=player.motion.mantleTop;
            const Vec3 look=cameraForward(false),side=normalize(cross(look,{0,1,0})),up=cross(side,look),to=lip-cameraPos();
            f.ledge={clampf(dot(to,side)-.20f,-.34f,-.10f),clampf(dot(to,up),-.46f,.04f),clampf(-dot(to,look),-.56f,-.30f)};
            f.hasLedge=true;
        } else if(gunBash)f.actionU=clampf(1-meleeTimer/MELEE_TIME,0.f,1.f);
        carry=hg::step(handling.graph,poseSet,f,dt);
        pos+=carry.pose.pos*(1-adsE);
        carry.release*=1-adsE;
    } else {   // ---- legacy sprint carry
    if(classic) {
        pos.x-=.025f*sp;pos.y-=.015f*sp;pos.z+=.055f*sp;
        rotX-=.19f*sp;rotY+=.14f*sp;rotZ-=.28f*sp;
    } else if(wi==W_DEAGLE) { // weighted high ready, clear of the sight line
        pos.x-=.025f*sp;pos.y-=.025f*sp;pos.z+=.055f*sp;
        rotX-=.24f*sp;rotY+=.11f*sp;rotZ-=.22f*sp;
    } else if (geo.pistolHand || wi == W_MP7 || wi==W_KESTREL) {  // compact weapons: compressed ready position
        pos.y -= .020f * sp; pos.x -= .030f * sp; pos.z += .040f * sp;
        rotX -= .12f * sp; rotY += .08f * sp; rotZ -= .30f * sp;
    } else if (wi == W_KATANA) {  // keep the blade angled clear of the centre of the view
        pos.y -= .10f * sp; pos.z += .05f * sp; rotZ -= .20f * sp;
    } else if(wi==W_M134||wi==W_BASTION||wi==W_ATLAS) {
        // Belt-fed guns remain in a low, supported cradle; rolling their mass
        // like a compact rifle pulled the support arm across the receiver.
        pos.x+=.025f*sp;pos.y-=.045f*sp;pos.z+=.065f*sp;
        rotX-=.10f*sp;rotY+=.04f*sp;rotZ-=.17f*sp;
    } else if(wi==W_M24||wi==W_SANDSTORM||wi==W_GARAND||wi==W_KAR98) {
        pos.x-=.028f*sp;pos.y-=.035f*sp;pos.z+=.070f*sp;
        rotX-=.17f*sp;rotY+=.065f*sp;rotZ-=.29f*sp;
    } else if(wi==W_SPAS||wi==W_FRONTIER||wi==W_COACH||wi==W_M320||wi==W_RPG) {
        // Long fore-ends and launch tubes stay forward of the supporting hand.
        pos.x+=.008f*sp;pos.y-=.028f*sp;pos.z+=.072f*sp;
        rotX-=.14f*sp;rotY+=.07f*sp;rotZ-=.25f*sp;
    } else {  // rifles: stock tucked against the shoulder, muzzle lowered across the chest
        pos.y -= .025f * sp; pos.x += .015f * sp; pos.z += .060f * sp;
        rotX -= .16f * sp; rotY += .10f * sp; rotZ -= (wi == W_M134 ? .22f : .42f) * sp;
    }
    }

    // Wall avoidance is applied to the complete fitted gun/hand pose below.
    // Otherwise the reach solver can cancel its deliberate backward movement.
    const float wallPull=vm.wall*(1-.5f*adsE);

    // ---- reload track
    Pose P = restPose(wi);
    bool shellRl = reloadProfile(wi).shell;
    if (w.reloading && (def.kind == 0 || def.kind == 2) && w.rl.phase != RP_NONE)
        P = shellRl ? evalShell(w.rl, wi) : evalTrack(trackFor(wi, w.rl.empty), w.rl, wi);
    if(!w.reloading&&handling.wasReloading) {
        handling.trackReturnAge=.20f;
        for(int c=0;c<NP;c++)handling.trackReturn[c]=handling.track[c];
    }
    if(!w.reloading&&handling.trackReturnAge>0) {
        handling.trackReturnAge=std::max(0.f,handling.trackReturnAge-dt);
        float back=sm01(handling.trackReturnAge/.20f);
        for(int c=0;c<NP;c++)P.v[c]=lerpf(P.v[c],handling.trackReturn[c],back);
    }
    for(int c=0;c<NP;c++)handling.track[c]=P.v[c];
    {   // Present the magwell near the chest, with room for the support elbow.
        float k = sm01(vm.reloadBlend);
        bool compact = (wi == W_DEAGLE || wi==W_MARSHAL||isArsenalHandgun(wi));
        const bool periodClip=wi==W_GARAND||wi==W_KAR98;
        pos.x -= 0.03f * k; pos.y += (periodClip?.04f:compact ? .035f : .055f) * k;
        // The short double-barrel sits high when ready, but its open breech
        // belongs at chest height while inserting shells. Keep that lift out
        // of the reload carry so the support elbow and wrist can stay relaxed.
        if(wi==W_COACH)pos.y-=.20f*k;
        // Bring the clip receiver within arm reach instead of exposing the shoulder cap.
        pos.z += (periodClip?.16f:compact?-.02f:.015f)*k;
        rotX += 0.06f * k;
    }
    pos.x += P.v[GPX]; pos.y += P.v[GPY]; pos.z += P.v[GPZ];
    rotX += P.v[GRX]; rotY += P.v[GRY]; rotZ += P.v[GRZ];
    if(w.reloading&&!shellRl&&w.rl.dur[RP_MAG_IN]>0) {
        // A restrained mechanical settling beat after the existing ammo
        // commitment. The entire assembly moves together, retaining both
        // magazine and grip contacts; this never emits a gameplay event.
        const float seated=reloadPhaseStart(w.rl,RP_MAG_IN)+w.rl.dur[RP_MAG_IN];
        const float age=w.rl.t-seated;
        if(age>0&&age<.14f) {
            const float u=age/.14f,pulse=std::sin(PI*u)*std::sin(PI*u);
            pos.y-=.003f*pulse;pos.z+=.005f*pulse/carriedMass;rotX+=.009f*pulse;
        }
    }

    // ---- equip: rises from below with a roll, tiny overshoot
    float sw = w.switchTimer;
    if (sw > 0.0f) {
        float u = clampf((.42f-sw-(handling.holster?.12f:0.f))/(handling.holster?.30f:.42f),0,1);
        float k = 1.0f - (wi==W_DEAGLE||classic?sm01(u):easeOutBack(u));
        if(graphOn) {
            const hg::Motion& m=poseSet.draw;
            pos+=Vec3(m.x,m.y,m.z)*k;rotX+=m.rx*k;rotY+=m.ry*k;rotZ+=m.rz*k;
        } else {
            pos.y -= k * .42f; pos.x += k * (wi==W_DEAGLE?.065f:.10f);
            rotX += k * (wi==W_DEAGLE?.65f:.80f); rotZ += k * (wi==W_DEAGLE?.22f:.35f); rotY -= k * .20f;
        }
    }
    {   // staging hooks: MW4_VMDBG=inspect:0..1 / throw:0..1 hold those states for screenshots
        static bool dbgInit = false;
        if (!dbgInit) {
            dbgInit = true;
            const char* f = getenv("MW4_VMDBG");
            if (f) {
                const char* q = strstr(f, "inspect:"); if (q) g_dbgInspect = (float)atof(q + 8);
                q = strstr(f, "throw:"); if (q) g_dbgThrow = (float)atof(q + 6);
            }
        }
        if (g_dbgThrow > -1.0f) throwTimer = 0.62f * (1.0f - clampf(g_dbgThrow, 0.0f, 0.999f));
    }
    const bool decoyDevice=pvpEvolutionOn()&&(evoDecoy.launchT>0||(pvpDroneLaunchT<=0&&grenadeType==GT_DECOY));
    const bool droneHeld=pvpOn()&&cooking&&((grenadeType==GT_DRONE&&!evoDogsOn()&&pvpDroneCharges>0)||(grenadeType==GT_DECOY&&evoDecoyCharges()>0));
    const bool droneDeploy=pvpOn()&&(pvpDroneLaunchT>0||evoDecoy.launchT>0);
    const bool dogDeploy=evoDogsOn()&&evoDogs.launchT>0;
    const float deviceDuration=decoyDevice?.58f:PVP_DRONE_LAUNCH_SECONDS;
    const float deviceRemaining=decoyDevice?evoDecoy.launchT:pvpDroneLaunchT;
    if (throwTimer > 0.0f && knifeThrowT <= 0.0f && !droneDeploy && !dogDeploy) {
        float u = clampf(1.0f - throwTimer / 0.62f, 0.0f, 1.0f);
        float k = sm01(u / 0.22f) * (1.0f - sm01((u - 0.55f) / 0.45f));
        pos.y -= k * 0.26f; rotZ += k * 0.5f; rotX += k * 0.15f;
    }
    if(droneHeld||droneDeploy) {
        float u=droneHeld?0:clampf(1-deviceRemaining/deviceDuration,0,1);
        float lower=droneHeld?1:1-sm01((u-.55f)/.45f);
        pos.y-=.23f*lower;pos.x+=.07f*lower;rotZ+=.24f*lower;rotX+=.10f*lower;
    }

    if(dogDeploy){
        const float progress=clampf(1-evoDogs.launchT/.42f,0,1),motion=std::sin(progress*PI);
        pos.y-=.12f*motion;rotZ+=.08f*motion;
    }

    vm.knifeVis = 0.0f;
    if (vm.dbgFlags & (16 | 32)) vm.knifeSlash = (vm.dbgFlags & 32) != 0;
    if (vm.dbgFlags & 16)                                   // frozen stab preview (MW4_VMDBG=knife[:0..1])
        meleeTimer = MELEE_TIME * (1.0f - (vm.dbgMeleeF >= 0.0f ? vm.dbgMeleeF : 0.48f));
    if (vm.dbgFlags & 32)                                   // frozen slash preview (MW4_VMDBG=knife2)
        meleeTimer = MELEE_TIME * (1.0f - (vm.dbgMeleeF >= 0.0f ? vm.dbgMeleeF : 0.58f));
    if (meleeTimer > 0.0f && wi == W_KATANA && meleeStage <= 2) {
        // Katana swings: both hands ride the handle, so everything below moves the whole sword. Each swing = a short wind-up (blade
        // goes back / up), the strike (peak at ~50 % of the swing) and a slow settle back to the ready stance (recovery).
        float u = clampf(1.0f - meleeTimer / std::max(meleeDur, 0.01f), 0.0f, 1.0f);
        float wind = u < 0.30f ? std::sin(clampf(u / 0.30f, 0.0f, 1.0f) * PI) : 0.0f;
        float strike = sm01((u - 0.16f) / 0.34f) * (1.0f - sm01((u - 0.55f) / 0.45f));
        float roll = 0.0f;
        if (meleeStage == 0) {            // diagonal: from the upper right across to the lower left
            pos.x += 0.07f * wind - 0.20f * strike; pos.y += 0.06f * wind - 0.03f * strike; pos.z += 0.04f * wind - 0.14f * strike;
            rotX += 0.30f * wind - 1.45f * strike; rotY += -0.20f * wind + 0.85f * strike; rotZ += -0.50f * wind + 0.90f * strike;
            roll = 1.0f;
        } else if (meleeStage == 1) {     // reverse: from the lower left back up to the right
            pos.x += -0.10f * wind + 0.24f * strike; pos.y += -0.04f * wind + 0.05f * strike; pos.z += 0.04f * wind - 0.12f * strike;
            rotX += -0.30f * wind + 0.35f * strike; rotY += 0.55f * wind - 1.30f * strike; rotZ += 0.45f * wind - 0.95f * strike;
            roll = -1.0f;
        } else {                          // overhead finisher: the blade goes back over the shoulder, then chops straight down
            pos.x += 0.0f; pos.y += 0.10f * wind - 0.16f * strike; pos.z += 0.09f * wind - 0.18f * strike;
            rotX += 0.60f * wind - 1.95f * strike; rotZ += 0.04f * strike;
            roll = 0.5f;
        }
        P.v[HRZ] += roll * 0.30f * strike;                    // wrist roll of the pommel hand (rotation about the handle axis keeps it on the tsuka)
        vm.katanaStrike = strike; vm.katanaRoll = roll;
    } else if (meleeTimer > 0.0f && !gunBash) {
        // commando knife: the equipped gun dips out of the way, the knife hand slashes / stabs
        const bool claw = infectionInfected(pvpLocalId());
        float k = clampf(1.f - meleeTimer / (claw ? std::max(meleeDur,.01f) : MELEE_TIME), 0.f, 1.f);
        if (claw) k = infectionClawPose(k,.56f,pvpm.find(pvpLocalId())?pvpm.find(pvpLocalId())->infection.kind:0);
        // equipped gun lowered off screen while the knife is up
        float drop = sm01(k / 0.16f) * (1.0f - sm01((k - 0.72f) / 0.26f));
        pos.x += drop * 0.36f; pos.y -= drop * 0.68f; pos.z += drop * 0.20f;
        rotZ += drop * 0.55f; rotX += drop * 0.75f; rotY += drop * 0.30f;
        // knife keyframes: hide -> cocked -> strike -> follow-through -> hide
        static const VmPose hide{Vec3(0.52f, -0.80f, -0.38f), 1.25f, -0.55f, -2.30f};
        VmPose cock, strike, follow;
        if (vm.knifeSlash) {     // diagonal slash: raised high right, sweeping down across to the left
            cock   = {Vec3(0.40f, 0.06f, -0.34f), -0.55f, -0.45f, -0.55f};
            strike = {Vec3(-0.14f, -0.26f, -0.48f), 0.30f, 0.15f, -2.05f};
            follow = {Vec3(-0.22f, -0.34f, -0.42f), 0.44f, 0.24f, -2.45f};
        } else {                 // straight stab: cocked at the shoulder, thrust into the centre
            cock   = {Vec3(0.35f, -0.15f, -0.32f), 0.42f, -0.30f, -1.15f};
            strike = {Vec3(0.05f, -0.13f, -0.56f), -0.12f, -0.16f, -1.35f};
            follow = {Vec3(-0.03f, -0.19f, -0.50f), 0.02f, -0.28f, -1.52f};
        }
        VmPose kp;
        if (k < 0.26f)      kp = lerpPose(hide, cock, sm01(k / 0.26f));
        else if (k < 0.42f) kp = cock;                                      // hold the wind-up
        else if (k < 0.56f) kp = lerpPose(cock, strike, sm01((k - 0.42f) / 0.14f));
        else if (k < 0.74f) kp = lerpPose(strike, follow, sm01((k - 0.56f) / 0.18f));
        else                kp = lerpPose(follow, hide, sm01((k - 0.74f) / 0.26f));
        vm.knifeVis = 1.0f;
        vm.knifeM = Mat4::translation(kp.p) * Mat4::rotationX(kp.rx) * Mat4::rotationY(kp.ry) *
                    Mat4::rotationZ(kp.rz) * Mat4::scaling(Vec3(1.0f, 1.0f, 1.0f));

    }

    // ---- throwing knife (ACT_THROWKNIFE): the gun drops away, the blade is raised and cocked while the key is held, whips forward on release.
    // Same commando-knife model / fist as the melee swing; the blade leaves the hand at KNIFE_RELEASE_AT (Game::knifeSpawn).
    if (meleeTimer <= 0.0f && vm.knifeUp > 0.001f) {
        const float up = sm01(vm.knifeUp);
        pos.x += up * 0.36f; pos.y -= up * 0.68f; pos.z += up * 0.20f;
        rotZ += up * 0.55f; rotX += up * 0.75f; rotY += up * 0.30f;
        static const VmPose hide{Vec3(0.52f, -0.80f, -0.38f), 1.25f, -0.55f, -2.30f};
        const VmPose ready{Vec3(0.40f, 0.02f, -0.36f), -0.50f, -0.42f, -0.62f};      // held up beside the head, point forward
        const VmPose back{Vec3(0.47f, 0.12f, -0.27f), -0.78f, -0.52f, -0.28f};       // wind-up: pulled behind the ear
        const VmPose whip{Vec3(0.05f, -0.10f, -0.68f), -0.10f, -0.16f, -1.32f};      // release: arm extended toward the target
        const VmPose through{Vec3(-0.05f, -0.24f, -0.56f), 0.06f, -0.20f, -1.50f};
        VmPose kp;
        bool show = true;
        if (knifeThrowT > 0.0f) {
            const float u = clampf(1.0f - knifeThrowT / KNIFE_THROW_TIME, 0.0f, 1.0f);
            if (u < 0.30f)      kp = lerpPose(ready, back, sm01(u / 0.30f));
            else if (u < 0.50f) kp = lerpPose(back, whip, sm01((u - 0.30f) / 0.20f));
            else if (u < 0.66f) kp = lerpPose(whip, through, sm01((u - 0.50f) / 0.16f));
            else { kp = lerpPose(through, hide, sm01((u - 0.66f) / 0.22f)); show = u < 0.78f; }   // the blade is gone: hand sweeps out of view
        } else {
            kp = lerpPose(hide, ready, up);
            if (knifeAiming) {                                    // a faint tremor builds the longer it is held
                const float hold = clampf(knifeAimT / 0.8f, 0.0f, 1.0f);
                kp.p.y += std::sin(gameTime * 9.0f) * 0.002f * hold; kp.rz += std::sin(gameTime * 7.0f) * 0.010f * hold;
            }
        }
        if (show && up > 0.05f) {
            vm.knifeVis = 1.0f;
            vm.knifeM = Mat4::translation(kp.p) * Mat4::rotationX(kp.rx) * Mat4::rotationY(kp.ry) * Mat4::rotationZ(kp.rz);
        }
    }

    // ---- weapon inspect (I): the gun turns in the hand, nothing else. Any action ends it.
    if (vm.inspectT > 0.0f) {
        bool busy = w.reloading || aiming || player.sprinting || throwTimer > 0.0f || meleeTimer > 0.0f || w.switchTimer > 0.0f ||
                    mouseDown[0] || wpnMenuOpen || state != ST_PLAY;
        if (busy) vm.inspectT = 0.0f;
        else { vm.inspectT += dt; if (vm.inspectT > INSPECT_TIME) vm.inspectT = 0.0f; }
    }
    if (g_dbgInspect > -1.0f) vm.inspectT = std::max(0.001f, g_dbgInspect * INSPECT_TIME);
    vm.handling.inspect = 0.0f;
    if(vm.inspectT>0)vm.inspectPoseT=vm.inspectT;
    float inspectTarget=vm.inspectT>0?1.f:0.f;
    spring(vm.inspectBlend,vm.inspectBlendV,inspectTarget,inspectTarget>0?22.f:30.f,dt);
    if (vm.inspectBlend > .0001f) {
        float u = vm.inspectPoseT / INSPECT_TIME;
        // Hold the last inspection pose while returning to ready. Firing/reload
        // still cancel immediately; the cosmetic turn settles instead of popping.
        float k = sm01(u / 0.16f) * (1.0f - sm01((u - 0.84f) / 0.16f))*
            clampf(vm.inspectBlend,0,1)*(1-adsE);
        vm.handling.inspect = k;
        float turn = std::sin(clampf((u - 0.16f) / 0.68f, 0.0f, 1.0f) * PI * 2.0f);   // slow rotate one way, back, ...
        if(isEvolutionWeapon(wi)) {
            const float yaw[]={.72f,-.68f,.54f,.42f,.35f,.86f};
            const float roll[]={.35f,.46f,.23f,-.34f,-.28f,.48f};int i=wi-W_KESTREL;
            pos.x-=.04f*k;pos.y+=.035f*k;pos.z+=.025f*k;
            rotY+=k*(.18f+yaw[i]*turn);rotX+=k*(wi==W_COACH?.10f:.16f);
            rotZ+=k*(roll[i]+.12f*turn);
        } else if(wi==W_M4) {
            // Present the M4 about its firing wrist, not the origin behind
            // the stock. A wide origin-centered turn swept the whole gun
            // below the viewport instead of showing the receiver and grips.
            const Vec3 pivot=handFrame(0,rightSock(wi).s,rightSock(wi).H,tune.scale).transformPoint({})*tune.scale;
            const Mat4 before=Mat4::rotationX(rotX)*Mat4::rotationY(rotY)*Mat4::rotationZ(rotZ);
            const float flank=std::tanh(turn*1.8f);
            rotY+=k*(.14f+.55f*flank);rotX+=.10f*k;rotZ+=k*(.21f+.14f*flank);
            const Mat4 after=Mat4::rotationX(rotX)*Mat4::rotationY(rotY)*Mat4::rotationZ(rotZ);
            pos+=before.transformDir(pivot)-after.transformDir(pivot)+Vec3(-.03f,.155f,.015f)*k;
        } else if(classic) {
            const float flank=std::tanh(turn*1.8f);
            pos.x-=.045f*k;pos.y+=.018f*k;pos.z+=.025f*k;
            rotY+=k*(.14f+.65f*flank);rotX+=k*(.10f+.035f*std::fabs(flank));
            rotZ+=k*(.21f+.17f*flank);
        } else if(wi==W_DEAGLE) {
            // Broadside pauses expose both brushed flanks and the grip without
            // spinning the pistol or breaking the two-hand grip.
            float flank=std::tanh(turn*2.1f);
            pos.x-=.055f*k;pos.y+=.032f*k;pos.z+=.015f*k;
            rotY+=k*(.02f+.94f*flank);rotX+=k*(.12f+.06f*std::fabs(flank));
            rotZ+=k*(.28f+.18f*flank);
        } else {
            pos.x -= 0.045f * k; pos.y += 0.025f * k; pos.z += 0.04f * k;
            rotY += k * (0.35f + 0.85f * turn);rotX += k * 0.18f;rotZ += k * (0.28f + 0.22f * turn);
        }
    }

    if(gameMode==MODE_EXTRACTION) {
        int local=extractionLocalId();const auto& s=exLife.slots[local];
        bool aid=false;
        if(s.status==XL_ACTIVE&&!ex.result) {
            aid=s.heal>0||(keys['H']&&s.kits>0&&s.health<100)||(keys['F']&&reviveNearIdx()>=0);
            for(const auto& casualty:exLife.slots)
                if(casualty.present&&casualty.status==XL_DOWN&&casualty.reviver==local&&casualty.progress>0)aid=true;
        }
        spring(vm.aidBlend,vm.aidVelocity,aid?1.f:0.f,12,dt);
        pos.y-=.20f*vm.aidBlend;rotX-=.35f*vm.aidBlend;
    } else {
        spring(vm.aidBlend,vm.aidVelocity,clampf(handling.context.aid,0,1),12,dt);
        pos.y-=.20f*vm.aidBlend;rotX-=.35f*vm.aidBlend;
    }
    auto contextBlend=[&](float& value,float target){value+=(clampf(target,0,1)-value)*(1-std::exp(-dt*12));};
    contextBlend(handling.heavyBlend,handling.context.heavy);
    contextBlend(handling.deviceBlend,handling.context.device);
    contextBlend(handling.downedBlend,handling.context.downed);
    pos.y-=.19f*handling.deviceBlend+.09f*handling.downedBlend;
    rotZ+=.12f*handling.downedBlend;rotX-=.14f*handling.deviceBlend;
    pos.z+=.018f*handling.heavyBlend;
    {
        // Carry and sway rotations turn the gun about the firing grip, so the trigger hand stays put.
        const Mat4 base=Mat4::rotationX(rotX)*Mat4::rotationY(rotY)*Mat4::rotationZ(rotZ)*Mat4::scaling(Vec3(tune.scale,tune.scale,tune.scale));
        Mat4 turn;
        if(graphOn) {
            const hg::Quat q=carry.pose.rot;
            const float angle=2*std::acos(clampf(q.w,-1.f,1.f)),s=std::sqrt(std::max(0.f,1-q.w*q.w));
            const Vec3 carried=s>1e-5f?Vec3(q.x,q.y,q.z)*(angle/s):Vec3();
            const Vec3 pivot=base.transformPoint(rightSock(wi).H);
            turn=Mat4::translation(pivot)*hg::toMatrix(hg::fromRotationVector(carried*(1-adsE)+layer.pivot))*Mat4::translation(-pivot);
        }
        vm.model=Mat4::translation(pos)*turn*base;
    }

    // Fit the pair of contact targets, not a stretched sleeve. Sight alignment
    // is untouched in full ADS; its authored contacts already fit human reach.
    // An intentionally holstered gun must be allowed below the viewport. Ease
    // reach fitting back in as the incoming weapon reaches its ready position.
    const float reachFit=(1-smoothstepf(.92f,1.f,adsE))*(1-sm01(w.switchTimer/.30f));
    // Apply it once below, after moving-part contacts and released hand paths
    // have been resolved. Legacy track waypoints are not additional wrists.

    // ---- extras: slide / bolt
    vm.slideBack = 0; vm.boltBack = 0; vm.boltRot = 0;
    bool trackOn = w.reloading && (def.kind == 0 || def.kind == 2);
    vm.pumpBack = 0;
    if(wi==W_FRONTIER) {
        if(trackOn||handling.trackReturnAge>0)vm.boltRot=P.v[B1];
        else if(w.cooldown>0) {
            const float u=clampf(1-w.cooldown/(60.f/std::max(1.f,def.rpm)),0,1);
            vm.boltRot=smoothstepf(.16f,.37f,u)*(1-smoothstepf(.48f,.76f,u));
            if(!vm.pumpSnd1&&u>.30f){vm.pumpSnd1=true;audio.play(SND_BOLT,.45f,0,1.20f);ejectCasing();}
            if(!vm.pumpSnd2&&u>.65f){vm.pumpSnd2=true;audio.play(SND_BOLT,.40f,0,.95f);}
        }
        if(w.cooldown<=0)vm.pumpSnd1=vm.pumpSnd2=false;
    } else if(wi==W_ARSENAL_SP_02) {
        const float interval=60.f/std::max(1.f,def.rpm);
        const float u=w.cooldown>0?clampf(1-w.cooldown/interval,0,1):1;
        vm.boltBack=(std::max(presentationShots,hfx.stats.shotsFired)-(w.cooldown>0?1.f-sm01(u):0.f))*PI/3;
    } else if(isArsenalRevolver(wi)) {
        if(trackOn||handling.trackReturnAge>0){vm.boltBack=P.v[B0];vm.boltRot=P.v[B1];}
        else if(w.cooldown>0)vm.boltBack=std::sin(PI*clampf(1-w.cooldown/(60.f/std::max(1.f,def.rpm)),0,1));
    } else if(wi==W_COACH||wi==W_MARSHAL) {
        if(trackOn||handling.trackReturnAge>0){vm.boltRot=P.v[B1];vm.boltBack=P.v[B0];}
        else if(wi==W_MARSHAL&&w.cooldown>0)vm.boltBack=sm01((1-w.cooldown/(60.f/std::max(1.f,def.rpm)))/.38f);
    } else if(wi==W_KESTREL||wi==W_TRIDENT||wi==W_ATLAS||(isArsenalWeapon(wi)&&!isPumpWeapon(wi)&&!isBoltActionWeapon(wi))) {
        const float travel=handlingSlideTravel(wi);
        if(trackOn)vm.slideBack=P.v[B0]*travel;
        else if(w.mag==0&&!infectionShapeHuman(pvpLocalId()))vm.slideBack=travel;
        else if(w.cooldown>0) {
            const float interval=60.f/std::max(1.f,def.rpm);
            const float shotCooldown=weaponShotSpan(wi,w.burstLeft,interval);
            vm.slideBack=travel*std::sin(PI*clampf((shotCooldown-w.cooldown)/.055f,0,1));
        }
    } else if (isSignatureWeapon(wi) || wi==W_GARAND || wi==W_THOMPSON || wi==W_MP40) {
        if(trackOn) { vm.slideBack=P.v[B0]*.075f; vm.boltRot=P.v[B1]; }
        else if(w.mag==0&&!infectionShapeHuman(pvpLocalId())) vm.slideBack=.075f;
        else if(w.cooldown>0) {
            float since=60.0f/def.rpm-w.cooldown;
            vm.slideBack=.075f*std::sin(PI*clampf(since/.065f,0,1));
        }
    } else if (wi == W_M4) {
        if (trackOn) vm.slideBack = P.v[B0] * .066f;
        else if (w.mag == 0&&!infectionShapeHuman(pvpLocalId())) vm.slideBack = .066f;
        else if (w.cooldown > 0.0f) {
            float sinceShot = 60.0f / def.rpm - w.cooldown;
            vm.slideBack = .066f * std::sin(PI * clampf(sinceShot / .045f, 0.0f, 1.0f));
        }
    } else if(classic) {
        if(trackOn)vm.slideBack=P.v[B0]*geo.slideTravel;
        else if(w.cooldown>0) {
            const float since=60.f/std::max(1.f,def.rpm*upgRpmMul(wi))-w.cooldown;
            vm.slideBack=geo.slideTravel*classicAkBoltCycle(since);
        } else if(handling.trackReturnAge>0)vm.slideBack=P.v[B0]*geo.slideTravel;
    } else if(wi==W_DEAGLE) {
        if(trackOn)vm.slideBack=P.v[B0]*geo.slideTravel;
        else if(w.mag==0&&!infectionShapeHuman(pvpLocalId()))vm.slideBack=geo.slideTravel;
        else if(w.cooldown>0) {
            // A committed reload can be interrupted before the thumb release.
            // An actual shot owns the action even while the hand eases home.
            const float since=60.f/std::max(1.f,def.rpm*upgRpmMul(wi))-w.cooldown;
            vm.slideBack=geo.slideTravel*sm01(since/.022f)*(1-sm01((since-.022f)/.078f));
        } else if(handling.trackReturnAge>0)vm.slideBack=P.v[B0]*geo.slideTravel;
    } else if (geo.slideTravel > 0.0f) {
        if (trackOn) vm.slideBack = P.v[B0] * geo.slideTravel;
        else if (w.mag == 0&&!infectionShapeHuman(pvpLocalId())) vm.slideBack = geo.slideTravel;
        else vm.slideBack = clampf(vmKick * 0.06f, 0.0f, geo.slideTravel + 0.004f);
    } else if (isPumpWeapon(wi)) {
        if (trackOn) vm.pumpBack = P.v[B0];
        else if (w.cooldown > 0.0f && !w.reloading) {          // pump rack after every shot: back, eject the shell, forward
            float total = 60.0f / std::max(def.rpm, 1.0f);
            float u = clampf(1.0f - w.cooldown / total, 0.0f, 1.0f);
            vm.pumpBack = smoothstepf(0.12f, 0.32f, u) * (1.0f - smoothstepf(0.40f, 0.62f, u));
            if (!vm.pumpSnd1 && u > 0.24f) { vm.pumpSnd1 = true; pumpChunkSnd(audio, false); ejectCasing(); }
            if (!vm.pumpSnd2 && u > 0.52f) { vm.pumpSnd2 = true; pumpChunkSnd(audio, true); }
        }
        if (w.cooldown <= 0.0f) { vm.pumpSnd1 = vm.pumpSnd2 = false; }
        if (!trackOn) P.v[HPZ] += vm.pumpBack * 0.14f;          // the left hand rides the fore-end
    } else if ((wi == W_M320 || wi == W_RPG)) {
        if (trackOn) vm.boltRot = P.v[B1];
    } else if (isBoltActionWeapon(wi)) {
        if (trackOn) { vm.boltBack = P.v[B0]; vm.boltRot = P.v[B1]; }
        else if (w.cooldown > 0.0f) {
            float total = 60.0f / std::max(def.rpm, 1.0f);
            float u = clampf(1.0f - w.cooldown / total, 0.0f, 1.0f);
            vm.boltRot = smoothstepf(0.10f, 0.22f, u) * (1.0f - smoothstepf(0.64f, 0.78f, u));
            vm.boltBack = smoothstepf(0.22f, 0.40f, u) * (1.0f - smoothstepf(0.46f, 0.64f, u));
            if (!vm.pumpSnd1 && u > 0.30f) { vm.pumpSnd1 = true; audio.play(SND_BOLT, 0.50f, 0.0f, 1.0f); ejectCasing(); }     // B23: the case leaves when the bolt is drawn back
            if (!vm.pumpSnd2 && u > 0.60f) { vm.pumpSnd2 = true; audio.play(SND_BOLT, 0.45f, 0.0f, 0.85f); }                // ... and the bolt closes
        }
        if (w.cooldown <= 0.0f) { vm.pumpSnd1 = vm.pumpSnd2 = false; }
    }

    // ---- hands: articulated gloves on per-weapon sockets, forearms from two-bone IK (elbows are always off screen)
    vm.drawHand = geo.leftHand; vm.drawHandR = (wi == W_KATANA);      // (flags only: the draw uses vm.handling.hands[])
    {
        const RightSock& rs = rightSock(wi);
        Vec3 hp(P.v[HPX], P.v[HPY], P.v[HPZ]), hrot(P.v[HRX], P.v[HRY], P.v[HRZ]);
        // right (shooting) hand rides the gun: wrist from the grip point, fingers wrap the grip, index on the frame until the shot
        bool trigNow = (mouseDown[0] && !w.reloading) || w.cooldown > 0.0f || adsE > 0.6f;
        { static const bool ft = getenv("MW4_VMTRIG") != nullptr; if (ft) trigNow = true; }     // debug: hold the trigger finger on the trigger
        vm.handling.trigger += ((trigNow ? 1.0f : 0.0f) - vm.handling.trigger) * (1.0f - std::exp(-dt * 16.0f));
        HandDraw& R = vm.handling.hands[0];
        R.on = true;
        HandSock rsk=rs.s;
        // sniper: while the bolt cycles the right hand leaves the grip, grabs the bolt knob and rides it back and forward
        Vec3 ringR = rs.H; float boltEase = 0.0f;
        if(wi==W_FRONTIER) {
            // The firing fingers remain inside the loop while the left hand
            // carries the rifle. Fingers ride the full lever arc while the
            // palm rolls inside the loop instead of bending sideways by60deg.
            const Mat4 lever=handlingActionTransform(wi,0,0,vm.boltRot,0);
            ringR=lever.transformPoint(rs.H);rsk.a=lever.transformDir(rs.s.a);rsk.n0=lever.transformDir(rs.s.n0);
            rsk.tilt+=.75f*clampf(vm.boltRot,0.f,1.f);
            vm.handling.bolt=0;
        } else if (isBoltActionWeapon(wi)) {
            bool eng = vm.boltRot > 0.02f || vm.boltBack > 0.02f;
            if(isArsenalBoltAction(wi)&&trackOn) {
                const auto& r=w.rl;const float u=(r.t-reloadPhaseStart(r,r.phase))/std::max(.001f,r.dur[r.phase]);
                eng=eng&&(r.phase==RP_CHARGE||(r.phase==RP_MAG_OUT&&u<.5f));
            }
            vm.handling.bolt += ((eng ? 1.0f : 0.0f) - vm.handling.bolt) * (1.0f - std::exp(-dt * 14.0f));
            boltEase = sm01(vm.handling.bolt);
            if (boltEase > 0.001f) {
                Mat4 Bm=handlingActionTransform(wi,0,vm.boltBack,vm.boltRot,0);
                Vec3 knob=handlingBoltPoint(wi,vm.boltBack,vm.boltRot);
                Vec3 stem=Bm.transformDir(normalize(wi==W_KAR98?Vec3(.060f,-.046f,0):Vec3(.082f,-.040f,.020f)));
                ringR = lerp(rs.H, knob, boltEase);
                rsk.a = normalize(lerp(rs.s.a, stem, boltEase));
                // Approach the M24 knob from its outer side so the cuff runs
                // beside the cheek stock instead of crossing through it.
                const Vec3 palmHint=wi==W_M24?Vec3(.2f,.9f,.55f):Vec3(.2f,.9f,-.1f);
                rsk.n0 = normalize(lerp(rs.s.n0, normalize(palmHint), boltEase));
                // Let the palm enter the knob diagonally while the firing
                // fingers remain on the measured moving bolt contact.
                rsk.tilt+=.25f*boltEase;
            }
        } else vm.handling.bolt = 0.0f;
        R.glove = vm.model * handFrame(0,rsk,ringR,tune.scale);
        R.contact=boltEase>.5f||(wi==W_FRONTIER&&vm.boltRot>.02f)?WHC_ACTION:WHC_WEAPON;
        if (wi == W_KATANA) R.pose = handPreset(HP_KATANA);
        else R.pose=handLerp(weaponHandling(wi).primaryPose,weaponHandling(wi).triggerPose,clampf(vm.handling.trigger,0,1));
        if (boltEase > 0.001f) R.pose = handLerp(R.pose, handPreset(HP_BOLT), boltEase);
        // left (support) hand: socket at the rest grip, reload tracks move / rotate it about the grip point
        HandDraw& L = vm.handling.hands[1];
        L.on = geo.leftHand;
        if (L.on) {
            const HandSock& ls=leftSock(wi);
            Mat4 Rd=handMat({},hrot)*rigidInv(handMat({},geo.restR));
            L.glove=vm.model*Mat4::translation(hp)*Rd*handFrame(1,ls,{},tune.scale);
            L.pose=leftFingerPose(wi,w,trackOn,0);L.contact=trackOn?WHC_FREE:WHC_WEAPON;
            Mat4 held=vm.model*handFrame(1,handlingSupportSocket(wi,foregrip),handlingSupportPoint(wi,foregrip),tune.scale);
            if(!trackOn&&handling.trackReturnAge<=0) {
                // The pump is an actual moving socket, not a second animation.
                if(isPumpWeapon(wi)&&!foregrip)held=vm.model*Mat4::translation({0,0,vm.pumpBack*.14f})*handFrame(1,ls,geo.gripL,tune.scale);
                L.glove=held;L.pose=foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose;
            } else if(trackOn&&w.rl.phase==RP_MAG_OUT) {
                float phase=clampf((w.rl.t-reloadPhaseStart(w.rl,RP_MAG_OUT))/std::max(.001f,w.rl.dur[RP_MAG_OUT]),0,1);
                L.glove=handlingRigidBlend(held,L.glove,sm01(phase/.42f));
            } else if(trackOn&&w.rl.phase==RP_RETURN) {
                float phase=clampf((w.rl.t-reloadPhaseStart(w.rl,RP_RETURN))/std::max(.001f,w.rl.dur[RP_RETURN]),0,1);
                L.glove=handlingRigidBlend(L.glove,held,sm01(phase));
            }
            if(handling.trackReturnAge>0) {
                float back=sm01(1-handling.trackReturnAge/.20f);
                L.glove=handlingRigidBlend(vm.model*handling.returnFrom,held,back);L.contact=WHC_FREE;
                L.pose=handLerp(handling.returnPose,foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose,back);
            }
        }
    }
    // ---- commando knife: the same articulated right hand grips the knife handle
    vm.handling.knifeHand.on = vm.knifeVis > 0.0f;
    if (vm.handling.knifeHand.on) {
        HandSock ks = {Vec3(0, 0, -1), normalize(Vec3(0.74f, 0.62f, 0.0f)), 0.0f, 0.0f, 1.0f, HP_KATANA};
        vm.handling.knifeHand.glove = vm.knifeM * handFrame(0, ks, Vec3(0.0f, 0.002f, 0.052f));
        vm.handling.knifeHand.pose = handPreset(HP_KATANA);
        vm.handling.hands[0].on = false;                      // the gun (and its hands) is lowered out of view while the knife is up
    }

    // ---- grenade throw: the gun hand leaves the gun, takes the grenade (pin pulled), winds back, throws and opens
    vm.handling.grenadeOn = false; vm.handling.throwHand.on = false; vm.handling.throwHandL.on = false; vm.handling.pinOn = false;
    if (throwTimer > 0.0f && knifeThrowT <= 0.0f && !droneDeploy && !dogDeploy) {
        float u = clampf(1.0f - throwTimer / 0.62f, 0.0f, 1.0f);
        struct K { float u; Vec3 p; };
        static const K ks[] = {{0.0f, Vec3(0.32f, -0.42f, -0.34f)}, {0.20f, Vec3(0.20f, -0.17f, -0.45f)}, {0.50f, Vec3(0.30f, -0.10f, -0.28f)},
                               {0.66f, Vec3(0.08f, -0.06f, -0.75f)}, {1.0f, Vec3(0.14f, -0.30f, -0.60f)}};
        Vec3 ring = ks[4].p;
        for (int i = 0; i < 4; i++) if (u <= ks[i + 1].u) { ring = lerp(ks[i].p, ks[i + 1].p, sm01((u - ks[i].u) / (ks[i + 1].u - ks[i].u))); break; }
        HandSock hs = {Vec3(0, 1, 0), Vec3(-1, 0, 0), 0.0f, -0.45f + 0.9f * sm01((u - 0.5f) / 0.2f), 1.0f, HP_GRENADE};
        vm.handling.throwHand.on = true;
        vm.handling.throwHand.glove = handFrame(0, hs, ring);
        float rel = sm01((u - 0.62f) / 0.10f);
        vm.handling.throwHand.pose = handLerp(handPreset(HP_GRENADE), handPreset(HP_OPEN), rel);
        vm.handling.grenadeOn = u < 0.66f;
        vm.handling.grenade = Mat4::translation(ring + Vec3(-0.004f, 0.004f, 0.0f));
        vm.handling.hands[0].on = false; vm.handling.hands[1].on = false;
        // pin pull: the other hand reaches the pin, pinches it and pulls it away before the wind-up
        vm.handling.throwHandL.on = u < 0.62f; vm.handling.pinOn = false;
        if (vm.handling.throwHandL.on) {
            Vec3 pinP = ks[1].p + Vec3(-0.040f, 0.050f, 0.0f);
            Vec3 from = pinP + Vec3(-0.34f, -0.30f, 0.14f), away = pinP + Vec3(-0.20f, 0.00f, 0.16f);
            Vec3 lp = u < 0.20f ? lerp(from, pinP, sm01(u / 0.20f)) : (u < 0.40f ? lerp(pinP, away, sm01((u - 0.20f) / 0.20f)) : lerp(away, away + Vec3(-0.10f, -0.40f, 0.10f), sm01((u - 0.40f) / 0.22f)));
            HandSock ls = {Vec3(0, 1, 0), Vec3(1, 0, 0), 0.25f, 0.0f, 1.0f, HP_PINCH};
            vm.handling.throwHandL.glove = handFrame(1, ls, lp);
            vm.handling.throwHandL.pose = handLerp(handPreset(HP_OPEN), handPreset(HP_PINCH), sm01((u - 0.10f) / 0.10f));
            if (u > 0.42f) vm.handling.throwHandL.pose = handLerp(handPreset(HP_PINCH), handPreset(HP_OPEN), sm01((u - 0.42f) / 0.08f));
            if (u > 0.18f && u < 0.46f) { vm.handling.pinOn = true; vm.handling.pin = Mat4::translation(lp + Vec3(0.012f, 0.0f, 0.0f)); }
        }
    }
    // Recon device: an open supporting palm lifts and releases the quadcopter.
    // It never borrows the frag's pin or clenched throwing hand.
    vm.handling.droneOn=false;
    if(droneHeld||droneDeploy) {
        float age=droneHeld?0:(deviceDuration-deviceRemaining)*(PVP_DRONE_LAUNCH_SECONDS/deviceDuration);
        float lift=sm01(age/.34f),withdraw=sm01((age-.36f)/.44f);
        Vec3 palm=lerp(Vec3(-.18f,-.24f,-.47f),Vec3(-.10f,-.13f,-.68f),lift);
        palm+=Vec3(-.14f,-.40f,.18f)*withdraw;
        if(droneHeld)palm.y+=std::sin(gameTime*4.f)*.002f;
        HandSock support={Vec3(-1,0,0),Vec3(0,1,0),0,.08f,1.0f,HP_CUP};
        vm.handling.throwHandL.on=true;vm.handling.throwHandL.glove=handFrame(1,support,palm);
        vm.handling.throwHandL.pose=handLerp(handPreset(HP_CUP),handPreset(HP_OPEN),sm01((age-.12f)/.20f));
        vm.handling.hands[1].on=false;vm.handling.throwHand.on=false;vm.handling.grenadeOn=vm.handling.pinOn=false;
        vm.handling.droneOn=droneHeld||age<.30f;
        vm.handling.drone=Mat4::translation(palm+Vec3(0,decoyDevice?.036f:.066f,-.035f))*Mat4::rotationX(decoyDevice?-.12f:-.04f)*Mat4::scaling(Vec3(.64f));
    }
    // Tracker command: sweep the support palm forward, then return to the grip.
    // This gesture has no grenade, pin pull or airborne quadcopter.
    if(dogDeploy){
        const float u=clampf(1-evoDogs.launchT/.42f,0,1),send=sm01(u/.40f),back=sm01((u-.5f)/.5f);
        const Vec3 palm=lerp(Vec3(-.18f,-.28f,-.40f),Vec3(-.12f,-.13f,-.64f),send)+Vec3(-.12f,-.24f,.20f)*back;
        HandSock command={Vec3(-1,0,0),Vec3(0,1,0),0,.08f,1.f,HP_OPEN};
        vm.handling.throwHandL.on=true;vm.handling.throwHandL.glove=handFrame(1,command,palm);vm.handling.throwHandL.pose=handPreset(HP_OPEN);
        vm.handling.hands[1].on=false;vm.handling.throwHand.on=false;vm.handling.grenadeOn=vm.handling.pinOn=vm.handling.droneOn=false;
    }
    {   // (kept for the headless tests: grip-point frames of the two hands, rigid with the gun / the reload tracks)
        Vec3 hp(P.v[HPX], P.v[HPY], P.v[HPZ]), hrot(P.v[HRX], P.v[HRY], P.v[HRZ]);
        vm.handM = vm.model * Mat4::translation(hp) * handMat(Vec3(0, 0, 0), hrot);
        vm.handMR = vm.model * Mat4::translation(rightSock(wi).H);
        vm.sleeveM = vm.handling.hands[1].sleeve; vm.sleeveMR = vm.handling.hands[0].sleeve;
    }
    if (meleeTimer <= 0.0f) vm.katanaStrike = 0.0f;

    // ---- magazine
    vm.drawMag = false; vm.drawRounds = false;
    if (geo.hasMag) {
        int mode = magMode(wi, w);
        Mat4 seatG = Mat4::translation(geo.seat) * Mat4::rotationX(geo.seatTilt);
        Mat4 Hgrab = handMat(geo.grabP, geo.grabR);
        Mat4 L = geo.roundsMag ? Mat4() : rigidInv(Hgrab) * seatG;
        Vec3 hp(P.v[HPX], P.v[HPY], P.v[HPZ]), hrot(P.v[HRX], P.v[HRY], P.v[HRZ]);
        if (mode == MM_SEATED) { vm.magM = vm.model * seatG; vm.drawMag = true; }
        else if (mode == MM_HAND) { vm.magM = vm.model * handMat(hp, hrot) * L; vm.drawMag = true; }
        vm.drawRounds = vm.drawMag && geo.roundsMag;
    }

    handling.loaderOn=false;
    if(isArsenalRevolver(wi)) {
        const float u=w.cooldown>0?clampf(1-w.cooldown/(60.f/std::max(1.f,def.rpm)),0,1):1;
        const float spin=(std::max(presentationShots,hfx.stats.shotsFired)-(w.cooldown>0?1.f-smoothstepf(.10f,.38f,u):0.f))*PI/3;
        vm.magM=vm.model*handlingCylinderTransform(wi,vm.boltRot,spin);vm.drawMag=true;
        handling.crane=vm.model*handlingCylinderTransform(wi,vm.boltRot,0);
        const float phaseU=(w.rl.t-reloadPhaseStart(w.rl,w.rl.phase))/std::max(.001f,w.rl.dur[w.rl.phase]);
        handling.loaderOn=trackOn&&((w.rl.phase==RP_MAG_SWAP&&phaseU>=reloadProfile(wi).grabAt)||w.rl.phase==RP_MAG_IN||(w.rl.phase==RP_CHARGE&&phaseU<.32f));
        handling.loader=vm.model*handMat({P.v[HPX],P.v[HPY],P.v[HPZ]},{P.v[HRX],P.v[HRY],P.v[HRZ]});
        if(handling.loaderOn){auto& left=handling.hands[1];left.glove=handlingMagazineHand(wi,handling.loader,tune.scale);left.pose=weaponHandling(wi).magazinePose;left.contact=WHC_ACTION;}
    }

    // Transfer ownership at the existing magazine event. A held prop and its
    // glove share this exact frame, including the real magazine dimensions.
    if(geo.hasMag&&trackOn&&handling.hands[1].on&&!isArsenalRevolver(wi)) {
        int mode=magMode(wi,w);auto& left=handling.hands[1];
        Mat4 seat=Mat4::translation(geo.seat)*Mat4::rotationX(geo.seatTilt);
        Mat4 link=geo.roundsMag?Mat4():rigidInv(handMat(geo.grabP,geo.grabR))*seat;
        Mat4 carried=vm.model*handMat({P.v[HPX],P.v[HPY],P.v[HPZ]},{P.v[HRX],P.v[HRY],P.v[HRZ]})*link;
        auto coverGrip=[&](float open) {
            const Mat4 cover=Mat4::translation({0,.062f,-.47f})*Mat4::rotationX(open*1.25f);
            // Hold the real left edge. The fingers roll around that edge as
            // the lid opens, rather than locking the palm to its full angle.
            HandSock socket={{1,0,0},{0,-1,0},.10f-.85f*open,.40f,1,HP_PINCH};
            socket.radius=.010f;
            return vm.model*cover*handFrame(1,socket,{-.045f,.023f,-.09f},tune.scale);
        };
        // Retain the grasp frame while the old magazine is released and the
        // new one is taken. Visibility changes must not teleport the wrist.
        if(w.rl.phase==RP_MAG_SWAP&&mode!=MM_HAND) {
            left.glove=handlingMagazineHand(wi,carried,tune.scale);left.pose=handPreset(HP_OPEN);
        }
        if(mode==MM_HAND) {
            left.glove=handlingMagazineHand(wi,vm.magM,tune.scale);left.contact=WHC_MAGAZINE;
            left.pose=weaponHandling(wi).magazinePose;
            if(w.rl.phase==RP_MAG_IN) {
                float u=(w.rl.t-reloadPhaseStart(w.rl,RP_MAG_IN))/std::max(.001f,w.rl.dur[RP_MAG_IN]);
                left.pose=handLerp(left.pose,handPreset(HP_OPEN),sm01((u-.88f)/.12f));
            }
        } else if(wi==W_SPAS&&w.rl.phase==RP_MAG_OUT) {
            // Finish the approach in the same shell-pinching frame used by
            // the first loading cycle; switching frames at the port jumped
            // the wrist seven centimetres despite a continuous gun track.
            const float u=(w.rl.t-reloadPhaseStart(w.rl,RP_MAG_OUT))/std::max(.001f,w.rl.dur[RP_MAG_OUT]);
            const Mat4 port=handlingMagazineHand(wi,vm.model*handMat({.01f,-.10f,-.42f},{-1.2f,0,0}),tune.scale);
            const Mat4 held=vm.model*handFrame(1,handlingSupportSocket(wi,foregrip),handlingSupportPoint(wi,foregrip),tune.scale);
            left.glove=handlingRigidBlend(held,port,sm01(u));
            left.pose=handLerp(foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose,handPreset(HP_OPEN),sm01(u));
            left.contact=WHC_FREE;
        } else if(isSingleLoadLauncher(wi)&&(w.rl.phase==RP_MAG_OUT||w.rl.phase==RP_CHARGE||w.rl.phase==RP_RETURN)) {
            // Travel straight between the front grip and the round. The free
            // track frame pointed the palm away from the arm, which folded the
            // wrist and threw the elbow across the body on the way to the pouch.
            const bool out=w.rl.phase==RP_MAG_OUT;
            // The way back lasts until the launcher is level again.
            const float from=reloadPhaseStart(w.rl,out?RP_MAG_OUT:RP_CHARGE),span=out?w.rl.dur[RP_MAG_OUT]:w.rl.total-from;
            const float u=clampf((w.rl.t-from)/std::max(.001f,span),0,1),hold=out?1-sm01(u):sm01(u);
            const Mat4 held=vm.model*handFrame(1,handlingSupportSocket(wi,foregrip),handlingSupportPoint(wi,foregrip),tune.scale);
            left.glove=handlingRigidBlend(handlingMagazineHand(wi,carried,tune.scale),held,hold);
            left.pose=handLerp(handPreset(HP_OPEN),foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose,hold);
            left.contact=hold>.999f?WHC_WEAPON:WHC_FREE;
        } else if(wi==W_KAR98&&w.rl.phase==RP_MAG_OUT) {
            // Roll the supporting palm around its fixed stock contact while
            // the right hand opens the bolt. A transverse palm here forced
            // the wrist sideways as the receiver was raised.
            const float u=(w.rl.t-reloadPhaseStart(w.rl,RP_MAG_OUT))/std::max(.001f,w.rl.dur[RP_MAG_OUT]);
            auto socket=handlingSupportSocket(wi,foregrip);socket.tilt+=.35f*sm01(u/.45f);
            left.glove=vm.model*handFrame(1,socket,handlingSupportPoint(wi,foregrip),tune.scale);
            left.pose=foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose;left.contact=WHC_WEAPON;
        } else if(wi==W_BASTION&&w.rl.phase==RP_MAG_IN) {
            const float u=(w.rl.t-reloadPhaseStart(w.rl,RP_MAG_IN))/std::max(.001f,w.rl.dur[RP_MAG_IN]);
            const float reach=sm01((u-.88f)/.12f);
            const Mat4 magazineGrip=handlingMagazineHand(wi,vm.model*seat,tune.scale);
            left.glove=handlingRigidBlend(magazineGrip,coverGrip(vm.boltRot),reach);
            left.pose=handLerp(weaponHandling(wi).magazinePose,handPreset(HP_PINCH),reach);
            left.contact=reach>.999f?WHC_WEAPON:WHC_FREE;
        } else if(wi==W_BASTION&&w.rl.phase==RP_MAG_OUT) {
            const float u=(w.rl.t-reloadPhaseStart(w.rl,RP_MAG_OUT))/std::max(.001f,w.rl.dur[RP_MAG_OUT]);
            const Mat4 lid=coverGrip(vm.boltRot);
            if(u<.22f) {
                const float reach=sm01(u/.22f);
                const Mat4 held=vm.model*handFrame(1,handlingSupportSocket(wi,foregrip),handlingSupportPoint(wi,foregrip),tune.scale);
                left.glove=handlingRigidBlend(held,lid,reach);
                left.pose=handLerp(foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose,handPreset(HP_PINCH),reach);
                left.contact=WHC_FREE;
            } else {
                const float release=sm01((u-.42f)/(GRAB_U-.42f));
                left.glove=handlingRigidBlend(lid,handlingMagazineHand(wi,vm.model*seat,tune.scale),release);
                left.pose=handLerp(handPreset(HP_PINCH),weaponHandling(wi).magazinePose,release);
                left.contact=release<.001f?WHC_WEAPON:WHC_FREE;
            }
        } else if(w.rl.phase==RP_MAG_OUT&&!geo.roundsMag) {
            float u=(w.rl.t-reloadPhaseStart(w.rl,RP_MAG_OUT))/std::max(.001f,w.rl.dur[RP_MAG_OUT]);
            const float contact=sm01(u/GRAB_U);
            const Mat4 held=vm.model*handFrame(1,handlingSupportSocket(wi,foregrip),handlingSupportPoint(wi,foregrip),tune.scale);
            left.glove=handlingRigidBlend(held,handlingMagazineHand(wi,vm.model*seat,tune.scale),contact);
            left.pose=handLerp(foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose,weaponHandling(wi).magazinePose,contact);
            left.contact=WHC_FREE;
        } else if(wi==W_SPAS&&(w.rl.phase==RP_CHARGE||(w.rl.phase==RP_RETURN&&w.rl.dur[RP_CHARGE]<=0))) {
            const float u=(w.rl.t-reloadPhaseStart(w.rl,w.rl.phase))/std::max(.001f,w.rl.dur[w.rl.phase]);
            const float back=sm01(u/(w.rl.phase==RP_CHARGE?.35f:1.f));
            const Mat4 port=handlingMagazineHand(wi,vm.model*handMat({.01f,-.10f,-.42f},{-1.2f,0,0}),tune.scale);
            const Vec3 grip=handlingSupportPoint(wi,foregrip)+Vec3(0,0,vm.pumpBack*.14f);
            const Mat4 held=vm.model*handFrame(1,handlingSupportSocket(wi,foregrip),grip,tune.scale);
            left.glove=handlingRigidBlend(port,held,back);
            left.pose=handLerp(handPreset(HP_OPEN),foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose,back);
            left.contact=back>.999f?WHC_WEAPON:WHC_FREE;
        } else if(w.rl.phase==RP_CHARGE&&(wi==W_M320||wi==W_RPG||wi==W_KAR98)) {
            // Release the loaded round before reaching for the closing
            // barrel. Switching straight to the old free-hand frame twisted
            // the wrist at the charge boundary even with a stable elbow.
            const float u=(w.rl.t-reloadPhaseStart(w.rl,RP_CHARGE))/std::max(.001f,w.rl.dur[RP_CHARGE]);
            ReloadState seatedState=w.rl;seatedState.t=reloadPhaseStart(w.rl,RP_CHARGE);
            const Pose seatedPose=evalTrack(trackFor(wi,w.rl.empty),seatedState,wi);
            const Mat4 loaded=handlingMagazineHand(wi,vm.model*handMat({seatedPose.v[HPX],seatedPose.v[HPY],seatedPose.v[HPZ]},{seatedPose.v[HRX],seatedPose.v[HRY],seatedPose.v[HRZ]}),tune.scale);
            if(wi==W_KAR98) {
                auto socket=handlingSupportSocket(wi,foregrip);socket.tilt+=.35f*(1-sm01(u/.85f));
                const Mat4 held=vm.model*handFrame(1,socket,handlingSupportPoint(wi,foregrip),tune.scale);
                left.glove=handlingRigidBlend(loaded,held,sm01(u/.35f));
                left.pose=handLerp(handPreset(HP_OPEN),foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose,sm01(u/.35f));
                left.contact=u>=.35f?WHC_WEAPON:WHC_FREE;
            } else left.glove=handlingRigidBlend(loaded,left.glove,sm01(u/.45f));
        } else if(w.rl.phase==RP_CHARGE&&!geo.roundsMag) {
            float u=(w.rl.t-reloadPhaseStart(w.rl,RP_CHARGE))/std::max(.001f,w.rl.dur[RP_CHARGE]);
            const auto action=handlingChargeGrip(wi,vm.slideBack);
            const Mat4 magazineGrip=handlingMagazineHand(wi,vm.model*seat,tune.scale);
            if(action.on) {
                // Leave the seated magazine directly for the receiver catch.
                // A second free-wrist rack waypoint adds sideways wrist bend
                // between two otherwise reachable, physically fixed contacts.
                const float contact=sm01((u-(wi==W_BASTION?.20f:0.f))/(action.grasp-(wi==W_BASTION?.20f:0.f)));
                const Mat4 grip=vm.model*handFrame(1,action.socket,action.point,tune.scale);
                left.glove=handlingRigidBlend(wi==W_BASTION?coverGrip(vm.boltRot):magazineGrip,grip,contact);
                left.pose=handLerp(wi==W_BASTION?handPreset(HP_PINCH):weaponHandling(wi).magazinePose,action.fingers,contact);
                if(contact>.999f)left.contact=WHC_ACTION;
                else if(wi==W_BASTION&&u<=.20f)left.contact=WHC_WEAPON;
            } else {
                left.glove=handlingRigidBlend(magazineGrip,left.glove,sm01(u/.34f));
            }
        } else if(w.rl.phase==RP_RETURN&&w.rl.dur[RP_CHARGE]<=0&&!geo.roundsMag) {
            float u=(w.rl.t-reloadPhaseStart(w.rl,RP_RETURN))/std::max(.001f,w.rl.dur[RP_RETURN]);
            Mat4 held=vm.model*handFrame(1,handlingSupportSocket(wi,foregrip),handlingSupportPoint(wi,foregrip),tune.scale);
            left.glove=handlingRigidBlend(handlingMagazineHand(wi,vm.model*seat,tune.scale),held,sm01(u));
        }
        if(wi==W_GARAND&&w.rl.phase==RP_MAG_SWAP) {
            // Release the open action before grasping a clip. The free palm
            // and clip grip have different bases even at the same track point.
            const float u=(w.rl.t-reloadPhaseStart(w.rl,RP_MAG_SWAP))/std::max(.001f,w.rl.dur[RP_MAG_SWAP]);
            ReloadState releasedState=w.rl;releasedState.t=reloadPhaseStart(w.rl,RP_MAG_SWAP);
            const Pose releasePose=evalTrack(trackFor(wi,w.rl.empty),releasedState,wi);
            const Mat4 rotation=handMat({},{releasePose.v[HRX],releasePose.v[HRY],releasePose.v[HRZ]})*rigidInv(handMat({},geo.restR));
            const Mat4 released=vm.model*Mat4::translation({releasePose.v[HPX],releasePose.v[HPY],releasePose.v[HPZ]})*rotation*handFrame(1,leftSock(wi),{},tune.scale);
            const float blend=sm01(u/.18f);
            left.glove=handlingRigidBlend(released,left.glove,blend);
            if(blend<.999f)left.contact=WHC_FREE;
        }
        if(wi==W_KAR98&&w.rl.phase==RP_MAG_SWAP) {
            const float u=(w.rl.t-reloadPhaseStart(w.rl,RP_MAG_SWAP))/std::max(.001f,w.rl.dur[RP_MAG_SWAP]);
            const float release=sm01(u/.18f);
            auto socket=handlingSupportSocket(wi,foregrip);socket.tilt+=.35f;
            const Mat4 supported=vm.model*handFrame(1,socket,handlingSupportPoint(wi,foregrip),tune.scale);
            left.glove=handlingRigidBlend(supported,left.glove,release);
            left.pose=handLerp(foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose,left.pose,release);
            if(release<.999f)left.contact=WHC_FREE;
        }
        if(handlingChargeGrip(wi,vm.slideBack).on&&!geo.roundsMag&&w.rl.dur[RP_CHARGE]>0) {
            const auto action=handlingChargeGrip(wi,vm.slideBack);
            const float released=reloadPhaseStart(w.rl,RP_CHARGE)+action.release*w.rl.dur[RP_CHARGE];
            if(w.rl.t>=released) {
                // Leave the receiver control for the real support grip in
                // one continuous return. Rejoining a legacy free-wrist track
                // in the last70ms of CHARGE made reach fitting jerk the gun.
                // Use the remaining charge+return time, preserving both the
                // release moment and the existing ready/ammunition deadline.
                const float back=sm01((w.rl.t-released)/std::max(.001f,w.rl.total-released));
                ReloadState releaseState=w.rl;releaseState.t=released;
                const Pose releasePose=evalTrack(trackFor(wi,w.rl.empty),releaseState,wi);
                const float travel=isSignatureWeapon(wi)||wi==W_THOMPSON||wi==W_MP40?.075f:
                    wi==W_KESTREL?.055f:wi==W_TRIDENT?.065f:wi==W_ATLAS?.075f:geo.slideTravel;
                const auto releaseAction=handlingChargeGrip(wi,releasePose.v[B0]*travel);
                const Mat4 catchGrip=vm.model*handFrame(1,releaseAction.socket,releaseAction.point,tune.scale);
                const Mat4 held=vm.model*handFrame(1,handlingSupportSocket(wi,foregrip),handlingSupportPoint(wi,foregrip),tune.scale);
                left.glove=handlingRigidBlend(catchGrip,held,back);
                left.pose=handLerp(action.fingers,foregrip?handPreset(HP_VGRIP):weaponHandling(wi).supportPose,back);
                left.contact=w.rl.t<=released+1e-5f?WHC_ACTION:WHC_FREE;
            }
        }
    }
    // Released support hand: tactical sprint pump, ledge, ladder rung. Kept inside the arm's span
    // before the shared reach fit so a free hand never drags the gun with it.
    if(graphOn&&carry.release>.001f&&handling.hands[1].on) {
        const HandlingSocket open={{-1,0,0},{0,1,0},0,.08f,1,HP_OPEN};
        Mat4 task=handFrame(1,open,carry.hand);
        const Vec3 reach=task.transformPoint({})-viewArmShoulder(1);
        const float span=length(reach),limit=VIEW_ARM_REACH-.05f;
        if(span>limit)task=Mat4::translation(reach*(limit/span-1))*task;
        auto& left=handling.hands[1];
        left.glove=handlingRigidBlend(left.glove,task,carry.release);
        left.pose=handLerp(left.pose,handPreset(HP_OPEN),carry.release);
        if(carry.release>.5f)left.contact=WHC_FREE;
    }
    // The shared weapon root absorbs unreachable contact offsets. Held hands
    // never get independently clamped away from their grip or moving part.
    {
        Mat4 fit=handlingFitRoot(Mat4(),handling.hands[0].glove,handling.hands[1].glove,reachFit);
        vm.model=fit*vm.model;vm.magM=fit*vm.magM;handling.loader=fit*handling.loader;handling.crane=fit*handling.crane;
        vm.handM=fit*vm.handM;vm.handMR=fit*vm.handMR;
        for(auto& hand:handling.hands)hand.glove=fit*hand.glove;
    }
    if(vm.aidBlend>0||handling.deviceBlend>0) {
        float aid=clampf(vm.aidBlend,0,1),device=handling.deviceBlend;
        HandlingSocket open={{-1,0,0},{0,1,0},0,.08f,1,HP_OPEN};
        Mat4 task=handFrame(1,open,lerp(Vec3(-.14f,-.24f,-.43f),Vec3(-.08f,-.31f,-.51f),aid));
        auto& left=handling.hands[1];float blend=std::max(aid,device);
        left.glove=handlingRigidBlend(left.glove,task,blend);left.pose=handLerp(left.pose,handPreset(HP_OPEN),blend);
        if(blend>.5f)left.contact=WHC_DEVICE;
    }
    // A released magazine or loose ammunition can turn in the carrying hand
    // while travelling from the pouch. Keep that free carry aligned with the moving
    // forearm, then square the prop to its fixed insertion frame on approach.
    // Rotate hand and ammunition together so their contact is never broken.
    if(w.reloading&&geo.hasMag&&w.rl.phase==RP_MAG_SWAP) {
        auto& left=handling.hands[1];
        const auto arm=advanceViewArm(1,left.glove,handling.armsInit?&handling.arms[1]:nullptr,dt);
        const Vec3 from=normalize(left.glove.transformDir({0,1,0})),to=normalize(arm.wrist-arm.elbow);
        const float angle=std::acos(clampf(dot(from,to),-1,1));Vec3 axis=cross(from,to);
        const float begin=reloadPhaseStart(w.rl,RP_MAG_SWAP),end=begin+w.rl.dur[RP_MAG_SWAP];
        const float seconds=std::max(.001f,end-begin),u=(w.rl.t-begin)/seconds;
        // Short pistol exchanges still need time to roll a loaded magazine.
        // Fraction-only ramps compressed this wrist turn into a few frames.
        const float approach=clampf(.11f/seconds,.14f,.40f);
        const float withdraw=clampf(.11f/seconds,.20f,.40f);
        const float weight=sm01(u/approach)*(1-sm01((u-(1-withdraw))/withdraw));
        if(angle>.62f&&length2(axis)>.000001f) {
            axis=normalize(axis);const float turn=(angle-.62f)*weight;
            auto rotate=[&](const Vec3& p){return p*std::cos(turn)+cross(axis,p)*std::sin(turn)+axis*dot(axis,p)*(1-std::cos(turn));};
            Mat4 rotation;for(int col=0;col<3;++col){const Vec3 p=rotate(col==0?Vec3(1,0,0):col==1?Vec3(0,1,0):Vec3(0,0,1));rotation.m[col*4]=p.x;rotation.m[col*4+1]=p.y;rotation.m[col*4+2]=p.z;}
            const Vec3 wrist=left.glove.transformPoint({});const Mat4 fit=Mat4::translation(wrist)*rotation*Mat4::translation(-wrist);
            left.glove=fit*left.glove;vm.handM=fit*vm.handM;
            if(left.contact==WHC_MAGAZINE)vm.magM=fit*vm.magM;
            else if(handling.loaderOn)handling.loader=fit*handling.loader;   // a revolver carries its speedloader, not magM
        }
    }
    // A hand travelling between two holds touches nothing, so it may turn at
    // the wrist. Without this the blend between two distant grips could fold
    // the palm back over the forearm (launchers and side-fed drums).
    if(w.reloading&&handling.hands[1].on&&handling.hands[1].contact==WHC_FREE) {
        auto& left=handling.hands[1];const float limit=1.08f;
        const auto arm=advanceViewArm(1,left.glove,handling.armsInit?&handling.arms[1]:nullptr,dt);
        const Vec3 from=normalize(left.glove.transformDir({0,1,0})),to=normalize(arm.wrist-arm.elbow);
        const float angle=std::acos(clampf(dot(from,to),-1,1));Vec3 axis=cross(from,to);
        if(angle>limit&&length2(axis)>.000001f) {
            axis=normalize(axis);const float turn=angle-limit;
            Mat4 rotation;for(int col=0;col<3;++col) {
                const Vec3 p=col==0?Vec3(1,0,0):col==1?Vec3(0,1,0):Vec3(0,0,1);
                const Vec3 q=p*std::cos(turn)+cross(axis,p)*std::sin(turn)+axis*dot(axis,p)*(1-std::cos(turn));
                rotation.m[col*4]=q.x;rotation.m[col*4+1]=q.y;rotation.m[col*4+2]=q.z;
            }
            const Vec3 wrist=left.glove.transformPoint({});const Mat4 fit=Mat4::translation(wrist)*rotation*Mat4::translation(-wrist);
            left.glove=fit*left.glove;vm.handM=fit*vm.handM;
        }
    }
    // Free hands still obey the same arm span as a held weapon. Fit the entire
    // carried object with its hand(s), so a knife thrust or grenade release
    // cannot stretch the sleeve or leave a prop floating beyond the fingers.
    // These are view-space transforms only; melee and throw gameplay stay on
    // their existing authoritative clocks and collision paths.
    if(handling.knifeHand.on) {
        const Mat4 fit=handlingFitRoot(Mat4(),handling.knifeHand.glove,Mat4::translation({-.23f,-.38f,.10f}));
        handling.knifeHand.glove=fit*handling.knifeHand.glove;vm.knifeM=fit*vm.knifeM;
    }
    if(handling.throwHand.on||handling.throwHandL.on) {
        const Mat4 right=handling.throwHand.on?handling.throwHand.glove:Mat4::translation({.23f,-.38f,.10f});
        const Mat4 left=handling.throwHandL.on?handling.throwHandL.glove:Mat4::translation({-.23f,-.38f,.10f});
        const Mat4 fit=handlingFitRoot(Mat4(),right,left);
        handling.throwHand.glove=fit*handling.throwHand.glove;handling.throwHandL.glove=fit*handling.throwHandL.glove;
        handling.grenade=fit*handling.grenade;handling.pin=fit*handling.pin;handling.drone=fit*handling.drone;
    }
    // Finger contact changes blend independently of the wrist anchor, so ADS
    // remains exact while fingers settle naturally around a new grip or magazine.
    { HandPose* last=handling.fingers;
      HandDraw* draw[2]={vm.handling.throwHand.on?&vm.handling.throwHand:vm.handling.knifeHand.on?&vm.handling.knifeHand:&vm.handling.hands[0],vm.handling.throwHandL.on?&vm.handling.throwHandL:&vm.handling.hands[1]};
      float blend=1-std::exp(-32.f*dt);
      for(int i=0;i<2;i++)if(draw[i]->on) {last[i]=handling.fingersInit?handLerp(last[i],draw[i]->pose,blend):draw[i]->pose;draw[i]->pose=last[i];}
      handling.fingersInit=true;
    }
    if(w.reloading) {
        // Store the release relative to its gun, before the next frame's
        // shared reach solve. Reusing a fitted view-space wrist beside an
        // unfitted gun applied the reach correction twice on cancellation.
        const Mat4 rigidGun=vm.model*Mat4::scaling(Vec3(1.f/tune.scale));
        handling.returnFrom=Mat4::scaling(Vec3(1.f/tune.scale))*rigidInv(rigidGun)*handling.hands[1].glove;
        handling.returnPose=handling.hands[1].pose;
    }
    handling.wasReloading=w.reloading;

    if(wallPull>0) {
        Vec3 origin=vm.model.transformPoint({});
        Mat4 avoid=Mat4::translation(origin+Vec3(.03f,-.045f,.20f)*wallPull)*
            Mat4::rotationX(-.40f*wallPull)*Mat4::rotationY(.18f*wallPull)*Mat4::translation(-origin);
        vm.model=avoid*vm.model;vm.magM=avoid*vm.magM;
        vm.handM=avoid*vm.handM;vm.handMR=avoid*vm.handMR;
        for(auto& hand:handling.hands)hand.glove=avoid*hand.glove;
    }

    if(vm.drawMag) {
        const Vec3 position=vm.magM.transformPoint({});
        vm.magVelV=dt>1e-4f?(position-vm.magPosV)/dt:Vec3();
        vm.magPosV=position;
    }
    vm.muzzleV = vm.model.transformPoint(armoryMuzzle(appearance));
    vm.ejectV = isArsenalRevolver(wi)?vm.magM.transformPoint({0,0,.06f}):vm.model.transformPoint(geo.eject);
    {
        const auto sample=handlingSample(handling);
        for(int side=0;side<2;++side)handling.arms[side]=advanceViewArm(side,sample.wrist[side],handling.armsInit?&handling.arms[side]:nullptr,dt);
        handling.armsInit=true;
    }
    vm.poseValid = true;

    updateDroppedMags(dtIn);

    if (vm.tailT > 0.0f) {
        vm.tailT -= dtIn;
        if (vm.tailT <= 0.0f) { vm.tailT = 0; audio.play(SND_RIFLE_TAIL, 0.30f, 0.0f, wi == W_M24 ? 0.85f : 1.0f); }
    }
}

// ---------------------------------------------------------------- draw
void Game::drawViewmodel(const Mat4& proj) {
    if(deathRaceOn()&&(!deathRaceCanFire()||deathRaceViewState().blend>.05f||raceRt.photo>0))return;
    if(demo&&std::getenv("MW4_INFECTED_POSE"))return;
    if(christmasDrawViewmodel())return;
    if(infectionCarrying(pvpLocalId()))return; // the Music Box is drawn in the world pass
    viewHandSelect(viewHandSkin());
    if (!vm.extrasBuilt) buildViewmodelExtras();
    if (!vm.poseValid) updateViewmodel(0.0f);
    const int wi = curWeapon;
    const bool infected = infectionInfected(pvpLocalId())&&!infectionShapeHuman(pvpLocalId());
    const armory::WeaponConfig appearance=armoryAppearance(weapons[wi],wi);
    const WeaponDef& def = WEAPONS[wi];
    const Geo& geo = geoFor(wi);
    // debug orbit view (MW4_VMVIEW): everything is re-posed around the gun's middle
    Mat4 DV;
    if (vm.dbgView) {
        Vec3 piv = vm.model.transformPoint(Vec3(0.0f, -0.05f, geo.muzzle.z * 0.5f));
        static const char* pv = getenv("MW4_VMPIV");      // debug: orbit around the right grip ('r') or the support hand ('l') instead of the gun middle
        if (pv && *pv == 'r') piv = vm.model.transformPoint(rightSock(wi).H);
        else if (pv && *pv == 'l') piv = Vec3(vm.handling.hands[1].glove.m[12], vm.handling.hands[1].glove.m[13], vm.handling.hands[1].glove.m[14]);
        DV = Mat4::translation(Vec3(0.0f, 0.0f, -vm.dbgViewDist)) * Mat4::rotationY(vm.dbgViewAng) * Mat4::translation(-piv);
    }
    if(infected)if(const auto* p=pvpm.find(pvpLocalId())) {
        if(p->infection.kind==INFECTION_MIND_CONTROLLER&&p->infection.mind.until>pvpm.t){
            const auto& mind=p->infection.mind;const float lift=smoothstepf(0,.25f,pvpm.t-mind.at)*smoothstepf(0,.3f,mind.until-pvpm.t);
            DV=DV*Mat4::translation({0,.09f*lift,-.035f*lift})*Mat4::rotationX(.16f*lift);
        }
        if(p->infection.kind==INFECTION_STALKER){
            const auto& s=p->infection.stalker;const float age=pvpm.t-s.at;
            const float grip=s.phase==IS_SURFACE?.5f+.15f*std::sin(gameTime*7):0.f;
            const float inhale=s.phase==IS_WINDUP?smoothstepf(0,INFECTION_STALKER_WARN,age):0.f;
            const float dive=s.phase==IS_POUNCE?std::sin(clampf((age-INFECTION_STALKER_WARN)/1.15f,0,1)*PI):0.f;
            DV=DV*Mat4::translation({0,.045f*grip+.04f*inhale,.045f*inhale-.10f*dive})*Mat4::rotationX(.08f*inhale-.12f*dive);
        }
        float age=infectionSpitPoseAge();
        if(p->infection.kind==INFECTION_SPITTER && age>=0 && age<.87f) {
            const float blend=infectionSpitPoseWeight(),draw=smoothstepf(0,.14f,age)*(1-smoothstepf(.18f,.36f,age));
            const float thrust=std::sin(smoothstepf(.14f,.76f,age)*PI);
            DV=DV*Mat4::translation(Vec3(0,.045f*draw-.016f*thrust,.06f*draw-.095f*thrust)*blend)*Mat4::rotationX((.1f*draw-.16f*thrust)*blend);
        }
        if(infectionFlying(p->id)&&!player.onGround) {
            const float dive=clampf(-player.vel.y/18.f,-1.f,1.f);
            DV=DV*Mat4::translation({0,.035f,.025f})*Mat4::rotationX(.06f*dive);
        }
        age=pvpm.t-p->infection.screamAt;
        if(p->infection.kind==INFECTION_SCREAMER && age>=0 && age<1.25f) {
            const float lift=std::sin(age/1.25f*PI);
            DV=DV*Mat4::translation({.004f*std::sin(age*65)*lift,.10f*lift,.035f*lift})*Mat4::rotationX(.12f*lift);
        }
    }
    if(const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr)if(p->infection.kind==INFECTION_SHAPE_SHIFTER&&p->infection.shape.serial){
        const float age=pvpm.t-p->infection.shape.at;
        const float fold=age>=0&&age<INFECTION_SHAPE_TRANSITION?std::sin(age/INFECTION_SHAPE_TRANSITION*PI):0;
        DV=DV*Mat4::translation({0,-.16f*fold,.035f*fold})*Mat4::rotationX(.3f*fold);
    }
    const Mat4 model = DV * vm.model;
    const Mat4 handM = DV * vm.handM, sleeveM = DV * vm.sleeveM, magM = DV * vm.magM;

    glClear(GL_DEPTH_BUFFER_BIT);
    if (scopeFade > 0.5f) return;                      // full-screen scope: no gun model
    (void)proj;
    Mat4 vmProj = Mat4::perspective(deg2rad(VM_FOV), (float)width / (float)height, 0.02f, 20.0f);
    const auto framing=viewmodelFraming(wi,adsT);
    vmProj.m[0] *= VM_SCREEN_SCALE*framing.scale;
    vmProj.m[5] *= VM_SCREEN_SCALE*framing.scale;
    vmProj.m[8] -= framing.x;
    vmProj.m[9] -= framing.y;
    vmShader.use();
    vmShader.setMat4("uVP", vmProj);
    vmShader.setMat4("uModel", model);
    vmShader.set1i("uTex", 0);
    vmShader.set1i("uNormalMap", 2);
    vmShader.set1i("uRoughMap",3);vmShader.set1i("uIblCube",4);
    vmShader.set1i("uPhysicalMaterial",0);vmShader.set1i("uNormalRG",0);
    Mat4 viewToWorld;
    Vec3 worldForward=cameraForward(),worldRight=cameraRight(),worldUp=cross(worldRight,worldForward);
    for(int axis=0;axis<3;axis++) {
        viewToWorld.m[axis]=axis==0?worldRight.x:axis==1?worldRight.y:worldRight.z;
        viewToWorld.m[4+axis]=axis==0?worldUp.x:axis==1?worldUp.y:worldUp.z;
        viewToWorld.m[8+axis]=axis==0?-worldForward.x:axis==1?-worldForward.y:-worldForward.z;
    }
    viewToWorld=viewToWorld*rigidInv(DV);
    vmShader.setMat4("uViewToWorld",viewToWorld);
    vmShader.set3f("uPbrLightDir",rigidInv(viewToWorld).transformDir(normalize(sunDir)));
    const float blackout=infected ? 0.f : worldBlackoutBlend();
    vmShader.set3f("uPbrLightColor",noSun?Vec3(0):sunColor*(waveEncounterLight()*lerpf(1.f,.006f,blackout)));
    const Vec3 handAmbient=lerp(ambient*waveEncounterLight(),Vec3(.0035f,.0050f,.0080f),blackout);
    vmShader.set3f("uPbrAmbient",handAmbient+Vec3(flashLevel*.08f));
    bindEnvironmentProbe(vmShader,handAmbient,4);
    vmShader.set1i("uUseRough",0);
    vmShader.set3f("uBaseColor", Vec3(1, 1, 1));
    vmShader.set1i("uUseTex", 1);
    vmShader.set1i("uUseNormal", 0);
    vmShader.set1f("uRough", 0.4f);
    vmShader.set1i("uTonemap", postEnabled && (gfxQuality > 0 || infectionVisionActive()) ? 0 : 1);
    vmShader.set1i("uGlass", 0);
    vmShader.set3f("uGlassCam",{0,0,0});
    vmShader.set3f("uFlashPos", vm.muzzleV);
    vmShader.set3f("uFlashColor", isEnergyWeapon(wi)?Vec3(.16f,.66f,1.f):Vec3(1.0f, 0.62f, 0.24f));
    vmShader.set1f("uFlashIntensity", vmFlash > 0.0f ? clampf(vmFlash / 0.055f, 0.0f, 1.0f) * 0.22f : 0.0f);
    float blastLight=0;
    if(blackout>0)for(int i=0;i<sceneFrame.pc;i++) {
        const Vec3 at(pointPos[i*4],pointPos[i*4+1],pointPos[i*4+2]);
        const float k=clampf(1-length(cameraPos()-at)/std::max(.01f,pointPos[i*4+3]),0,1);
        blastLight=std::max(blastLight,k*k*std::max(pointColor[i*3],std::max(pointColor[i*3+1],pointColor[i*3+2])));
    }
    if(blackout>0)vmShader.set3f("uPbrAmbient",handAmbient+Vec3(flashLevel*.08f+std::min(1.f,blastLight)*.12f));
    // The weapon shares the blackout, then catches a short local blast glow.
    // It never stays studio-lit while the world is dark.
    vmShader.set1f("uLightScale",lerpf(vmLightScale,.045f+std::min(1.f,blastLight),blackout)+flashLevel*.30f);

    if(vm.handling.holster&&vm.handling.holsterAge<.12f&&vm.handling.holsterWeapon>=0) {
        // Show the actual outgoing pose before drawing the incoming weapon.
        // The complete transition still fits inside the existing .42 s switch.
        const auto& h=vm.handling;int previous=h.holsterWeapon;
        auto config=armoryAppearance(weapons[previous],previous);
        float t=sm01(h.holsterAge/.12f);
        const hg::Motion away=hg::enabled()?hg::poses(previous).holster:hg::Motion{.07f,-.64f,.06f,.20f,0,0};
        Mat4 lower=DV*Mat4::translation(Vec3(away.x,away.y,away.z)*t)*Mat4::rotationX(away.rx*t)*Mat4::rotationY(away.ry*t)*Mat4::rotationZ(away.rz*t);
        for(int slot=0;slot<3;slot++)drawArmoryWeaponPart(*this,vmShader,lower*h.holsterGun,config,slot);
        if(h.holsterMag)drawArmoryWeaponPart(*this,vmShader,lower*h.holsterMagazine,config,3);
        drawArmoryWeaponPart(*this,vmShader,lower*h.holsterAction,config,4);
        if(isArsenalRevolver(previous))drawArmoryWeaponPart(*this,vmShader,lower*h.holsterCrane,config,6);
        if(isEnergyWeapon(previous))drawArmoryWeaponPart(*this,vmShader,lower*h.holsterGun,config,6);
        if(previous==W_BASTION)drawArmoryWeaponPart(*this,vmShader,lower*h.holsterGun*Mat4::translation({0,.062f,-.47f}),config,5);
        g_viewHands.build();vmShader.set1f("uMetal",0);vmShader.set1i("uPhysicalMaterial",0);vmShader.set1i("uNormalRG",0);
        const GLuint handRough=viewHandRoughTex();
        glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,handRough);vmShader.set1i("uUseRough",handRough?1:0);
        for(int side=0;side<2;side++)if(h.holsterHands[side].on) {
            const auto& hand=h.holsterHands[side];Mat4 wrist=lower*hand.glove;
            g_viewHands.poseArm(side,wrist,&h.arms[side]);g_viewHands.pose(side,hand.pose);vmShader.setMat4("uModel",wrist);
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,viewHandGloveTex());
            const GLuint normal=viewHandGloveNormal();
            glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,normal);
            vmShader.set1i("uUseNormal",normal?1:0);vmShader.set1f("uRough",.82f);g_viewHands.glove(side).draw();
            vmShader.setMat4("uModel",Mat4());
            const GLuint armTexture=viewHandArmTex(),armNormal=viewHandArmNormal();
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,armTexture?armTexture:texCamo.id);
            glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,armNormal);
            vmShader.set1i("uUseNormal",armNormal?1:0);vmShader.set1f("uRough",.86f);g_viewHands.sleeve(side).draw();
        }
        vmShader.set1i("uUseRough",0);glActiveTexture(GL_TEXTURE0);
        return;
    }

    Texture* vmTex[VMM_COUNT] = {&texMetal, &texMetal, &texMetal, &texWhite, &texCamo};   // hands/gloves/skin use a flat albedo
    static const int vmMap[VMM_COUNT] = {MAT_METAL, MAT_METAL, MAT_METAL, MAT_WOOD, MAT_WHITE};
    static const float vmRoughBase[VMM_COUNT] = {0.30f, 0.62f, 0.46f, 0.50f, 0.78f};
    float vmRough[VMM_COUNT]; for (int i = 0; i < VMM_COUNT; i++) vmRough[i] = vmRoughBase[i];
    // every gun: own generated materials per slot (METAL / TAN / BLACK), textures generated once per kind and shared
    float slotMetal[VMM_COUNT] = {};
    GLuint gunNormal[VMM_COUNT] = {};
    for(int i=0;i<3;i++) {
        GunMaterial material=gunMaterial(wi,i);
        static Texture shared[3];shared[i].id=material.albedo;
        vmTex[i]=&shared[i];gunNormal[i]=material.normal;vmRough[i]=material.rough;slotMetal[i]=material.metal;
    }
    GunMaterial actionMaterial=gunMaterial(wi,0,true);
    GLuint pistolSlideTex=actionMaterial.albedo,pistolSlideN=actionMaterial.normal;
    float pistolSlideRough=actionMaterial.rough,pistolSlideMetal=actionMaterial.metal;
    GLuint pistolMagTex = vmTex[VMM_BLACK]->id, pistolMagN = gunNormal[VMM_BLACK]; float pistolMagRough = vmRough[VMM_BLACK];
    vmShader.set1f("uMetal", 0.0f);
    const Mesh* meshes = vmGun[wi];
    Texture camoTex; camoTex.id = isWorldWarWeapon(wi)?0:camoTextureId(appearance.skin);
    if (camoTex.id) for (int i = 0; i < 3; i++) vmTex[i] = &camoTex;
    const Vec3 gunTint(1, 1, 1);   // guns never change colour (upgrades included)
    static const bool hideGun = getenv("MW4_VMHIDE") && strstr(getenv("MW4_VMHIDE"), "gun");      // debug: gloves only
    for (int i = 0; i < VMM_COUNT; i++) {
        if (!meshes[i].indexCount || infected || (hideGun && i < 3)) continue;
        if(i<3){drawArmoryWeaponPart(*this,vmShader,model,appearance,i);if(i==0&&infectionShapeHuman(pvpLocalId()))infectionShapeVeins(vmShader,model,wi);continue;}
        vmShader.set3f("uBaseColor", i < 3 ? gunTint : Vec3(1, 1, 1));       // metal/wood parts only, hands and sleeves keep their colour
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, vmTex[i]->id);
        glActiveTexture(GL_TEXTURE2);
        GLuint nid = gunNormal[i] ? gunNormal[i] : matMaps[vmMap[i]].normal.id;
        glBindTexture(GL_TEXTURE_2D, nid);
        vmShader.set1i("uUseNormal", nid ? 1 : 0);
        vmShader.set1f("uRough", vmRough[i]);
        vmShader.set1f("uMetal", slotMetal[i]);
        meshes[i].draw();
    }

    bool gunMeshOk = false;
    for (int i = 0; i < VMM_COUNT; i++) if (meshes[i].indexCount) gunMeshOk = true;
    auto drawPart = [&](const Mesh& mesh, const Mat4& m, GLuint tex, float rough, GLuint nrm = 0, GLuint roughMap = 0) {
        if (!mesh.indexCount) return;
        vmShader.set1i("uUseRough",roughMap?1:0);
        glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,roughMap);
        if(&mesh==&vmExtra[wi]){drawArmoryWeaponPart(*this,vmShader,m,appearance,4);return;}
        if(&mesh==&vmMag[wi]){drawArmoryWeaponPart(*this,vmShader,m,appearance,3);return;}
        if(&mesh==&vmBastionCover){drawArmoryWeaponPart(*this,vmShader,m,appearance,5);return;}
        vmShader.setMat4("uModel", m);
        vmShader.set1i("uPhysicalMaterial",0);vmShader.set1i("uNormalRG",0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, nrm ? nrm : matMaps[MAT_METAL].normal.id);
        vmShader.set1i("uUseNormal", nrm ? 1 : 0);
        vmShader.set1f("uRough", rough);
        mesh.draw();
    };

    vmShader.set3f("uBaseColor", Vec3(1, 1, 1));
    if (gunMeshOk) {          // articulated hands (skinned glove + forearm sleeve = 2 draws each)
        vmShader.set1f("uMetal",0.0f);
        g_viewHands.build();
        auto drawHand = [&](int side, const HandDraw& h) {
            if (!h.on) return;
            { static const char* hv2 = getenv("MW4_VMHIDE"); if (hv2 && ((side == 1 && strstr(hv2, "left")) || (side == 0 && strstr(hv2, "right")))) return; }     // debug: hide one hand
            const auto& arm=vm.handling.arms[side];
            g_viewHands.poseArm(side,h.glove,length2(arm.requestedWrist-h.glove.transformPoint({}))<1.e-8f?&arm:nullptr);g_viewHands.pose(side, h.pose);
            if (infected) vmShader.set3f("uBaseColor", infectionStalker(pvpLocalId())?Vec3(.84f,.80f,.75f):Vec3(.59f,.67f,.61f));
            drawPart(g_viewHands.glove(side),DV*h.glove,infected?infectionSkinTex.id:viewHandGloveTex(),.82f,infected?0:viewHandGloveNormal(),viewHandRoughTex());
            static const char* hv = getenv("MW4_VMHIDE");          // debug: MW4_VMHIDE=sleeve hides the forearms so the gloves can be judged
            if (!(hv && strstr(hv, "sleeve"))) {
                const GLuint armTexture=viewHandArmTex();
                const bool periodTint=worldWarOn()&&!armTexture;
                vmShader.set3f("uBaseColor",infected?Vec3(.40f,.48f,.40f):periodTint?(worldWarTeam()==1?Vec3(.16f,.21f,.18f):Vec3(.28f,.25f,.14f)):Vec3(1));
                drawPart(g_viewHands.sleeve(side),DV,infected?infectionClothTex.id:armTexture?armTexture:worldWarOn()?texWhite.id:texCamo.id,.78f,viewHandArmNormal(),viewHandRoughTex());
                vmShader.set3f("uBaseColor",Vec3(1));
            }
        };
        drawHand(0, vm.handling.hands[0]);
        drawHand(1, vm.handling.hands[1]);
        if (vm.handling.throwHand.on) drawHand(0, vm.handling.throwHand);
        if (vm.handling.throwHandL.on) drawHand(1, vm.handling.throwHandL);
        if (vm.handling.knifeHand.on) drawHand(0, vm.handling.knifeHand);
        vmShader.set1i("uUseRough",0);
        if (infected) { glActiveTexture(GL_TEXTURE0); return; }
        if (vm.handling.pinOn) {
            static Mesh pm;
            if (!pm.indexCount) {
                MeshBuilder pb;
                // pull ring (a loop of short capsules, 16 segments) + the cotter pin it hangs off (two parallel shafts and a bent tip)
                const Vec3 mc(0.62f, 0.62f, 0.66f);
                const float rr = 0.0135f, th = 0.0017f;
                for (int i = 0; i < 16; i++) {
                    float a0 = i * (2.0f * PI / 16.0f), a1 = (i + 1) * (2.0f * PI / 16.0f);
                    pb.addCapsule(Vec3(std::cos(a0) * rr, std::sin(a0) * rr, 0.0f), Vec3(std::cos(a1) * rr, std::sin(a1) * rr, 0.0f), th, 6, mc);
                }
                pb.addCapsule(Vec3(-rr, 0.0015f, 0.0f), Vec3(-rr - 0.040f, 0.0015f, 0.0f), 0.0015f, 6, mc);
                pb.addCapsule(Vec3(-rr, -0.0015f, 0.0f), Vec3(-rr - 0.036f, -0.0015f, 0.0f), 0.0015f, 6, mc);
                pb.addCapsule(Vec3(-rr - 0.036f, -0.0015f, 0.0f), Vec3(-rr - 0.046f, -0.0075f, 0.0f), 0.0013f, 6, mc);
                pm = pb.build();
            }
            drawPart(pm, DV * vm.handling.pin, texWhite.id, 0.35f);
        }
        if (vm.handling.grenadeOn) {
            static Mesh gm;
            if (!gm.indexCount) {
                MeshBuilder gb;
                gb.addSphere(Vec3(0, 0, 0), Vec3(0.030f, 0.040f, 0.030f), Vec3(0.20f, 0.26f, 0.15f), 14, 9);
                gb.addCylinder(Vec3(0, 0.036f, 0), 0.010f, 0.016f, 10, Vec3(0.30f, 0.30f, 0.30f));
                gb.addBox(Vec3(0.030f, 0.012f, 0), Vec3(0.006f, 0.060f, 0.014f), Vec3(0.35f, 0.33f, 0.25f));
                gm = gb.build();
            }
            if(grenadeType==GT_AIR){static Mesh marker;if(!marker.indexCount){MeshBuilder b;buildAirMarker(b);marker=b.build();}drawPart(marker,DV*vm.handling.grenade,texWhite.id,.55f);}
            else drawPart(gm, DV * vm.handling.grenade, texWhite.id, 0.45f);
        }
    }
    if(vm.handling.droneOn) {
        if(pvpEvolutionOn()&&(evoDecoy.launchT>0||(pvpDroneLaunchT<=0&&grenadeType==GT_DECOY))) {
            static Mesh projector,signal;static HGLRC projectorContext=nullptr;
            if(projectorContext!=wglGetCurrentContext()){projector=Mesh();signal=Mesh();projectorContext=wglGetCurrentContext();}
            if(!projector.indexCount) {
                MeshBuilder b,l;
                b.addRoundedBox({0,0,0},{.205f,.052f,.153f},.020f,{.075f,.095f,.115f},4);
                b.addRoundedBox({0,.028f,0},{.173f,.012f,.121f},.012f,{.28f,.32f,.35f},3);
                b.addCylinder({0,.036f,0},.045f,.008f,24,{.025f,.06f,.075f});
                l.addCylinder({0,.041f,0},.030f,.003f,24,{.10f,.85f,1.35f});
                for(int side:{-1,1})for(int i=0;i<3;i++) {
                    b.addBox({side*.091f,.013f,-.032f+i*.032f},{.006f,.020f,.018f},{.015f,.02f,.025f});
                    l.addBox({side*.075f,.036f,-.025f+i*.025f},{.012f,.003f,.008f},{.12f,1.f,1.4f});
                }
                for(int x:{-1,1})for(int z:{-1,1})b.addCylinder({x*.071f,.035f,z*.046f},.004f,.004f,8,{.52f,.55f,.57f});
                projector=b.build();signal=l.build();
            }
            drawPart(projector,DV*vm.handling.drone,texWhite.id,.42f);
            vmShader.set1i("uUseTex",0);vmShader.set1i("uUseNormal",0);vmShader.set1f("uEmissive",.8f);
            vmShader.set3f("uBaseColor",1,1,1);vmShader.setMat4("uModel",DV*vm.handling.drone);signal.draw();vmShader.set1f("uEmissive",0);
        } else pvpDrawDroneModel(vmShader,DV*vm.handling.drone,gameTime*(pvpDroneLaunchT>0?136.f:17.f),1.15f);
        vmShader.set1i("uUseTex",1);
    }
    vmShader.set3f("uBaseColor", gunTint);
    vmShader.set1f("uMetal", isWorldWarWeapon(wi)?slotMetal[VMM_BLACK]:0.0f);
    if (infectionCureEquipped()) { // antidote rig: a glowing vial and dart tube on the sidearm
        vmShader.set1i("uUseTex",0);vmShader.set1i("uUseNormal",0);vmShader.set1f("uEmissive",.9f);
        vmShader.set3f("uBaseColor",Vec3(.18f,1.f,.45f));
        drawPart(cubeMesh,model*Mat4::translation({0,.085f,-.10f})*Mat4::scaling({.045f,.045f,.13f}),texWhite.id,.3f);
        drawPart(cubeMesh,model*Mat4::translation({0,.04f,-.30f})*Mat4::scaling({.022f,.022f,.20f}),texWhite.id,.3f);
        vmShader.set1f("uEmissive",0);vmShader.set1i("uUseTex",1);
        vmShader.set3f("uBaseColor",Vec3(1,1,1));
    }
    if (vm.drawMag) drawPart(vmMag[wi], magM, pistolMagTex, pistolMagRough, pistolMagN);
    if(vm.handling.loaderOn)drawArmoryWeaponPart(*this,vmShader,DV*vm.handling.loader,appearance,5);
    if(isArsenalRevolver(wi))drawArmoryWeaponPart(*this,vmShader,DV*vm.handling.crane,appearance,6);
    if(isEnergyWeapon(wi))drawArmoryWeaponPart(*this,vmShader,model,appearance,6);
    vmShader.set1f("uMetal",0.0f);

    // ---- commando knife (V melee): drawn with the same slot materials while the gun is lowered away
    if (vm.knifeVis > 0.0f) {
        vmShader.set1i("uPhysicalMaterial",0);vmShader.set1i("uNormalRG",0);
        vmShader.set3f("uBaseColor", 1, 1, 1);
        for (int i = 0; i < VMM_COUNT; i++) {
            if (!vmKnife[i].indexCount) continue;
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, i < 3 ? texMetal.id : vmTex[i]->id);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, matMaps[vmMap[i]].normal.id);
            vmShader.set1i("uUseNormal", matMaps[vmMap[i]].normal.id ? 1 : 0);
            vmShader.set1f("uRough", vmRoughBase[i]);
            vmShader.setMat4("uModel", DV * vm.knifeM);
            vmKnife[i].draw();
        }
    }

    vmShader.set3f("uBaseColor", gunTint);

    // ---- moving weapon parts
    float dtf = clampf(frameTime, 0.0f, 0.05f);
    if(isWorldWarWeapon(wi)||isEvolutionWeapon(wi)||isArsenalWeapon(wi)) {
        vmShader.set1f("uMetal",pistolSlideMetal);
        Mat4 action=model*handlingActionTransform(wi,vm.slideBack,vm.boltBack,vm.boltRot,vm.pumpBack);
        drawPart(vmExtra[wi],action,pistolSlideTex,pistolSlideRough,pistolSlideN);
    } else if (isSignatureWeapon(wi)) {
        vmShader.set1f("uMetal",pistolSlideMetal);
        drawPart(vmExtra[wi],model*Mat4::translation(Vec3(0,0,vm.slideBack)),pistolSlideTex,pistolSlideRough,pistolSlideN);
        if(wi==W_BASTION) drawPart(vmBastionCover,model*Mat4::translation(Vec3(0,.062f,-.47f))*Mat4::rotationX(vm.boltRot*1.25f),pistolSlideTex,.50f,pistolSlideN);
    } else if (wi == W_M4) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[W_M4], model * Mat4::translation(Vec3(0, 0, vm.slideBack)), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (geo.slideTravel > 0.0f) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[wi], model * Mat4::translation(Vec3(0, 0, vm.slideBack)), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (wi == W_SPAS) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[W_SPAS], model * Mat4::translation(Vec3(0, 0, -0.62f + vm.pumpBack * 0.14f)), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (wi == W_RPG) {
        // Front-load the rocket along the tube instead of hinging a 40 mm breech.
        const auto& reload=weapons[wi].rl;
        const bool seating=weapons[wi].reloading&&reload.phase>=RP_MAG_IN;
        if(weapons[wi].mag>0||seating) {
            const float insert=seating&&reload.phase==RP_MAG_IN?1.f-clampf((reload.t-reloadPhaseStart(reload,RP_MAG_IN))/std::max(.001f,reload.dur[RP_MAG_IN]),0.f,1.f):0.f;
            drawPart(vmExtra[wi],model*Mat4::translation({0,0,-insert*.38f}),pistolSlideTex,pistolSlideRough,pistolSlideN);
        }
    } else if (wi == W_M320) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[W_M320], model * Mat4::translation(Vec3(0, 0.004f, -0.52f)) * Mat4::rotationX(-vm.boltRot * 0.55f), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (wi == W_M134) {
        static float spin = 0.0f, spinSpeed = 0.0f;
        bool firing = mouseDown[0] && weapons[W_M134].mag > 0 && !weapons[W_M134].reloading && state == ST_PLAY;
        float target = firing ? 62.0f : 0.0f;
        spinSpeed += (target - spinSpeed) * std::min(1.0f, dtf * (target > spinSpeed ? 3.5f : 1.1f));
        spin += spinSpeed * dtf;
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[W_M134], model * Mat4::translation(Vec3(0, 0, -0.70f)) * Mat4::rotationZ(spin), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (wi == W_M24) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        Mat4 bm=model*handlingActionTransform(wi,vm.slideBack,vm.boltBack,vm.boltRot,vm.pumpBack);
        drawPart(vmExtra[W_M24], bm, pistolSlideTex, pistolSlideRough, pistolSlideN);
    }
    vmShader.set1f("uMetal", 0.0f);
    static Mesh minigunGlass;
    if(wi==W_M134&&!minigunGlass.indexCount){MeshBuilder glass;buildM134Glass(glass);minigunGlass=glass.build();}
    if(isArsenalWeapon(wi)) {
        const Mat4 glassModel=model;
        drawArmoryWeaponGlass(*this,vmShader,glassModel,appearance);
        if(vm.drawMag)drawArmoryWeaponGlass(*this,vmShader,magM,appearance,true);
    }
    const Mesh& opticGlass = isSignatureWeapon(wi) ? vmSignatureGlass[wi-W_SPECTRE] : (wi == W_M4 ? vmM4Glass : wi==W_M134 ? minigunGlass : vmExtra[W_MP7]);
    if ((wi == W_M4 || wi == W_M134 || wi == W_MP7 || isSignatureWeapon(wi)) && opticGlass.indexCount && armory::resolve(appearance).optic==weaponStockOptic(wi)) {
        // Blend the glass over the already-rendered world and weapon without hiding geometry behind it.
        GLboolean wasBlend = glIsEnabled(GL_BLEND), wasCull = glIsEnabled(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        vmShader.set1i("uGlass", 1);
        // MP7's glass is stored in vmExtra[7], so bypass the opaque action dispatch.
        Mat4 lensModel=model;
        vmShader.setMat4("uModel",lensModel);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texWhite.id);opticGlass.draw();
        vmShader.set1i("uGlass", 0);
        glDepthMask(GL_TRUE);
        if (wasCull) glEnable(GL_CULL_FACE);
        if (!wasBlend) glDisable(GL_BLEND);
    }
    (void)def;
}


// ====================================================================================================
//  Aim down sights: progress, scope state, FOV, breathing sway, overlay
// ====================================================================================================

float Game::adsDuration(int w) const {
    return weaponAdsDuration(weapons[w],w);
}

float Game::adsDurationBase(int w) const {
    return weaponAdsSettleTime(w);
}

float Game::sensScale() const {
    float r = std::tan(deg2rad(fovNow) * 0.5f) / std::tan(deg2rad(vm.fovBase) * 0.5f);
    return clampf(r, 0.05f, 1.5f);
}

// called from updateWeapons after `aiming` has been decided (aiming keeps its old meaning: RMB held and allowed)
void Game::updateAds(float dt) {
    const WeaponDef def = armoryWeaponDef(weapons[curWeapon],curWeapon);
    WeaponState& w = weapons[curWeapon];
    if (vm.rechamberT > 0.0f) vm.rechamberT = std::max(0.0f, vm.rechamberT - dt);

    // progress runs on a fixed time (0.18-0.28 s); pose, FOV and crosshair all read the same eased value
    float target = aiming ? 1.0f : 0.0f;
    if (aiming && vm.rechamberT > 0.0f && isBoltActionWeapon(curWeapon)) target = 0.45f;     // bolt cycle: scope view drops, then re-enters
    float step = dt / adsDuration(curWeapon);
    if (adsT < target) adsT = std::min(target, adsT + step);
    else adsT = std::max(target, adsT - step * 1.25f);
    bool dbg = vm.dbgAds >= 0.0f && (def.kind == 0 || def.kind == 2);
    if (dbg) { adsT = vm.dbgAds; aiming = adsT > 0.001f; }
    float adsE = adsCurve(adsT);

    // scope view (sniper): enters at ~78 % of the transition, leaves below 60 %
    bool was = vm.scoped;
    const int optic = opticNow();
    int style = def.kind == 0 && optic == OPT_SCOPE ? 2 : 0;   // only the M24 scope is a full-screen overlay; the M4 ACOG is a mounted 3x optic
    vm.scoped = style > 0 && aiming && !w.reloading && w.switchTimer <= 0.0f &&
                (vm.rechamberT <= 0.0f || !isBoltActionWeapon(curWeapon)) && adsE >= (was ? 0.60f : 0.78f);
    if (vm.scoped) vm.scopeStyle = style;
    float tgt = vm.scoped ? 1.0f : 0.0f;
    if (dbg) scopeFade = tgt;
    else if (scopeFade < tgt) scopeFade = std::min(tgt, scopeFade + dt / 0.07f);
    else scopeFade = std::max(tgt, scopeFade - dt / 0.10f);
    if (adsT <= 0.001f && !aiming) vm.zoomStep = 0;

    // FOV: hip value keeps the sprint kick, zoom value is per weapon (8x step on the sniper)
    float baseT = g_set.fov + (player.sprinting ? 4.0f * g_set.fxScale : 0.0f);   // C13: FOV kick scales with the camera effects slider   // hip FOV from the settings
    float zt = def.kind == 1 ? def.adsFov : weaponSightFov(curWeapon, optic, g_set.fov);
    if (optic == OPT_SCOPE && vm.zoomStep) zt *= 0.5f;
    if (dbg) { vm.fovBase = 80.0f; vm.zoomFov = zt; }
    else {
        vm.fovBase += (baseT - vm.fovBase) * (refinedMotionEnabled()?1-std::exp(-dt*9.f):std::min(1.0f, dt * 9.0f));
        const float zoomRate=style>0?14.f:30.f;
        vm.zoomFov += (zt - vm.zoomFov) * (refinedMotionEnabled()?1-std::exp(-dt*zoomRate):std::min(1.0f, dt * zoomRate));
    }

    // breathing sway of the aim through the scope (applied to the real view, so the reticle stays honest); Shift holds breath
    float hspeed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    bool hold = vm.scoped && style == 2 && actDown(ACT_SPRINT) && vm.breath > 0.0f && vm.breathLock <= 0.0f;
    if (hold) {
        vm.breath -= dt / 4.0f;
        if (vm.breath <= 0.0f) { vm.breath = 0.0f; vm.breathLock = 2.0f; hold = false; }
    } else {
        if (vm.breathLock > 0.0f) vm.breathLock = std::max(0.0f, vm.breathLock - dt);
        vm.breath = std::min(1.0f, vm.breath + dt / 6.0f);
    }
    vm.breathK += ((hold ? 0.10f : 1.0f) - vm.breathK) * (refinedMotionEnabled()?1-std::exp(-dt*6.f):std::min(1.0f, dt * 6.0f));
    float amp = dbg ? 0.0f : 0.0030f * (player.crouched ? 0.55f : 1.0f) * vm.breathK * scopeFade * (vm.scopeStyle == 2 ? 1.0f : 0.35f) * (1.0f + std::min(hspeed, 6.0f) * 0.25f);
    float t = gameTime;
    float sx = amp * (0.7f * std::sin(t * 1.7f) + 0.5f * std::sin(t * 0.83f + 1.3f));
    float sy = amp * (0.9f * std::sin(t * 1.25f + 0.4f) + 0.2f * std::sin(t * 2.9f));
    player.yaw += sx - vm.swayPX;
    player.pitch += sy - vm.swayPY;
    vm.swayPX = sx; vm.swayPY = sy;
}

// mask texture helper: value goes to the red channel (the HUD shader reads alpha from .r)
static unsigned makeMaskTex(int N, float (*fn)(float nx, float ny)) {
    std::vector<unsigned char> d((size_t)N * N * 4);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        float v = clampf(fn((x + 0.5f) / N * 2 - 1, (y + 0.5f) / N * 2 - 1), 0.0f, 1.0f);
        size_t i = ((size_t)y * N + x) * 4;
        d[i] = d[i + 1] = d[i + 2] = (unsigned char)(v * 255.0f);
        d[i + 3] = 255;
    }
    return createTextureRGBA(N, N, d.data(), false, false);
}

void Game::drawAdsOverlay() {
    float W = (float)width, H = (float)height, cx = W * 0.5f, cy = H * 0.5f;
    float adsE = adsCurve(adsT);

    // mild peripheral darkening that grows with the transition (not on top of a lens, which has its own surround)
    if (adsE > 0.01f) {
        hud.setTexture(texVignette.id);
        hud.rectTex(0, 0, W, H, 0, 0, 1, 1, Vec4(0.01f, 0.015f, 0.02f, adsE * 0.24f * (1.0f - scopeFade)));
    }
    if (!vm.dotTex) {
        vm.dotTex = makeMaskTex(64, [](float nx, float ny) {
            float r = std::sqrt(nx * nx + ny * ny);
            float core = 1.0f - smoothstepf(0.10f, 0.16f, r);
            float glow = std::exp(-(r * r) / (0.20f * 0.20f)) * 0.55f;
            return std::max(core, glow) * (1.0f - smoothstepf(0.85f, 1.0f, r));
        });
    }
    // Fixed and attached reflex optics share the true aim centre, including M134.
    if (WEAPONS[curWeapon].kind != 1 && opticNow() == OPT_REDDOT && adsE > 0.5f && scopeFade < 0.01f) {
        float a = adsCurve((adsE - 0.5f) / 0.4f);
        hud.setTexture(vm.dotTex);
        hud.rectTex(cx - 9, cy - 9, 18, 18, 0, 0, 1, 1, Vec4(1.0f, 0.18f, 0.12f, 0.95f * a));
    }
    // The M4 reticle sits inside its physical ocular; the receiver and optic remain visible.
    if (opticNow()==OPT_ACOG && adsE > .90f && scopeFade < .01f) {
        float alpha=adsCurve((adsE-.90f)/.10f), r=H*.010f;
        Vec4 red(1,.13f,.08f,alpha*.95f), ink(.025f,.025f,.025f,alpha*.8f);
        hud.line(cx,cy,cx-r,cy+r,1.7f,red);
        hud.line(cx,cy,cx+r,cy+r,1.7f,red);
        for(int i=0;i<3;i++) {
            float y=cy+r*(2.0f+i*1.3f), half=r*(.75f-i*.17f);
            hud.line(cx-half,y,cx+half,y,1.1f,ink);
        }
        hud.line(cx,cy+r*1.8f,cx,cy+r*5.0f,1.1f,ink);
    }
    if (scopeFade <= 0.001f) return;
    float f = scopeFade;

    // ---------------- M24: full-screen sniper scope
    float R = H * 0.49f;                               // lens circle fitted to the screen height
    if (!vm.scopeTex) {
        vm.scopeTex = makeMaskTex(1024, [](float nx, float ny) {
            float r = std::sqrt(nx * nx + ny * ny);
            float edge = smoothstepf(0.992f, 0.998f, r);                     // hard lens edge
            float v = smoothstepf(0.60f, 0.99f, r);
            float inner = v * v * 0.60f;                                      // lens vignette / edge darkening
            return inner + (1.0f - inner) * edge;
        });
    }
    Vec4 blk(0, 0, 0, f);
    hud.rect(0, 0, cx - R, H, blk);
    hud.rect(cx + R, 0, W - cx - R, H, blk);
    hud.rect(cx - R, 0, 2 * R, cy - R, blk);
    hud.rect(cx - R, cy + R, 2 * R, H - cy - R, blk);
    hud.setTexture(vm.scopeTex);
    hud.rectTex(cx - R, cy - R, 2 * R, 2 * R, 0, 0, 1, 1, blk);

    // reticle: thin crosshair near the centre, thick outer bars, mil dots
    Vec4 ink(0.02f, 0.02f, 0.02f, 0.93f * f);
    float thin = 1.3f, thick = 5.0f, innerR = 0.30f * R, gap = 3.0f, outerR = R * 0.985f;
    hud.rect(cx - outerR, cy - thick * 0.5f, outerR - innerR, thick, ink);           // thick outer bars
    hud.rect(cx + innerR, cy - thick * 0.5f, outerR - innerR, thick, ink);
    hud.rect(cx - thick * 0.5f, cy - outerR, thick, outerR - innerR, ink);
    hud.rect(cx - thick * 0.5f, cy + innerR, thick, outerR - innerR, ink);
    hud.rect(cx - innerR, cy - thin * 0.5f, innerR - gap, thin, ink);                // thin inner lines with a centre gap
    hud.rect(cx + gap, cy - thin * 0.5f, innerR - gap, thin, ink);
    hud.rect(cx - thin * 0.5f, cy - innerR, thin, innerR - gap, ink);
    hud.rect(cx - thin * 0.5f, cy + gap, thin, innerR - gap, ink);
    for (int i = 1; i <= 5; i++) {                                                   // mil-dot ticks on the thin part
        float o = i * 0.05f * R;
        if (o > innerR - 4) break;
        hud.rect(cx - 1.7f + o, cy - 1.7f, 3.4f, 3.4f, ink);
        hud.rect(cx - 1.7f - o, cy - 1.7f, 3.4f, 3.4f, ink);
        hud.rect(cx - 1.7f, cy - 1.7f + o, 3.4f, 3.4f, ink);
        hud.rect(cx - 1.7f, cy - 1.7f - o, 3.4f, 3.4f, ink);
    }
    // zoom step + breath reserve
    float ratio = std::tan(deg2rad(80.0f) * 0.5f) / std::tan(deg2rad(vm.zoomFov) * 0.5f);
    char zb[16];
    snprintf(zb, sizeof(zb), "%dX", (int)(ratio + 0.5f));
    hud.text(fontSmall, cx - R * 0.72f, cy + R * 0.40f, 0.50f, Vec4(0.85f, 0.88f, 0.85f, 0.75f * f), zb);
    if (vm.breath < 0.999f) {
        hud.rect(cx - 60, cy + R * 0.80f, 120, 3, Vec4(0, 0, 0, 0.5f * f));
        hud.rect(cx - 60, cy + R * 0.80f, 120 * vm.breath, 3, Vec4(0.85f, 0.88f, 0.85f, 0.8f * f));
    }
}


// ====================================================================================================
//  Attachments (plan 1.3): B cycles the optic, N the suppressor, H the foregrip. The state lives in WeaponState
//  (optic / suppressor / grip); everything else is derived from it (weapon_logic.cpp has the rules).
// ====================================================================================================
int Game::opticNow() const {
    return weaponOpticOf(curWeapon, weapons[curWeapon].optic);
}

void Game::cycleOptic() {
    WeaponState& w = weapons[curWeapon];
    const WeaponDef& def = WEAPONS[curWeapon];
    if (state != ST_PLAY || def.kind == 1 || w.reloading || w.switchTimer > 0.0f) return;
    // Looking through a scope, B steps its magnification like the wheel. Guns whose only sight is a scope do so at any time.
    if (opticNow() == OPT_SCOPE && (vm.scoped || !weaponOpticMask(curWeapon))) {
        vm.zoomStep ^= 1;
        float z=def.adsFov*(vm.zoomStep?.5f:1.0f);
        int zoom=(int)(std::tan(deg2rad(g_set.fov)*.5f)/std::tan(deg2rad(z)*.5f)+.5f);
        addFeed("SCOPE: "+std::to_string(zoom)+"X", Vec3(0.75f, 0.9f, 1.0f));
        return;
    }
    if (pvpEvolutionOn()) return;
    if (!weaponOpticMask(curWeapon)) { addFeed("NO OPTIC RAIL ON THIS WEAPON", Vec3(0.9f, 0.7f, 0.4f)); return; }
    if(w.armoryConfigured){addFeed("EDIT BUILD IN LOADOUTS / APPLIES NEXT SPAWN",{.9f,.75f,.45f});return;}
    int nx = weaponNextOptic(curWeapon, opticNow());
    w.optic = nx;
    static const char* N[OPT_COUNT] = {"IRON SIGHTS", "RED DOT", "ACOG 2.4X", "SCOPE"};
    addFeed(std::string("OPTIC: ") + N[nx], Vec3(0.75f, 0.9f, 1.0f));
    audio.play(SND_EQUIP, 0.30f, 0.0f, 1.6f);
}

void Game::toggleSuppressor() {
    if (pvpEvolutionOn()) return;
    if(weapons[curWeapon].armoryConfigured){addFeed("EDIT BUILD IN LOADOUTS / APPLIES NEXT SPAWN",{.9f,.75f,.45f});return;}
    if(gameMode==MODE_EXTRACTION) {addFeed("FIELD LOADOUT / ATTACHMENTS LOCKED",{.8f,.75f,.5f});return;}
    if(curWeapon==W_SPECTRE) { addFeed("INTEGRAL SUPPRESSOR - ALWAYS QUIET",Vec3(.75f,.9f,1)); return; }
    WeaponState& w = weapons[curWeapon];
    if (state != ST_PLAY || WEAPONS[curWeapon].kind != 0 || w.reloading || w.switchTimer > 0.0f) return;
    if (!weaponCanSuppress(curWeapon)) { addFeed("NO SUPPRESSOR FOR THIS WEAPON", Vec3(0.9f, 0.7f, 0.4f)); return; }
    w.suppressor = !w.suppressor;
    addFeed(w.suppressor ? "SUPPRESSOR ON  (-8% DAMAGE, QUIET)" : "SUPPRESSOR OFF", Vec3(0.75f, 0.9f, 1.0f));
    audio.play(SND_EQUIP, 0.30f, 0.0f, 0.8f);
}

void Game::toggleGrip() {
    if (pvpEvolutionOn()) return;
    if(weapons[curWeapon].armoryConfigured){addFeed("EDIT BUILD IN LOADOUTS / APPLIES NEXT SPAWN",{.9f,.75f,.45f});return;}
    if(gameMode==MODE_EXTRACTION) {addFeed("FIELD LOADOUT / ATTACHMENTS LOCKED",{.8f,.75f,.5f});return;}
    WeaponState& w = weapons[curWeapon];
    if (state != ST_PLAY || WEAPONS[curWeapon].kind != 0 || w.reloading || w.switchTimer > 0.0f) return;
    if (!weaponCanGrip(curWeapon)) { addFeed("NO FOREGRIP FOR THIS WEAPON", Vec3(0.9f, 0.7f, 0.4f)); return; }
    w.grip = !w.grip;
    addFeed(w.grip ? "FOREGRIP ON  (-20% RECOIL, SLOWER ADS)" : "FOREGRIP OFF", Vec3(0.75f, 0.9f, 1.0f));
    audio.play(SND_EQUIP, 0.30f, 0.0f, 1.1f);
}

// small rail sights + a suppressor can, built once from the same gun models the viewmodel uses (mount points are measured on the meshes)
void Game::buildAttachmentMeshes() {
    if (vm.attBuilt) return;
    vm.attBuilt = true;
    const Vec3 dark(.16f,.18f,.20f), metal(.32f,.35f,.38f);
    for(int optic=0;optic<2;optic++) {
        MeshBuilder b;buildRailOpticModel(b,optic!=0);
        vm.attOptic[optic]=b.build();
    }
    {   // Folding rear iron, used when a baked optical sight is removed.
        MeshBuilder b;
        b.addBox({0,.003f,0},{.034f,.006f,.018f},metal);
        for(int side:{-1,1})b.addBox({side*.011f,.010f,0},{.007f,.016f,.007f},dark);
        vm.attOptic[2]=b.build();
    }
    {   // suppressor can: a capsule from the muzzle forward (-Z)
        MeshBuilder b;
        b.addCapsule(Vec3(0, 0, -0.012f), Vec3(0, 0, -SUPPRESSOR_CAN_LEN + 0.020f), 0.0225f, 14, metal * 0.8f);
        vm.attSupp = b.build();
    }
    for (int w = 0; w < WEAPON_COUNT; w++) {
        vm.attOk[w] = false;
        vm.attMuzzleP[w] = geoFor(w).muzzle;
        vm.attGripP[w]=Vec3(0,-.035f,geoFor(w).gripL.z);
        if (!weaponOpticMask(w) && !weaponCanSuppress(w)) continue;
        vm.attMountP[w] = armoryWeaponSockets(w).optic;
        vm.attOk[w] = true;
    }
    {
        MeshBuilder b;b.addRoundedBox({0,-.045f,0},{.035f,.09f,.04f},.008f,dark,2);
        b.addBox({0,0,0},{.045f,.018f,.06f},metal);vm.attGrip=b.build();
    }
}

void Game::drawAttachments(const Mat4& model) {
    if (!vm.attBuilt) buildAttachmentMeshes();
    const int wi = curWeapon;
    if (WEAPONS[wi].kind != 0 || !vm.attOk[wi]) return;
    const WeaponState& w = weapons[wi];
    auto part = [&](const Mesh& m, const Mat4& mm, float rough) {
        if (!m.indexCount) return;
        vmShader.setMat4("uModel", mm);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texMetal.id);
        vmShader.set1i("uUseNormal", 0);
        vmShader.set1f("uRough", rough);
        vmShader.set3f("uBaseColor", Vec3(1, 1, 1));
        m.draw();
    };
    // optic on the rail: only when it differs from the sight the model already carries, and not while looking through it (it would fill the view)
    int o = opticNow();
    if (o != weaponStockOptic(wi) && (o == OPT_REDDOT || o == OPT_ACOG) && adsT < 0.12f)
        part(vm.attOptic[o == OPT_REDDOT ? 0 : 1], model * Mat4::translation(vm.attMountP[wi]), 0.45f);
    if (w.suppressor && weaponCanSuppress(wi))
        part(vm.attSupp, model * Mat4::translation(vm.attMuzzleP[wi]), 0.40f);
    if(w.grip&&weaponCanGrip(wi))part(vm.attGrip,model*Mat4::translation(vm.attGripP[wi]),.65f);
}
