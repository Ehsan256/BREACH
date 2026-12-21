#pragma once
#include "math.h"
#include "weapon_roster.h"
#include <algorithm>
#include <functional>
#include <string>
#include <vector>

enum HuntPhase { HUNT_WAITING, HUNT_PREPARATION, HUNT_ACTIVE, HUNT_ESCALATION, HUNT_EXTRACTION, HUNT_FINISHED };
enum HuntLife { HUNT_ALIVE, HUNT_DOWNED, HUNT_ELIMINATED, HUNT_SPECTATOR };
enum HuntClass { HUNT_SCOUT, HUNT_ENGINEER, HUNT_MEDIC, HUNT_TECHNICIAN, HUNT_ASSAULT, HUNT_RECON, HUNT_CLASS_COUNT };
enum HuntOutcome { HUNT_NO_RESULT, HUNT_HUNTER_DEAD, HUNT_EXTRACTED, HUNT_ALL_ELIMINATED, HUNT_TIMEOUT, HUNT_HUNTER_LEFT, HUNT_SURVIVORS_LEFT, HUNT_ABORTED };
enum HuntAction { HUNT_SELECT_CLASS, HUNT_HOLD_REVIVE, HUNT_THERMAL, HUNT_SCAN, HUNT_EMP, HUNT_SHOCK, HUNT_OVERDRIVE, HUNT_CLASS_ABILITY, HUNT_HEAL, HUNT_CANCEL_HOLD, HUNT_DISGUISE, HUNT_ROTATE };
constexpr int HUNT_SCAN_CHARGES=6;
constexpr float HUNT_SCAN_SECONDS=6.f,HUNT_SCAN_CELL=24.f,HUNT_PROP_COOLDOWN=.8f;
enum HuntEvidenceKind { HUNT_NOISE_SHOT, HUNT_NOISE_SPRINT, HUNT_NOISE_DEVICE, HUNT_NOISE_TRAP, HUNT_NOISE_SCAN, HUNT_NOISE_RECON };
struct HuntRules {
    float preparation=60, active=300, escalation=180, extraction=60;
    float hunterHealth=2000, hunterArmor=300, survivorHealth=100, hunterSpeed=.75f, survivorSpeed=1;
    float downedHealth=30, bleedSeconds=30, reviveSeconds=5, medicReviveSeconds=3, reviveHealth=45, reviveRange=2.1f, crawlSpeed=.16f;
    float extractionHold=8, extractionRadius=3, extractionVertical=1.1f;
    float thermalRadius=35, thermalSeconds=6, thermalRecharge=24, scannerRadius=55, scannerCooldown=25, evidenceSeconds=9;
    float empCooldown=90, shockCooldown=120, overdriveCooldown=150, empRadius=18, empSeconds=10, shockRadius=15, shockSeconds=3, overdriveSeconds=8;
    float classCooldown=30, medicHeal=35, trapDamage=70, trapRadius=2.6f;
    int minimumPlayers=2, maximumPlayers=8, engineerTraps=2, medicCharges=2, technicianCharges=2, reconCharges=2, scoutCharges=3;
    float total()const{return preparation+active+escalation+extraction;}
};
bool huntValidateRules(const HuntRules&,std::string& error);
HuntRules huntLoadRules();
const char* huntClassName(int klass);
const char* huntPhaseName(int phase);
const char* huntOutcomeName(int outcome);
struct HuntState;
int huntScanPool(const HuntState&);   // Hunt: HUNT_SCAN_CHARGES; Prop Panic: shared 2+props/2 pool (newmodes::propScanCharges)
struct HuntSpawn { Vec3 pos; float yaw=0; };
struct HuntDevice { Vec3 pos; int kind=0; float radius=2; };
struct HuntMap {
    int id=-1; Vec3 prisonMin,prisonMax; HuntSpawn prison,release;
    std::vector<HuntSpawn> survivors; std::vector<Vec3> extractions; std::vector<HuntDevice> devices;
};
const HuntMap* huntMapFor(int map);
int huntDefaultMap();
bool huntMapValid(const HuntMap&,std::string& error);
struct HuntKit { int primary=W_M4,secondary=W_DEAGLE,primaryMag=30,primaryReserve=60,secondaryMag=7,secondaryReserve=21; int frag=0,flash=0,smoke=1; };
HuntKit huntKit(bool hunter,int klass);
struct HuntRotation { std::vector<int> served; unsigned random=0x615ad37u; int choose(const std::vector<int>& eligible); };
struct HuntPlayer {
    int id=0,status=HUNT_SPECTATOR,klass=HUNT_SCOUT,revivesUsed=0,reviver=-1,lastRescuer=-1,holdTarget=-1,request=0;
    int abilityCharges=0,healCharges=0,revives=0,eliminations=0,traps=0,recon=0,extractions=0;
    int scanAttempts=0,scanSuccesses=0; // Accepted scans; successes count scans finding at least one eligible target.
    int prop=-1,lastProp=-1;
    float propChangedAt=0,propReady=0,propYaw=0;
    float propVisualYaw=0; bool propVisualValid=false; // Presentation only; damage uses authoritative propYaw.
    float bleed=0,reviveProgress=0,holdLease=0,extractProgress=0,survival=0,undetected=0,damageDealt=0,damageReceived=0;
    float classReady=0,empUntil=0,disorientedUntil=0,jamUntil=0,reconUntil=0,scoutUntil=0,protectionUntil=0;
    Vec3 pos,previousPos; bool connected=true,moving=false,sprinting=false,admitted=false,classLocked=false;
};
struct HuntEvidence { int id=0,kind=0,subject=0; Vec3 pos; float until=0,radius=8; };
struct HuntContact { int id=0,kind=0; Vec3 pos; float until=0,radius=6; }; // recipient-authorized observations only
struct HuntTrap { int id=0,owner=0; Vec3 pos; bool armed=true; float disabledUntil=0; };
struct HuntState {
    HuntRules rules; int epoch=0,sequence=0,seen=0,hunterId=-1,phase=HUNT_WAITING,winner=-1,outcome=HUNT_NO_RESULT;
    std::vector<int> hunterIds;   // Phase 5 Prop Panic multi-hunter (includes hunterId when set)
    float clock=0,phaseLeft=0,thermalUntil=0,thermalReady=0,scannerReady=0,empReady=0,shockReady=0,overdriveReady=0,overdriveUntil=0;
    int scanCharges=HUNT_SCAN_CHARGES; float scanUntil=0;
    Vec3 extractionPoint; int extractionIndex=-1,event=0,lastEvent=0,nextEvidence=1,nextTrap=1;
    bool dirty=true,started=false,released=false,classRequestSent=false; float sync=0,input=0;
    bool propPanic=false;   // PROP PANIC preset: unarmed props, no classes/revive/extraction, timeout = props win
    int localClass=HUNT_SCOUT,localRequest=0,appliedEpoch=-1,appliedLife=-1,appliedClass=-1,teleportSeen=0,rewardSeen=0,rewardSequence=0;
    std::vector<HuntPlayer> players; std::vector<HuntEvidence> evidence; std::vector<HuntContact> contacts; std::vector<HuntTrap> traps;
    std::vector<HuntContact> scanContacts; // Fixed coarse areas captured on the host when E is accepted.
    HuntPlayer* find(int id); const HuntPlayer* find(int id)const;
    bool hunter(int id)const{
        if(!hunterIds.empty()){for(int h:hunterIds)if(h==id)return true;return false;}
        return id==hunterId&&hunterId>0;}
    int hunterCount()const{return hunterIds.empty()?1:(int)hunterIds.size();}
    bool anyHunterLive()const;   // a hunter is connected and not eliminated
    bool live(int id)const; bool participant(int id)const; bool fighting()const{return started&&phase>=HUNT_ACTIVE&&phase<HUNT_FINISHED;}
    float remaining()const{return started?std::max(0.f,rules.total()-clock):rules.total();}
    void reset(int newEpoch,const HuntRules& config);
    bool start(const std::vector<int>& roster,HuntRotation&,const HuntMap&);
    void admit(int id,bool late=false); void disconnect(int id); void finish(int team,int reason);
    bool fatal(int id); void evidenceAt(int subject,int kind,const Vec3&,float radius=8);
    void tick(float dt,const std::function<bool(const Vec3&,const Vec3&)>& los);
};
class Game;
int runHuntTests(Game&);
int runHuntGameTests(Game&);
