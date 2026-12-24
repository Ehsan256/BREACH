#pragma once

#include "math.h"
#include "armory.h"
#include <vector>
#include <array>
#include <algorithm>
#include <iosfwd>

constexpr int INFECTION_SURVIVOR = 0;
constexpr int INFECTION_INFECTED = 1;
enum InfectionClass { INFECTION_RUNNER, INFECTION_SPITTER, INFECTION_BRUTE, INFECTION_SCREAMER, INFECTION_HARPY, INFECTION_TELEPORTER, INFECTION_KNIGHTMARE, INFECTION_STALKER, INFECTION_MIND_CONTROLLER, INFECTION_SHAPE_SHIFTER, INFECTION_SWAPPER, INFECTION_LEASH, INFECTION_CLASS_COUNT };
constexpr float INFECTION_MIND_SECONDS=2.f, INFECTION_MIND_RECHARGE=40.f;
constexpr float INFECTION_SHAPE_TRANSITION=.35f, INFECTION_SHAPE_SPEED=1.2f, INFECTION_SHAPE_BREATH_RANGE=7.f;
enum InfectionShapeResult { ISH_READY, ISH_CHANGED, ISH_NO_HUMAN, ISH_BUSY };
struct InfectionShape {
    int request=0,serial=0,life=0,target=0,targetLife=0,skin=0,result=ISH_READY;
    bool human=false;
    float at=0;
    armory::WeaponConfig weapon;
    std::string name,loadout;
};
struct InfectionShapeControl {
    int epoch=-1,life=0,request=0,applied=0;
    float sentAt=-10,feedbackUntil=0;
    bool waiting=false;
    int savedWeapon=-1;
    bool savedConfigured=false;
    armory::WeaponConfig savedConfig;
};
void infectionShapeEncode(std::ostream&,const InfectionShape&);
bool infectionShapeDecode(std::istream&,InfectionShape&,int life,float now);
enum InfectionMindResult { IM_READY, IM_LOCKED, IM_NO_TARGET, IM_RECHARGING, IM_PROTECTED, IM_BUSY, IM_UNAVAILABLE };
struct InfectionMind {
    int request=0,result=IM_READY,serial=0,life=0,target=0,targetLife=0;
    float at=0,until=0,ready=0,yaw=0,pitch=0;
    int lift=-1; float liftHeight=0;
    Vec3 anchor;
};
struct InfectionMindControl {
    int epoch=-1,life=0,request=0,heardOwner=0,heardSerial=0;
    bool waiting=false;
    float sentAt=-10,feedbackUntil=0,scanAt=-10;
    int preview=0;
};
void infectionMindEncode(std::ostream&,const InfectionMind&);
bool infectionMindDecode(std::istream&,InfectionMind&,int life,float now);
constexpr int INFECTION_POUNCE_WEAPON=-25;
constexpr float INFECTION_STALKER_HEIGHT=1.15f, INFECTION_STALKER_EYE=.78f, INFECTION_STALKER_RADIUS=.36f;
constexpr float INFECTION_STALKER_RANGE=32.f, INFECTION_STALKER_TRAVEL=24.f, INFECTION_STALKER_CRAWL=7.8f;
constexpr float INFECTION_STALKER_POUNCE=65.f, INFECTION_STALKER_RECHARGE=7.f, INFECTION_STALKER_WARN=.24f;
enum InfectionStalkerPhase { IS_GROUND, IS_APPROACH, IS_SURFACE, IS_WINDUP, IS_POUNCE, IS_RECOVERY };
enum InfectionStalkerResult { IS_OK, IS_NO_SURFACE, IS_BLOCKED, IS_RECHARGING, IS_UNAVAILABLE };
struct InfectionStalker {
    int serial=0,life=0,request=0,result=IS_OK,phase=IS_GROUND,count=0,pounce=0;
    float at=0,until=0,ready=0;
    Vec3 normal{0,1,0},from,velocity;
    std::array<Vec3,4> route{};
    bool frame=false,hit=false;
    // The host samples the accepted owner pose; this history is never received from a client.
    Vec3 previous;
    float previousAt=0;
};
struct InfectionStalkerControl {
    int epoch=-1,life=0,request=0,applied=0,arrived=0,ended=0,step=0;
    float sentAt=-10,feedbackUntil=0,scanAt=-10,scratchAt=0,heartbeatAt=0;
    bool waiting=false,locked=false;
    // Local tangent basis travels around corners with held movement input.
    // Replicated surface normals still drive remote bodies and hitboxes.
    bool surfaceBasis=false;
    float surfaceYaw=0;
    Vec3 surfaceNormal{0,1,0},surfaceForward{0,0,-1},surfaceRight{1,0,0};
    InfectionStalker preview;
};
struct InfectionCamper { int life=0; Vec3 anchor; float since=0; bool settled=false; };
void infectionStalkerEncode(std::ostream&,const InfectionStalker&);
bool infectionStalkerDecode(std::istream&,InfectionStalker&,int life,float now);
Mat4 infectionStalkerRoot(const Vec3& feet,float yaw,const Vec3& normal);
void infectionStalkerBoxes(const Vec3& feet,float yaw,const Vec3& normal,AABB& body,AABB& head);
float infectionStalkerExtent(const Vec3& normal);
Vec3 infectionStalkerFeet(const Vec3& contact,const Vec3& normal);
constexpr int INFECTION_POISON_WEAPON=-24;
constexpr float INFECTION_HARPY_JUMP=18.f, INFECTION_HARPY_GRAVITY=.60f;
struct InfectionClassDef { const char* name; float health,speed,damage,cooldown,windup,duration; int creature; };
const InfectionClassDef& infectionClassDef(int kind);
float infectionCullDistance(bool infected);
struct InfectionSpit {
    int id=0,owner=0,life=0; Vec3 pos,velocity;
    float born=0,impact=-1,nextTick=0;
    int request=0; bool released=true;
    float simulated=0; // Authoritative position timestamp; milliseconds on the wire.
};

