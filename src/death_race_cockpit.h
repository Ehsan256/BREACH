#pragma once
#include "death_race.h"
#include <functional>
struct Shader;
struct DeathRaceInstruments {
    float speed=0,rpm=0,nitro=0,armor=0;
    int gear=0; // -1 reverse, 0 neutral, 1..5 forward
    bool powered=false,boost=false,braking=false,critical=false;
};
DeathRaceInstruments deathRaceInstruments(const DeathRaceCar&,const DeathRaceConfig&);
Mat4 deathRaceSteering(float steer);
Mat4 deathRacePedal(int pedal,float amount);
void drawDeathRaceCockpit(Shader&,const DeathRaceCar&,const DeathRaceConfig&,bool shadow,const Vec3& eye);

// ---- Seat eye heights (car-local metres) -----------------------------------
// The seat anchors in deathRaceSeat() sit at cushion height (driver y=1.10,
// gunner y=1.85) and deathRaceBody() drops 0.55 below them, so stacking the
// standing-operator eye offset (1.45) put the driver eye at y=2.00 -- just
// under the roof underside (2.225) with the rear sightline crossing the roof
// slab -- and the gunner eye at y=2.75. These are the seated eye heights the
// camera, shot-origin validation and head placement should all share:
// driver 2.00 is the original high first-person view (standing operator offset
// on the seat), under the roof underside (2.225); gunner 2.65 sits inside the head hitbox (2.40..2.85)
// and sees over the roof (top ~2.36) to the hood.
constexpr float DEATH_RACE_DRIVER_EYE_Y=2.00f;
constexpr float DEATH_RACE_GUNNER_EYE_Y=2.65f;
// Eye position in car-local space (x/z match the seat anchors).
Vec3 deathRaceEyeLocal(int role);
// Eye height above the deathRaceBody() root, for player.eye / eyeTarget:
// driver 2.00-(1.10-0.55)=1.45, gunner 2.65-(1.85-0.55)=1.35.
float deathRaceEyeOffset(int role);
// World-space eye for a seat (swap blending stays with the caller).
Vec3 deathRaceEye(const DeathRaceCar&,int role);

// ---- Local view: first person (default), chase cam, hold look-back --------
// Render-only and local-only: nothing here is simulated or sent on the wire,
// and aim/shots keep using the seated eye above. The state lives in
// death_race_cockpit.cpp so render/glass can read it without a Game field;
// input glue feeds deathRaceViewUpdate() once per frame.
struct DeathRaceViewState {
    bool chase=false;      // toggled with V; first person is the default
    float blend=0;         // 0 = first person, 1 = chase (smoothed)
    bool lookBack=false;   // held look-back (glue: hold the ping binding)
    float chaseDist=7.59f; // smoothed eye->chase distance; pulled in fast by walls, eased back out
};
DeathRaceViewState& deathRaceViewState();
void deathRaceViewReset();
// togglePressed: V edge this frame. lookBackHeld: look-back key currently
// down. Call only while seated and playing; dt in seconds.
void deathRaceViewUpdate(bool togglePressed,bool lookBackHeld,float dt);
// True while the camera is still in/near the cabin, so the own roof,
// headrest and gunner seat should be hidden (they would fill the screen).
bool deathRaceViewInCabin();
struct DeathRaceCamera { Vec3 pos,forward; };
// World-obstacle probe for the chase camera: true + hit distance when the
// ray from the seat eye toward the desired chase position is blocked.
// Empty callback = no collision (the pre-existing behaviour; tests stay pure).
using DeathRaceCameraObstacle=std::function<bool(const Vec3& origin,const Vec3& dir,float maxDist,float& hitDist)>;
// Blend the first-person camera (fpPos/fpForward, already including shake
// and viewOffset) toward a chase camera behind/above the seat eye, orbiting
// with the player's yaw so gunner aim and the crosshair stay aligned.
// lookBack flips the view direction 180 degrees in either mode. When blend
// is 0 and lookBack is off this returns the FP camera unchanged.
DeathRaceCamera deathRaceViewCamera(const DeathRaceCar&,int role,float yaw,float pitch,
                                    const Vec3& fpPos,const Vec3& fpForward,
                                    const DeathRaceCameraObstacle& obstacle={});
