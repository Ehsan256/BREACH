#include "game.h"
#include "phase5.h"
#include <algorithm>
#include <cmath>
#include <sstream>

bool Game::huntOn()const{return pvpm.active&&(pvpm.mode==PVP_HUNT||pvpm.mode==PVP_PROP);}   // PROP PANIC is a Hunt preset (hunt.propPanic)
bool Game::huntCanAct(int id)const{return !huntOn()||(hunt.started&&hunt.live(id)&&hunt.phase!=HUNT_FINISHED&&(!hunt.hunter(id)||hunt.phase>HUNT_PREPARATION));}
float Game::huntMoveScale(int id)const{if(!huntOn())return 1;auto* p=hunt.find(id);if(!p||!hunt.participant(id)||hunt.phase==HUNT_FINISHED)return 0;if(p->status==HUNT_DOWNED)return hunt.rules.crawlSpeed;if(hunt.hunter(id))return hunt.phase==HUNT_PREPARATION?0:hunt.rules.hunterSpeed;return hunt.rules.survivorSpeed*(p->prop>=0?.65f:1.f);}
float Game::huntMaxHealth(int id)const{return huntOn()?(hunt.hunter(id)?hunt.rules.hunterHealth:hunt.rules.survivorHealth):100.f;}
float Game::huntMaxArmor(int id)const{return huntOn()?(hunt.hunter(id)?hunt.rules.hunterArmor:100.f):ARMOR_MAX;}
void Game::huntReset(){
    HuntRules rules=huntLoadRules();
    const bool prop=pvpm.mode==PVP_PROP;
    if(prop){   // PROP PANIC preset: 30s hide, 3min hunt, no extraction phase
        rules.preparation=newmodes::PROP_HIDE;rules.active=newmodes::PROP_HUNT-1;rules.escalation=.5f;rules.extraction=.5f;
        rules.hunterHealth=150;rules.hunterArmor=1;rules.hunterSpeed=.92f;rules.extractionHold=.5f;
        rules.engineerTraps=rules.medicCharges=rules.technicianCharges=rules.reconCharges=rules.scoutCharges=0;
    }
    hunt.reset(pvpm.epoch,rules);hunt.propPanic=prop;huntNetReset();huntWorldReset();
}
bool Game::huntStart(){
    std::string error;const auto* map=huntMapFor(mapIndex);if(!huntOn()||!map||!huntMapValid(*map,error))return false;
    pickups.clear(); // Hunt supplies are the finite authored containers and medical stations.
    if((!net.active()||net.isHost())&&huntRotation.served.empty()&&huntRotation.random==0x615ad37u){
        const auto now=GetTickCount64();huntRotation.random=(unsigned)now^(unsigned)(now>>32)^((unsigned)pvpm.epoch*2654435761u);
        if(!huntRotation.random||huntRotation.random==0x615ad37u)huntRotation.random=0x9e3779b9u;
    }
    for(auto& q:pvpm.pl){hunt.admit(q.id);q.alive=false;q.health=q.armor=0;q.respawnAt=-1;q.protectUntil=0;q.droneCharges=0;}
    if(auto* me=hunt.find(pvpLocalId()))me->klass=hunt.localClass;
    huntBindNet();huntWorldReset();return true;
}
void Game::huntTeleport(int id,const HuntSpawn& spawn,bool newLife){
    auto* q=pvpm.find(id);auto* h=hunt.find(id);if(!q||!h)return;
    // PH ordering is monotonic across lives, including for remote observers.
    // Resetting it here makes every post-revive health update look stale.
    if(newLife){q->life++;q->alive=true;q->respawnAt=-1;}
    q->pos=h->pos=h->previousPos=spawn.pos;q->protectUntil=0;
    if(auto* p=net.findById(id)){p->x=spawn.pos.x;p->y=spawn.pos.y;p->z=spawn.pos.z;p->rx=p->x;p->ry=p->y;p->rz=p->z;p->yaw=spawn.yaw;p->pvpLife=q->life;p->alive=q->alive;}
    huntAuthorityTeleport(id,spawn.pos);
    if(id==pvpLocalId()){
        player.pos=spawn.pos;player.yaw=spawn.yaw;player.pitch=0;player.vel={};player.health=q->health;player.armor=q->armor;player.deathTimer=0;
        pvpAppliedLife=pvpGrantLife=q->life;pvpGrant=false;spawnShield=0;
        if(h->status<=HUNT_DOWNED&&state!=ST_PAUSE)leaveDeadState(shotPath.empty()&&!demo);
        prt.camOn=false;prt.kc.skip();
    }
    if(net.isHost()){
        // Hunt's reliable teleport advances the life without the ordinary
        // respawn routine, which replenishes every weapon and grenade.
        std::ostringstream out;out.precision(6);out<<"HT "<<pvpm.epoch<<' '<<++hunt.event<<' '<<id<<' '<<q->life<<' '<<spawn.pos.x<<' '<<spawn.pos.y<<' '<<spawn.pos.z<<' '<<spawn.yaw;net.sendHunt(out.str(),true,id);
    }
    hunt.dirty=true;pvpSyncT=0;
}
void Game::huntApplyLoadout(int id){
    auto* h=hunt.find(id);auto* q=pvpm.find(id);if(!h||!q||!h->admitted)return;
    if(!net.active()||net.isHost())huntWeaponReset(id);
    if(id!=pvpLocalId())return;
    HuntKit kit=huntKit(hunt.hunter(id),h->klass);
    if(hunt.propPanic&&!hunt.hunter(id)){kit.primary=W_DEAGLE;kit.primaryMag=kit.primaryReserve=kit.secondaryMag=kit.secondaryReserve=kit.frag=kit.flash=kit.smoke=0;}   // props are unarmed
    for(int w=0;w<WEAPON_COUNT;w++){reloadCancel(weapons[w]);weapons[w].mag=weapons[w].reserve=0;weapons[w].switchTimer=weapons[w].cooldown=0;weapons[w].armoryConfigured=false;weapons[w].optic=-1;weapons[w].suppressor=weapons[w].grip=false;weapons[w].configuration=armory::WeaponConfig();weapons[w].configuration.weapon=w;}
    weapons[kit.primary].mag=kit.primaryMag;weapons[kit.primary].reserve=kit.primaryReserve;weapons[kit.secondary].mag=kit.secondaryMag;weapons[kit.secondary].reserve=kit.secondaryReserve;
    curWeapon=kit.primary;lastWeapon=kit.secondary;grenades=kit.frag;flashGren=kit.flash;smokeGren=kit.smoke;
    grenadeType=kit.frag>0?GT_FRAG:kit.flash>0?GT_FLASH:kit.smoke>0?GT_SMOKE:GT_FRAG;
    armoryMelee=0;air.charges=0;pvpDroneCharges=0;wpnMenuOpen=false;upg.open=false;aiming=false;adsT=scopeFade=0;
    hunt.appliedEpoch=hunt.epoch;hunt.appliedClass=h->klass;hunt.appliedLife=q->life;prt.spawnApplied=true;
}
void Game::huntApplyLocal(){
    if(!huntOn())return;const int id=pvpLocalId();auto* h=hunt.find(id);auto* q=pvpm.find(id);if(!h||!q)return;
    if(!hunt.propPanic&&net.active()&&!net.isHost()&&hunt.started&&hunt.phase==HUNT_PREPARATION&&!hunt.hunter(id)&&!hunt.classRequestSent&&!h->classLocked&&h->klass!=hunt.localClass){hunt.classRequestSent=true;huntSendInput(HUNT_SELECT_CLASS,hunt.localClass);}
    if(hunt.started&&h->admitted&&(hunt.appliedEpoch!=hunt.epoch||hunt.appliedClass!=h->klass)){huntApplyLoadout(id);hunt.appliedLife=q->life;}
    if(h->status<=HUNT_DOWNED&&h->admitted&&hunt.phase!=HUNT_FINISHED){
        if(state==ST_DEAD&&q->alive&&q->health>0){leaveDeadState(shotPath.empty()&&!demo);prt.camOn=false;prt.kc.skip();}
        player.health=q->health;player.armor=q->armor;
        if(h->status==HUNT_DOWNED){player.crouched=true;player.sprinting=false;aiming=false;mouseDown[0]=mouseDown[1]=false;mousePressed[0]=mousePressed[1]=false;player.eyeTarget=.52f;}
        else if(hunt.hunter(id)&&hunt.phase==HUNT_PREPARATION){player.vel={};mouseDown[0]=mouseDown[1]=false;}
    }else if(!q->alive||h->status>=HUNT_ELIMINATED){player.health=0;player.vel={};if(state!=ST_DEAD)enterDeadState();}
    if(h->disorientedUntil>hunt.clock){flashBlind=std::max(flashBlind,std::min(1.7f,h->disorientedUntil-hunt.clock));player.shake=std::max(player.shake,.16f);}
}
bool Game::huntOnFatal(int id){
    if(!huntOn())return false;auto* q=pvpm.find(id);if(!q)return false;
    const bool down=hunt.fatal(id);if(down){q->health=hunt.rules.downedHealth;q->armor=0;q->alive=true;q->respawnAt=-1;hunt.dirty=true;if(id==pvpLocalId()){reloadCancel(weapons[curWeapon]);addFeed("DOWNED - CRAWL TO COVER. HOLD ON FOR A TEAMMATE",{1,.4f,.25f});}}
    return down;
}
void Game::huntEvidence(int id,int kind,const Vec3& at){if(!huntOn()||(net.active()&&!net.isHost()))return;hunt.evidenceAt(id,kind,at);}
void Game::huntAward(int id,int amount){
    if(amount<=0||amount>3||!huntOn())return;
    if(id==pvpLocalId()){for(int i=0;i<amount;i++)progObjective();return;}
    if(net.isHost())net.sendHunt("HR "+std::to_string(pvpm.epoch)+" "+std::to_string(++hunt.rewardSequence)+" "+std::to_string(id)+" "+std::to_string(amount),true,id);
}
void huntAdvancePropVisuals(HuntState&,int,bool,float);
void Game::huntUpdate(float dt){
    if(!huntOn())return;
    if(hunt.epoch!=pvpm.epoch){huntReset();huntStart();}
    huntNetUpdate(dt);
    huntAdvancePropVisuals(hunt,pvpLocalId(),state==ST_PLAY,dt);
    const bool host=!net.active()||net.isHost();const int me=pvpLocalId();
    if(!host){
        if(hunt.started&&(net.status()==NET_FAILED||net.status()==NET_LOST)&&hunt.phase!=HUNT_FINISHED){hunt.finish(-1,HUNT_ABORTED);pvpm.over=true;pvpm.winnerTeam=pvpm.winnerPlayer=-1;addFeed("HOST CONNECTION LOST - HUNT ABORTED",{1,.6f,.35f});}
        huntWorldUpdate(dt);huntApplyLocal();return;
    }
    const HuntMap* map=huntMapFor(mapIndex);if(!map){hunt.finish(-1,HUNT_ABORTED);return;}
    // Release disconnected roster slots before admitting a replacement in the
    // same network update. Historical entries must not count toward capacity.
    for(const auto& p:hunt.players){const auto* q=pvpm.find(p.id);if(!q||!q->present)hunt.disconnect(p.id);}
    for(auto& q:pvpm.pl)if(q.present&&!hunt.find(q.id)){
        hunt.admit(q.id,hunt.started);
        q.team=0;net.setAssignedTeam(q.id,0);q.alive=false;q.health=q.armor=0;q.respawnAt=-1;q.droneCharges=0;
        if(!hunt.started||!hunt.live(q.id))continue;
        // Join the running round as an escaper without resetting its hunter,
        // timer, world supplies, or any existing participant's loadout.
        HuntSpawn spawn=map->survivors[(size_t)q.id%map->survivors.size()];
        float best=-1e30f;
        for(size_t offset=0;offset<map->survivors.size();++offset){
            const auto& candidate=map->survivors[((size_t)q.id+offset)%map->survivors.size()];
            if(circleBlocked(candidate.pos.x,candidate.pos.z,candidate.pos.y+.05f,.36f,1.8f,0))continue;
            float value=0;
            for(const auto& other:hunt.players)if(other.id!=q.id&&hunt.participant(other.id)){
                const float distance=length(other.pos-candidate.pos);
                if(distance<1.5f)value-=10000;
                if(hunt.hunter(other.id)){
                    value+=std::min(distance,80.f);
                    if(lineOfSight(other.pos+Vec3(0,1.6f,0),candidate.pos+Vec3(0,1.6f,0)))value-=100;
                }
            }
            if(hunt.phase==HUNT_EXTRACTION&&length(candidate.pos-hunt.extractionPoint)<hunt.rules.extractionRadius+2)value-=1000;
            if(value>best){best=value;spawn=candidate;}
        }
        q.health=hunt.rules.survivorHealth;q.alive=true;
        huntTeleport(q.id,spawn,true);huntApplyLoadout(q.id);pvpSyncVitals(q.id);
    }
    for(auto& p:hunt.players){const auto* q=pvpm.find(p.id);if(!q||!q->present){hunt.disconnect(p.id);continue;}if(!p.connected)continue;if(p.id==me){p.previousPos=p.pos;p.pos=q->pos;p.moving=length2(Vec3(player.vel.x,0,player.vel.z))>.04f;p.sprinting=player.sprinting&&p.moving;}else p.pos=q->pos;}
    if(!hunt.started){
        std::vector<int> roster;for(const auto& q:pvpm.pl)if(q.present)roster.push_back(q.id);
        if(hunt.start(roster,huntRotation,*map)){
            if(hunt.propPanic){
                // Phase 5 multi-hunter: 6+ players get a second hunter
                // (9+ a third, capped by the 8-player Hunt roster in
                // practice); the health pool splits between them.
                const int hunters=p5::propHunterCount((int)roster.size(),matchApplied.propMultiHunter);
                hunt.hunterIds={hunt.hunterId};
                for(int id:roster){if((int)hunt.hunterIds.size()>=hunters)break;
                    if(id!=hunt.hunterId)hunt.hunterIds.push_back(id);}
                const int props=std::max(1,(int)roster.size()-(int)hunt.hunterIds.size());
                hunt.rules.hunterHealth=p5::propHunterHealthEach(props,(int)hunt.hunterIds.size());
                hunt.scanCharges=newmodes::propScanCharges(props);   // shared scan pool
            }
            size_t index=0;for(auto& p:hunt.players)if(p.admitted){auto* q=pvpm.find(p.id);if(!q)continue;q->team=hunt.hunter(p.id)?1:0;net.setAssignedTeam(p.id,q->team);q->health=huntMaxHealth(p.id);q->armor=hunt.hunter(p.id)?hunt.rules.hunterArmor:0;q->alive=true;q->droneCharges=0;
                HuntSpawn spawn=hunt.hunter(p.id)?map->prison:map->survivors[index++%map->survivors.size()];huntTeleport(p.id,spawn,true);huntApplyLoadout(p.id);pvpSyncVitals(p.id);
            }huntWorldReset();
        }
    }
    std::vector<std::pair<int,int>> before;for(const auto& p:hunt.players)before.push_back({p.id,p.status});
    hunt.tick(dt,[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);});
    if(hunt.started&&!hunt.released&&hunt.phase>=HUNT_ACTIVE&&hunt.phase<HUNT_FINISHED){hunt.released=true;if(hunt.hunterIds.empty())huntTeleport(hunt.hunterId,map->release,false);else for(int hid:hunt.hunterIds)huntTeleport(hid,map->release,false);}
    for(const auto& old:before){auto* p=hunt.find(old.first);auto* q=pvpm.find(old.first);if(!p||!q)continue;
        if(old.second==HUNT_DOWNED&&p->status==HUNT_ALIVE){q->health=hunt.rules.reviveHealth;q->armor=0;HuntSpawn at{q->pos,0};if(auto* peer=net.findById(p->id))at.yaw=peer->yaw;huntTeleport(p->id,at,true);pvpSyncVitals(p->id);if(p->lastRescuer>0)huntAward(p->lastRescuer,1);}
        else if(old.second!=HUNT_ELIMINATED&&p->status==HUNT_ELIMINATED&&q->alive){pvpHandleKill(-1,p->id,false);pvpSyncVitals(p->id,true,p->pos);}
    }
    for(auto& trap:hunt.traps)if(trap.armed&&trap.disabledUntil<=hunt.clock&&hunt.fighting()){
        const auto* hunter=hunt.find(hunt.hunterId);if(hunter&&hunt.live(hunter->id)&&length(hunter->pos-trap.pos)<hunt.rules.trapRadius&&lineOfSight(trap.pos+Vec3(0,.25f,0),hunter->pos+Vec3(0,.8f,0))){trap.armed=false;pvpDamage(trap.owner,hunter->id,hunt.rules.trapDamage,false,trap.pos,-1);if(auto* owner=hunt.find(trap.owner)){owner->traps++;huntAward(owner->id,1);}hunt.dirty=true;hunt.event++;}
    }
    huntWorldUpdate(dt);
    for(auto& p:hunt.players)if(p.klass==HUNT_RECON&&hunt.live(p.id)&&!hunt.hunter(p.id)&&p.reconUntil>hunt.clock&&p.scoutUntil!=p.reconUntil){const auto contacts=huntContacts(p.id);if(std::any_of(contacts.begin(),contacts.end(),[](const HuntContact& c){return c.kind==7;})){p.scoutUntil=p.reconUntil;p.recon++;huntAward(p.id,1);hunt.dirty=true;}}
    hunt.contacts=huntContacts(me);
    pvpm.t=hunt.clock;pvpm.timeLeft=hunt.remaining();
    if(hunt.phase==HUNT_FINISHED&&!pvpm.over){pvpm.over=true;pvpm.winnerTeam=hunt.winner;pvpm.winnerPlayer=-1;if(hunt.winner>=0)pvpm.teamScore[hunt.winner]=1;pvpm.events.push_back({PvpEvent::END,hunt.winner,-1});pvpSyncT=0;hunt.dirty=true;
        if(hunt.outcome!=HUNT_ABORTED)for(auto& p:hunt.players)if(p.admitted&&p.connected){int reward=p.extractions>0?2:!hunt.hunter(p.id)&&p.status==HUNT_ALIVE?1:0;if(reward)huntAward(p.id,reward);}
    }
    hunt.sync-=dt;if(hunt.dirty||hunt.sync<=0){const bool reliable=hunt.dirty;hunt.sync=.2f;hunt.sequence++;if(net.isHost())for(const auto& p:net.players())if(!p.local)net.sendHunt(huntSnapshot(p.id),reliable,p.id);for(const auto& p:pvpm.pl)if(p.present&&p.life>0)pvpSyncVitals(p.id);hunt.dirty=false;}
    huntApplyLocal();
}
