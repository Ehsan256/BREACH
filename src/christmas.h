#pragma once
#include "math.h"
#include <functional>
#include <string>
#include <vector>

constexpr int CHRISTMAS_MAX_PLAYERS=16,CHRISTMAS_MAX_SNOWBALLS=32,CHRISTMAS_MAX_MARSHMALLOWS=8;
constexpr int CHRISTMAS_SNOW_START=5,CHRISTMAS_SNOW_MAX=8;
constexpr float CHRISTMAS_TURN_SECONDS=300.f,CHRISTMAS_PREP_SECONDS=8.f,CHRISTMAS_INTERVAL_SECONDS=6.f;
constexpr float CHRISTMAS_SIEGE_SECONDS=180.f,CHRISTMAS_KINGDOM_SECONDS=120.f,CHRISTMAS_SANTA_HEALTH=1000.f;
constexpr float CHRISTMAS_RESPAWN_SECONDS=2.f,CHRISTMAS_SNOW_SPEED=65.f,CHRISTMAS_SNOW_GRAVITY=12.f;
constexpr float CHRISTMAS_RUSH_SECONDS=3.f,CHRISTMAS_RUSH_COOLDOWN=12.f,CHRISTMAS_RUSH_SPEED=1.65f;
constexpr float CHRISTMAS_DOG_SECONDS=5.f;
constexpr float CHRISTMAS_SIEGE_RIFLE_DAMAGE=28.f,CHRISTMAS_COOKIE_REGEN_DELAY=4.f,CHRISTMAS_COOKIE_REGEN_RATE=14.f;
constexpr float CHRISTMAS_GUARD_SECONDS=4.f,CHRISTMAS_GUARD_COOLDOWN=20.f,CHRISTMAS_GUARD_HEALTH=45.f;
constexpr float CHRISTMAS_SNOW_BLUR=3.5f,CHRISTMAS_MAX_BLUR=6.f,CHRISTMAS_SNOW_FREEZE=1.f;
// One transform keeps authored geometry, gameplay regions and network bounds
// aligned as the journey grows. Weapon ranges and movement speeds are metres.
constexpr float CHRISTMAS_Z_SCALE=1.3f;
constexpr float christmasZ(float authoredZ){return authoredZ*CHRISTMAS_Z_SCALE;}
inline Vec3 christmasStretchZ(Vec3 p){p.z=christmasZ(p.z);return p;}
constexpr float CHRISTMAS_WORLD_HALF_X=150.f,CHRISTMAS_WORLD_HALF_Z=christmasZ(450.f);
constexpr float CHRISTMAS_WORLD_MAX_Z=1060.f,CHRISTMAS_KINGDOM_START_Z=600.f;
constexpr float CHRISTMAS_FLIGHT_HALF_X=120.f,CHRISTMAS_FLIGHT_HALF_Z=christmasZ(400.f);
constexpr float CHRISTMAS_START_Z=christmasZ(-420.f),CHRISTMAS_FINISH_Z=christmasZ(415.f),CHRISTMAS_HOUSE_BACK_Z=christmasZ(440.f);
constexpr float CHRISTMAS_CHECKPOINT_Z[5]={christmasZ(-300.f),christmasZ(-150.f),0.f,christmasZ(150.f),christmasZ(300.f)};
const Vec3 CHRISTMAS_SHELTERS[5]={{-28,0,CHRISTMAS_CHECKPOINT_Z[0]},{35,0,CHRISTMAS_CHECKPOINT_Z[1]},{-38,0,0},{30,0,CHRISTMAS_CHECKPOINT_Z[3]},{-20,0,CHRISTMAS_CHECKPOINT_Z[4]}};
enum ChristmasPhase { CHRISTMAS_WAITING,CHRISTMAS_PREPARATION,CHRISTMAS_ACTIVE,CHRISTMAS_INTERMISSION,CHRISTMAS_FINISHED };
enum ChristmasStage { CHRISTMAS_HUNT,CHRISTMAS_SIEGE,CHRISTMAS_KINGDOM };
constexpr int CHRISTMAS_ALL_STAGES=-1;
enum ChristmasLife { CHRISTMAS_ALIVE,CHRISTMAS_RESPAWNING,CHRISTMAS_ESCAPED,CHRISTMAS_ELIMINATED };
using ChristmasLOS=std::function<bool(const Vec3&,const Vec3&)>;

