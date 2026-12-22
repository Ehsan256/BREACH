#include "game.h"
#include "phase4.h"
#include "phase5.h"
#include "death_race_cockpit.h"
#include "death_race_hazards.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
float turn(float a){while(a>PI)a-=2*PI;while(a< -PI)a+=2*PI;return a;}
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
Vec3 local(const DeathRaceCar& c,Vec3 p,bool direction=false){if(!direction)p-=deathRaceTransform(c).transformPoint({});return (Mat4::rotationZ(-c.roll)*Mat4::rotationX(-c.pitch)*Mat4::rotationY(-c.yaw)).transformDir(p);}
}
bool Game::deathRaceOn()const{return pvpm.active&&(pvpm.mode==PVP_DEATH_RACE||pvpm.mode==PVP_DERBY);}   // DEMOLITION DERBY is a Death Race arena preset (race.derby)
void Game::deathRaceReset(){race=DeathRaceState();raceRt=DeathRaceRuntime();net.vehiclePose=nullptr;deathRaceViewReset();}
const DeathRaceCar* Game::deathRaceVehicle(int id,bool visual)const{
    if(!deathRaceOn())return nullptr;const int team=race.teamOf(id);if(team<0)return nullptr;
    return &(visual&&raceRt.ready?raceRt.visual:race.cars)[team];
}
Vec3 Game::deathRaceBody(int id,bool visual)const{
    const auto* car=deathRaceVehicle(id,visual);if(!car)return {};
    const int role=race.roleOf(id);Vec3 seat=deathRaceSeat(*car,role);
    if(car->swap>0)seat=lerp(deathRaceSeat(*car,1-role),seat,smoothstepf(0,1,1-car->swap/race.config.swapSeconds));
    return seat-deathRaceTransform(*car).transformDir({0,.55f,0});
}
bool Game::deathRaceCanFire(int id)const{
    // Looking back blocks the local trigger itself, so no ammo or rocket is spent.
    if(!deathRaceOn())return true;if(id<0){if(deathRaceViewState().lookBack)return false;id=pvpLocalId();}const auto* p=pvpm.find(id);const auto* c=deathRaceVehicle(id);
    return race.phase==DR_RACING&&race.weaponsLive(race.teamOf(id))&&!pvpm.over&&p&&p->alive&&c&&c->health>0&&c->respawn<=0&&c->swap<=0&&c->rollover<=0&&
        race.roleOf(id)!=DR_NO_SEAT;
}
void Game::deathRaceAnchor(){
    if(!deathRaceOn())return;
    for(auto& p:pvpm.pl)if(p.present){const auto* car=deathRaceVehicle(p.id);if(!car)continue;p.pos=deathRaceBody(p.id);
        if(auto* peer=net.findById(p.id)){peer->x=p.pos.x;peer->y=p.pos.y;peer->z=p.pos.z;peer->rx=p.pos.x;peer->ry=p.pos.y;peer->rz=p.pos.z;peer->motion.maximumSpeed=50;}
    }
    if(state!=ST_DEAD&&deathRaceVehicle(pvpLocalId())){
        const int role=race.roleOf(pvpLocalId());float eyeOff=deathRaceEyeOffset(role);if(const auto* c=deathRaceVehicle(pvpLocalId(),true);c&&c->swap>0)eyeOff=lerpf(deathRaceEyeOffset(1-role),eyeOff,smoothstepf(0,1,1-c->swap/race.config.swapSeconds));
        player.pos=deathRaceBody(pvpLocalId(),true);player.vel={};player.launch={};player.onGround=true;player.eye=eyeOff;player.camRoll=player.camBob=player.camStep=player.landDip=0;
        player.sprinting=player.walking=player.crouched=false;player.eyeTarget=eyeOff;player.eyeV=0;
    }
}
bool Game::deathRaceMoveLocal(float){
    if(!deathRaceOn()||freecam)return false;
    deathRaceAnchor();return true;
}
void Game::deathRaceUpdate(float dt){
    if(!deathRaceOn()||!std::isfinite(dt)||dt<0)return;
    const bool authority=!net.active()||net.isHost();const int me=pvpLocalId();
    circuit::activate(deathRaceCircuitForMap(mapIndex));   // every PC derives the circuit from the map
    if(race.epoch!=pvpm.epoch){const auto pending=raceRt.pending;DeathRaceConfig cfg=deathRaceLoadConfig();
        const bool derby=pvpm.mode==PVP_DERBY;
        if(derby){cfg.seconds=newmodes::DERBY_TIME;cfg.countdown=3;cfg.health=newmodes::DERBY_HEALTH;cfg.respawn=4;cfg.protection=2;
            cfg.collisionDamage=2.6f;cfg.collisionThreshold=6;cfg.repairHealth=newmodes::DERBY_REPAIR_HEAL;}
        int present=0;for(const auto& p:pvpm.pl)if(p.present&&p.connected)++present;
        const bool ffa=derby&&matchApplied.derbyFfa;
        race.reset(pvpm.epoch,cfg,derby,ffa,p5::derbyCarCount(present,8,ffa));
        raceRt=DeathRaceRuntime();raceRt.pending=pending;}
    if(!raceRt.pending.empty()){auto pending=std::move(raceRt.pending);raceRt.pending.clear();deathRaceRead(0,pending);}
    std::vector<DeathRaceActor> actors;
    if(authority){
        // Preserve chosen teams whenever possible. A third member is moved to
        // the other car before roles are assigned; no one receives a ghost seat.
        if(!race.derbyFfa){int counts[2]={0,0};for(auto& p:pvpm.pl)if(p.present&&p.connected){p.team=clampInt(p.team,0,1);if(counts[p.team]>=2&&counts[1-p.team]<2)p.team=1-p.team;counts[p.team]++;net.applyPvpTeam(p.id,p.team);}}
        if(net.isHost())net.setMaxPlayers(race.derbyFfa?8:4);
        for(const auto& p:pvpm.pl)actors.push_back({p.id,p.team,p.life,p.alive,p.present&&p.connected});
        race.roster(actors);
        net.vehiclePose=[this](int id,Vec3& pos){if(!deathRaceOn())return true;const auto* c=deathRaceVehicle(id);if(!c)return false;pos=deathRaceBody(id);return true;};
    }
    const auto* playerState=pvpm.find(me);const auto* vehicle=deathRaceVehicle(me);
    const bool controls=state==ST_PLAY&&!freecam&&!wpnMenuOpen&&!armoryVisible()&&playerState&&playerState->alive&&vehicle&&!pvpm.over;
    // Camera reuses the melee binding, look-back the ping binding (squad ping
    // is suppressed while seated, see squadEnabled), so rebinds just work.
    deathRaceViewUpdate(controls&&actPressed(ACT_KNIFE),controls&&actDown(ACT_PING),dt);
    DeathRaceInput input;
    if(controls&&race.roleOf(me)==DR_DRIVER){input.throttle=float(actDown(ACT_FORWARD))-float(actDown(ACT_BACK));input.steer=float(actDown(ACT_RIGHT))-float(actDown(ACT_LEFT));input.brake=actDown(ACT_JUMP);input.recover=actDown(ACT_VEHICLE_RESET);input.nitro=actDown(ACT_SPRINT);}
    raceRt.input=input;
    const int action=actPressed(ACT_VEHICLE_SWAP)?DR_EXCHANGE:actPressed(ACT_GRIP)?DR_GRAPPLE:actPressed(ACT_VEHICLE_OIL)?DR_OIL:
        actPressed(ACT_GRENADE)?DR_PULSE:actPressed(ACT_GRENADE_TYPE)?DR_GUARD:-1;
    if(controls&&action>=0&&(!race.derby||action==DR_EXCHANGE)){   // derby: seat swap only, no grapple/oil/pulse/guard
        if(authority){if(race.use(me,action))raceRt.sync=0;}
        else {std::ostringstream o;o<<"DRA "<<race.epoch<<' '<<++raceRt.action<<' '<<playerState->life<<' '<<vehicle->revision<<' '<<action;net.sendThrowable(o.str(),true);}
    }
    raceRt.age+=dt;raceRt.send-=dt;
    if(!authority&&raceRt.send<=0&&playerState&&vehicle){raceRt.send=1.f/30;
        std::ostringstream o;o<<"DRI "<<race.epoch<<' '<<++raceRt.request<<' '<<playerState->life<<' '<<vehicle->revision<<' '<<input.throttle<<' '<<input.steer<<' '<<input.brake<<' '<<input.recover<<' '<<input.nitro;
        net.sendThrowable(o.str(),false);
    }
    if(authority){
        if(playerState&&vehicle){auto& lease=raceRt.leases[me];lease.input=input;lease.until=raceRt.age+race.config.inputLease;lease.life=playerState->life;lease.revision=vehicle->revision;}
        std::array<DeathRaceInput,DeathRaceState::MAX_CARS> inputs;
        for(int t=0;t<race.carCount;t++){const auto& c=race.cars[t];const auto it=raceRt.leases.find(c.driver);const auto* p=pvpm.find(c.driver);
            if(it!=raceRt.leases.end()&&p&&it->second.life==p->life&&it->second.revision==c.revision&&it->second.until>=raceRt.age)inputs[t]=it->second.input;
            if(!race.derby&&matchApplied.huntRaceBots&&c.driver>=matchset::BOT_ID_BASE&&c.driverAlive&&race.phase==DR_RACING){
                // Phase 4 (#9): pure-pursuit centreline driver.
                const auto proj=deathRaceProject(c.pos);
                const float look=10.f+std::fabs(c.speed)*0.9f;
                const auto ahead=deathRaceTrackAt(proj.distance+look);
                const auto further=deathRaceTrackAt(proj.distance+look*2.2f);
                Vec3 to=ahead.pos-c.pos;to.y=0;
                const float desired=std::atan2(-to.x,-to.z);
                float err=desired-c.yaw;
                while(err>PI)err-=2*PI;while(err<-PI)err+=2*PI;
                Vec3 t1=ahead.tangent,t2=further.tangent;t1.y=t2.y=0;
                const float curvature=length(t1)>0.01f&&length(t2)>0.01f
                    ? std::min(1.f,length(normalize(t2)-normalize(t1))*1.6f) : 0.f;
                const auto& foe=race.cars[1-t];
                const float gap=std::max(0.f,deathRaceProject(foe.pos).distance-proj.distance);
                nmDerbyStuck[t]=std::fabs(c.speed)<.8f?nmDerbyStuck[t]+dt:0;
                p4::RaceInput rin;rin.headingErr=err;rin.curvature=curvature;
                rin.speed=c.speed;rin.topSpeed=42.f;rin.gapToLeader=gap;rin.stuckFor=nmDerbyStuck[t];
                const auto ctl=p4::raceBotControl(rin);
                if(nmDerbyStuck[t]>3.5f)nmDerbyStuck[t]=0;
                inputs[t].steer=ctl.steer;
                inputs[t].throttle=ctl.reverse?-1.f:ctl.throttle;
                inputs[t].brake=ctl.throttle<-0.1f&&!ctl.reverse;
                inputs[t].nitro=ctl.nitro&&c.nitro>10;
            }
            if(race.derby&&c.driver>=matchset::BOT_ID_BASE&&c.driverAlive&&race.phase==DR_RACING){
                // Bot driver: pursuit steering toward the nearest rival car
                // (or a nitro pad when dry), reverse out when wedged.
                // Any other car; 1-t went negative (cars[-1]) from the third car on.
                const DeathRaceCar* foe=&race.cars[t==0?1:0];
                float bestD=1e18f;
                for(int u=0;u<race.carCount;++u){if(u==t)continue;const auto& o=race.cars[u];
                    if(o.respawn>0)continue;const float d=length(o.pos-c.pos);
                    if(d<bestD){bestD=d;foe=&o;}}
                Vec3 goal=foe->pos;
                // Hurt bots break off for a repair pad instead of donating
                // the wreck; dry bots detour for nitro only if no foe is near.
                if(c.health<race.config.health*.35f){
                    float bestPad=1e18f;
                    for(int i=0;i<newmodes::DERBY_REPAIR_COUNT;i++){
                        if(c.pickupTimers[newmodes::DERBY_NITRO_COUNT+i]>0)continue;
                        const Vec3 pad=newmodes::derbyRepair(i);
                        const float d=length(pad-c.pos);
                        if(d<bestPad){bestPad=d;goal=pad;}
                    }
                }else if(c.nitro<25&&bestD>18)for(int i=0;i<newmodes::DERBY_NITRO_COUNT;i++)
                    if(c.pickupTimers[i]<=0){goal=newmodes::derbyNitro(i);break;}
                nmDerbyStuck[t]=std::fabs(c.speed)<.8f?nmDerbyStuck[t]+dt:0;
                const auto in=newmodes::derbyBotInput(c.pos,c.yaw,c.speed,goal,nmDerbyStuck[t]);
                if(nmDerbyStuck[t]>2.2f)nmDerbyStuck[t]=0;
                inputs[t].throttle=in.throttle;inputs[t].steer=in.steer;inputs[t].brake=in.brake;inputs[t].nitro=in.nitro;
            }
        }
        if((race.derby||matchApplied.huntRaceBots)&&race.phase==DR_RACING){
            // Bot gunner: visible host-checked fire at the enemy car. Derby
            // bots fire one staggered burst each (interval x car count, so
            // ~1.4 s per bot on a 4-car grid), with a tracer, positional
            // shot sound, a hit chance and ~12 effective damage inside 30 m
            // instead of invisible 26-damage hitscan at 42 m every 0.9 s.
            // Death Race hunt bots keep their old cadence/damage, now visible.
            nmDerbyGunnerT-=dt;
            if(nmDerbyGunnerT<=0){
                nmDerbyGunnerT=race.derby?newmodes::DERBY_GUNNER_EVERY/std::max(1,race.carCount):.9f;
                const int onlyCar=race.derby?int(race.time/std::max(.01f,nmDerbyGunnerT))%std::max(1,race.carCount):-1;
                for(int t=0;t<race.carCount;t++){const auto& c=race.cars[t];
                    if(onlyCar>=0&&t!=onlyCar)continue;
                    const int shooter=race.derbyFfa?c.driver:c.gunner;
                    const bool shooterAlive=race.derbyFfa?c.driverAlive:c.gunnerAlive;
                    if(shooter<matchset::BOT_ID_BASE||!shooterAlive||!race.weaponsLive(t))continue;
                    int foeIdx=-1;float bestD=1e18f;
                    for(int u=0;u<race.carCount;++u){if(u==t)continue;const auto& o=race.cars[u];
                        const float d=length(o.pos-c.pos);if(d<bestD){bestD=d;foeIdx=u;}}
                    if(foeIdx<0)continue;
                    const auto& foe=race.cars[foeIdx];
                    const float range=race.derby?newmodes::DERBY_GUNNER_RANGE:42.f;
                    if(bestD>range||foe.respawn>0||foe.protect>0)continue;
                    const Vec3 muzzle=c.pos+Vec3(0,1.4f,0),aim=foe.pos+Vec3(0,.8f,0);
                    if(!lineOfSight(muzzle,aim))continue;
                    // Skill variance per car; fast/distant targets are harder.
                    const float skill=.85f+.1f*float(t%3);
                    const float hitChance=clampf((.82f-bestD/range*.38f-std::fabs(foe.speed)*.008f)*skill,.25f,.85f);
                    const bool hit=rnd01()<hitChance;
                    const Vec3 end=hit?aim:aim+Vec3(rndRange(-2.2f,2.2f),rndRange(-.4f,1.2f),rndRange(-2.2f,2.2f));
                    addTracer(muzzle,end,.05f);
                    audio.playAt(SND_ENEMY_SHOT,muzzle,cameraPos(),cameraRight(),.8f);
                    if(!hit)continue;
                    const float dmg=race.derby?newmodes::DERBY_GUNNER_DAMAGE:26.f;
                    if(race.damage(foeIdx,dmg,shooter,DR_BODY,DR_DMG_BULLET)&&
                       (foe.driver==me||foe.gunner==me))
                        hudFxPlayerHurt(dmg*DEATH_RACE_BULLET_HULL,muzzle);   // direction arc
                }
            }
        }
        const int before=race.event;
        int wrecks[DeathRaceState::MAX_CARS];for(int t=0;t<race.carCount;++t)wrecks[t]=race.cars[t].destructions;
        race.tick(dt,actors,inputs,[this](const Vec3& p,float r){return circleBlocked(p.x,p.z,p.y,r,1.1f,0);});
        for(int t=0;t<race.carCount;++t)if(wrecks[t]!=race.cars[t].destructions)deathRaceKillCrew(t);
        raceRt.visual=race.cars;raceRt.ready=true;
        raceRt.sync-=dt;
        if(net.isHost()&&(raceRt.sync<=0||before!=race.event)){raceRt.sync=1.f/20;++race.sequence;net.sendThrowable(deathRaceEncode(race),before!=race.event);}
    }else if(raceRt.ready){
        for(int t=0;t<race.carCount;t++){auto& visual=raceRt.visual[t];const auto& target=race.cars[t];
            const bool localDriver=target.driver==me;
            if(localDriver&&controls&&race.phase==DR_RACING&&target.driverAlive&&target.respawn<=0)deathRaceDrive(visual,input,dt,race.config,{},race.derby);
            else if(raceRt.age<.15f&&target.driverAlive&&target.respawn<=0)visual.pos+=target.vel*dt;
            const Vec3 expected=target.pos+target.vel*std::min(.10f,raceRt.age);
            const float blend=length2(expected-visual.pos)>12*12||visual.revision!=target.revision?1.f:1-std::exp(-dt*(localDriver?5.f:15.f));
            Vec3 pos=lerp(visual.pos,expected,blend);float yaw=turn(visual.yaw+turn(target.yaw-visual.yaw)*blend),wheels=visual.wheels;
            const bool predictedBoost=visual.boosting,predictedDrift=visual.drifting;
            const float gas=visual.acceleratorPedal,brake=visual.brakePedal;
            visual=target;visual.pos=pos;visual.yaw=yaw;visual.wheels=localDriver?wheels:target.wheels+target.speed*std::min(.10f,raceRt.age)/.62f;
            visual.acceleratorPedal=lerpf(gas,target.acceleratorPedal,blend);visual.brakePedal=lerpf(brake,target.brakePedal,blend);
            if(localDriver&&controls){visual.boosting=predictedBoost;visual.drifting=predictedDrift;}
        }
    }
    if(raceRt.announced!=race.phase){raceRt.announced=race.phase;if(race.phase==DR_RACING){addFeed(race.derby?("DEMOLITION DERBY - FIRST TO "+std::to_string(newmodes::DERBY_TARGET)+" DESTRUCTIONS").c_str():("DEATH RACE - DRIVE / "+keyName(g_set.key[ACT_VEHICLE_SWAP])+" SWAP SEATS / WIN THE CIRCUIT").c_str(),{1,.78f,.3f});audio.play(SND_WAVE_START,.6f);}}
    deathRaceRushEffects(dt);
    deathRaceEffects(dt);
    for(int t=0;t<race.carCount;t++)if(raceRt.wrecks[t]!=race.cars[t].destructions){raceRt.wrecks[t]=race.cars[t].destructions;
        audio.playAt(SND_EXPLOSION,race.cars[t].pos,cameraPos(),cameraRight(),.85f);
        rpgBlastFx(race.cars[t].pos+Vec3(0,1,0),4,{0,1,0},false);
    }
    if(race.derby&&race.derbyFfa){
        for(int t=0;t<race.carCount;++t)if(auto* p=pvpm.find(race.cars[t].driver)){
            p->score=race.cars[t].score;p->objective=race.cars[t].score;p->carDestructions=race.cars[t].score;}
    }else if(race.derby){pvpm.teamScore[0]=race.cars[1].destructions;pvpm.teamScore[1]=race.cars[0].destructions;pvpm.nm.destructions[0]=pvpm.teamScore[0];pvpm.nm.destructions[1]=pvpm.teamScore[1];}
    if(race.phase==DR_FINISHED){pvpm.over=true;
        if(race.derbyFfa){pvpm.winnerTeam=-1;pvpm.winnerPlayer=race.winner>=0?race.cars[race.winner].driver:-1;}
        else{pvpm.winnerTeam=race.winner;pvpm.winnerPlayer=-1;if(!race.derby){pvpm.teamScore[0]=race.winner==0?1:0;pvpm.teamScore[1]=race.winner==1?1:0;}}}
    pvpm.timeLeft=race.left;deathRaceAnchor();
}

