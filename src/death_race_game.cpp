#include "game.h"
#include "death_race_cockpit.h"
#include "death_race_hazards.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
float turn(float a){while(a>PI)a-=2*PI;while(a< -PI)a+=2*PI;return a;}
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
constexpr size_t PACKET=1400,PART=1350;
// "DRS +index epoch sequence data"; spaces travel as '~' so none are trimmed.
void sendSnapshot(Net& net,const DeathRaceState& s,bool reliable){
    const std::string wire=deathRaceEncode(s);
    if(wire.size()<=PACKET){net.sendThrowable(wire,reliable);return;}
    for(int i=0;i<2;++i){
        std::string data=wire.substr(i*PART,PART);std::replace(data.begin(),data.end(),' ','~');
        net.sendThrowable("DRS +"+std::to_string(i)+" "+std::to_string(s.epoch)+" "+std::to_string(s.sequence)+" "+data,reliable);
    }
}
Vec3 local(const DeathRaceCar& c,Vec3 p,bool direction=false){if(!direction)p-=deathRaceTransform(c).transformPoint({});return (Mat4::rotationZ(-c.roll)*Mat4::rotationX(-c.pitch)*Mat4::rotationY(-c.yaw)).transformDir(p);}
}
bool Game::deathRaceOn()const{return pvpm.active&&pvpm.mode==PVP_DEATH_RACE;}
void Game::deathRaceReset(){pvpm.raceSolo=false;race=DeathRaceState();raceRt=DeathRaceRuntime();net.vehiclePose=nullptr;deathRaceViewReset();}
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
    // The pit crew has both hands on the car.
    if(c&&race.roleOf(id)==(c->gunner?DR_GUNNER:DR_DRIVER)&&(c->repairing||(id==pvpLocalId()&&raceRt.input.repair)))return false;
    return race.phase==DR_RACING&&race.weaponsLive(race.teamOf(id))&&!pvpm.over&&p&&p->alive&&c&&c->health>0&&c->respawn<=0&&c->swap<=0&&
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
        race.reset(pvpm.epoch,cfg);
        raceRt=DeathRaceRuntime();raceRt.pending=pending;}
    if(!raceRt.pending.empty()){auto pending=std::move(raceRt.pending);raceRt.pending.clear();deathRaceRead(0,pending);}
    std::vector<DeathRaceActor> actors;
    if(authority){
        deathRaceBots(dt);
        // Preserve chosen teams whenever possible. A third member is moved to
        // the other car before roles are assigned; no one receives a ghost seat.
        int counts[2]={0,0};int present=0;for(const auto& p:pvpm.pl)present+=p.present&&p.connected;
        for(auto& p:pvpm.pl)if(p.present&&p.connected){p.team=clampInt(p.team,0,1);
            // Two racers left on one team (rematch) would wait forever.
            if(present==2&&race.phase<DR_RACING&&counts[p.team]==1&&counts[1-p.team]==0)p.team=1-p.team;if(counts[p.team]>=2&&counts[1-p.team]<2)p.team=1-p.team;counts[p.team]++;net.applyPvpTeam(p.id,p.team);}
        if(net.isHost())net.setMaxPlayers(4);
        for(const auto& p:pvpm.pl)actors.push_back({p.id,p.team,p.life,p.alive,p.present&&p.connected});
        race.roster(actors);
        pvpm.raceSolo=race.carCount==3;net.setFfa(pvpm.raceSolo);
        net.vehiclePose=[this](int id,Vec3& pos){if(!deathRaceOn())return true;const auto* c=deathRaceVehicle(id);if(!c)return false;pos=deathRaceBody(id);return true;};
    }
    const auto* playerState=pvpm.find(me);const auto* vehicle=deathRaceVehicle(me);
    const bool controls=state==ST_PLAY&&!freecam&&!wpnMenuOpen&&!armoryVisible()&&playerState&&playerState->alive&&vehicle&&!pvpm.over;
    // Camera reuses the melee binding, look-back the ping binding (squad ping
    // is suppressed while seated, see squadEnabled), so rebinds just work.
    deathRaceViewUpdate(controls&&actPressed(ACT_KNIFE),controls&&actDown(ACT_PING),dt);
    DeathRaceInput input;
    if(controls&&race.roleOf(me)==DR_DRIVER){input.throttle=float(actDown(ACT_FORWARD))-float(actDown(ACT_BACK));input.steer=float(actDown(ACT_RIGHT))-float(actDown(ACT_LEFT));input.brake=actDown(ACT_JUMP);input.recover=actDown(ACT_VEHICLE_RESET);input.nitro=actDown(ACT_SPRINT);}
    // Repairing is the gunner's job; a solo driver does it alone.
    if(controls&&(race.roleOf(me)==DR_GUNNER||race.solo(race.teamOf(me))))input.repair=actDown(ACT_CROUCH);
    raceRt.input=input;
    const int action=actPressed(ACT_VEHICLE_SWAP)?DR_EXCHANGE:actPressed(ACT_GRIP)?DR_GRAPPLE:actPressed(ACT_VEHICLE_OIL)?DR_OIL:
        actPressed(ACT_GRENADE)?DR_PULSE:actPressed(ACT_GRENADE_TYPE)?DR_GUARD:actPressed(ACT_SLIDE)?DR_HORN:actPressed(ACT_STREAK)?DR_TAUNT:-1;
    if(controls&&action>=0){
        if(authority){if(race.use(me,action))raceRt.sync=0;}
        else {std::ostringstream o;o<<"DRA "<<race.epoch<<' '<<++raceRt.action<<' '<<playerState->life<<' '<<vehicle->revision<<' '<<action;net.sendThrowable(o.str(),true);}
    }
    raceRt.age+=dt;raceRt.send-=dt;
    if(!authority&&raceRt.send<=0&&playerState&&vehicle){raceRt.send=1.f/30;
        std::ostringstream o;o<<"DRI "<<race.epoch<<' '<<++raceRt.request<<' '<<playerState->life<<' '<<vehicle->revision<<' '<<input.throttle<<' '<<input.steer<<' '<<input.brake<<' '<<input.recover<<' '<<input.nitro<<' '<<input.repair;
        net.sendThrowable(o.str(),false);
    }
    if(authority){
        if(playerState&&vehicle){auto& lease=raceRt.leases[me];lease.input=input;lease.until=raceRt.age+race.config.inputLease;lease.life=playerState->life;lease.revision=vehicle->revision;}
        std::array<DeathRaceInput,DeathRaceState::MAX_CARS> inputs;
        for(int t=0;t<race.carCount;t++){const auto& c=race.cars[t];const auto it=raceRt.leases.find(c.driver);const auto* p=pvpm.find(c.driver);
            if(it!=raceRt.leases.end()&&p&&it->second.life==p->life&&it->second.revision==c.revision&&it->second.until>=raceRt.age)inputs[t]=it->second.input;
            const auto crew=raceRt.leases.find(c.gunner);const auto* g=pvpm.find(c.gunner);
            if(c.gunner)inputs[t].repair=crew!=raceRt.leases.end()&&g&&crew->second.life==g->life&&crew->second.revision==c.revision&&crew->second.until>=raceRt.age&&crew->second.input.repair;
        }
        const int before=race.event;
        int wrecks[DeathRaceState::MAX_CARS];for(int t=0;t<race.carCount;++t)wrecks[t]=race.cars[t].destructions;
        race.tick(dt,actors,inputs,[this](const Vec3& p,float r){return circleBlocked(p.x,p.z,p.y,r,1.1f,0);});
        for(int t=0;t<race.carCount;++t)if(wrecks[t]!=race.cars[t].destructions)deathRaceKillCrew(t);
        raceRt.visual=race.cars;raceRt.ready=true;
        raceRt.sync-=dt;
        if(net.isHost()&&(raceRt.sync<=0||before!=race.event)){raceRt.sync=1.f/20;++race.sequence;sendSnapshot(net,race,before!=race.event);}
    }else if(raceRt.ready){
        for(int t=0;t<race.carCount;t++){auto& visual=raceRt.visual[t];const auto& target=race.cars[t];
            const bool localDriver=target.driver==me;
            if(localDriver&&controls&&race.phase==DR_RACING&&target.driverAlive&&target.respawn<=0)
                deathRaceDrive(visual,input,dt,race.config,[this](const Vec3& p,float r){return circleBlocked(p.x,p.z,p.y,r,1.1f,0);});
            else if(raceRt.age<.15f&&target.driverAlive&&target.respawn<=0)visual.pos+=target.vel*dt;
            const Vec3 expected=target.pos+target.vel*std::min(.10f,raceRt.age);
            const float blend=length2(expected-visual.pos)>12*12||visual.revision!=target.revision?1.f:1-std::exp(-dt*(localDriver?5.f:15.f));
            Vec3 pos=lerp(visual.pos,expected,blend);float yaw=turn(visual.yaw+turn(target.yaw-visual.yaw)*blend),wheels=visual.wheels;
            const bool predictedBoost=visual.boosting,predictedDrift=visual.drifting;
            const float gas=visual.acceleratorPedal,brake=visual.brakePedal;
            const float pitch=lerpf(visual.pitch,target.pitch,blend),roll=lerpf(visual.roll,target.roll,blend);
            const float speed=lerpf(visual.speed,target.speed,blend),steer=lerpf(visual.steer,target.steer,blend);
            const Vec3 vel=lerp(visual.vel,target.vel,blend);
            visual=target;visual.pos=pos;visual.pitch=pitch;visual.roll=roll;
            if(localDriver&&controls){visual.speed=speed;visual.steer=steer;visual.vel=vel;}
            visual.yaw=yaw;visual.wheels=localDriver?wheels:target.wheels+target.speed*std::min(.10f,raceRt.age)/.62f;
            visual.acceleratorPedal=lerpf(gas,target.acceleratorPedal,blend);visual.brakePedal=lerpf(brake,target.brakePedal,blend);
            if(localDriver&&controls){visual.boosting=predictedBoost;visual.drifting=predictedDrift;}
        }
    }
    // Photo finish: record while racing, then replay a close one.
    raceRt.clock+=dt;
    if(race.phase==DR_RACING&&raceRt.ready){
        raceRt.judged=false;raceRt.photo=0;
        raceRt.tape.push_back({raceRt.clock,raceRt.visual});
        while(raceRt.tape.front().at<raceRt.clock-DEATH_RACE_PHOTO_TAPE)raceRt.tape.pop_front();
    }else if(race.phase==DR_FINISHED&&!raceRt.judged){
        raceRt.judged=true;
        const float line=deathRaceTrackLength()*race.config.laps;
        float margin=1e9f;
        if(race.winner>=0&&race.cars[race.winner].finishAt>=0)for(int t=0;t<race.carCount;++t){
            const auto& c=race.cars[t];if(t==race.winner||c.respawn>0||!c.driver)continue;
            margin=std::min(margin,std::max(0.f,line-deathRaceProgress(c))/std::max(5.f,std::fabs(c.speed)));}
        if(margin<DEATH_RACE_PHOTO_MARGIN&&raceRt.tape.size()>10){
            raceRt.margin=margin;raceRt.photo=DEATH_RACE_PHOTO_TAPE/DEATH_RACE_PHOTO_SPEED;}
    }
    if(raceRt.photo>0&&!raceRt.tape.empty()){
        raceRt.photo=std::max(0.f,raceRt.photo-dt);
        const float u=1-raceRt.photo*DEATH_RACE_PHOTO_SPEED/DEATH_RACE_PHOTO_TAPE;
        const float want=lerpf(raceRt.tape.front().at,raceRt.tape.back().at,u);
        for(const auto& frame:raceRt.tape){raceRt.visual=frame.cars;if(frame.at>=want)break;}
    }
    for(int t=0;t<race.carCount;++t){const auto& c=race.cars[t];
        if(raceRt.horns[t]!=c.horns){raceRt.horns[t]=c.horns;audio.playAt(SND_RACE_HORN,c.pos,cameraPos(),cameraRight(),.8f,1.35f);}
        if(raceRt.taunts[t]!=c.taunts){raceRt.taunts[t]=c.taunts;
            static const char* lines[]={"EAT MY DUST!","IS THAT ALL YOU HAVE?","BEEP BEEP, COMING THROUGH!","NICE PARKING!","CATCH ME IF YOU CAN!","HOLD ON TO YOUR BUMPER!"};
            const auto* who=pvpm.find(c.tauntBy);
            addFeed((who?who->name:std::string(deathRaceCarName(t)))+": "+lines[c.taunts%6],{deathRaceCarColor(t).x,deathRaceCarColor(t).y,deathRaceCarColor(t).z});}
    }
    if(raceRt.announced!=race.phase){raceRt.announced=race.phase;if(race.phase==DR_RACING){addFeed("DEATH RACE - DRIVE / "+keyName(g_set.key[ACT_VEHICLE_SWAP])+" SWAP SEATS / WIN THE CIRCUIT",{1,.78f,.3f});audio.play(SND_WAVE_START,.6f);}}
    deathRaceRushEffects(dt);
    deathRaceEffects(dt);
    for(int t=0;t<race.carCount;t++)if(raceRt.wrecks[t]!=race.cars[t].destructions){raceRt.wrecks[t]=race.cars[t].destructions;
        audio.playAt(SND_EXPLOSION,race.cars[t].pos,cameraPos(),cameraRight(),.85f);
        rpgBlastFx(race.cars[t].pos+Vec3(0,1,0),4,{0,1,0},false);
    }
    pvpm.raceSolo=race.carCount==3;net.setFfa(pvpm.raceSolo);
    if(race.phase==DR_FINISHED&&raceRt.photo<=0){pvpm.over=true;
        // Solo cars have no teams: the winner is the person in the winning car.
        const bool solo=race.carCount==3;
        pvpm.winnerTeam=solo?-1:race.winner;
        pvpm.winnerPlayer=solo&&race.winner>=0&&race.cars[race.winner].driver?race.cars[race.winner].driver:-1;
        pvpm.teamScore[0]=!solo&&race.winner==0?1:0;pvpm.teamScore[1]=!solo&&race.winner==1?1:0;}
    pvpm.timeLeft=race.left;deathRaceAnchor();
}