enum InfectionPhase { INFECTION_WAITING, INFECTION_PREPARING, INFECTION_ACTIVE, INFECTION_FINISHED };
enum InfectionEvent { INFECTION_NO_EVENT, INFECTION_SUPPLY_DROP, INFECTION_HUNT_SURGE, INFECTION_BLACKOUT,
    INFECTION_DOUBLE_POINTS, INFECTION_QUIET_STEPS, INFECTION_RESTOCK, INFECTION_EVENT_COUNT };
enum InfectionDevice { INFECTION_DEVICE_NONE, INFECTION_DEVICE_FLARE, INFECTION_DEVICE_HOWL };
enum InfectionOutcome { INFECTION_OUTCOME_NONE, INFECTION_OUTCOME_CONVERTED, INFECTION_OUTCOME_HELD,
    INFECTION_OUTCOME_EXHAUSTED, INFECTION_OUTCOME_DISCONNECTED, INFECTION_OUTCOME_RESCUED };
enum InfectionPreset { INFECTION_BALANCED, INFECTION_SURVIVOR_FAVORED, INFECTION_HORDE_FAVORED, INFECTION_PRESET_COUNT };

struct InfectionBalance {
    float seconds, openingHealth, openingRespawn;
};

struct InfectionConfig {
    InfectionBalance lobbies[7] = {
        {180, 150, 3}, {240, 175, 2.5f}, {240, 200, 2},
        {240, 225, 2}, {240, 225, 2}, {300, 250, 1.5f}, {300, 250, 1.5f}
    };
    float preparation = 10, infectedHealth = 150, infectedRespawn = 2;
    float infectedSpeed = 1.2f, openingSpeed = 1.25f, meleeDamage = 70, meleeCooldown = .8f;
    float clawWindup = .36f, clawDuration = .58f;
    float flashlightRange = 7.5f, flashlightVisibility = 32, flashlightDownTilt = .18f;
    float lungeCharge = .27f, lungeCooldown = 1.35f;
    float rescueWindow = 60, rescueWait = 12, rescueBoard = 2.5f;
    float lastHealth = 150, lastSpeed = 1.1f, firstDuelReveal = 40, revealInterval = 20, revealDuration = 3;
    float revealWarning = 3, bottleRange = 12, breakerDuration = 15, breakerCooldown = 35;
    float cacheRefillDelay = 22, medkitRefillDelay = 55, quietFinalSeconds = 25;
    float flareDuration = 15, howlDuration = 3.5f, howlCooldown = 32;
    int primaryReserves = 4, secondaryReserves = 5, cacheMagazines = 3;
    float survivorSight = 9.5f, infectedSight = 45;
    bool events = true;
    float firstEvent = 60, eventCooldown = 45;
};