struct ChristmasPlayer {
    int id=0,life=0,status=CHRISTMAS_ALIVE,score=0,kills=0,escapes=0,deaths=0,siegeKills=0;
    int admission=0; // New roster record only; ordinary reconnects/lives retain it.
    int progressMask=0,snowballs=CHRISTMAS_SNOW_START,lastRequest=0;
    bool connected=true,served=false,bot=false;
    bool arrived=false;
    int arrivalSerial=0,teleportSerial=0;
    float respawn=0,throwReady=0,refillReady=0,lastKillAward=-100;
    // Host-only retirement order; retained wire state stays bounded to16.
    int departedTurn=0;
    float departedAt=0;
    float rushLeft=0,rushCooldown=0,guardLeft=0,guardCooldown=0,guardHealth=0,guardPulse=0,snowAwardCooldown=0;
    int snowAwards=0; // At most ten distraction points per turn, even across deaths.
    int cookieGun=0,cookieOwned=0,cookieMag[3]={0,0,0},cookieReserve[3]={0,0,0},lootMask=0;
    float gunCooldown=0,gunReload=0;
    int gunShot=0,gunHit=0,materials=0,houseSupplyMask=0;
    Vec3 gunFrom,gunTo;
    Vec3 pos;
};
struct ChristmasSnowball { int id=0,owner=0,life=0;Vec3 pos,vel;float age=0; };
struct ChristmasMarshmallow { int id=0,owner=0,life=0,stageSerial=0;Vec3 pos,vel;float age=0; };
struct ChristmasDog { int id=0,target=-1,life=0;float age=0,yaw=0;Vec3 pos,vel,renderPos; };
struct ChristmasState {
    int epoch=0,seq=0,phase=CHRISTMAS_WAITING,turn=0,santaId=-1,winner=-1,event=0;
    int nextTurn=0,nextBall=1,lastSnowHit=-1;
    int dogCharges=0,dogsLaunched=0;std::vector<ChristmasDog> dogs;
    int stage=CHRISTMAS_HUNT,stageSerial=0,roundWinner=-1,cycle=0;
    int stageSelection=CHRISTMAS_ALL_STAGES;
    int siegeCookies=0,siegeSantaKills=0,siegeCookieKills=0,siegeWinner=-1;
    float prepLeft=0,santaHealth=CHRISTMAS_SANTA_HEALTH;
    int trapsMask=0,trapSpentMask=0;
    float trapSlowLeft=0;
    unsigned seed=1;
    bool paused=true,started=false;
    float clock=0,phaseLeft=0,blur=0,snowHitPulse=0,santaFreeze=0;
    Vec3 sleighPos=christmasStretchZ({-35,32,-340}),sleighVel,flightTarget=christmasStretchZ({35,32,-330});
    float sleighYaw=0,flightTime=0,nextFlight=0;
    std::vector<ChristmasPlayer> players;
    std::vector<int> order;
    std::vector<ChristmasSnowball> balls;
    std::vector<ChristmasMarshmallow> marshmallows;
    // Transport/presentation fields, never accepted as client authority.
    float sync=0,receivedAge=0;
    Vec3 renderSleigh=christmasStretchZ({-35,32,-340});
    ChristmasPlayer* find(int id);
    const ChristmasPlayer* find(int id)const;
    bool isSanta(int id)const{return started&&id==santaId&&santaId>0;}
    bool alive(int id)const;
    bool escaped(int id)const;
    bool fighting()const{return started&&phase==CHRISTMAS_ACTIVE&&!paused&&prepLeft<=0;}
    int connectedCount()const;
    int remainingTurns()const;
    int liveCookies()const;
    int escapedCookies()const;
    int santaGoal()const{return siegeCookies>1?10:5;}
    int cookieGoal()const{return siegeCookies+2;}
    void refreshDogs();
    void reset(int newEpoch,unsigned randomSeed=1);
    bool start(const std::vector<int>& roster);
    bool admit(int id,int previousLife=0,bool bot=false);
    bool disconnect(int id);
    bool pose(int id,const Vec3& position);
    bool fatal(int victim,int killer);
    bool damageSanta(float damage);
    bool throwSnow(int id,int request,const Vec3& origin,const Vec3& direction,const ChristmasLOS& los={});
    bool refillSnow(int id);
    bool useAbility(int id,int request,int kind); // 3 icing guard; former rush requests are rejected.
    bool throwDog(int id,int request,const Vec3& direction);
    bool dogReveals(int id)const;
    float moveScale(int id)const;
    float absorbGuard(int id,float damage); // Returns remaining damage.
    void tick(float dt,const ChristmasLOS& los={});
    void finish();
    void endTurn(int winningTeam=-1);
    void endSiege();
    void beginNextTurn();
    void beginStage(int nextStage);
};
Vec3 christmasCookieSpawn(int id);
Vec3 christmasHouseSpawn(int id);
Vec3 christmasSantaGroundSpawn();
bool christmasHouseContains(const Vec3&);
bool christmasHoneyLakeContains(const Vec3&);
const char* christmasPhaseName(int);
const char* christmasStageName(int);
const char* christmasStageSelectionName(int);
std::string christmasEncode(const ChristmasState&);
bool christmasDecode(const std::string&,int epoch,ChristmasState&);
class Game;
int runChristmasTests(Game&);