bool Game::deathRaceRead(int sender,const std::string& line){
    if(line.size()>2600)return false;
    if(line.rfind("DRS ",0)==0){
        if(!net.active()||net.isHost()||sender!=0)return false;DeathRaceState next;if(!deathRaceDecode(line,next))return false;
        if(next.epoch>pvpm.epoch){DeathRaceState old;if(!deathRaceDecode(raceRt.pending,old)||next.epoch>old.epoch||(next.epoch==old.epoch&&next.sequence>old.sequence))raceRt.pending=line;return false;}
        if(!deathRaceOn()||next.epoch!=pvpm.epoch||next.sequence<=raceRt.seen)return false;
        if(race.epoch==next.epoch&&race.phase==DR_FINISHED&&next.phase!=DR_FINISHED)return false;
        if(!raceRt.ready){raceRt.visual=next.cars;raceRt.ready=true;}
        // Confirm once on receipt, not again when the visual car catches up.
        for(int t=0;t<next.carCount;t++)if(next.cars[t].lastDamager==pvpLocalId()&&next.cars[t].hitEvent!=race.cars[t].hitEvent){hitmarker=.18f;hitmarkerHead=false;hudFxHitConfirm(false,false,true);}
        // Bot gunner fire is host-simulated; rebuild its tracer/sound (and
        // the damage-direction arc when we are the victim) from the snapshot
        // hit event so LAN clients do not take invisible damage either.
        if(race.epoch==next.epoch)for(int t=0;t<next.carCount;t++){
            const auto& victim=next.cars[t];
            if(victim.hitEvent==race.cars[t].hitEvent||victim.lastDamager<matchset::BOT_ID_BASE)continue;
            const int from=next.teamOf(victim.lastDamager);
            if(from<0||from==t)continue;
            const Vec3 muzzle=next.cars[from].pos+Vec3(0,1.4f,0),aim=victim.pos+Vec3(0,.8f,0);
            if(length(aim-muzzle)<6)continue;   // a ram, not gunfire
            addTracer(muzzle,aim,.05f);
            audio.playAt(SND_ENEMY_SHOT,muzzle,cameraPos(),cameraRight(),.8f);
            if(victim.driver==pvpLocalId()||victim.gunner==pvpLocalId())
                hudFxPlayerHurt(newmodes::DERBY_GUNNER_DAMAGE*DEATH_RACE_BULLET_HULL,muzzle);
        }
        race=next;raceRt.seen=next.sequence;raceRt.age=0;return true;
    }
    if(!net.isHost()||!deathRaceOn()||pvpm.over)return false;
    std::istringstream in(line);std::string tag,extra;int epoch,request,life;
    if(!(in>>tag>>epoch>>request>>life)||epoch!=race.epoch||request<=0||request>10000000)return false;
    const auto* p=pvpm.find(sender);const auto* c=deathRaceVehicle(sender);
    if(!p||!p->alive||!p->connected||p->life!=life||!c)return false;
    auto& lease=raceRt.leases[sender];
    if(tag=="DRI"){
        int revision,brake,recover,nitro;DeathRaceInput input;
        if(!(in>>revision>>input.throttle>>input.steer>>brake>>recover>>nitro)||in>>extra||!std::isfinite(input.throttle+input.steer)||std::fabs(input.throttle)>1||std::fabs(input.steer)>1||brake<0||brake>1||recover<0||recover>1||nitro<0||nitro>1||revision!=c->revision||c->driver!=sender||request<=lease.input.sequence)return false;
        input.brake=brake;input.recover=recover;input.nitro=nitro;input.sequence=request;lease.input=input;lease.life=life;lease.revision=revision;lease.until=raceRt.age+race.config.inputLease;return true;
    }
    if(tag=="DRA"){
        int revision,action;
        if(!(in>>revision>>action)||in>>extra||revision!=c->revision||request<=lease.action||action<DR_EXCHANGE||action>DR_OIL)return false;
        lease.action=request;
        if(!race.use(sender,action))return false;
        raceRt.sync=0;++race.sequence;net.sendThrowable(deathRaceEncode(race),true);return true;
    }
    if(tag=="DRH"){
        int weapon,pellet;Vec3 origin,dir;if(!(in>>weapon>>pellet>>origin.x>>origin.y>>origin.z>>dir.x>>dir.y>>dir.z)||in>>extra)return false;
        return deathRaceShot(sender,epoch,life,request,weapon,pellet,origin,dir);
    }
    return false;
}