const InfectionConfig& infectionConfig();
bool infectionMapSupported(int map);
constexpr int INFECTION_MAX_RESPAWNS = 20;
const char* infectionEventName(int event);
const char* infectionPresetName(int preset);

struct InfectionLighting {
    float darkness, sight, fogDensity, mapLampGain;
};
InfectionLighting infectionLighting(bool infected, bool blackout);
float infectionEmergencyLamp(float clock, int site);

struct InfectionFlashlight {
    float used = 0, outage = 0;
    unsigned cycle = 0;
    float advance(bool switchedOn, float dt, unsigned seed, float drain = 1.f); // drain > 1: it fails more often
};

struct InfectionRoute {
    const char* name;
    Vec3 pickup, approach[2], light;
    int pickupType;
};
const InfectionRoute* infectionRoutes(int map, int& count);
Vec3 infectionSirenPos(int map, int site);
int infectionNearestRoute(int map, const Vec3& pos);
struct InfectionArenaCue {
    const char* name;
    int site;
    float warning, active;
};
InfectionArenaCue infectionArenaCue(int map, float elapsed);
bool infectionSurgeAllowed(float now, float duration, float nextReveal, float revealUntil, int players);
float infectionClawPose(float swingProgress, float contactPose, int kind=INFECTION_RUNNER);

