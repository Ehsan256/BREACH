#include "game.h"
#include "hunt_props.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
std::vector<float*> configFloats(HuntRules& r){return {&r.preparation,&r.active,&r.escalation,&r.extraction,&r.hunterHealth,&r.hunterArmor,&r.survivorHealth,&r.hunterSpeed,&r.survivorSpeed,&r.downedHealth,&r.bleedSeconds,&r.reviveSeconds,&r.medicReviveSeconds,&r.reviveHealth,&r.reviveRange,&r.crawlSpeed,&r.extractionHold,&r.extractionRadius,&r.extractionVertical,&r.classCooldown,&r.medicHeal,&r.trapDamage,&r.trapRadius};}
std::vector<int*> configInts(HuntRules& r){return {&r.minimumPlayers,&r.maximumPlayers,&r.engineerTraps,&r.medicCharges,&r.technicianCharges,&r.reconCharges,&r.scoutCharges};}
Vec3 coarse(const Vec3& p,float cell){return {std::floor(p.x/cell)*cell+cell*.5f,p.y,std::floor(p.z/cell)*cell+cell*.5f};}
bool sane(const Vec3& p){return std::isfinite(p.x+p.y+p.z)&&std::fabs(p.x)+std::fabs(p.y)+std::fabs(p.z)<100000;}
}

