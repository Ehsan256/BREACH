#include "hunt.h"
#include "weapon_roster.h"
#include <cmath>

namespace {
void clearProp(HuntPlayer& p){p.prop=p.lastProp=-1;p.propChangedAt=p.propReady=p.propYaw=p.propVisualYaw=0;p.propVisualValid=false;}
void clearScanSubject(HuntState& h,int id){
    auto gone=[&](const HuntContact& c){return c.id==id;};
    h.scanContacts.erase(std::remove_if(h.scanContacts.begin(),h.scanContacts.end(),gone),h.scanContacts.end());
    h.contacts.erase(std::remove_if(h.contacts.begin(),h.contacts.end(),gone),h.contacts.end());
}
}

const char* huntClassName(int c){static const char* n[]={"SCOUT","ENGINEER","MEDIC","TECHNICIAN","ASSAULT","RECON"};return c>=0&&c<HUNT_CLASS_COUNT?n[c]:"SURVIVOR";}
const char* huntPhaseName(int p){static const char* n[]={"WAITING FOR PLAYERS","PREPARATION","THE HUNT","ESCALATION","EXTRACTION","ROUND COMPLETE"};return p>=0&&p<=HUNT_FINISHED?n[p]:"HUNT";}
const char* huntOutcomeName(int r){static const char* n[]={"","HUNTER ELIMINATED","SURVIVOR EXTRACTED","ALL SURVIVORS ELIMINATED","TIME EXPIRED","HUNTER DISCONNECTED","SURVIVORS DISCONNECTED","MATCH INTERRUPTED"};return r>=0&&r<=HUNT_ABORTED?n[r]:"";}
int huntScanPool(const HuntState& h){
    if(!h.propPanic)return HUNT_SCAN_CHARGES;
    int props=0;for(const auto& p:h.players)if(p.admitted&&!h.hunter(p.id))props++;
    return 2+props/2;   // keep in step with newmodes::propScanCharges; host fixes the pool at round start
}
HuntKit huntKit(bool hunter,int c){
    HuntKit k;k.secondary=W_DEAGLE;k.secondaryMag=7;k.secondaryReserve=21;
    if(hunter){k.primary=W_BASTION;k.primaryMag=90;k.primaryReserve=192;k.smoke=0;return k;}
    if(c==HUNT_SCOUT){k.primary=W_MP7;k.primaryMag=40;k.primaryReserve=80;k.flash=1;}
    else if(c==HUNT_ENGINEER){k.primary=W_SPAS;k.primaryMag=6;k.primaryReserve=18;}
    else if(c==HUNT_MEDIC){k.primary=W_MP7;k.primaryMag=40;k.primaryReserve=40;k.smoke=2;}
    else if(c==HUNT_TECHNICIAN){k.primary=W_M4;k.primaryMag=30;k.primaryReserve=60;k.flash=1;}
    else if(c==HUNT_ASSAULT){k.primary=W_AK;k.primaryMag=30;k.primaryReserve=120;k.frag=1;}
    else if(c==HUNT_RECON){k.primary=W_M24;k.primaryMag=5;k.primaryReserve=10;}
    return k;
}
int HuntRotation::choose(const std::vector<int>& input){
    std::vector<int> ids=input;std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
    ids.erase(std::remove_if(ids.begin(),ids.end(),[](int id){return id<=0;}),ids.end());if(ids.empty())return -1;
    served.erase(std::remove_if(served.begin(),served.end(),[&](int id){return std::find(ids.begin(),ids.end(),id)==ids.end();}),served.end());
    std::vector<int> options;for(int id:ids)if(std::find(served.begin(),served.end(),id)==served.end())options.push_back(id);
    if(options.empty()){int previous=served.empty()?-1:served.back();served.clear();options=ids;if(options.size()>1)options.erase(std::remove(options.begin(),options.end(),previous),options.end());}
    random^=random<<13;random^=random>>17;random^=random<<5;int chosen=options[random%options.size()];served.push_back(chosen);return chosen;
}
HuntPlayer* HuntState::find(int id){for(auto& p:players)if(p.id==id)return &p;return nullptr;}
const HuntPlayer* HuntState::find(int id)const{for(const auto& p:players)if(p.id==id)return &p;return nullptr;}
bool HuntState::live(int id)const{auto* p=find(id);return p&&p->connected&&p->admitted&&p->status==HUNT_ALIVE;}
bool HuntState::participant(int id)const{auto* p=find(id);return p&&p->connected&&p->admitted&&p->status<=HUNT_DOWNED;}
void HuntState::reset(int e,const HuntRules& r){int choice=localClass;*this=HuntState();epoch=e;rules=r;localClass=choice;phaseLeft=r.preparation;}
bool HuntState::anyHunterLive()const{
    if(hunterIds.empty()){const auto* h=find(hunterId);return h&&h->connected&&h->status!=HUNT_ELIMINATED;}
    for(int id:hunterIds){const auto* h=find(id);if(h&&h->connected&&h->status!=HUNT_ELIMINATED)return true;}
    return false;}