struct InfectionFlare {
    Vec3 start, end;
    float born = 0, flight = 0, arc = 0, burn = 15; // burn: seconds of light after landing
    float ends() const { return born+flight+burn; }
    Vec3 position(float now) const {
        const float u = clampf((now-born)/std::max(.001f,flight),0,1);
        return lerp(start,end,u)+Vec3(0,arc*4*u*(1-u),0);
    }
};
constexpr int INFECTION_FLARES = 5;
constexpr float INFECTION_FLARE_LIGHT_SCALE = 1.2f;
constexpr float INFECTION_VISION_SECONDS = 3.f, INFECTION_VISION_RECHARGE = 30.f;
constexpr int INFECTION_TELEPORT_CHARGES=2;
constexpr float INFECTION_TELEPORT_RANGE=6.5f*1.25f, INFECTION_TELEPORT_REUSE=1.2f;
// A 1.9m landing leaves roughly 5cm before the claws touch the human capsule.
// This is a geometric gap, never a post-teleport combat/input lockout.
constexpr float INFECTION_TELEPORT_LANDING=1.9f, INFECTION_TELEPORT_REACH=1.5f;
constexpr float INFECTION_TELEPORT_BLINK=.15f, INFECTION_TELEPORT_BUFFER=.15f;
enum InfectionTeleportResult { IT_READY, IT_NO_CHARGES, IT_OUT_OF_RANGE, IT_BLOCKED, IT_COOLDOWN, IT_PROTECTED, IT_UNAVAILABLE, IT_SUCCESS, IT_CONNECTION_DELAY };
struct InfectionTeleportPlan {
    int result=IT_UNAVAILABLE,target=0; Vec3 destination,human; float yaw=0,score=0;
};
struct InfectionTeleportControl {
    int epoch=-1,life=0,request=0,reply=0,baseSerial=0;
    bool waiting=false; float sentAt=0,clickUntil=0,arrivedAt=-10,feedbackUntil=0;
    int feedback=IT_READY;
};
constexpr float INFECTION_GRAPPLE_RANGE=96.f, INFECTION_GRAPPLE_RECHARGE=5.f/1.8f, INFECTION_GRAPPLE_DURATION=16.8f;
constexpr float INFECTION_GRAPPLE_SPEED=3.5f, INFECTION_GRAPPLE_MAX_SPEED=22.f*INFECTION_GRAPPLE_SPEED;
constexpr float INFECTION_GRAPPLE_LAUNCH=.06f;
constexpr float INFECTION_FRAME_RANGE=80.f, INFECTION_FRAME_SPEED=4.f, INFECTION_FRAME_TAP=.28f;
constexpr float INFECTION_GRAPPLE_BUFFER=.20f, INFECTION_FRAME_GRACE=.15f, INFECTION_AMBUSH_REFUND=1.f;
constexpr float INFECTION_SWING_DAMAGE_SCALE=.70f, INFECTION_AMBUSH_DAMAGE=60.f;
constexpr float INFECTION_AMBUSH_SECONDS=3.f, INFECTION_CLING_SECONDS=8.f;
inline float infectionKnightmareGlow(float distance) { return distance>50.f?0.f:lerpf(1.f,.35f,smoothstepf(8.f,50.f,distance)); }
struct InfectionGrapple {
    int serial=0,life=0; float at=-10,until=0,ready=0; bool ledge=false,window=false,frame=false;
    Vec3 anchor,normal,landing,entry,exit;
    int target=0,targetLife=0; float targetHeight=0; // Living human anchor, owned by the host.
    int decoy=0; // a planned hook would hit this owner's fake human; never part of a live rope
    bool clinging=false,armored=false;
    float clingAt=0; Vec3 clingPos;
    // Input leases and travel are host-only. A fresh rope cannot inherit them.
    int holdRequest=0; float holdUntil=0,travel=0,previousAt=0; Vec3 previousPos;
};
inline float infectionRopeSpeedLimit(const InfectionGrapple& g){return INFECTION_GRAPPLE_MAX_SPEED*(g.frame?INFECTION_FRAME_SPEED:1.f);}
// One body on a rope, advanced by Game::infectionGrappleStep for the real flight and for its preview.
struct InfectionRopeBody { Vec3 pos,vel; bool ground=false,crouched=false; int phase=0; float stall=0; };
enum InfectionRopeStep { IRS_FLYING, IRS_ARRIVED, IRS_CRESTED, IRS_STALLED };
// Where a hook fired right now would take its owner. Local to that owner's screen.
struct InfectionHookMark {
    bool valid=false,deadly=false,cut=false,person=false; // cut: something in the way ends the flight early
    Vec3 contact,arrival,land; float fall=0;
};
struct InfectionHookPreview { float scanAt=-10; InfectionHookMark hook,frame; };
struct InfectionFrameControl {
    int epoch=-1,life=0;
    float scanAt=-10,tapUntil=0,feedbackUntil=0,lockUntil=0,queuedUntil=0;
    int queuedSerial=0;
    bool locked=false,queuedFrame=false;
    Vec3 eye,aim,lockPoint,lockAim; InfectionGrapple route;
};
constexpr float INFECTION_SPIT_RECHARGE = 4.f;
constexpr float INFECTION_SPIT_WINDUP = .22f;
constexpr float INFECTION_SPIT_BUFFER=.20f, INFECTION_SPIT_RADIUS=.14f, INFECTION_SPIT_SPEED=18.f, INFECTION_SPIT_GRAVITY=3.5f;
constexpr float INFECTION_SPIT_RANGE=30.f; // eye to aimed point; a surface past this is refused
constexpr float INFECTION_POISON_SECONDS=3.f, INFECTION_POISON_RADIUS=2.3f, INFECTION_POISON_DPS=10.f;
enum InfectionSpitResult { IP_READY, IP_WINDUP, IP_RELEASED, IP_RECHARGING, IP_BLOCKED, IP_PROTECTED, IP_BUSY, IP_OUT_OF_RANGE, IP_UNAVAILABLE, IP_QUEUED, IP_CONNECTION_DELAY };
struct InfectionSpitControl {
    int epoch=-1,life=0,request=0,reply=0,result=IP_READY,feedback=IP_READY,hitSeen=0;
    bool waiting=false,wasReady=false;
    float queuedUntil=0,sentAt=-10,animationAt=-10,cancelAt=-10,feedbackUntil=0,readyAt=-10,hitAt=-10,readyUntil=0;
    Vec3 aimFrom,aimDir; // camera ray captured when the key was pressed
};
struct InfectionSpitVisual {
    Vec3 pos; float seenAt=0; bool initialized=false,impactHeard=false;
};
struct InfectionPoisonExposure {
    int life=0,owner=0,ownerLife=0; float damage=0; Vec3 source;
};
inline float infectionPoisonFade(float age) { return 1-smoothstepf(INFECTION_POISON_SECONDS-.85f,INFECTION_POISON_SECONDS,age); }
constexpr float INFECTION_SCREAM_SECONDS = 3.f;
constexpr int INFECTION_SCREAM_CHARGES = 3;