void Game::huntSendInput(int action,int target){
    if(!huntOn())return;auto* q=pvpm.find(pvpLocalId());if(!q)return;
    std::string line="MI U "+std::to_string(pvpm.epoch)+" "+std::to_string(q->life)+" "+std::to_string(++hunt.localRequest)+" "+std::to_string(action)+" "+std::to_string(target);
    if(action==HUNT_ROTATE){const auto* p=hunt.find(pvpLocalId());if(!p)return;line+=' '+std::to_string(p->propChangedAt);}
    if(net.active()&&!net.isHost())net.sendModeInput(line);else huntInput(pvpLocalId(),line);
}
void Game::huntInput(int id,const std::string& line){
    if(!huntOn()||(net.active()&&!net.isHost())||hunt.phase==HUNT_FINISHED)return;
    std::istringstream in(line);std::string mi,tag,extra;int epoch,life,sequence,action,target;
    if(!(in>>mi>>tag>>epoch>>life>>sequence>>action>>target)||mi!="MI"||tag!="U"||epoch!=pvpm.epoch||sequence<1||sequence>10000000||action<HUNT_SELECT_CLASS||action>HUNT_ROTATE)return;
    float form=0;if(action==HUNT_ROTATE&&(!(in>>form)||!std::isfinite(form)))return;
    if(in>>extra)return;
    auto* p=hunt.find(id);auto* q=pvpm.find(id);if(!p||!q||!p->connected||life!=q->life||sequence<=p->request)return;
    if(action==HUNT_ROTATE){
        // Streamed angles cannot consume the discrete action sequence: a later
        // angle may arrive before X, which must still be allowed to change form.
        // The form timestamp prevents a delayed angle affecting a later disguise.
        // HU rounds timestamps to six significant digits; .02s is far below the
        // .8s minimum between transformations while tolerating that rounding.
        auto it=huntNet.shooters.find(id);
        if(it==huntNet.shooters.end()||sequence<=it->second.rotateSeq||!huntCanAct(id)||hunt.hunter(id)||
           p->prop<0||std::fabs(form-p->propChangedAt)>.02f||target< -3142||target>3142)return;
        it->second.rotateSeq=sequence;p->propYaw=std::remainder(target*.001f,2*PI);
        // Use the existing unreliable snapshots, without restarting the disguise
        // animation, emitting ability events or flooding reliable world updates.
        hunt.sync=std::min(hunt.sync,.05f);return;
    }
    p->request=sequence;
    if(p->prop>=0&&action!=HUNT_DISGUISE&&action!=HUNT_CANCEL_HOLD)return;
    if(hunt.propPanic&&action!=HUNT_DISGUISE&&action!=HUNT_CANCEL_HOLD&&action!=HUNT_SCAN&&action!=HUNT_ROTATE)return;   // no classes/abilities/revive/heal in Prop Panic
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
        // E is the only Hunter ability. Old/forged thermal, EMP, shock and
        // overdrive requests cannot change any gameplay state.
        if(action!=HUNT_SCAN||target!=-1||!hunt.fighting()||hunt.scanCharges<=0||hunt.scanUntil>now)return;
        --hunt.scanCharges;hunt.scanUntil=now+HUNT_SCAN_SECONDS;hunt.scanContacts.clear();p->scanAttempts++;
        for(auto& s:hunt.players)if(hunt.live(s.id)&&!hunt.hunter(s.id)&&hunt.scanContacts.size()<7){
            Vec3 area=coarse(s.pos,HUNT_SCAN_CELL);area.y=0;
            hunt.scanContacts.push_back({s.id,HUNT_NOISE_SCAN+1,area,hunt.scanUntil,HUNT_SCAN_CELL*.5f});
            s.undetected=std::max(0.f,s.undetected-2);p->recon++;
        }
        if(!hunt.scanContacts.empty())p->scanSuccesses++;
    }else if(action==HUNT_DISGUISE){
        // target -1: random disguise (or back to human). target >= 0: aim-to-copy
        // that fixture kind; the host still validates kind, proximity and fit.
        if(target<-1||target>=HD_COUNT||now<p->propReady)return;
        if(target>=0&&!huntPropValid(mapIndex,target))return;
        if(id==pvpLocalId()&&(player.mantleT>0||trav.onLadder>=0))return;
        const float floor=groundHeightAt(p->pos.x,p->pos.z,.53f,p->pos.y,.05f);
        if(std::fabs(p->pos.y-floor)>.18f)return;
        float yaw=id==pvpLocalId()?player.yaw:net.findById(id)?net.findById(id)->yaw:0;
        if(id!=pvpLocalId()&&!net.findById(id))for(const auto& e:enemies)if(e.pvpBotId==id){yaw=e.yaw;break;}   // bot props face their heading, not north
        if(!std::isfinite(yaw))return;
        yaw=std::remainder(yaw,2*PI);
        if(p->prop>=0&&target<0){
            // Never expand back into a human through a low roof or wall.
            if(circleBlocked(p->pos.x,p->pos.z,p->pos.y+.025f,.36f,1.8f,0))return;
            p->lastProp=p->prop;p->prop=-1;
        }else{
            if(target>=0&&target==p->prop)return;   // already that object: never spend the change
            if(hunt.propPanic&&!pvpm.nm.hidePhase&&pvpm.nm.ensure(id).charges<=0)return;   // change-once spent (direct swaps count too)
            int chosen=-1;float chosenYaw=yaw;
            if(target>=0){
                // Copy only near a real example (client aims within 6m; 8m here
                // absorbs pose lag) and inherit that fixture's heading.
                float best=64.f;bool found=false;
                for(const auto& f:huntFixtures(mapIndex))if(f.kind==target){
                    const float dx=f.pos.x-p->pos.x,dz=f.pos.z-p->pos.z,d2=dx*dx+dz*dz;
                    if(d2<best){best=d2;chosenYaw=f.yaw;found=true;}
                }
                if(!found)return;
                chosen=target;
                if(circleBlocked(p->pos.x,p->pos.z,p->pos.y+.025f,huntPropRadius(chosen),1.8f,0))return;
            }else{
                auto kinds=huntPropKinds(mapIndex);
                kinds.erase(std::remove(kinds.begin(),kinds.end(),p->lastProp),kinds.end());
                if(p->prop>=0)kinds.erase(std::remove(kinds.begin(),kinds.end(),p->prop),kinds.end());
                // Prop-sized fit: a small object may transform in a gap the old
                // fixed .53 hull refused; kinds that do not fit are not rolled.
                kinds.erase(std::remove_if(kinds.begin(),kinds.end(),[&](int kind){
                    return circleBlocked(p->pos.x,p->pos.z,p->pos.y+.025f,huntPropRadius(kind),1.8f,0);
                }),kinds.end());
                if(kinds.empty())return;
                auto& seed=huntRotation.random;seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
                chosen=kinds[seed%kinds.size()];
            }
            p->prop=chosen;p->lastProp=p->prop;p->propYaw=std::remainder(chosenYaw,2*PI);
            if(hunt.propPanic&&!pvpm.nm.hidePhase)pvpm.nm.ensure(id).charges--;   // hide changes are free
        }
        p->propChangedAt=now;p->propReady=now+HUNT_PROP_COOLDOWN;p->propVisualValid=false;
        if(p->prop>=0)p->reconUntil=0; // A stowed drone must not audibly reveal a hidden prop.
        p->holdTarget=-1;p->holdLease=0;p->extractProgress=0;
        if(auto it=huntNet.shooters.find(id);it!=huntNet.shooters.end()){
            for(auto& ammo:it->second.ammo){ammo.reloading=false;ammo.reload=ReloadState();}
            it->second.equipUntil=std::max(it->second.equipUntil,now+.3f);
            huntSendAmmo(id);
        }
        if(id==pvpLocalId()){
            for(auto& weapon:weapons)reloadCancel(weapon);
            cooking=false;cookT=throwTimer=meleeTimer=lungeT=lungeLeft=0;actQueue=ActionQueue();fireBufT=0;
            aiming=adsLatch=false;adsT=scopeFade=0;mouseDown[0]=mouseDown[1]=mousePressed[0]=mousePressed[1]=false;
        }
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
    const auto& p=*self;
    if(hunt.hunter(viewer)){
        if(hunt.scanUntil>hunt.clock)for(const auto& c:hunt.scanContacts)if(c.until>hunt.clock&&hunt.live(c.id)&&!hunt.hunter(c.id))contacts.push_back(c);
    }else if(const auto* h=hunt.find(hunt.hunterId)){
        Vec3 drone=p.pos+Vec3(0,1,0),normal;float ceiling;
        drone.y+=rayWorld(drone,{0,1,0},1.25f,ceiling,normal)?clampf(ceiling-.25f,.15f,1.f):1.f;
        if(p.reconUntil>hunt.clock&&p.reconUntil-hunt.clock<6.3f&&p.empUntil<=hunt.clock&&length(h->pos-p.pos)<=45&&lineOfSight(drone,h->pos+Vec3(0,1,0)))contacts.push_back({h->id,7,coarse(h->pos,5),hunt.clock+.3f,5});
        if(p.klass==HUNT_SCOUT&&h->moving&&length(h->pos-p.pos)<(p.scoutUntil>hunt.clock?35:18))contacts.push_back({h->id,8,coarse(h->pos,12),hunt.clock+.3f,12});
    }
    if(contacts.size()>7)contacts.resize(7);return contacts;
}
std::string Game::huntSnapshot(int viewer)const{
    std::ostringstream out;out.precision(6);const auto* self=hunt.find(viewer);const bool hunter=hunt.hunter(viewer);
    Vec3 extract=hunt.phase>=HUNT_EXTRACTION?(hunter?coarse(hunt.extractionPoint,24):hunt.extractionPoint):Vec3();
    out<<"HU "<<hunt.epoch<<' '<<hunt.sequence<<' '<<hunt.hunterId<<' '<<hunt.phase<<' '<<hunt.clock<<' '<<hunt.phaseLeft<<' '<<hunt.winner<<' '<<hunt.outcome<<' '<<hunt.event<<' '<<hunt.started<<' '<<hunt.released<<' '<<extract.x<<' '<<extract.y<<' '<<extract.z;
    out.precision(4);HuntRules rules=hunt.rules;for(float* v:configFloats(rules))out<<' '<<*v;for(int* v:configInts(rules))out<<' '<<*v;
    size_t connected=0;for(const auto& p:hunt.players)if(p.connected)connected++;
    out<<' '<<connected;for(const auto& p:hunt.players)if(p.connected){
        const bool allied=!hunter&&!hunt.hunter(p.id);const auto* target=hunt.find(p.holdTarget);
        const int helping=allied&&p.status==HUNT_ALIVE&&target&&target->status==HUNT_DOWNED&&target->reviver==p.id?p.holdTarget:-1;
        const bool visible=allied||(hunter&&huntCanObserve(viewer,p.id));
        out<<' '<<p.id<<' '<<p.status<<' '<<p.klass<<' '<<p.revivesUsed<<' '<<p.connected<<' '<<p.admitted<<' '<<helping<<' '<<(allied?p.reviveProgress:0)<<' '<<(visible?p.reconUntil:0)<<' '<<(visible?p.jamUntil:0)<<' '<<(hunt.phase==HUNT_FINISHED?p.extractions:0);
        out<<' '<<p.prop;out.precision(6);out<<' '<<p.propChangedAt<<' '<<p.propReady;out.precision(4);out<<' '<<p.propYaw;
    }
    const HuntPlayer empty;const auto& p=self?*self:empty;
    out<<' '<<p.id<<' '<<p.abilityCharges<<' '<<p.healCharges<<' '<<p.bleed<<' '<<p.reviveProgress<<' '<<p.reviver<<' '<<p.extractProgress<<' '<<p.classReady<<' '<<p.empUntil<<' '<<p.disorientedUntil<<' '<<p.jamUntil<<' '<<p.reconUntil<<' '<<p.scoutUntil<<' '<<p.protectionUntil<<' '<<p.classLocked;
    out<<' '<<p.survival<<' '<<p.undetected<<' '<<p.damageDealt<<' '<<p.damageReceived<<' '<<p.revives<<' '<<p.eliminations<<' '<<p.traps<<' '<<p.recon<<' '<<p.extractions<<' '<<p.scanAttempts<<' '<<p.scanSuccesses;
    out.precision(6);out<<' '<<(hunter?hunt.scanCharges:0)<<' '<<(hunter?hunt.scanUntil:0);
    const auto contacts=huntContacts(viewer);out<<' '<<contacts.size();for(const auto& c:contacts){
        // A Hunter area always has the same kind, zero altitude, 12m half-
        // width and the common scan expiry. Do not repeat those per target.
        if(hunter){int slot=0;for(const auto& row:hunt.players)if(row.connected){if(row.id==c.id)break;++slot;}out<<' '<<slot<<' '<<(int)c.pos.x<<' '<<(int)c.pos.z;}
        else out<<' '<<c.id<<' '<<c.kind<<' '<<c.pos.x<<' '<<c.pos.y<<' '<<c.pos.z<<' '<<c.until<<' '<<c.radius;
    }
    out<<" MH "<<hunt.hunterIds.size();   // Phase 5 multi-hunter roster
    for(int hid:hunt.hunterIds)out<<' '<<hid;
    return out.str();
}
bool Game::huntReceive(const char* line){
    if(!line||!huntOn()||!net.active()||net.isHost())return false;
    std::istringstream in(line);std::string tag,extra;if(!(in>>tag))return false;
    if(tag=="HT"){
        int epoch,event,id,life;Vec3 pos;float yaw;if(!(in>>epoch>>event>>id>>life>>pos.x>>pos.y>>pos.z>>yaw)||in>>extra||epoch!=pvpm.epoch||event<=hunt.teleportSeen||id!=pvpLocalId()||!sane(pos)||!std::isfinite(yaw)||life<1)return false;
        auto* q=pvpm.find(id);if(!q||life<q->life)return false;hunt.teleportSeen=event;player.pos=pos;player.yaw=yaw;player.vel={};q->pos=pos;q->life=life;pvpAppliedLife=pvpGrantLife=life;pvpGrant=false;if(auto* h=hunt.find(id))h->pos=pos;
        // Hunt teleports bypass ordinary respawn/loadout application, but the
        // owner pose still must advertise the authoritative life to the host.
        if(auto* own=net.findById(id)){own->pvpLife=own->ownerLife=life;own->x=own->rx=pos.x;own->y=own->ry=pos.y;own->z=own->rz=pos.z;own->yaw=own->rYaw=yaw;own->motion=NetMotion();own->motion.pos=pos;own->alive=q->alive;own->health=q->health;}
        return true;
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
    for(int n=0;n<count;n++){int id,status,klass,revived,connected,admitted,helping,extracted,prop;float progress,recon,jam,changed,ready,yaw;
        if(!(in>>id>>status>>klass>>revived>>connected>>admitted>>helping>>progress>>recon>>jam>>extracted)||id<1||status<0||status>HUNT_SPECTATOR||klass<0||klass>=HUNT_CLASS_COUNT||revived<0||revived>1||(connected!=0&&connected!=1)||(admitted!=0&&admitted!=1)||helping< -1||helping==id||!std::isfinite(progress)||progress<0||progress>1||!std::isfinite(recon)||recon<0||recon>7200||!std::isfinite(jam)||jam<0||jam>7200||extracted<0||extracted>1||(next.phase!=HUNT_FINISHED&&extracted))return false;
        if(!(in>>prop>>changed>>ready>>yaw)||prop< -1||(prop>=0&&!huntPropValid(mapIndex,prop))||!std::isfinite(changed+ready+yaw)||changed<0||changed>next.clock+.1f||ready<changed||ready>changed+HUNT_PROP_COOLDOWN+.02f||ready>next.clock+HUNT_PROP_COOLDOWN+.1f||std::fabs(yaw)>PI+.001f)return false;
        if((prop>=0&&(status!=HUNT_ALIVE||!admitted||id==next.hunterId))||((status!=HUNT_ALIVE||!admitted||id==next.hunterId)&&(changed!=0||ready!=0||yaw!=0)))return false;
        for(auto& r:rows)if(r.id==id)return false;HuntPlayer p;if(auto* prior=next.find(id))p=*prior;p.id=id;p.status=status;p.klass=klass;p.revivesUsed=revived;p.connected=connected!=0;p.admitted=admitted!=0;p.holdTarget=helping;p.reviveProgress=progress;p.reconUntil=recon;p.jamUntil=jam;p.extractions=extracted;
        if(p.prop!=prop||std::fabs(p.propChangedAt-changed)>.02f)p.propVisualValid=false;
        p.prop=prop;p.propChangedAt=changed;p.propReady=ready;p.propYaw=yaw;if(prop>=0)p.lastProp=prop;else if(changed==0||status!=HUNT_ALIVE||!admitted||id==next.hunterId||next.phase==HUNT_FINISHED)p.lastProp=-1;rows.push_back(p);
    }
    next.players=std::move(rows);int self,locked;if(!(in>>self))return false;auto* p=next.find(self);if(!p||self!=pvpLocalId())return false;
    if(!(in>>p->abilityCharges>>p->healCharges>>p->bleed>>p->reviveProgress>>p->reviver>>p->extractProgress>>p->classReady>>p->empUntil>>p->disorientedUntil>>p->jamUntil>>p->reconUntil>>p->scoutUntil>>p->protectionUntil>>locked))return false;
    for(float v:{p->bleed,p->reviveProgress,p->extractProgress,p->classReady,p->empUntil,p->disorientedUntil,p->jamUntil,p->reconUntil,p->scoutUntil,p->protectionUntil})if(!std::isfinite(v)||v<0||v>7200)return false;
    if(p->abilityCharges<0||p->abilityCharges>6||p->healCharges<0||p->healCharges>6||locked<0||locked>1||p->reviver< -1)return false;p->classLocked=locked!=0;
    if(!(in>>p->survival>>p->undetected>>p->damageDealt>>p->damageReceived>>p->revives>>p->eliminations>>p->traps>>p->recon>>p->extractions>>p->scanAttempts>>p->scanSuccesses))return false;
    for(float v:{p->survival,p->undetected,p->damageDealt,p->damageReceived})if(!std::isfinite(v)||v<0||v>10000000)return false;
    for(int v:{p->revives,p->eliminations,p->traps,p->recon,p->extractions})if(v<0||v>10000)return false;
    if(p->scanAttempts<0||p->scanAttempts>HUNT_SCAN_CHARGES||p->scanSuccesses<0||p->scanSuccesses>p->scanAttempts)return false;
    if(!(in>>next.scanCharges>>next.scanUntil)||next.scanCharges<0||next.scanCharges>HUNT_SCAN_CHARGES||!std::isfinite(next.scanUntil)||next.scanUntil<0||next.scanUntil>next.clock+HUNT_SCAN_SECONDS+.1f)return false;
    if(!next.hunter(self)&&(next.scanCharges!=0||next.scanUntil!=0))return false;
    // Hunt's pool is exactly HUNT_SCAN_CHARGES for its one hunter. Prop Panic's
    // pool is smaller (2+props/2, fixed at round start) and shared between
    // hunters, so charges+own attempts can be below it (a co-hunter scanned)
    // and a roster-derived pool would shrink when a prop disconnects: cap at
    // the Hunt maximum instead of demanding equality, which rejected every
    // LAN hunter snapshot in Prop Panic.
    if(next.hunter(self)&&((next.propPanic?next.scanCharges+p->scanAttempts>HUNT_SCAN_CHARGES
                                            :next.scanCharges+p->scanAttempts!=HUNT_SCAN_CHARGES)
                           ||(next.scanUntil>0&&p->scanAttempts==0)))return false;
    next.thermalUntil=next.thermalReady=next.scannerReady=next.empReady=next.shockReady=next.overdriveReady=next.overdriveUntil=0;
    if(!(in>>count)||count<0||count>7)return false;next.contacts.clear();for(int n=0;n<count;n++){
        HuntContact c;
        if(next.hunter(self)){int slot;if(!(in>>slot>>c.pos.x>>c.pos.z)||slot<0||slot>=(int)next.players.size())return false;c.id=next.players[slot].id;c.kind=HUNT_NOISE_SCAN+1;c.pos.y=0;c.until=next.scanUntil;c.radius=HUNT_SCAN_CELL*.5f;}
        else if(!(in>>c.id>>c.kind>>c.pos.x>>c.pos.y>>c.pos.z>>c.until>>c.radius))return false;
        if(!sane(c.pos)||!std::isfinite(c.until+c.radius)||c.until<next.clock-.1f||c.until>next.clock+HUNT_SCAN_SECONDS+.1f||c.radius<1||c.radius>100)return false;
        const auto* subject=next.find(c.id);if(!subject||!next.live(c.id))return false;
        if(std::any_of(next.contacts.begin(),next.contacts.end(),[&](const HuntContact& other){return other.id==c.id&&other.kind==c.kind;}))return false;
        if(next.hunter(self)){
            const auto centered=[](float value){return std::fabs((value-HUNT_SCAN_CELL*.5f)/HUNT_SCAN_CELL-std::round((value-HUNT_SCAN_CELL*.5f)/HUNT_SCAN_CELL))<.001f;};
            if(next.hunter(c.id)||c.kind!=HUNT_NOISE_SCAN+1||next.scanUntil<=next.clock||std::fabs(c.until-next.scanUntil)>.1f||c.radius!=HUNT_SCAN_CELL*.5f||c.pos.y!=0||!centered(c.pos.x)||!centered(c.pos.z))return false;
        }else if(!next.hunter(c.id)||(c.kind!=7&&c.kind!=8)||(c.kind==7&&c.radius!=5)||(c.kind==8&&c.radius!=12))return false;
        next.contacts.push_back(c);
    }
    { std::string mh; size_t nh=0;
      if(!(in>>mh>>nh)||mh!="MH"||nh>3)return false;
      next.hunterIds.clear();
      for(size_t i=0;i<nh;i++){int hid;if(!(in>>hid)||hid<1||hid>1000000)return false;
          if(!next.find(hid))return false;next.hunterIds.push_back(hid);}
      if(nh&&next.hunterIds[0]!=next.hunterId)return false; }
    if(in>>extra)return false;
    next.scanContacts=next.hunter(self)?next.contacts:std::vector<HuntContact>();
    const auto* oldSelf=hunt.find(self);const bool formChanged=oldSelf&&(oldSelf->prop!=p->prop||oldSelf->propChangedAt!=p->propChangedAt);
    next.started=started!=0;next.released=released!=0;next.seen=next.sequence;hunt=std::move(next);
    if(formChanged){
        for(auto& weapon:weapons)reloadCancel(weapon);
        cooking=false;cookT=throwTimer=meleeTimer=lungeT=lungeLeft=0;actQueue=ActionQueue();fireBufT=0;
        aiming=adsLatch=false;adsT=scopeFade=0;mouseDown[0]=mouseDown[1]=mousePressed[0]=mousePressed[1]=false;
    }
    for(auto& h:hunt.players)if(auto* q=pvpm.find(h.id)){q->team=hunt.hunter(h.id)?1:0;net.setAssignedTeam(h.id,q->team);q->alive=h.admitted&&h.status<=HUNT_DOWNED;if(!q->alive)q->health=0;h.pos=q->pos;}
    huntApplyLocal();return true;
}