void HuntState::admit(int id,bool late){
    // Only a new roster entry may receive a life and equipment. Repeated
    // snapshots or admission attempts must not resurrect an eliminated player.
    if(id<=0||find(id))return;
    HuntPlayer p;p.id=id;p.connected=true;p.admitted=!late;
    const int participants=(int)std::count_if(players.begin(),players.end(),[](const HuntPlayer& other){return other.connected&&other.admitted;});
    if(late&&started&&phase>=HUNT_PREPARATION&&phase<HUNT_FINISHED&&participants<rules.maximumPlayers){
        p.admitted=true;p.status=HUNT_ALIVE;p.abilityCharges=rules.scoutCharges;
        p.classLocked=phase>HUNT_PREPARATION;
    }
    players.push_back(p);dirty=true;
}
bool HuntState::start(const std::vector<int>& roster,HuntRotation& rotation,const HuntMap& map){
    std::string error;if(started||!huntValidateRules(rules,error)||!huntMapValid(map,error))return false;
    std::vector<int> ids=roster;std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
    if((int)ids.size()<rules.minimumPlayers||(int)ids.size()>rules.maximumPlayers)return false;
    hunterId=rotation.choose(ids);if(hunterId<=0)return false;
    for(int id:ids){admit(id);auto& p=*find(id);int klass=p.klass;p=HuntPlayer();p.id=id;p.klass=klass;p.status=HUNT_ALIVE;p.admitted=true;
        p.healCharges=klass==HUNT_MEDIC?rules.medicCharges:0;p.abilityCharges=klass==HUNT_ENGINEER?rules.engineerTraps:klass==HUNT_TECHNICIAN?rules.technicianCharges:klass==HUNT_RECON?rules.reconCharges:klass==HUNT_SCOUT?rules.scoutCharges:0;
    }
    started=true;clock=0;phase=HUNT_PREPARATION;phaseLeft=rules.preparation;winner=-1;outcome=0;released=false;
    scanCharges=HUNT_SCAN_CHARGES;scanUntil=0;scanContacts.clear();contacts.clear();evidence.clear();
    rotation.random^=rotation.random<<13;rotation.random^=rotation.random>>17;rotation.random^=rotation.random<<5;
    extractionIndex=(int)(rotation.random%map.extractions.size());extractionPoint=map.extractions[extractionIndex];dirty=true;event++;return true;
}
void HuntState::finish(int team,int reason){if(phase==HUNT_FINISHED)return;phase=HUNT_FINISHED;winner=team;outcome=reason;thermalUntil=overdriveUntil=scanUntil=0;scanContacts.clear();contacts.clear();for(auto& p:players)clearProp(p);dirty=true;event++;}
void HuntState::disconnect(int id){auto* p=find(id);if(!p||!p->connected)return;p->connected=false;p->holdTarget=-1;p->extractProgress=0;
    clearProp(*p);clearScanSubject(*this,id);
    if(p->admitted)p->status=HUNT_ELIMINATED;dirty=true;
    if(started&&hunter(id)&&!anyHunterLive())finish(0,HUNT_HUNTER_LEFT);
}
bool HuntState::fatal(int id){auto* p=find(id);if(!p||!participant(id)||phase==HUNT_FINISHED)return false;
    p->holdTarget=-1;p->extractProgress=0;p->reviveProgress=0;p->reviver=-1;
    clearProp(*p);clearScanSubject(*this,id);
    if(hunter(id)){p->status=HUNT_ELIMINATED;dirty=true;event++;if(!anyHunterLive())finish(0,HUNT_HUNTER_DEAD);return false;}
    if(!propPanic&&p->status==HUNT_ALIVE&&p->revivesUsed==0){p->status=HUNT_DOWNED;p->bleed=rules.bleedSeconds;dirty=true;event++;return true;}
    p->status=HUNT_ELIMINATED;p->bleed=0;dirty=true;event++;return false;
}
void HuntState::evidenceAt(int,int,const Vec3&,float){
    // Gunfire, sprinting and map devices remain audible in the world, but do
    // not grant additional map markers beyond the Hunter's six area scans.
}
void HuntState::tick(float dt,const std::function<bool(const Vec3&,const Vec3&)>& los){
    if(!started||phase==HUNT_FINISHED||!std::isfinite(dt)||dt<0)return;
    const float old=clock;clock=std::min(rules.total(),clock+dt);dt=clock-old;
    const int previous=phase;
    float prep=rules.preparation,escalate=prep+rules.active,extract=escalate+rules.escalation;
    phase=clock<prep?HUNT_PREPARATION:clock<escalate?HUNT_ACTIVE:clock<extract?HUNT_ESCALATION:HUNT_EXTRACTION;
    phaseLeft=std::max(0.f,(phase==HUNT_PREPARATION?prep:phase==HUNT_ACTIVE?escalate:phase==HUNT_ESCALATION?extract:rules.total())-clock);
    if(previous!=phase){dirty=true;event++;}
    evidence.erase(std::remove_if(evidence.begin(),evidence.end(),[&](const HuntEvidence& e){return e.until<=clock;}),evidence.end());
    contacts.erase(std::remove_if(contacts.begin(),contacts.end(),[&](const HuntContact& e){return e.until<=clock;}),contacts.end());
    if(scanUntil>0&&scanUntil<=clock){scanUntil=0;scanContacts.clear();dirty=true;}
    int remaining=0,connected=0;
    for(auto& p:players){
        p.holdLease=std::max(0.f,p.holdLease-dt);if(p.holdLease<=0)p.holdTarget=-1;
        if(!p.connected||!p.admitted||hunter(p.id))continue;
        connected++;if(p.status==HUNT_ALIVE){p.survival+=dt;const auto* predator=find(hunterId);const bool observed=fighting()&&predator&&length(predator->pos-p.pos)<150&&los&&los(predator->pos+Vec3(0,1.6f,0),p.pos+Vec3(0,1,0));if(!observed)p.undetected+=dt;}
        if(p.status==HUNT_DOWNED){
            int rescuer=-1;for(auto& a:players)if(a.id!=p.id&&!hunter(a.id)&&live(a.id)&&a.holdTarget==p.id&&a.holdLease>0&&length(a.pos-p.pos)<=rules.reviveRange&&std::fabs(a.pos.y-p.pos.y)<1.1f&&(!los||los(a.pos+Vec3(0,.8f,0),p.pos+Vec3(0,.35f,0)))){rescuer=a.id;break;}
            if(rescuer<0){p.bleed=std::max(0.f,p.bleed-dt);p.reviveProgress=0;p.reviver=-1;}
            else{if(p.reviver!=rescuer)p.reviveProgress=0;p.reviver=rescuer;auto* a=find(rescuer);p.reviveProgress+=dt/(a->klass==HUNT_MEDIC?rules.medicReviveSeconds:rules.reviveSeconds);
                if(p.reviveProgress>=1){p.status=HUNT_ALIVE;p.revivesUsed++;p.bleed=0;p.reviveProgress=0;p.lastRescuer=rescuer;p.reviver=-1;p.protectionUntil=clock+.75f;clearProp(p);clearScanSubject(*this,p.id);a->revives++;a->holdTarget=-1;dirty=true;event++;}}
            if(p.status==HUNT_DOWNED&&p.bleed<=0){p.status=HUNT_ELIMINATED;p.reviveProgress=0;p.reviver=-1;dirty=true;event++;}
        }
        if(p.status<=HUNT_DOWNED)remaining++;
        const bool inside=!propPanic&&phase==HUNT_EXTRACTION&&   // Prop Panic has no extraction; its .5s tail phases must never extract a prop
            p.status==HUNT_ALIVE&&length2(Vec3(p.pos.x-extractionPoint.x,0,p.pos.z-extractionPoint.z))<=rules.extractionRadius*rules.extractionRadius&&std::fabs(p.pos.y-extractionPoint.y)<=rules.extractionVertical&&(!los||los(p.pos+Vec3(0,.7f,0),extractionPoint+Vec3(0,.7f,0)));
        if(inside){p.extractProgress+=std::max(0.f,clock-std::max(old,extract))/rules.extractionHold;if(p.extractProgress>=1){p.extractions++;finish(0,HUNT_EXTRACTED);return;}}else p.extractProgress=0;
    }
    if(!anyHunterLive()){
        const auto* h=find(hunterId);
        finish(0,h&&h->connected?HUNT_HUNTER_DEAD:HUNT_HUNTER_LEFT);return;}
    if(!connected){finish(1,HUNT_SURVIVORS_LEFT);return;}
    if(!remaining){finish(1,HUNT_ALL_ELIMINATED);return;}
    if(clock>=rules.total())finish(propPanic?0:1,HUNT_TIMEOUT);   // Prop Panic: surviving the hunt is the win
}