// Comeback powers. Each one has a host row in MATCH RULES (matchset::Config::infectionPowers).
enum InfectionPower { IPW_ANTIDOTE, IPW_LAST_STAND, IPW_SIREN, IPW_UV, IPW_ALPHA, IPW_BLACKOUT, IPW_NEST, IPW_COUNT };
constexpr float INFECTION_CURE_BONUS=60.f, INFECTION_CURE_RELOAD=4.f, INFECTION_CURE_RANGE=45.f;
constexpr int INFECTION_STAND_KILLS=3;
constexpr float INFECTION_STAND_RADIUS=12.f, INFECTION_STAND_STUN=3.f;
constexpr int INFECTION_SIREN_SITES=3;
constexpr float INFECTION_SIREN_REPAIR=3.f, INFECTION_SIREN_DRAIN=2.f, INFECTION_SIREN_STUN=5.f, INFECTION_SIREN_REACH=2.4f;
constexpr float INFECTION_UV_SECONDS=10.f, INFECTION_UV_RADIUS=6.f, INFECTION_UV_SLOW=.45f;
constexpr float INFECTION_ALPHA_DROUGHT=60.f, INFECTION_ALPHA_SECONDS=20.f, INFECTION_ALPHA_HEALTH=3.f,
    INFECTION_ALPHA_DAMAGE=1.5f, INFECTION_ALPHA_SPEED=1.15f, INFECTION_ALPHA_SCALE=1.45f;
constexpr int INFECTION_BLACKOUT_COST=3;
constexpr float INFECTION_BLACKOUT_SECONDS=10.f, INFECTION_BLACKOUT_REUSE=45.f;
constexpr int INFECTION_NEST_SPAWNS=4;
constexpr float INFECTION_NEST_REUSE=30.f, INFECTION_NEST_CLEARANCE=10.f, INFECTION_NEST_SPAWN_CLEARANCE=5.f, INFECTION_NEST_BURN=3.f;
// Which gear slot Y has selected: flare, Last Light, decoy heart, UV lamp, antidote gun.
enum InfectionGearSlot { IGEAR_FLARE, IGEAR_VISION, IGEAR_HEART, IGEAR_UV, IGEAR_CURE, IGEAR_COUNT };
struct InfectionPowers {
    int enabled=0; // bit per InfectionPower, published by the host
    bool cureUsed=false; int cureSerial=0, curedId=-1;
    int shotSerial=0; float shotAt=-10; Vec3 shotFrom, shotTo;
    int standKills=0, standSerial=0;
    std::array<float,INFECTION_SIREN_SITES> siren{}; // repair progress 0..1
    int sirenSerial=0; // nonzero: the siren has been spent this round
    int alpha=-1, alphaSerial=0; float alphaUntil=0, lastConversion=0;
    float blackoutUntil=0, blackoutReady=0; int blackoutSerial=0;
    int nestUses=0, nestSerial=0, nestBurns=0; float nestReady=0; Vec3 nest;
    bool on(int power) const { return (enabled>>power)&1; }
};