bool Game::deathRaceRead(int sender,const std::string& line){
    if(line.size()>2*PACKET)return false;
    if(line.rfind("DRS +",0)==0){
        if(!net.active()||net.isHost()||sender!=0||line.size()>PACKET)return false;
        std::istringstream in(line.substr(5));int index,epoch,sequence;std::string data,extra;
        if(!(in>>index>>epoch>>sequence>>data)||(in>>extra)||index<0||index>1)return false;
        if(epoch<raceRt.partEpoch||(epoch==raceRt.partEpoch&&sequence<raceRt.partSequence))return false;
        if(epoch!=raceRt.partEpoch||sequence!=raceRt.partSequence){raceRt.partEpoch=epoch;raceRt.partSequence=sequence;raceRt.part[0].clear();raceRt.part[1].clear();}
        std::replace(data.begin(),data.end(),'~',' ');raceRt.part[index]=data;
        if(raceRt.part[0].empty()||raceRt.part[1].empty())return true;
        return deathRaceRead(sender,raceRt.part[0]+raceRt.part[1]);
    }
    if(line.rfind("DRS ",0)==0){
        if(!net.active()||net.isHost()||sender!=0)return false;DeathRaceState next;if(!deathRaceDecode(line,next))return false;
        if(next.epoch>pvpm.epoch){DeathRaceState old;if(!deathRaceDecode(raceRt.pending,old)||next.epoch>old.epoch||(next.epoch==old.epoch&&next.sequence>old.sequence))raceRt.pending=line;return false;}
        if(!deathRaceOn()||next.epoch!=pvpm.epoch||next.sequence<=raceRt.seen)return false;
        if(race.epoch==next.epoch&&race.phase==DR_FINISHED&&next.phase!=DR_FINISHED)return false;
        if(!raceRt.ready){raceRt.visual=next.cars;raceRt.ready=true;   // joined late: what already happened stays silent
            for(int t=0;t<next.carCount;++t){raceRt.horns[t]=next.cars[t].horns;raceRt.taunts[t]=next.cars[t].taunts;raceRt.wrecks[t]=next.cars[t].destructions;}}
        // Confirm once on receipt, not again when the visual car catches up.
        for(int t=0;t<next.carCount;t++)if(next.cars[t].lastDamager==pvpLocalId()&&next.cars[t].hitEvent!=race.cars[t].hitEvent){hitmarker=.18f;hitmarkerHead=false;hudFxHitConfirm(false,false,true);}
        race=next;pvpm.raceSolo=race.carCount==3;raceRt.seen=next.sequence;raceRt.age=0;return true;
    }
    if(!net.isHost()||!deathRaceOn()||pvpm.over)return false;
    std::istringstream in(line);std::string tag,extra;int epoch,request,life;
    if(!(in>>tag>>epoch>>request>>life)||epoch!=race.epoch||request<=0||request>10000000)return false;
    const auto* p=pvpm.find(sender);const auto* c=deathRaceVehicle(sender);
    if(!p||!p->alive||!p->connected||p->life!=life||!c)return false;
    auto& lease=raceRt.leases[sender];
    if(tag=="DRI"){
        int revision,brake,recover,nitro,repair;DeathRaceInput input;
        if(!(in>>revision>>input.throttle>>input.steer>>brake>>recover>>nitro>>repair)||repair<0||repair>1||in>>extra||!std::isfinite(input.throttle+input.steer)||std::fabs(input.throttle)>1||std::fabs(input.steer)>1||brake<0||brake>1||recover<0||recover>1||nitro<0||nitro>1||revision!=c->revision||request<=lease.input.sequence)return false;
        input.brake=brake;input.recover=recover;input.nitro=nitro;input.repair=repair;input.sequence=request;
        // A passenger can only repair; their pedals are ignored.
        if(c->driver!=sender){input=DeathRaceInput();input.repair=repair;input.sequence=request;}lease.input=input;lease.life=life;lease.revision=revision;lease.until=raceRt.age+race.config.inputLease;return true;
    }
    if(tag=="DRA"){
        int revision,action;
        if(!(in>>revision>>action)||in>>extra||revision!=c->revision||request<=lease.action||action<DR_EXCHANGE||action>DR_TAUNT)return false;
        lease.action=request;
        if(!race.use(sender,action))return false;
        raceRt.sync=0;++race.sequence;sendSnapshot(net,race,true);return true;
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
    float yaw=c->yaw;if(id==pvpLocalId())yaw=player.yaw;else if(const auto* bot=id>=matchset::BOT_ID_BASE?botBody(id):nullptr)yaw=bot->yaw;else if(const auto* peer=net.findById(id))yaw=peer->rYaw;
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
    else if(const auto* bot=owner>=matchset::BOT_ID_BASE?botBody(owner):nullptr){if(bot->operatorWeapon!=weapon)return false;yaw=bot->yaw;pitch=bot->operatorPitch;}
    else{const auto* peer=net.findById(owner);if(!peer||peer->weapon!=weapon)return false;if(peer->armoryConfigured)config=peer->armoryConfig;yaw=peer->yaw;pitch=peer->pitch;}
    const Vec3 forward(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
    // A moving seat is a snapshot behind on the client: widen with speed.
    const float slack=3+std::fabs(deathRaceVehicle(owner)->speed)*.25f;
    if(length2(origin-eye)>slack*slack||dot(forward,dir)<.90f)return false;
    const auto def=armory::resolveWeapon(config);if(def.kind!=0||pellet>=std::max(1,def.pellets))return false;
    auto& lease=raceRt.leases[owner];const bool same=lease.shotLife==life;const bool continued=same&&lease.shot==request;
    if(same&&(request<lease.shot||(continued&&(lease.pellets&(1u<<pellet)))))return false;
    // Up to three shots that arrive bunched by the network still count; the
    // long-run rate is still the weapon's own.
    const float budget=std::min(3.f,(same?lease.shotBudget:3.f)+std::max(0.f,gameTime-lease.shotAt)*std::max(60.f,def.rpm)/60.f*1.1f);
    if(!continued&&budget<1)return false;
    float maximum=def.range,world;Vec3 normal;if(rayBallistic(origin,dir,maximum,world,normal))maximum=world;
    float hit=maximum;int part=DR_BODY,team=deathRaceRayCar(origin,dir,maximum,hit,race.teamOf(owner),false,&part);
    float trapHit;const int target=deathRaceRayTrap(origin,dir,team>=0?hit:maximum,trapHit);
    if(target>=0){if(!race.triggerTrap(target,owner))return false;raceRt.sync=0;return true;}
    float potatoHit;const auto& mine=race.cars[std::max(0,race.teamOf(owner))];
    // A remote shooter's origin trails the moving car, and the potato is small:
    // also trace from the seat where the host has it now.
    const bool onPotato=race.rayPotato(owner,mine,origin,dir,hit,potatoHit)||race.rayPotato(owner,mine,eye,dir,hit,potatoHit);
    if(team<0&&!onPotato)return false;
    if(!onPotato)for(const auto& actor:pvpm.pl)if(actor.id!=owner&&actor.alive&&race.teamOf(actor.id)!=race.teamOf(owner)){float distance;bool head;if(deathRaceRayPlayer(actor.id,origin,dir,hit,distance,head))return false;}
    if(!continued){lease.shot=request;lease.shotLife=life;lease.pellets=0;lease.shotBudget=budget-1;lease.shotAt=gameTime;}lease.pellets|=1u<<pellet;
    const float charge=chargeShotMul(owner,weapon);
    if(onPotato){
        if(!race.shootPotato(owner,charge*def.damage*weaponFalloff(def,potatoHit)))return false;
        raceRt.sync=0;return true;
    }
    deathRaceDamageCar(team,charge*def.damage*weaponFalloff(def,hit),owner,part,DR_DMG_BULLET);return true;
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
