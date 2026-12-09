#include "game.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
float turn(float a){while(a>PI)a-=2*PI;while(a< -PI)a+=2*PI;return a;}
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
Mat4 carMatrix(const DeathRaceCar& c){return Mat4::translation(c.pos)*Mat4::rotationY(c.yaw)*Mat4::rotationX(c.pitch)*Mat4::rotationZ(c.roll);}
Vec3 local(const DeathRaceCar& c,Vec3 p,bool direction=false){if(!direction)p-=c.pos;return (Mat4::rotationZ(-c.roll)*Mat4::rotationX(-c.pitch)*Mat4::rotationY(-c.yaw)).transformDir(p);}
}
bool Game::deathRaceOn()const{return pvpm.active&&pvpm.mode==PVP_DEATH_RACE;}
void Game::deathRaceReset(){race=DeathRaceState();raceRt=DeathRaceRuntime();net.vehiclePose=nullptr;}
const DeathRaceCar* Game::deathRaceVehicle(int id,bool visual)const{
    if(!deathRaceOn())return nullptr;const int team=race.teamOf(id);if(team<0)return nullptr;
    return &(visual&&raceRt.ready?raceRt.visual:race.cars)[team];
}
Vec3 Game::deathRaceBody(int id,bool visual)const{
    const auto* car=deathRaceVehicle(id,visual);if(!car)return {};
    const int role=race.roleOf(id);Vec3 seat=deathRaceSeat(*car,role);
    if(car->swap>0)seat=lerp(deathRaceSeat(*car,1-role),seat,smoothstepf(0,1,1-car->swap/race.config.swapSeconds));
    return seat-Vec3(0,.55f,0);
}
bool Game::deathRaceCanFire(int id)const{
    if(!deathRaceOn())return true;if(id<0)id=pvpLocalId();const auto* p=pvpm.find(id);const auto* c=deathRaceVehicle(id);
    return race.phase==DR_RACING&&!pvpm.over&&p&&p->alive&&c&&c->health>0&&c->respawn<=0&&c->swap<=0&&
        (race.roleOf(id)==DR_GUNNER||race.solo(p->team));
}
void Game::deathRaceAnchor(){
    if(!deathRaceOn())return;
    for(auto& p:pvpm.pl)if(p.present){const auto* car=deathRaceVehicle(p.id);if(!car)continue;p.pos=deathRaceBody(p.id);
        if(auto* peer=net.findById(p.id)){peer->x=p.pos.x;peer->y=p.pos.y;peer->z=p.pos.z;peer->rx=p.pos.x;peer->ry=p.pos.y;peer->rz=p.pos.z;peer->motion.maximumSpeed=50;}
    }
    if(state!=ST_DEAD&&deathRaceVehicle(pvpLocalId())){
        player.pos=deathRaceBody(pvpLocalId(),true);player.vel={};player.onGround=true;player.eye=1.45f;player.camBob=player.camStep=player.landDip=0;
        player.sprinting=player.walking=player.crouched=false;player.eyeTarget=1.45f;player.eyeV=0;
    }
}
bool Game::deathRaceMoveLocal(float){
    if(!deathRaceOn()||freecam)return false;
    deathRaceAnchor();return true;
}
void Game::deathRaceUpdate(float dt){
    if(!deathRaceOn()||!std::isfinite(dt)||dt<0)return;
    const bool authority=!net.active()||net.isHost();const int me=pvpLocalId();
    if(race.epoch!=pvpm.epoch){const auto pending=raceRt.pending;race.reset(pvpm.epoch,deathRaceLoadConfig());raceRt=DeathRaceRuntime();raceRt.pending=pending;}
    if(!raceRt.pending.empty()){auto pending=std::move(raceRt.pending);raceRt.pending.clear();deathRaceRead(0,pending);}
    std::vector<DeathRaceActor> actors;
    if(authority){
        // Preserve chosen teams whenever possible. A third member is moved to
        // the other car before roles are assigned; no one receives a ghost seat.
        int counts[2]={0,0};for(auto& p:pvpm.pl)if(p.present&&p.connected){p.team=clampInt(p.team,0,1);if(counts[p.team]>=2&&counts[1-p.team]<2)p.team=1-p.team;counts[p.team]++;net.applyPvpTeam(p.id,p.team);}
        if(net.isHost())net.setMaxPlayers(4);
        for(const auto& p:pvpm.pl)actors.push_back({p.id,p.team,p.life,p.alive,p.present&&p.connected});
        race.roster(actors);
        net.vehiclePose=[this](int id,Vec3& pos){if(!deathRaceOn())return true;const auto* c=deathRaceVehicle(id);if(!c)return false;pos=deathRaceBody(id);return true;};
    }
    const auto* playerState=pvpm.find(me);const auto* vehicle=deathRaceVehicle(me);
    const bool controls=state==ST_PLAY&&!freecam&&!wpnMenuOpen&&!armoryVisible()&&playerState&&playerState->alive&&vehicle&&!pvpm.over;
    DeathRaceInput input;
    if(controls&&race.roleOf(me)==DR_DRIVER){input.throttle=float(actDown(ACT_FORWARD))-float(actDown(ACT_BACK));input.steer=float(actDown(ACT_RIGHT))-float(actDown(ACT_LEFT));input.brake=actDown(ACT_JUMP);input.recover=keys[VK_BACK];}
    raceRt.input=input;
    if(controls&&pressed['F']){
        if(authority)race.swap(me);
        else {std::ostringstream o;o<<"DRA "<<race.epoch<<' '<<++raceRt.action<<' '<<playerState->life<<' '<<vehicle->revision;net.sendThrowable(o.str(),true);}
    }
    raceRt.age+=dt;raceRt.send-=dt;
    if(!authority&&raceRt.send<=0&&playerState&&vehicle){raceRt.send=1.f/30;
        std::ostringstream o;o<<"DRI "<<race.epoch<<' '<<++raceRt.request<<' '<<playerState->life<<' '<<vehicle->revision<<' '<<input.throttle<<' '<<input.steer<<' '<<input.brake<<' '<<input.recover;
        net.sendThrowable(o.str(),false);
    }
    if(authority){
        if(playerState&&vehicle){auto& lease=raceRt.leases[me];lease.input=input;lease.until=raceRt.age+race.config.inputLease;lease.life=playerState->life;lease.revision=vehicle->revision;}
        std::array<DeathRaceInput,2> inputs;
        for(int t=0;t<2;t++){const auto& c=race.cars[t];const auto it=raceRt.leases.find(c.driver);const auto* p=pvpm.find(c.driver);
            if(it!=raceRt.leases.end()&&p&&it->second.life==p->life&&it->second.revision==c.revision&&it->second.until>=raceRt.age)inputs[t]=it->second.input;
        }
        const int before=race.event;const auto* previousCar=deathRaceVehicle(me);const float previousYaw=previousCar?previousCar->yaw:0;
        race.tick(dt,actors,inputs,[this](const Vec3& p,float r){return circleBlocked(p.x,p.z,p.y,r,1.1f,0);});
        raceRt.visual=race.cars;raceRt.ready=true;
        if(controls&&race.roleOf(me)==DR_DRIVER&&!race.solo(race.teamOf(me)))player.yaw+=turn(race.cars[race.teamOf(me)].yaw-previousYaw);
        raceRt.sync-=dt;
        if(net.isHost()&&(raceRt.sync<=0||before!=race.event)){raceRt.sync=1.f/20;++race.sequence;net.sendThrowable(deathRaceEncode(race),before!=race.event);}
    }else if(raceRt.ready){
        for(int t=0;t<2;t++){auto& visual=raceRt.visual[t];const auto& target=race.cars[t];
            const Vec3 prior=visual.pos;const float priorYaw=visual.yaw;const bool localDriver=target.driver==me;
            if(localDriver&&controls&&race.phase==DR_RACING&&target.driverAlive&&target.respawn<=0)deathRaceDrive(visual,input,dt,race.config);
            else if(raceRt.age<.15f&&target.driverAlive&&target.respawn<=0)visual.pos+=target.vel*dt;
            const Vec3 expected=target.pos+target.vel*std::min(.10f,raceRt.age);
            const float blend=length2(expected-visual.pos)>12*12||visual.revision!=target.revision?1.f:1-std::exp(-dt*(localDriver?5.f:15.f));
            Vec3 pos=lerp(visual.pos,expected,blend);float yaw=turn(visual.yaw+turn(target.yaw-visual.yaw)*blend),wheels=visual.wheels;
            visual=target;visual.pos=pos;visual.yaw=yaw;visual.wheels=localDriver?wheels:target.wheels+target.speed*std::min(.10f,raceRt.age)/.62f;
            if(localDriver&&race.solo(t)==false&&controls)player.yaw+=turn(yaw-priorYaw);
        }
    }
    if(raceRt.announced!=race.phase){raceRt.announced=race.phase;if(race.phase==DR_RACING){addFeed("DEATH RACE - DRIVE / F SWAP SEATS / WIN THE CIRCUIT",{1,.78f,.3f});audio.play(SND_WAVE_START,.6f);}}
    raceRt.sound-=dt;
    if(raceRt.sound<=0){raceRt.sound=.75f;for(const auto& c:raceRt.visual)if(c.driver&&c.respawn<=0){
        audio.playAt(SND_AIR_ENGINE,c.pos,cameraPos(),cameraRight(),.13f+std::fabs(c.speed)*.004f,.65f+std::fabs(c.speed)*.025f);
        if(c.grounded&&std::fabs(c.steer)>.65f&&std::fabs(c.speed)>16)audio.playAt(SND_SLIDE,c.pos,cameraPos(),cameraRight(),.16f,.70f);
    }}
    for(int t=0;t<2;t++)if(raceRt.wrecks[t]!=race.cars[t].destructions){raceRt.wrecks[t]=race.cars[t].destructions;
        audio.playAt(SND_EXPLOSION,race.cars[t].pos,cameraPos(),cameraRight(),.85f);
        rpgBlastFx(race.cars[t].pos+Vec3(0,1,0),4,{0,1,0},false);
    }
    if(race.phase==DR_FINISHED){pvpm.over=true;pvpm.winnerTeam=race.winner;pvpm.winnerPlayer=-1;pvpm.teamScore[0]=race.winner==0?1:0;pvpm.teamScore[1]=race.winner==1?1:0;}
    pvpm.timeLeft=race.left;deathRaceAnchor();
}

