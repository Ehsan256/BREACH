#include "game.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
std::vector<float*> configFloats(HuntRules& r){return {&r.preparation,&r.active,&r.escalation,&r.extraction,&r.hunterHealth,&r.hunterArmor,&r.survivorHealth,&r.hunterSpeed,&r.survivorSpeed,&r.downedHealth,&r.bleedSeconds,&r.reviveSeconds,&r.medicReviveSeconds,&r.reviveHealth,&r.reviveRange,&r.crawlSpeed,&r.extractionHold,&r.extractionRadius,&r.extractionVertical,&r.thermalRadius,&r.thermalSeconds,&r.thermalRecharge,&r.scannerRadius,&r.scannerCooldown,&r.evidenceSeconds,&r.empCooldown,&r.shockCooldown,&r.overdriveCooldown,&r.empRadius,&r.empSeconds,&r.shockRadius,&r.shockSeconds,&r.overdriveSeconds,&r.classCooldown,&r.medicHeal,&r.trapDamage,&r.trapRadius};}
std::vector<int*> configInts(HuntRules& r){return {&r.minimumPlayers,&r.maximumPlayers,&r.engineerTraps,&r.medicCharges,&r.technicianCharges,&r.reconCharges,&r.scoutCharges};}
Vec3 coarse(const Vec3& p,float cell){return {std::floor(p.x/cell)*cell+cell*.5f,p.y,std::floor(p.z/cell)*cell+cell*.5f};}
bool sane(const Vec3& p){return std::isfinite(p.x+p.y+p.z)&&std::fabs(p.x)+std::fabs(p.y)+std::fabs(p.z)<100000;}
}