// ---- Swapper, Leash, Music Box and the camping rules ----
// Host switches (matchset::Config::infectionExtras). Paranoia holds two bits: off, 30 s, 1 minute, 2 minutes.
enum InfectionExtra { IXR_MUSIC_BOX=1, IXR_CAMP_LIGHTS=2, IXR_LAST_BOOST=4, IXR_PARANOIA=8, IXR_HEART=32, IXR_BELL=64, IXR_HOUR=128 };
constexpr int INFECTION_EXTRAS_MASK=255, INFECTION_EXTRAS_DEFAULT=IXR_MUSIC_BOX|IXR_CAMP_LIGHTS|IXR_LAST_BOOST|2*IXR_PARANOIA|IXR_HEART|IXR_BELL|IXR_HOUR;
inline float infectionParanoiaPeriod(int extras) {
    constexpr float seconds[]={0,30,60,120};
    return seconds[(extras/IXR_PARANOIA)&3];
}
constexpr float INFECTION_CAMP_RADIUS=10.f, INFECTION_CAMP_START=30.f; // the lights start to fail after CAMP_START
constexpr float INFECTION_CAMP_DRAIN=2.5f, INFECTION_CAMP_FLARE=.5f, INFECTION_PARANOIA_SECONDS=10.f;

// A host-ordered relocation of any body, acknowledged by its owner (infection_swapper.cpp).
struct InfectionWarp { int serial=0,life=0; float at=0; Vec3 pos; };

constexpr float INFECTION_SWAP_RANGE=100.f, INFECTION_SWAP_WINDUP=1.f, INFECTION_SWAP_SHIELD=1.f, INFECTION_SWAP_REUSE=3.f;
constexpr int INFECTION_SWAP_CHARGES=2;
enum InfectionSwapResult { ISW_READY, ISW_WINDUP, ISW_SWAPPED, ISW_NO_TARGET, ISW_LOST_SIGHT, ISW_BLOCKED, ISW_WAIT, ISW_SPENT, ISW_PROTECTED, ISW_UNAVAILABLE };
struct InfectionSwap {
    int request=0,result=ISW_READY,used=0,life=0,target=0,targetLife=0,serial=0;
    float at=0,until=0,ready=0,doneAt=0; // until > 0 only while the wind-up runs
    Vec3 from,to;
};

constexpr int INFECTION_CHAIN_WEAPON=-26;
constexpr float INFECTION_LEASH_RANGE=12.f, INFECTION_LEASH_WINDUP=.45f, INFECTION_LEASH_FLIGHT=20.f, INFECTION_LEASH_REUSE=20.f;
constexpr float INFECTION_LEASH_HOLD=20.f, INFECTION_LEASH_HEALTH=1000.f;
constexpr float INFECTION_LEASH_SOLO_LENGTH=3.f, INFECTION_LEASH_ANCHOR_REACH=8.f, INFECTION_LEASH_PAIR_LENGTH=5.f, INFECTION_LEASH_PAIR_REACH=5.f, INFECTION_LEASH_SNAP=9.f;
constexpr float INFECTION_LEASH_STILL=1.5f, INFECTION_LEASH_BURN=6.f;
enum InfectionLeashPhase { ILP_NONE, ILP_WINDUP, ILP_FLIGHT, ILP_HELD };
enum InfectionLeashResult { ILR_READY, ILR_THROWN, ILR_CAUGHT, ILR_MISSED, ILR_RELEASED, ILR_BROKEN, ILR_RECHARGING, ILR_PROTECTED, ILR_UNAVAILABLE };
struct InfectionLeash {
    int request=0,result=ILR_READY,serial=0,life=0,phase=ILP_NONE,first=0,firstLife=0,second=0,secondLife=0;
    float at=0,until=0,ready=0,health=0,reach=0;
    Vec3 from,aim,anchor; // anchor: the wall, object or floor a lone human is chained to
    // host only
    float tip=0,strain=0,burnAt=0,shotAt=0; std::array<float,2> still{}; std::array<Vec3,2> last{};
};

