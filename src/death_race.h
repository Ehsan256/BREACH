#pragma once
#include "math.h"
#include "death_race_circuit.h"
#include <array>
#include <functional>
#include <string>
#include <vector>

// The vehicle simulation, seats and checkpoint rules share one coordinate
// system. Rendering never owns progress, health, roles or the finish result.
struct DeathRaceConfig {
    int laps=2;
    float countdown=5,seconds=480,health=1400,respawn=5,protection=1.5f;
    float topSpeed=30,reverseSpeed=8,acceleration=11,braking=24,grip=9,gravity=18;
    float inputLease=.35f,swapSeconds=.4f,recoveryHold=2;
    float nitroCapacity=100,nitroDrain=26,driveCharge=1.4f,driftCharge=8,nitroCooldown=1.2f,nitroSpeed=1.35f,nitroAcceleration=1.9f;
    float driftGrip=2.8f,driftMinimumSpeed=12,jumpReward=6,nearMissReward=3,ramReward=8,tireReward=6,wreckReward=22;
    float tireHealth=120,tireDamageMultiplier=.5f,zoneHealth=380,collisionDamage=1.2f,collisionThreshold=8;
    float pickupSeconds=22,pickupNitro=45,repairHealth=280,shieldSeconds=5,shieldReduction=.65f,airControl=.5f,landingDamage=2;
    float pursuitSpeed=.22f,pursuitCharge=5,draftSeconds=.9f;
};
struct DeathRaceTuning { const char* name;float DeathRaceConfig::* value;float minimum,maximum; };
const std::vector<DeathRaceTuning>& deathRaceTuning();
bool deathRaceParseConfig(const std::string&,DeathRaceConfig&,std::string* error=nullptr);
DeathRaceConfig deathRaceLoadConfig();
constexpr int DEATH_RACE_GATES=20;
// Fair start: weapons stay locked for the first seconds of racing and until
// the car has passed this many gates, whichever is later. Spawn protection
// at reset matches the time lock so nobody can be wrecked off the line.
constexpr float DEATH_RACE_WEAPONS_GRACE=8;
constexpr int DEATH_RACE_WEAPONS_GATE=2;
constexpr float DEATH_RACE_BLAST_HULL_CAP=320,DEATH_RACE_BLAST_TIRE_CAP=45;
constexpr float DEATH_RACE_BULLET_HULL=0.55f,DEATH_RACE_CREW_BLAST=0.5f;
constexpr int DEATH_RACE_LAUNCHERS_PER_LAP=2;
// Hitting whoever is in front pays nitro per point of damage.
constexpr float DEATH_RACE_BOUNTY=.12f;
// Pit crew, per second: hull points, and the share of one tyre or armour plate.
constexpr float DEATH_RACE_REPAIR_HULL=25,DEATH_RACE_REPAIR_TIRE=.25f,DEATH_RACE_REPAIR_ZONE=.15f;
// Callers tag weapon damage so balance scaling never touches crashes or
// other generic hull damage. Generic is the legacy default.
enum DeathRaceDamageKind { DR_DMG_GENERIC,DR_DMG_BULLET,DR_DMG_BLAST,DR_DMG_POTATO };
// Seated crew take half blast damage; the PvP damage path applies this.
inline float deathRaceCrewBlastDamage(float amount){return amount*DEATH_RACE_CREW_BLAST;}
enum DeathRacePhase { DR_WAITING,DR_COUNTDOWN,DR_RACING,DR_FINISHED };
enum DeathRaceRole { DR_NO_SEAT=-1,DR_DRIVER=0,DR_GUNNER=1 };
struct DeathRaceTrackPoint { Vec3 pos,tangent;float distance=0,halfWidth=7; };
const std::vector<DeathRaceTrackPoint>& deathRaceTrack();
float deathRaceTrackLength();
DeathRaceTrackPoint deathRaceTrackAt(float distance);
DeathRaceTrackPoint deathRaceProject(const Vec3& pos,float* lateral=nullptr);
bool deathRaceNearTrack(const Vec3& pos,float margin=0);
float deathRaceRoadHeight(float distance);
Vec3 deathRaceGate(int gate);
int deathRaceMapId();

