#pragma once
#include "math.h"
#include <functional>
#include <string>
#include <vector>

constexpr int CHRISTMAS_MAX_PLAYERS=16,CHRISTMAS_MAX_SNOWBALLS=32;
constexpr int CHRISTMAS_SNOW_START=5,CHRISTMAS_SNOW_MAX=8;
constexpr float CHRISTMAS_TURN_SECONDS=300.f,CHRISTMAS_PREP_SECONDS=8.f,CHRISTMAS_INTERVAL_SECONDS=6.f;
constexpr float CHRISTMAS_RESPAWN_SECONDS=2.f,CHRISTMAS_SNOW_SPEED=65.f,CHRISTMAS_SNOW_GRAVITY=12.f;
constexpr float CHRISTMAS_START_Z=-420.f,CHRISTMAS_FINISH_Z=415.f;
constexpr float CHRISTMAS_CHECKPOINT_Z[5]={-300.f,-150.f,0.f,150.f,300.f};
const Vec3 CHRISTMAS_SHELTERS[5]={{-28,0,-300},{35,0,-150},{-38,0,0},{30,0,150},{-20,0,300}};
enum ChristmasPhase { CHRISTMAS_WAITING,CHRISTMAS_PREPARATION,CHRISTMAS_ACTIVE,CHRISTMAS_INTERMISSION,CHRISTMAS_FINISHED };
enum ChristmasLife { CHRISTMAS_ALIVE,CHRISTMAS_RESPAWNING,CHRISTMAS_ESCAPED };
using ChristmasLOS=std::function<bool(const Vec3&,const Vec3&)>;

struct ChristmasPlayer {
    int id=0,life=0,status=CHRISTMAS_ALIVE,score=0,kills=0,escapes=0,deaths=0;
    int progressMask=0,snowballs=CHRISTMAS_SNOW_START,lastRequest=0;
    bool connected=true,served=false;
    float respawn=0,throwReady=0,refillReady=0,lastKillAward=-100;
    Vec3 pos;
};
struct ChristmasSnowball { int id=0,owner=0,life=0;Vec3 pos,vel;float age=0; };
struct ChristmasState {
    int epoch=0,seq=0,phase=CHRISTMAS_WAITING,turn=0,santaId=-1,winner=-1,event=0;
    int nextTurn=0,nextBall=1,lastSnowHit=-1;
    unsigned seed=1;
    bool paused=true,started=false;
    float clock=0,phaseLeft=0,blur=0,snowHitPulse=0;
    Vec3 sleighPos={-35,32,-340},sleighVel,flightTarget={35,32,-330};
    float sleighYaw=0,flightTime=0,nextFlight=0;
    std::vector<ChristmasPlayer> players;
    std::vector<int> order;
    std::vector<ChristmasSnowball> balls;
    // Transport/presentation fields, never accepted as client authority.
    float sync=0,receivedAge=0;
    Vec3 renderSleigh={-35,32,-340};
    ChristmasPlayer* find(int id);
    const ChristmasPlayer* find(int id)const;
    bool isSanta(int id)const{return started&&id==santaId&&santaId>0;}
    bool alive(int id)const;
    bool escaped(int id)const;
    bool fighting()const{return started&&phase==CHRISTMAS_ACTIVE&&!paused;}
    int connectedCount()const;
    int remainingTurns()const;
    void reset(int newEpoch,unsigned randomSeed=1);
    bool start(const std::vector<int>& roster);
    bool admit(int id);
    bool disconnect(int id);
    bool pose(int id,const Vec3& position);
    bool fatal(int victim,int killer);
    bool throwSnow(int id,int request,const Vec3& origin,const Vec3& direction,const ChristmasLOS& los={});
    bool refillSnow(int id);
    void tick(float dt,const ChristmasLOS& los={});
    void finish();
    void endTurn();
    void beginNextTurn();
};
Vec3 christmasCookieSpawn(int id);
bool christmasHouseContains(const Vec3&);
const char* christmasPhaseName(int);
std::string christmasEncode(const ChristmasState&);
bool christmasDecode(const std::string&,int epoch,ChristmasState&);
class Game;
int runChristmasTests(Game&);
