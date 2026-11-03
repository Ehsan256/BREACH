#pragma once
#include "math.h"
#include <array>
#include <cmath>

class Game;
struct MapDef;

// Authored world-space contract shared by the map, Castel and outdoor fire support.
namespace WoodenPalace {
constexpr float minX=-104.f, maxX=104.f, minZ=-78.f, maxZ=78.f;
constexpr float castleFront=42.f, castleBack=96.f, castleHalfZ=46.f;
constexpr float floorHeight=5.f, roofY=20.5f;
constexpr int floorCount=4;
constexpr float stairFootX=77.f, stairZ=30.f, stairWidth=4.f;
constexpr float stairTread=.42f, stairRiser=.29f, stairLanding=1.8f;
constexpr int stairSteps=18;
constexpr float stairRun=stairSteps*stairTread;
constexpr float stairEndX=stairFootX-stairRun-stairLanding;
inline float side(int team) { return team==0?-1.f:1.f; }
inline Vec3 flag(int team) { return {side(team)*86.f,15.f,0.f}; }
inline Vec3 stairFoot(int team,int route,int floor) {
    return {side(team)*stairFootX,floorHeight*floor,route==0?-stairZ:stairZ};
}
inline bool insideCastle(const Vec3& p,int team) {
    const float x=p.x*side(team);
    return x>=castleFront-.5f && x<=castleBack+.5f && std::fabs(p.z)<=castleHalfZ+.5f;
}
inline bool courtyard(const Vec3& p) {
    return p.x>minX+1.f && p.x<maxX-1.f && p.z>minZ+1.f && p.z<maxZ-1.f
        && p.y>=-1.f && p.y<=1.5f && !insideCastle(p,0) && !insideCastle(p,1);
}
// Optional side-route hazards, deliberately clear of spawn rooms, stair landings,
// flag circles and primary doorways. kind 0 = powder keg, 1 = pressure trap.
struct HazardAnchor { Vec3 pos; int kind; };
inline std::array<HazardAnchor,28> hazards() {
    std::array<HazardAnchor,28> out{}; int i=0;
    for(int team=0;team<2;team++) {
        const float s=side(team);
        for(int floor=0;floor<4;floor++) {
            out[i++]={{s*55.f,floor*floorHeight,18.f},0};
            out[i++]={{s*81.f,floor*floorHeight,-18.f},0};
            out[i++]={{s*65.f,floor*floorHeight,-9.f},1};
        }
        out[i++]={{s*24.f,0.f,38.f},0};
        out[i++]={{s*27.f,0.f,-43.f},1};
    }
    return out;
}
}

int woodenPalaceMapId();
inline bool woodenPalaceInsideCastle(const Vec3& p,int team=-1) {
    return team<0?(WoodenPalace::insideCastle(p,0)||WoodenPalace::insideCastle(p,1)):WoodenPalace::insideCastle(p,team);
}
inline bool woodenPalaceCourtyard(const Vec3& p) { return WoodenPalace::courtyard(p); }
void woodenPalaceDefine(MapDef&);
void buildWoodenPalaceLevel(Game&);
int runWoodenPalaceTests(Game&);