void Game::huntSendInput(int action,int target){
    if(!huntOn())return;auto* q=pvpm.find(pvpLocalId());if(!q)return;
    std::string line="MI U "+std::to_string(pvpm.epoch)+" "+std::to_string(q->life)+" "+std::to_string(++hunt.localRequest)+" "+std::to_string(action)+" "+std::to_string(target);
    if(net.active()&&!net.isHost())net.sendModeInput(line);else huntInput(pvpLocalId(),line);
}
void Game::huntInput(int id,const std::string& line){
    if(!huntOn()||(net.active()&&!net.isHost())||hunt.phase==HUNT_FINISHED)return;
    std::istringstream in(line);std::string mi,tag,extra;int epoch,life,sequence,action,target;
    if(!(in>>mi>>tag>>epoch>>life>>sequence>>action>>target)||in>>extra||mi!="MI"||tag!="U"||epoch!=pvpm.epoch||sequence<1||sequence>10000000||action<HUNT_SELECT_CLASS||action>HUNT_CANCEL_HOLD)return;
    auto* p=hunt.find(id);auto* q=pvpm.find(id);if(!p||!q||!p->connected||life!=q->life||sequence<=p->request)return;p->request=sequence;
    if(action==HUNT_SELECT_CLASS){
        if(target<0||target>=HUNT_CLASS_COUNT||hunt.phase>HUNT_PREPARATION||hunt.hunter(id)||p->classLocked)return;
        if(p->klass==target)return;p->klass=target;
        if(hunt.started){p->classLocked=true;p->healCharges=target==HUNT_MEDIC?hunt.rules.medicCharges:0;p->abilityCharges=target==HUNT_ENGINEER?hunt.rules.engineerTraps:target==HUNT_TECHNICIAN?hunt.rules.technicianCharges:target==HUNT_RECON?hunt.rules.reconCharges:target==HUNT_SCOUT?hunt.rules.scoutCharges:0;huntApplyLoadout(id);}
        hunt.dirty=true;return;
    }
    if(action==HUNT_CANCEL_HOLD){p->holdTarget=-1;p->holdLease=0;return;}
    if(!huntCanAct(id))return;
    if(action==HUNT_HOLD_REVIVE){auto* other=hunt.find(target);if(!hunt.hunter(id)&&other&&!hunt.hunter(target)&&other->status==HUNT_DOWNED&&other->connected&&target!=id){p->holdTarget=target;p->holdLease=.35f;}return;}
    const auto& r=hunt.rules;const float now=hunt.clock;
    if(hunt.hunter(id)){
        if(!hunt.fighting())return;
        // Retain the protocol-30 timed scanner request for older peers. The
        // portable T sensor is local, unlimited and never sends this request.
        if(action==HUNT_THERMAL&&now>=hunt.thermalReady&&now>=hunt.overdriveUntil){hunt.thermalUntil=now+r.thermalSeconds;hunt.thermalReady=hunt.thermalUntil+r.thermalRecharge;}
        else if(action==HUNT_SCAN&&now>=hunt.scannerReady){
            hunt.scannerReady=now+r.scannerCooldown;p->scanAttempts++;bool detected=false;
            for(auto& s:hunt.players)if(hunt.live(s.id)&&!hunt.hunter(s.id)&&s.moving&&s.jamUntil<=now&&length(s.pos-p->pos)<=r.scannerRadius){hunt.evidenceAt(s.id,HUNT_NOISE_SCAN,s.pos,10);s.undetected=std::max(0.f,s.undetected-2);p->recon++;detected=true;}
            if(detected)p->scanSuccesses++;
        }
        else if(action==HUNT_EMP&&now>=hunt.empReady){hunt.empReady=now+r.empCooldown;for(auto& s:hunt.players)if(hunt.live(s.id)&&!hunt.hunter(s.id)&&length(s.pos-p->pos)<=r.empRadius&&lineOfSight(p->pos+Vec3(0,1,0),s.pos+Vec3(0,1,0))){s.empUntil=now+r.empSeconds;s.reconUntil=s.jamUntil=0;}for(auto& t:hunt.traps)if(t.armed&&length(t.pos-p->pos)<=r.empRadius)t.disabledUntil=now+r.empSeconds;}
        else if(action==HUNT_SHOCK&&now>=hunt.shockReady){hunt.shockReady=now+r.shockCooldown;for(auto& s:hunt.players)if(hunt.live(s.id)&&!hunt.hunter(s.id)&&length(s.pos-p->pos)<=r.shockRadius&&lineOfSight(p->pos+Vec3(0,1,0),s.pos+Vec3(0,1,0))){s.disorientedUntil=now+r.shockSeconds;hunt.evidenceAt(s.id,HUNT_NOISE_SCAN,s.pos,8);}}
        else if(action==HUNT_OVERDRIVE&&now>=hunt.overdriveReady){hunt.overdriveReady=now+r.overdriveCooldown;hunt.overdriveUntil=now+r.overdriveSeconds;hunt.thermalUntil=0;}
        else return;
    }else if(action==HUNT_HEAL){
        if(p->klass!=HUNT_MEDIC||p->healCharges<=0||now<p->classReady)return;auto* ally=hunt.find(target<0?id:target);auto* vital=ally?pvpm.find(ally->id):nullptr;
        if(!ally||!vital||!hunt.live(ally->id)||hunt.hunter(ally->id)||vital->health>=r.survivorHealth||length(ally->pos-p->pos)>r.reviveRange||!lineOfSight(p->pos+Vec3(0,.8f,0),ally->pos+Vec3(0,.8f,0)))return;
        p->healCharges--;p->classLocked=true;p->classReady=now+8;vital->health=std::min(r.survivorHealth,vital->health+r.medicHeal);pvpSyncVitals(ally->id);if(ally->id!=id)huntAward(id,1);
    }else if(action==HUNT_CLASS_ABILITY){
        if(p->abilityCharges<=0||now<p->classReady||p->empUntil>now)return;
        if(p->klass==HUNT_SCOUT)p->scoutUntil=now+10;
        else if(p->klass==HUNT_ENGINEER){
            float yaw=id==pvpLocalId()?player.yaw:net.findById(id)?net.findById(id)->yaw:0;
            Vec3 at=p->pos+Vec3(-std::sin(yaw),0,-std::cos(yaw))*1.8f,normal;float hit=2;
            if(!rayWorld(at+Vec3(0,1.2f,0),{0,-1,0},3,hit,normal)||normal.y<.65f)return;at.y+=1.2f-hit;
            if(circleBlocked(at.x,at.z,at.y+.05f,.25f,.4f,0)||!lineOfSight(p->pos+Vec3(0,.7f,0),at+Vec3(0,.2f,0)))return;
            if(hunt.traps.size()>=16)return;for(auto& t:hunt.traps)if(t.armed&&length(t.pos-at)<1)return;
            hunt.traps.push_back({hunt.nextTrap++,id,at,true,0});
        }else if(p->klass==HUNT_TECHNICIAN){for(auto& s:hunt.players)if(hunt.live(s.id)&&!hunt.hunter(s.id)&&length(s.pos-p->pos)<12)s.jamUntil=now+12;
            hunt.evidence.erase(std::remove_if(hunt.evidence.begin(),hunt.evidence.end(),[&](const HuntEvidence& e){return length(e.pos-p->pos)<18;}),hunt.evidence.end());
        }else if(p->klass==HUNT_RECON)p->reconUntil=now+7;
        else return;
        p->abilityCharges--;p->classLocked=true;p->classReady=now+r.classCooldown;hunt.evidenceAt(id,HUNT_NOISE_DEVICE,p->pos,10);
    }else return;
    hunt.dirty=true;hunt.event++;
}