constexpr float INFECTION_BOX_BEAT=8.f, INFECTION_BOX_REACH=2.2f, INFECTION_BOX_SPEED=.55f, INFECTION_BOX_RANGE=16.f;
constexpr int INFECTION_BOX_FLASHES=3; // every BEAT seconds, 24 seconds in all
struct InfectionMusicBox {
    bool used=false,live=false; // used: this zombie's one box of the match is spent
    int carrier=0,flashes=0;
    InfectionFlare path; Vec3 rest; float yaw=0;
    float landed() const { return path.born+path.flight; }
    float nextFlash() const { return landed()+INFECTION_BOX_BEAT*(flashes+1); }
};
// ---- What humans fight back with: the decoy heart, the Bell and Hunter's Hour (infection_survival.cpp) ----
constexpr int INFECTION_HEARTS=2, INFECTION_HEART_ID=700000; // the fake human's body id is HEART_ID + its owner
constexpr float INFECTION_HEART_RISE=.4f, INFECTION_HEART_SECONDS=10.f, INFECTION_HEART_SPEED=4.6f;
constexpr float INFECTION_HEART_STUN=3.f, INFECTION_HEART_LIT=6.f, INFECTION_HEART_REACH=3.8f;
constexpr float INFECTION_HEART_BEAT=2.4f, INFECTION_HEART_RUN=1.8f; // every beat it runs, then stands and fires three shots
struct InfectionHeart {
    int used=0, legs=0, hitBy=0; // legs: points of the route it runs up and down
    float ends=0, hitAt=0, yaw=0;
    InfectionFlare path; std::array<Vec3,5> route{};
    float landed() const { return path.born+path.flight; }
    float rises() const { return landed()+INFECTION_HEART_RISE; }
    bool live(float now) const { return used>0&&now<ends; }
    bool human(float now) const { return live(now)&&now>=rises(); }
    bool standing(float now) const { return std::fmod(std::max(0.f,now-rises()),INFECTION_HEART_BEAT)>=INFECTION_HEART_RUN||legs<2; }
    int shots(float now) const {
        const float s=std::max(0.f,now-rises()),beat=std::floor(s/INFECTION_HEART_BEAT),left=s-beat*INFECTION_HEART_BEAT-INFECTION_HEART_RUN;
        return int(beat)*3+(left<0?0:std::min(3,1+int(left/.16f)));
    }
    Vec3 spot(float now,float& heading) const; // same place on every screen; heading = the way it faces
};

constexpr int INFECTION_BELL_USES=2;
constexpr float INFECTION_BELL_RING=4.f, INFECTION_BELL_SILENCE=12.f, INFECTION_BELL_REACH=2.4f;
struct InfectionBell {
    Vec3 pos; bool placed=false;
    int uses=INFECTION_BELL_USES, ringer=0, serial=0;
    float progress=0, until=0; // until: the infected have no powers before this moment
};

constexpr float INFECTION_HOUR_CALM=90.f, INFECTION_HOUR_SECONDS=15.f, INFECTION_HOUR_SPEED=.6f, INFECTION_HOUR_WARNING=30.f;
struct InfectionHour { float calm=0, until=0; int serial=0; }; // calm: round time since when no human was lost

// Local request bookkeeping shared by the two G abilities.
struct InfectionCastControl {
    int epoch=-1,life=0,request=0,preview=0; bool waiting=false;
    float sentAt=-10,feedbackUntil=0,scanAt=-10;
};

