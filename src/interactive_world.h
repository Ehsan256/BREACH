#pragma once
// Interactive building glass + doors (graphics/windows/doors branch).
// Every GK_WINDOW manifest item becomes a transparent, breakable glass pane;
// every GK_DOOR becomes a hinged leaf the player opens/closes with E.
// Registry is rebuilt by buildManifest on each map build; colliders are
// appended during level build and registered dynamic in buildCollisionGrid.
#include "math.h"
#include <vector>

struct IwPane {
    Vec3 base{0,0,0};      // centre of the sill (bottom edge centre)
    Vec3 dir{1,0,0};       // along-pane horizontal direction
    Vec3 nrm{0,0,1};       // pane normal
    float w=1.2f, h=1.2f;
    Vec3 tint{0.75f,0.85f,0.9f};
    int collider=-1;
    float hp=25.0f;
    bool broken=false;
    float crack=0.0f;      // 0 intact .. 1 heavily cracked (pre-break hits)
    Vec3 crackAt{0,0,0};   // local uv of first crack centre
};
struct IwDoor {
    Vec3 base{0,0,0};      // centre of the doorway at floor level
    Vec3 dir{1,0,0};       // along-doorway direction (closed leaf direction)
    Vec3 nrm{0,0,1};
    float w=1.6f, h=2.3f;
    Vec3 tint{0.45f,0.38f,0.3f};
    int mat=4;             // MAT_WOOD default; manifest mat kept for leaf look
    int collider=-1;
    float angle=0.0f;      // radians, 0 closed .. ~1.75 open
    float target=0.0f;
    float swing=1.0f;      // +1 / -1 hinge swing side (away from opener)
    bool open=false;
    float creakT=0.0f;
};

std::vector<IwPane>& iwPanes();
std::vector<IwDoor>& iwDoors();
void iwReset();
// colliderIndex: index into Game::colliders already appended by the caller.
int iwAddWindow(const Vec3& base, float yawDeg, float w, float h, const Vec3& tint, int colliderIndex);
int iwAddDoor(const Vec3& base, float yawDeg, float w, float h, const Vec3& tint, int mat, int colliderIndex);
void iwColliderIndices(std::vector<int>& out);
// AABB for a pane / for a door leaf at its current angle.
AABB iwPaneBox(const IwPane& p);
AABB iwDoorBox(const IwDoor& d);
// Ray vs intact panes / closed-ish doors. Returns index or -1, t = distance.
int iwRayPane(const Vec3& ro, const Vec3& rd, float maxT, float& tOut, Vec3& hitOut);
int iwRayDoor(const Vec3& ro, const Vec3& rd, float maxT, float& tOut);
int iwNearestDoor(const Vec3& feet, float maxDist);   // door index or -1
// Pure state helpers (unit-tested, no Game needed).
bool iwDamagePane(IwPane& p, float dmg, const Vec3& hit);  // true if this hit broke it
void iwSetDoor(IwDoor& d, bool open, const Vec3& openerPos);
void iwStepDoor(IwDoor& d, float dt);                       // animate angle toward target
