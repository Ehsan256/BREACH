#pragma once
#include "math.h"
#include <vector>

struct WorldBounds;
struct PvpMatch;
struct NetPlayer;
class Game;

bool pvpHudEnabled(bool matchActive,bool networkActive,bool cooperative,bool extraction);
bool pvpHudFriendly(bool freeForAll,int localTeam,int otherTeam);
bool pvpWorldMarkerVisible(bool pvp,bool friendly,bool alive,bool present=true);
Vec2 pvpMapForward(float yaw);
int pvpMapElevation(float targetY,float localY);

struct PvpMapTransform {
    float x=0,y=0,size=1,span=1,minX=0,minZ=0,padX=0,padZ=0;
    // Player-up view: world offsets from the focus are rotated and centred in the square.
    bool rotate=false;float focusX=0,focusZ=0,c=1,s=0;
    bool round=false;       // circular map inscribed in the square
    Vec2 clampInside(Vec2 p,float margin) const;   // keeps a screen point on the map face
    Vec2 project(const Vec3& p,bool clamp=true,float margin=6) const;
    Vec2 dir(const Vec2& d) const {return rotate?Vec2(c*d.x-s*d.y,s*d.x+c*d.y):d;}
};
PvpMapTransform pvpMapTransform(const WorldBounds& bounds,float x,float y,float size);

struct PvpRadarContact {
    int id=0;bool friendly=false,heading=false;
    Vec3 pos;float yaw=0;
};
// A LAN match uses its actual human peer list and authoritative match life/team
// state. Offline fixtures retain match participants without inventing net peers.
std::vector<PvpRadarContact> pvpRadarContacts(const PvpMatch& match,const std::vector<NetPlayer>& peers,int localId,int localTeam,bool networkActive,bool rawFfa);

constexpr float PVP_RADAR_NEAR_METRES=18.f;
constexpr float PVP_RADAR_REGION_METRES=24.f;
struct PvpRadarIntel {
    // Only friendlies and enemies explicitly authorized by a current drone
    // retain an identity, heading, floor or precise position in the minimap.
    std::vector<PvpRadarContact> exact;
    std::vector<Vec3> regions;
    bool nearby=false;
};
PvpRadarIntel pvpRadarIntel(const std::vector<PvpRadarContact>& contacts,const Vec3& localPosition,const std::vector<int>& revealedIds);
int runPvpVisibilityTests(Game& game);