struct DeathRaceInput { float throttle=0,steer=0;bool brake=false,recover=false,nitro=false,repair=false;int sequence=0; };
struct DeathRaceActor { int id=0,team=-1,life=0;bool alive=false,connected=false; };
constexpr int DEATH_RACE_PICKUPS=9;
enum DeathRaceAction { DR_EXCHANGE,DR_PULSE,DR_GUARD,DR_GRAPPLE,DR_OIL,DR_HORN,DR_TAUNT };
enum DeathRaceEvent { DR_NORMAL,DR_FRENZY,DR_MAGNET,DR_MOON };
enum DeathRaceCue { DR_QUIET,DR_LAUNCH,DR_SLINGSHOT,DR_DRIFT_EXIT,DR_FAST_LANE,DR_SERVICE,DR_RING,DR_COUNTER,DR_ESCAPED,DR_JAMMED,DR_PULSE_SENT,DR_GUARDED };
struct DeathRaceArcade {
    float pursuit=0,draft=0,draftLock=0,burst=0;
    float pulseCooldown=0,guardCooldown=0,warning=0,jam=0;
    int pulseFrom=-1;   // host only: the car whose pulse is on its way
    int cue=DR_QUIET,serial=0,ringMask=0,trackEvent=DR_NORMAL;
    bool launchArmed=false,throttleHeld=false;
};
struct DeathRaceSlick { Vec3 pos;float life=0; };
struct DeathRaceRush {
    float hook=0,hookCooldown=0,oilCooldown=0,skid=0,revenge=0;
    float resetCd=0;   // fair-reset cooldown left; replicated in the circuit wire suffix
    int oils=2,route=-1,planks=0;
    bool finalLap=false,trainStop=false;
    float mainRoad=0;  // host only: seconds back on the main road while branched
    std::array<DeathRaceSlick,2> slicks;
};
// The potato rides on the rear deck, behind the gunner's chair, so it never
// covers the road ahead. Its own crew can shoot it off before the fuse ends.
constexpr float DEATH_RACE_POTATO_HEALTH=6000,DEATH_RACE_POTATO_RADIUS=.6f;
inline Vec3 deathRacePotatoLocal(){return {0,1.30f,2.30f};}
struct DeathRacePotato {
    int carrier=-1,lastBlast=-1,blasts=0;
    float fuse=0,lock=0,next=0,health=0;
    bool touching=false;
};
struct DeathRaceWindow { int active=DR_NORMAL,next=DR_NORMAL;float seconds=0; };
DeathRaceWindow deathRaceWindow(int epoch,float time);
bool deathRaceFork(int gate);
DeathRaceTrackPoint deathRaceHoop(int ramp);
Mat4 deathRaceSeatRotation(float carYaw,float pitch,float roll,float aimYaw);
// Counted by the host, replicated, shown on the finish screen.
struct DeathRaceStats {
    float topSpeed=0,damage=0,bestLap=0,lapStart=0; // m/s, hull+tire points, seconds
    int hits=0,overtakes=0;
};
struct DeathRaceCar {
    Vec3 pos,vel;
    float yaw=0,pitch=0,roll=0,speed=0,steer=0,wheels=0,health=1400;
    float respawn=0,protect=0,recover=0,swap=0,checkpointAt=0,finishAt=-1;
    float driverDeadFor=0;int launchers=DEATH_RACE_LAUNCHERS_PER_LAP;
    int driver=0,gunner=0,revision=1,passed=0,destructions=0,event=0,lastDamager=0;
    bool grounded=true,driverAlive=false,gunnerAlive=false;
    float nitro=60,boostCooldown=0,driftTime=0,slip=0,acceleration=0,nearMissCooldown=0;
    bool boosting=false,drifting=false,braking=false;
    float acceleratorPedal=0,brakePedal=0;
    std::array<float,4> tires={{120,120,120,120}},zones={{380,380,380,380}};
    float shield=0,collisionCooldown=0,impact=0,airTime=0,airDistance=0,landing=0;
    int hitEvent=0,lastHitPart=-1,impactEvent=0,pickupEvent=0,lastPickup=-1,landingEvent=0;
    float pendingImpact=0;int pendingPart=0,jumpRewardGate=-1,surface=0;
    std::array<float,DEATH_RACE_PICKUPS> pickupTimers={};
    DeathRaceArcade arcade;
    DeathRaceRush rush;
    bool repairing=false;                 // pit crew at work: no shooting
    int horns=0,taunts=0,tauntBy=0;       // counters, so every PC hears each one once
    float shout=0;                        // host only: horn/taunt cooldown
    DeathRaceStats stats;
};
enum DeathRacePart { DR_FRONT,DR_REAR,DR_LEFT,DR_RIGHT,DR_TIRE_FL,DR_TIRE_FR,DR_TIRE_RL,DR_TIRE_RR,DR_BODY };
enum DeathRacePickupKind { DR_NITRO,DR_REPAIR,DR_SHIELD };
struct DeathRacePickup { Vec3 pos;int kind=0; };
const std::array<DeathRacePickup,DEATH_RACE_PICKUPS>& deathRacePickups();
Vec3 deathRaceWheel(int index);
Mat4 deathRaceTransform(const DeathRaceCar&);
int deathRaceSurface(const Vec3&);
using DeathRaceObstacle=std::function<bool(const Vec3&,float)>;
void deathRaceDrive(DeathRaceCar&,const DeathRaceInput&,float dt,const DeathRaceConfig&,const DeathRaceObstacle& blocked={});
Vec3 deathRaceSeat(const DeathRaceCar&,int role);
float deathRaceProgress(const DeathRaceCar&);
struct DeathRaceState {
    int epoch=0,sequence=0,phase=DR_WAITING,winner=-1,event=0;
    float time=0,left=480,countdown=5;
    DeathRaceConfig config;
    // Two shared crews, or three solo cars when exactly three people are on the
    // grid at the green light. The layout is locked for the rest of the race.
    static constexpr int MAX_CARS=3;
    float missing[MAX_CARS]={};   // seconds each car has had nobody present
    int carCount=2;
    int contactCar=-1;  // host only: who the potato carrier is touching (3 cars)
    std::array<DeathRaceCar,MAX_CARS> cars;
    DeathRacePotato potato;
    float finalAt=-1;
    // Shootable traps (hazard circuits). trapAt<0 = idle; spent = already
    // fired this lap. trapHits/trapLap are host only.
    static constexpr int TRAPS=3;
    std::array<float,TRAPS> trapAt={{-1,-1,-1}};
    std::array<bool,TRAPS> trapSpent={};
    std::array<int,TRAPS> trapLap={},trapHits={};
    int leader=-1;      // host only, for the overtake count
    int rivalOf(int team)const;   // nearest car ahead, else nearest behind
    float laneOffset(int team)const{return carCount==3?(team-1)*3.f:(team?2.6f:-2.6f);}
    bool triggerTrap(int trap,int actor);
    void hazardTick(float dt);
    void reset(int epoch,const DeathRaceConfig& config=DeathRaceConfig());
    void roster(const std::vector<DeathRaceActor>&);
    int teamOf(int id)const;
    int roleOf(int id)const;
    bool solo(int team)const;
    bool swap(int actor);
    bool use(int actor,int action);
    void rushTick(float dt);
    void rushContact(float dt,bool contact);
    void rushGate(int team);
    void arcadeTick(float dt,const std::array<DeathRaceInput,MAX_CARS>&);
    void arcadeCross(int team,Vec3 old,int gate);
    bool weaponsLive(int team)const;
    float weaponsLiveIn(int team)const;
    bool consumeLauncher(int actor);
    bool shootPotato(int actor,float amount);
    // Distance to the potato on the shooter's own car, or false.
    bool rayPotato(int actor,const DeathRaceCar& car,const Vec3& origin,const Vec3& dir,float maximum,float& hit)const;
    int launcherAmmo(int team)const;
    bool damage(int team,float amount,int attacker,int part=DR_BODY,int kind=DR_DMG_GENERIC);
    bool collect(int team,int pickup);
    void recover(int team,bool wreck);
    void tick(float dt,const std::vector<DeathRaceActor>&,const std::array<DeathRaceInput,MAX_CARS>&,const DeathRaceObstacle& blocked={});
};
std::string deathRaceEncode(const DeathRaceState&);
bool deathRaceDecode(const std::string&,DeathRaceState&);
int runDeathRaceTests();