bool Game::deathRaceRead(int sender,const std::string& line){
    if(line.size()>1400)return false;
    if(line.rfind("DRS ",0)==0){
        if(!net.active()||net.isHost()||sender!=0)return false;DeathRaceState next;if(!deathRaceDecode(line,next))return false;
        if(next.epoch>pvpm.epoch){DeathRaceState old;if(!deathRaceDecode(raceRt.pending,old)||next.epoch>old.epoch||(next.epoch==old.epoch&&next.sequence>old.sequence))raceRt.pending=line;return false;}
        if(!deathRaceOn()||next.epoch!=pvpm.epoch||next.sequence<=raceRt.seen)return false;
        if(race.epoch==next.epoch&&race.phase==DR_FINISHED&&next.phase!=DR_FINISHED)return false;
        if(!raceRt.ready){raceRt.visual=next.cars;raceRt.ready=true;}
        for(int t=0;t<2;t++)if(next.cars[t].lastDamager==pvpLocalId()&&next.cars[t].health<race.cars[t].health){hitmarker=.18f;hitmarkerHead=false;hudFxHitConfirm(false,false,true);}
        race=next;raceRt.seen=next.sequence;raceRt.age=0;return true;
    }
    if(!net.isHost()||!deathRaceOn()||pvpm.over)return false;
    std::istringstream in(line);std::string tag,extra;int epoch,request,life;
    if(!(in>>tag>>epoch>>request>>life)||epoch!=race.epoch||request<=0||request>10000000)return false;
    const auto* p=pvpm.find(sender);const auto* c=deathRaceVehicle(sender);
    if(!p||!p->alive||!p->connected||p->life!=life||!c)return false;
    auto& lease=raceRt.leases[sender];
    if(tag=="DRI"){
        int revision,brake,recover;DeathRaceInput input;
        if(!(in>>revision>>input.throttle>>input.steer>>brake>>recover)||in>>extra||!std::isfinite(input.throttle+input.steer)||std::fabs(input.throttle)>1||std::fabs(input.steer)>1||brake<0||brake>1||recover<0||recover>1||revision!=c->revision||c->driver!=sender||request<=lease.input.sequence)return false;
        input.brake=brake;input.recover=recover;input.sequence=request;lease.input=input;lease.life=life;lease.revision=revision;lease.until=raceRt.age+race.config.inputLease;return true;
    }
    if(tag=="DRA"){
        int revision;if(!(in>>revision)||in>>extra||revision!=c->revision||request<=lease.action)return false;
        lease.action=request;bool swapped=race.swap(sender);if(swapped){raceRt.sync=0;++race.sequence;net.sendThrowable(deathRaceEncode(race),true);}return swapped;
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
    // The seated pelvis is .55 above the model root; the head remains directly
    // above that seat. No invisible standing shins or stale world-space body.
    if(rayAABB(ro,rd,{root+Vec3(-.32f,.43f,-.3f),root+Vec3(.32f,1.25f,.3f)},a,b)&&a>.001f&&a<best){best=a;head=false;found=true;}
    if(rayAABB(ro,rd,{root+Vec3(-.21f,1.25f,-.22f),root+Vec3(.21f,1.65f,.22f)},a,b)&&a>.001f&&a<best){best=a;head=true;found=true;}
    if(found)hit=best;return found;
}
int Game::deathRaceRayCar(const Vec3& ro,const Vec3& rd,float maximum,float& hit,int skip,bool visual)const{
    if(!deathRaceOn())return -1;float best=maximum;int result=-1;
    for(int t=0;t<2;t++){if(t==skip)continue;const auto& c=(visual&&raceRt.ready?raceRt.visual:race.cars)[t];if(c.respawn>0||c.health<=0)continue;
        const Vec3 origin=local(c,ro),dir=local(c,rd,true);
        // Open side windows and exposed rear seat deliberately have no armor
        // box. The actual hood, deck and low doors intercept lower bullets.
        const AABB parts[]={{{-1.05f,.35f,-2.5f},{1.05f,.92f,2.45f}},{{-.96f,.9f,-2.35f},{.96f,t==0?1.42f:1.23f,-1.02f}},{{-1.07f,.9f,-.9f},{-.90f,1.31f,.8f}},{{.90f,.9f,-.9f},{1.07f,1.31f,.8f}},{{-1.03f,2.22f,-.98f},{1.03f,2.35f,.7f}}};
        for(const auto& box:parts){float a,b;if(rayAABB(origin,dir,box,a,b)&&a>.001f&&a<best){best=a;result=t;}}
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
    Vec3 eye=deathRaceBody(owner)+Vec3(0,1.45f,0);armory::WeaponConfig config;config.weapon=weapon;
    float yaw=player.yaw,pitch=player.pitch;
    if(owner==pvpLocalId()){if(curWeapon!=weapon)return false;config=armoryAppearance(weapons[weapon],weapon);}
    else{const auto* peer=net.findById(owner);if(!peer||peer->weapon!=weapon)return false;if(peer->armoryConfigured)config=peer->armoryConfig;yaw=peer->yaw;pitch=peer->pitch;}
    const Vec3 forward(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
    if(length2(origin-eye)>9||dot(forward,dir)<.90f)return false;
    const auto def=armory::resolveWeapon(config);if(def.kind!=0||pellet>=std::max(1,def.pellets))return false;
    auto& lease=raceRt.leases[owner];const bool same=lease.shotLife==life;const bool continued=same&&lease.shot==request;
    if(same&&(request<lease.shot||(continued&&(lease.pellets&(1u<<pellet)))||(!continued&&gameTime-lease.shotAt<60.f/std::max(60.f,def.rpm)*.7f)))return false;
    float maximum=def.range,world;Vec3 normal;if(rayBallistic(origin,dir,maximum,world,normal))maximum=world;
    float hit;int team=deathRaceRayCar(origin,dir,maximum,hit,p->team);if(team<0)return false;
    for(const auto& actor:pvpm.pl)if(actor.id!=owner&&actor.alive&&actor.team!=p->team){float distance;bool head;if(deathRaceRayPlayer(actor.id,origin,dir,hit,distance,head))return false;}
    if(!continued){lease.shot=request;lease.shotLife=life;lease.pellets=0;lease.shotAt=gameTime;}lease.pellets|=1u<<pellet;
    deathRaceDamageCar(team,def.damage*weaponFalloff(def,hit),owner);return true;
}
void Game::deathRaceDamageCar(int team,float damage,int owner){
    if(!deathRaceOn()||(net.active()&&!net.isHost()))return;
    const auto* p=pvpm.find(owner);if(!p||p->team==team)return;
    if(!race.damage(team,damage,owner))return;
    if(owner==pvpLocalId()){hitmarker=.18f;hitmarkerHead=false;hudFxHitConfirm(false,false,true);}
    if(race.cars[team].health<=0){for(int id:{race.cars[team].driver,race.cars[team].gunner})if(auto* victim=pvpm.find(id))if(victim->alive){pvpHandleKill(owner,id,false);if(id==pvpLocalId()){pvpApplyingVitals=true;killPlayer();pvpApplyingVitals=false;}else pvpSyncVitals(id);}}
    raceRt.sync=0;
}
void Game::deathRaceBlast(const Vec3& pos,float radius,float damage,int owner){
    if(!deathRaceOn()||(net.active()&&!net.isHost())||radius<=0||damage<=0)return;
    const auto* p=pvpm.find(owner);if(!p)return;for(int t=0;t<2;t++)if(t!=p->team){const Vec3 centre=race.cars[t].pos+Vec3(0,1,0);float d=std::max(0.f,length(centre-pos)-2.1f);
        if(d<radius&&lineOfSight(pos+Vec3(0,.12f,0),centre))deathRaceDamageCar(t,damage*(1-d/radius),owner);
    }
}