bool Game::deathRaceRayPlayer(int id,const Vec3& ro,const Vec3& rd,float maximum,float& hit,bool& head)const{
    const auto* c=deathRaceVehicle(id,true);const auto* p=pvpm.find(id);if(!c||!p||!p->alive||c->respawn>0)return false;
    const Vec3 root=deathRaceBody(id,true);float best=maximum,a,b;bool found=false;
    float yaw=c->yaw;if(id==pvpLocalId())yaw=player.yaw;else if(const auto* peer=net.findById(id))yaw=peer->rYaw;
    const Mat4 inverse=Mat4::rotationY(c->yaw-yaw)*Mat4::rotationZ(-c->roll)*Mat4::rotationX(-c->pitch)*Mat4::rotationY(-c->yaw);
    const Vec3 origin=inverse.transformDir(ro-root),direction=inverse.transformDir(rd);
    // The seated pelvis is .55 above the model root; the head remains directly
    // above that seat. No invisible standing shins or stale world-space body.
    // The seated rig attaches its neck at .55 + .02 + .51 = 1.08.
    // Keeping a standing torso up to 1.25 misclassified the seated face.
    if(rayAABB(origin,direction,{{-.32f,.43f,-.3f},{.32f,1.10f,.3f}},a,b)&&a>.001f&&a<best){best=a;head=false;found=true;}
    if(rayAABB(origin,direction,{{-.21f,1.10f,-.22f},{.21f,1.55f,.22f}},a,b)&&a>.001f&&a<best){best=a;head=true;found=true;}
    if(found)hit=best;return found;
}
int Game::deathRaceRayCar(const Vec3& ro,const Vec3& rd,float maximum,float& hit,int skip,bool visual,int* part)const{
    if(!deathRaceOn())return -1;float best=maximum;int result=-1;
    for(int t=0;t<race.carCount;t++){if(t==skip)continue;const auto& c=(visual&&raceRt.ready?raceRt.visual:race.cars)[t];if(c.respawn>0||c.health<=0)continue;
        const Vec3 origin=local(c,ro),dir=local(c,rd,true);
        // Open side windows and exposed rear seat deliberately have no armor
        // box. The actual hood, deck and low doors intercept lower bullets.
        const AABB parts[]={{{-1.05f,.35f,-2.5f},{1.05f,.92f,2.45f}},{{-.96f,.9f,-2.35f},{.96f,t%2==0?1.42f:1.23f,-1.02f}},{{-1.07f,.9f,-.9f},{-.90f,1.31f,.8f}},{{.90f,.9f,-.9f},{1.07f,1.31f,.8f}},{{-1.03f,2.22f,-.98f},{1.03f,2.35f,.7f}}};
        for(const auto& box:parts){float a,b;if(rayAABB(origin,dir,box,a,b)&&a>.001f&&a<best){best=a;result=t;if(part){const Vec3 at=origin+dir*a;*part=at.z< -1?DR_FRONT:at.z>1?DR_REAR:at.x<0?DR_LEFT:DR_RIGHT;}}}
        for(int wheel=0;wheel<4;++wheel){const bool flat=c.tires[wheel]<=0;Vec3 center=deathRaceWheel(wheel);center.y-=flat?.18f:0;
            const Mat4 wheelRotation=Mat4::rotationY(wheel<2?c.steer*.40f:0);const Vec3 p=wheelRotation.transformDir(origin-center),direction=wheelRotation.transformDir(dir);const float height=flat?.46f:.64f;
            const Vec3 q(p.x/.29f,p.y/height,p.z/height),v(direction.x/.29f,direction.y/height,direction.z/height);
            const float aa=dot(v,v),bb=dot(q,v),cc=dot(q,q)-1,disc=bb*bb-aa*cc;
            if(disc>=0&&aa>.0001f){const float at=(-bb-std::sqrt(disc))/aa;if(at>.001f&&at<best){best=at;result=t;if(part)*part=DR_TIRE_FL+wheel;}}
        }
    }
    if(result>=0)hit=best;return result;
}
bool Game::deathRaceShoot(int weapon,int request,int pellet,const Vec3& origin,const Vec3& dir){
    if(net.active()&&!net.isHost()){
        std::ostringstream o;o<<std::setprecision(7)<<"DRH "<<race.epoch<<' '<<request<<' '<<airLife(pvpLocalId())<<' '<<weapon<<' '<<pellet<<' '<<origin.x<<' '<<origin.y<<' '<<origin.z<<' '<<dir.x<<' '<<dir.y<<' '<<dir.z;
        net.sendThrowable(o.str(),true);return true;
    }
    return deathRaceShot(pvpLocalId(),race.epoch,airLife(pvpLocalId()),request,weapon,pellet,origin,dir);
}
bool Game::deathRaceShot(int owner,int epoch,int life,int request,int weapon,int pellet,const Vec3& origin,const Vec3& dir){
    if(!deathRaceOn()||(net.active()&&!net.isHost())||epoch!=race.epoch||life!=airLife(owner)||!deathRaceCanFire(owner)||request<=0||weapon<0||weapon>=WEAPON_COUNT||pellet<0||pellet>=32||!finite(origin)||!finite(dir)||std::fabs(length2(dir)-1)>.04f)return false;
    const auto* p=pvpm.find(owner);if(!p)return false;
    Vec3 eye=deathRaceBody(owner)+Vec3(0,deathRaceEyeOffset(race.roleOf(owner)),0);armory::WeaponConfig config;config.weapon=weapon;
    float yaw=player.yaw,pitch=player.pitch;
    if(owner==pvpLocalId()){if(curWeapon!=weapon)return false;config=armoryAppearance(weapons[weapon],weapon);}
    else{const auto* peer=net.findById(owner);if(!peer||peer->weapon!=weapon)return false;if(peer->armoryConfigured)config=peer->armoryConfig;yaw=peer->yaw;pitch=peer->pitch;}
    const Vec3 forward(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
    // A moving seat is a snapshot behind on the client: widen with speed.
    const float slack=3+std::fabs(deathRaceVehicle(owner)->speed)*.25f;
    if(length2(origin-eye)>slack*slack||dot(forward,dir)<.90f)return false;
    const auto def=armory::resolveWeapon(config);if(def.kind!=0||pellet>=std::max(1,def.pellets))return false;
    auto& lease=raceRt.leases[owner];const bool same=lease.shotLife==life;const bool continued=same&&lease.shot==request;
    if(same&&(request<lease.shot||(continued&&(lease.pellets&(1u<<pellet)))||(!continued&&gameTime-lease.shotAt<60.f/std::max(60.f,def.rpm)*.7f)))return false;
    float maximum=def.range,world;Vec3 normal;if(rayBallistic(origin,dir,maximum,world,normal))maximum=world;
    float hit=maximum;int part=DR_BODY,team=deathRaceRayCar(origin,dir,maximum,hit,race.teamOf(owner),false,&part);
    float trapHit;const int target=deathRaceRayTrap(origin,dir,team>=0?hit:maximum,trapHit);
    if(target>=0){if(!race.triggerTrap(target,owner))return false;raceRt.sync=0;return true;}
    if(team<0)return false;
    for(const auto& actor:pvpm.pl)if(actor.id!=owner&&actor.alive&&race.teamOf(actor.id)!=race.teamOf(owner)){float distance;bool head;if(deathRaceRayPlayer(actor.id,origin,dir,hit,distance,head))return false;}
    if(!continued){lease.shot=request;lease.shotLife=life;lease.pellets=0;lease.shotAt=gameTime;}lease.pellets|=1u<<pellet;
    deathRaceDamageCar(team,def.damage*weaponFalloff(def,hit),owner,part,DR_DMG_BULLET);return true;
}
int Game::deathRaceRayTrap(const Vec3& origin,const Vec3& dir,float maximum,float& hit)const{
    return deathRaceOn()?hazard::ray(race,origin,dir,maximum,hit):-1;
}
void Game::deathRaceKillCrew(int team){
    const int owner=race.cars[team].lastDamager>0?race.cars[team].lastDamager:-1;
    for(int id:{race.cars[team].driver,race.cars[team].gunner})if(auto* victim=pvpm.find(id))if(victim->alive){pvpHandleKill(owner,id,false);if(id==pvpLocalId()){pvpApplyingVitals=true;killPlayer();pvpApplyingVitals=false;}else pvpSyncVitals(id);}
}
void Game::deathRaceDamageCar(int team,float damage,int owner,int part,int kind){
    if(!deathRaceOn()||(net.active()&&!net.isHost()))return;
    const auto* p=pvpm.find(owner);if(!p||race.teamOf(owner)==team)return;
    if(!race.damage(team,damage,owner,part,kind))return;
    if(owner==pvpLocalId()){hitmarker=.18f;hitmarkerHead=false;hudFxHitConfirm(false,false,true);}
    if(race.cars[team].health<=0)deathRaceKillCrew(team);
    raceRt.sync=0;
}
void Game::deathRaceBlast(const Vec3& pos,float radius,float damage,int owner){
    if(!deathRaceOn()||(net.active()&&!net.isHost())||radius<=0||damage<=0)return;
    const auto* p=pvpm.find(owner);if(!p)return;
    for(int i=0;i<DeathRaceState::TRAPS;++i)if(hazard::armed(race,i)&&length(hazard::trigger(i)-pos)<radius+hazard::triggerRadius&&race.triggerTrap(i,owner))raceRt.sync=0;
    for(int t=0;t<race.carCount;t++)if(t!=race.teamOf(owner)){const Vec3 centre=race.cars[t].pos+Vec3(0,1,0);float d=std::max(0.f,length(centre-pos)-2.1f);
        if(d<radius&&lineOfSight(pos+Vec3(0,.12f,0),centre)){
            const auto localBlast=local(race.cars[t],pos);const int part=std::fabs(localBlast.z)>std::fabs(localBlast.x)?(localBlast.z<0?DR_FRONT:DR_REAR):(localBlast.x<0?DR_LEFT:DR_RIGHT);
            deathRaceDamageCar(t,damage*(1-d/radius),owner,part,DR_DMG_BLAST);
            for(int i=0;i<4;++i){const Vec3 wheel=deathRaceTransform(race.cars[t]).transformPoint(deathRaceWheel(i));const float distance=length(wheel-pos);
                if(distance<radius&&lineOfSight(pos+Vec3(0,.12f,0),wheel))deathRaceDamageCar(t,damage*.22f*(1-distance/radius),owner,DR_TIRE_FL+i,DR_DMG_BLAST);}
        }
    }
}