std::vector<HuntContact> Game::huntContacts(int viewer)const{
    std::vector<HuntContact> contacts;const auto* self=hunt.find(viewer);if(!self||!hunt.live(viewer)||!hunt.fighting())return contacts;
    const auto& p=*self;const auto& rules=hunt.rules;
    if(hunt.hunter(viewer)){
        if(hunt.thermalUntil>hunt.clock)for(const auto& s:hunt.players)if(hunt.live(s.id)&&!hunt.hunter(s.id)&&s.jamUntil<=hunt.clock&&length(s.pos-p.pos)<=rules.thermalRadius&&lineOfSight(p.pos+Vec3(0,1.5f,0),s.pos+Vec3(0,1,0)))contacts.push_back({s.id,0,coarse(s.pos,2),hunt.clock+.3f,2});
        for(auto it=hunt.evidence.rbegin();it!=hunt.evidence.rend()&&contacts.size()<6;++it)if(it->until>hunt.clock)contacts.push_back({it->id,it->kind+1,it->pos,it->until,it->radius});
    }else if(const auto* h=hunt.find(hunt.hunterId)){
        Vec3 drone=p.pos+Vec3(0,1,0),normal;float ceiling;
        drone.y+=rayWorld(drone,{0,1,0},1.25f,ceiling,normal)?clampf(ceiling-.25f,.15f,1.f):1.f;
        if(p.reconUntil>hunt.clock&&p.reconUntil-hunt.clock<6.3f&&p.empUntil<=hunt.clock&&length(h->pos-p.pos)<=45&&lineOfSight(drone,h->pos+Vec3(0,1,0)))contacts.push_back({h->id,7,coarse(h->pos,5),hunt.clock+.3f,5});
        if(p.klass==HUNT_SCOUT&&h->moving&&length(h->pos-p.pos)<(p.scoutUntil>hunt.clock?35:18))contacts.push_back({h->id,8,coarse(h->pos,12),hunt.clock+.3f,12});
    }
    if(contacts.size()>6)contacts.resize(6);return contacts;
}
std::string Game::huntSnapshot(int viewer)const{
    std::ostringstream out;out.precision(4);const auto* self=hunt.find(viewer);const bool hunter=hunt.hunter(viewer);
    Vec3 extract=hunt.phase>=HUNT_EXTRACTION?(hunter?coarse(hunt.extractionPoint,24):hunt.extractionPoint):Vec3();
    out<<"HU "<<hunt.epoch<<' '<<hunt.sequence<<' '<<hunt.hunterId<<' '<<hunt.phase<<' '<<hunt.clock<<' '<<hunt.phaseLeft<<' '<<hunt.winner<<' '<<hunt.outcome<<' '<<hunt.event<<' '<<hunt.started<<' '<<hunt.released<<' '<<extract.x<<' '<<extract.y<<' '<<extract.z;
    HuntRules rules=hunt.rules;for(float* v:configFloats(rules))out<<' '<<*v;for(int* v:configInts(rules))out<<' '<<*v;
    size_t connected=0;for(const auto& p:hunt.players)if(p.connected)connected++;
    out<<' '<<connected;for(const auto& p:hunt.players)if(p.connected){
        const bool allied=!hunter&&!hunt.hunter(p.id);const auto* target=hunt.find(p.holdTarget);
        const int helping=allied&&p.status==HUNT_ALIVE&&target&&target->status==HUNT_DOWNED&&target->reviver==p.id?p.holdTarget:-1;
        const bool visible=allied||(hunter&&huntCanObserve(viewer,p.id));
        out<<' '<<p.id<<' '<<p.status<<' '<<p.klass<<' '<<p.revivesUsed<<' '<<p.connected<<' '<<p.admitted<<' '<<helping<<' '<<(allied?p.reviveProgress:0)<<' '<<(visible?p.reconUntil:0)<<' '<<(visible?p.jamUntil:0)<<' '<<(hunt.phase==HUNT_FINISHED?p.extractions:0);
    }
    const HuntPlayer empty;const auto& p=self?*self:empty;
    out<<' '<<p.id<<' '<<p.abilityCharges<<' '<<p.healCharges<<' '<<p.bleed<<' '<<p.reviveProgress<<' '<<p.reviver<<' '<<p.extractProgress<<' '<<p.classReady<<' '<<p.empUntil<<' '<<p.disorientedUntil<<' '<<p.jamUntil<<' '<<p.reconUntil<<' '<<p.scoutUntil<<' '<<p.protectionUntil<<' '<<p.classLocked;
    out<<' '<<p.survival<<' '<<p.undetected<<' '<<p.damageDealt<<' '<<p.damageReceived<<' '<<p.revives<<' '<<p.eliminations<<' '<<p.traps<<' '<<p.recon<<' '<<p.extractions<<' '<<p.scanAttempts<<' '<<p.scanSuccesses;
    out<<' '<<(hunter?hunt.thermalUntil:0)<<' '<<(hunter?hunt.thermalReady:0)<<' '<<(hunter?hunt.scannerReady:0)<<' '<<(hunter?hunt.empReady:0)<<' '<<(hunter?hunt.shockReady:0)<<' '<<(hunter?hunt.overdriveReady:0)<<' '<<(hunter?hunt.overdriveUntil:0);
    const auto contacts=huntContacts(viewer);out<<' '<<contacts.size();for(const auto& c:contacts)out<<' '<<c.id<<' '<<c.kind<<' '<<c.pos.x<<' '<<c.pos.y<<' '<<c.pos.z<<' '<<c.until<<' '<<c.radius;
    return out.str();
}
bool Game::huntReceive(const char* line){
    if(!line||!huntOn()||!net.active()||net.isHost())return false;
    std::istringstream in(line);std::string tag,extra;if(!(in>>tag))return false;
    if(tag=="HT"){
        int epoch,event,id,life;Vec3 pos;float yaw;if(!(in>>epoch>>event>>id>>life>>pos.x>>pos.y>>pos.z>>yaw)||in>>extra||epoch!=pvpm.epoch||event<=hunt.teleportSeen||id!=pvpLocalId()||!sane(pos)||!std::isfinite(yaw)||life<1)return false;
        auto* q=pvpm.find(id);if(!q||life<q->life)return false;hunt.teleportSeen=event;player.pos=pos;player.yaw=yaw;player.vel={};q->pos=pos;q->life=life;pvpAppliedLife=pvpGrantLife=life;pvpGrant=false;if(auto* h=hunt.find(id))h->pos=pos;return true;
    }
    if(tag=="HR"){
        int epoch,seq,id,count;if(!(in>>epoch>>seq>>id>>count)||in>>extra||epoch!=pvpm.epoch||seq<=hunt.rewardSeen||id!=pvpLocalId()||count<1||count>3)return false;hunt.rewardSeen=seq;for(int n=0;n<count;n++)progObjective();return true;
    }
    if(tag!="HU")return false;
    HuntState next=hunt;int started,released;
    if(!(in>>next.epoch>>next.sequence>>next.hunterId>>next.phase>>next.clock>>next.phaseLeft>>next.winner>>next.outcome>>next.event>>started>>released>>next.extractionPoint.x>>next.extractionPoint.y>>next.extractionPoint.z)||next.epoch!=pvpm.epoch||next.sequence<=hunt.seen||next.phase<HUNT_WAITING||next.phase>HUNT_FINISHED||next.winner< -1||next.winner>1||next.outcome<0||next.outcome>HUNT_ABORTED||!sane(next.extractionPoint)||!std::isfinite(next.clock+next.phaseLeft)||next.clock<0||next.phaseLeft<0||(started!=0&&started!=1)||(released!=0&&released!=1))return false;
    for(float* v:configFloats(next.rules))if(!(in>>*v))return false;for(int* v:configInts(next.rules))if(!(in>>*v))return false;
    std::string error;if(!huntValidateRules(next.rules,error)||next.clock>next.rules.total()+.1f)return false;
    int count;if(!(in>>count)||count<0||count>8)return false;std::vector<HuntPlayer> rows;
    for(int n=0;n<count;n++){int id,status,klass,revived,connected,admitted,helping,extracted;float progress,recon,jam;
        if(!(in>>id>>status>>klass>>revived>>connected>>admitted>>helping>>progress>>recon>>jam>>extracted)||id<1||status<0||status>HUNT_SPECTATOR||klass<0||klass>=HUNT_CLASS_COUNT||revived<0||revived>1||(connected!=0&&connected!=1)||(admitted!=0&&admitted!=1)||helping< -1||helping==id||!std::isfinite(progress)||progress<0||progress>1||!std::isfinite(recon)||recon<0||recon>7200||!std::isfinite(jam)||jam<0||jam>7200||extracted<0||extracted>1||(next.phase!=HUNT_FINISHED&&extracted))return false;
        for(auto& r:rows)if(r.id==id)return false;HuntPlayer p;if(auto* prior=next.find(id))p=*prior;p.id=id;p.status=status;p.klass=klass;p.revivesUsed=revived;p.connected=connected!=0;p.admitted=admitted!=0;p.holdTarget=helping;p.reviveProgress=progress;p.reconUntil=recon;p.jamUntil=jam;p.extractions=extracted;rows.push_back(p);
    }
    next.players=std::move(rows);int self,locked;if(!(in>>self))return false;auto* p=next.find(self);if(!p||self!=pvpLocalId())return false;
    if(!(in>>p->abilityCharges>>p->healCharges>>p->bleed>>p->reviveProgress>>p->reviver>>p->extractProgress>>p->classReady>>p->empUntil>>p->disorientedUntil>>p->jamUntil>>p->reconUntil>>p->scoutUntil>>p->protectionUntil>>locked))return false;
    for(float v:{p->bleed,p->reviveProgress,p->extractProgress,p->classReady,p->empUntil,p->disorientedUntil,p->jamUntil,p->reconUntil,p->scoutUntil,p->protectionUntil})if(!std::isfinite(v)||v<0||v>7200)return false;
    if(p->abilityCharges<0||p->abilityCharges>6||p->healCharges<0||p->healCharges>6||locked<0||locked>1||p->reviver< -1)return false;p->classLocked=locked!=0;
    if(!(in>>p->survival>>p->undetected>>p->damageDealt>>p->damageReceived>>p->revives>>p->eliminations>>p->traps>>p->recon>>p->extractions>>p->scanAttempts>>p->scanSuccesses))return false;
    for(float v:{p->survival,p->undetected,p->damageDealt,p->damageReceived})if(!std::isfinite(v)||v<0||v>10000000)return false;
    for(int v:{p->revives,p->eliminations,p->traps,p->recon,p->extractions})if(v<0||v>10000)return false;
    if(p->scanAttempts<0||p->scanAttempts>10000000||p->scanSuccesses<0||p->scanSuccesses>p->scanAttempts)return false;
    if(!(in>>next.thermalUntil>>next.thermalReady>>next.scannerReady>>next.empReady>>next.shockReady>>next.overdriveReady>>next.overdriveUntil))return false;
    for(float v:{next.thermalUntil,next.thermalReady,next.scannerReady,next.empReady,next.shockReady,next.overdriveReady,next.overdriveUntil})if(!std::isfinite(v)||v<0||v>7200)return false;
    if(!(in>>count)||count<0||count>6)return false;next.contacts.clear();for(int n=0;n<count;n++){HuntContact c;if(!(in>>c.id>>c.kind>>c.pos.x>>c.pos.y>>c.pos.z>>c.until>>c.radius)||c.kind<0||c.kind>8||!sane(c.pos)||!std::isfinite(c.until+c.radius)||c.until<0||c.radius<1||c.radius>100)return false;next.contacts.push_back(c);}if(in>>extra)return false;
    next.started=started!=0;next.released=released!=0;next.seen=next.sequence;hunt=std::move(next);
    for(auto& h:hunt.players)if(auto* q=pvpm.find(h.id)){q->team=hunt.hunter(h.id)?1:0;net.setAssignedTeam(h.id,q->team);q->alive=h.admitted&&h.status<=HUNT_DOWNED;if(!q->alive)q->health=0;h.pos=q->pos;}
    huntApplyLocal();return true;
}
