#pragma once
#include "math.h"
#include <cmath>

class Game;
struct MapDef;

// The complete playable hull stays in train-local coordinates. Only the scenery
// moves: collision, projectiles, LAN positions and navigation share this frame.
namespace TrainLayout {
constexpr float deckY=2.2f, roofY=6.2f;
constexpr float front=-128.f, rear=128.f, halfWidth=6.f, bodyHalfWidth=4.f;
constexpr float minX=-18.f, maxX=18.f, minZ=-138.f, maxZ=138.f;
constexpr float controlZ=-110.f, fallY=.7f;
constexpr int carCount=12;
constexpr float roofBridgeWidth=3.4f;
constexpr float stairWidth=1.65f, stairTread=.42f, stairLanding=1.2f;
constexpr int stairSteps=15;
constexpr float stairRun=stairTread*stairSteps;

inline float carMin(int i) { return i<=0?front:(i>=11?100.f:-100.f+(i-1)*20.f); }
inline float carMax(int i) { return i<=0?-100.f:(i>=11?rear:-80.f+(i-1)*20.f); }
inline float carCenter(int i) { return (carMin(i)+carMax(i))*.5f; }
inline int carAt(float z) {
    if(z<front||z>rear)return -1;
    if(z<-100.f)return 0;
    if(z>=100.f)return 11;
    return 1+clampInt((int)((z+100.f)/20.f),0,9);
}
inline bool openCar(int i) { return i==3||i==6||i==9; }
inline bool stairCar(int i) { return i==1||i==4||i==7||i==10; }
inline float stairX(int i) { return ((i/3)&1)?-2.65f:2.65f; }
inline Vec3 stairFoot(int i) { return {stairX(i),deckY,carCenter(i)-5.5f}; }
inline Vec3 control() { return {0,deckY,controlZ}; }
inline bool deckFootprint(const Vec3& p,float margin=0.f) {
    return std::fabs(p.x)<=halfWidth+margin && p.z>=front-margin && p.z<=rear+margin;
}
inline bool onTrain(const Vec3& p) {
    return deckFootprint(p,.15f) && p.y>=fallY && p.y<=roofY+5.f;
}
inline bool insideHome(const Vec3& p,int team) {
    if(team<0||team>1||std::fabs(p.x)>3.7f||p.y<deckY-.15f||p.y>deckY+2.f)return false;
    return team==0?(p.z>=108.f&&p.z<=126.f):(p.z>=-126.f&&p.z<=-116.f);
}
inline const char* carName(int i) {
    static const char* const names[carCount]={"LOCOMOTIVE","COMMAND","PASSENGER","HEAVY CARGO",
        "ARMORY","MESS CAR","OPEN FREIGHT","ENGINEERING","PASSENGER","SUPPLY DECK",
        "ROOF ACCESS","REAR GUARD"};
    return i>=0&&i<carCount?names[i]:"OFF TRAIN";
}
}

int trainMapId();
void trainDefine(MapDef&);
void buildTrainLevel(Game&);