struct InfectionPlayer {
    InfectionWarp warp;
    InfectionSwap swap;
    InfectionLeash leash;
    InfectionMusicBox box;
    InfectionHeart heart;
    float litUntil=0;   // struck a decoy: everybody sees this infected through walls
    float bellAt=-10;   // host only: last ring message
    float campSince=-1; // when this survivor settled inside one 10 m circle; -1 = not tracked
    float stunUntil=0, uvLeft=INFECTION_UV_SECONDS;
    bool uvOn=false; Vec3 uvPos;
    float workAt=-10, cureReady=0; // host only
    int flaresUsed = 0, visionUsed = 0, gearRequest = 0;
    float visionUntil = 0, gearReady = 0;
    std::array<InfectionFlare,INFECTION_FLARES> flares{};
    int kind=INFECTION_RUNNER,selected=INFECTION_RUNNER,spitRequest=0;
    int spitResult=IP_READY,spitHitSerial=0;
    float nextSpit=0,spitAt=-10;
    int screamUsed=0, screamSerial=0;
    float screamAt=-10;
    int teleportUsed=0,teleportSerial=0,teleportLife=0,teleportTarget=0;
    int teleportRequest=0,teleportResult=IT_READY;
    float teleportAt=-10,teleportYaw=0;
    Vec3 teleportPos,teleportWarn;
    InfectionGrapple grapple;
    InfectionStalker stalker;
    InfectionMind mind;
    InfectionShape shape;
    bool camping=false;
    float ambushUntil=0;
    float survived = 0, infectedTime = 0, nextStrike = 0;
    int infections = 0, supplies = 0, ammoGrants = 0;
    bool wasFirst = false, wasLast = false;
    Vec3 bottlePos;
    float bottleAt = 0;
    Vec3 devicePos;
    float deviceUntil = 0;
    int device = INFECTION_DEVICE_NONE;
    int entrance = 0;
    bool reinforcement = false, redeploy = false;
    int respawnsUsed = 0;           // this zombie's own respawns, out of InfectionRound::respawnLimit
};

inline float infectionVisionCooldown(const InfectionPlayer& p,float now) {
    return p.visionUsed?std::max(0.f,p.visionUntil-INFECTION_VISION_SECONDS+INFECTION_VISION_RECHARGE-now):0.f;
}

struct InfectionRound {
    std::vector<InfectionSpit> spit; int spitSerial=0; float snapshotClock=0;
    int phase = INFECTION_WAITING, first = -1, last = -1, playersAtStart = 0;
    int conversion = 0, convertedId = -1, event = INFECTION_NO_EVENT;
    int eventSerial = 0, supplySite = -1;
    int previousEvent = INFECTION_NO_EVENT, breakerSite = -1;
    bool deferredSurge = false;
    int respawnLimit = 20, ticketsUsed = 0, outcome = INFECTION_OUTCOME_NONE, preset = INFECTION_BALANCED;
    float elapsed = 0, eventUntil = 0, nextEvent = 0, nextReveal = 0, revealUntil = 0;
    float breakerUntil = 0, breakerReady = 0;
    float firstConversion = -1, lastSurvivorAt = -1;
    Vec3 reveal, firstClawPos;
    InfectionPowers powers;
    InfectionBell bell;
    InfectionHour hour;
    int extras = INFECTION_EXTRAS_DEFAULT; // InfectionExtra bits, published by the host
};

struct InfectionMark {
    Vec3 pos;
    float until = 0;
    int ammoMask = 0;
};

struct InfectionGearTransfer {
    int request = 0, life = 0, weapon = -1, rounds = 0;
};

struct InfectionField {
    int sequence = 0, received = 0;
    int alarm = -1, spoiled = -1, rescueSite = -1, bracer = -1;
    int doorHealth = 3;
    bool alarmUsed = false, spoilUsed = false, rescueEnabled = false;
    float braceUntil = 0, rescueAt = 0, boardingSince = 0;
    InfectionMark noise;
    int noiseKind = 0, noiseSerial = 0, noiseSeen = 0;
    float nextTrailAt = 0, nextCueAt = 0, publishAt = 0;
    std::vector<InfectionMark> droppedAmmo, blood;
};
