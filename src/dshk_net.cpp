#include "dshk.h"
#include <algorithm>
#include <cmath>
#include <sstream>

void Game::dshkAdoptHost() {
    dshk.pending=false;dshkMatchEpoch=gameMode==MODE_EXTRACTION?ex.epoch:mapIndex*8+gameMode;dshkSync=0;
    dshkRemotes.erase(net.myId());for(auto& gun:dshkRemotes)if(!net.findById(gun.first))gun.second.on=gun.second.deployed=false;
}
void Game::dshkHostChanged() {
    dshkEpoch=dshkSequence=0;dshk.sequence=0;dshk.pending=false;dshkMatchEpoch=-2;
    for(auto& gun:dshkRemotes)gun.second.sequence=0;
}

void Game::dshkRemoteFire(int owner,DshkState& gun) {
    const float cp=std::cos(gun.pitch);Vec3 direction(-std::sin(gun.aimYaw)*cp,std::sin(gun.pitch),-std::cos(gun.aimYaw)*cp);
    const Vec3 muzzle=gun.pos+Vec3(0,.98f,0)+direction*1.65f;
    const Vec3 origin=gun.anchor+Vec3(0,dshk::EYE,0),side=normalize(cross(direction,Vec3(0,1,0))),up=normalize(cross(side,direction));
    const float angle=rnd01()*PI*2,spread=std::sqrt(rnd01())*dshk::SPREAD;
    direction=normalize(direction+side*(std::cos(angle)*spread)+up*(std::sin(angle)*spread));
    float wall=0;Vec3 normal;const bool blocked=rayBallistic(origin,direction,dshk::RANGE,wall,normal);
    float hit=0,mult=1;int enemy=-1;const float worldLimit=blocked?wall:dshk::RANGE;
    bool enemyHit=rayEnemy(origin,direction,worldLimit,hit,enemy,mult);float participantT=worldLimit;int participant=0;bool headshot=false;
    if(pvpOn())for(const auto& target:pvpm.pl)if(target.present&&target.alive&&target.id!=owner) {
        const auto* shooter=pvpm.find(owner);if(shooter&&pvpm.sameSide(*shooter,target)&&!pvpm.friendlyFire)continue;
        PosedActor posed;
        if(posedActor(target.id,posed)) {
            float t=0;bool head=false;
            if(rayActor(posed,origin,direction,participantT,t,head)){participantT=t;participant=target.id;headshot=head;}
            continue;
        }
        float entry=0,exit=0;
        if(rayAABB(origin,direction,{target.pos+Vec3(-.38f,0,-.38f),target.pos+Vec3(.38f,1.55f,.38f)},entry,exit)&&entry>.01f&&entry<participantT){participantT=entry;participant=target.id;headshot=false;}
        if(rayAABB(origin,direction,{target.pos+Vec3(-.20f,1.55f,-.20f),target.pos+Vec3(.20f,1.94f,.20f)},entry,exit)&&entry>.01f&&entry<participantT){participantT=entry;participant=target.id;headshot=true;}
    }
    float deviceT=std::min(participantT,enemyHit?hit:worldLimit);dshkRayIgnore=owner;const int device=sentryRay(origin,direction,deviceT,deviceT);dshkRayIgnore=0;
    Vec3 end=origin+direction*worldLimit;
    if(device){end=origin+direction*deviceT;sentryApply(device,dshk::DAMAGE,owner);addImpact(end,-direction,false);}
    else if(participant&&(!enemyHit||participantT<=hit+.4f)) {
        end=origin+direction*participantT;const auto def=dshkWeaponDef();pvpDamage(owner,participant,dshk::DAMAGE*(headshot?def.headMul:1.f)*weaponFalloff(def,participantT),headshot,origin,PVP_DSHK_WEAPON);
    } else if(enemyHit&&enemy>=0) {
        end=origin+direction*hit;
        const auto* peer=net.findById(owner);const bool credit=creditKill;creditKill=false;
        hfx.shooter=peer?peer->name:"TEAMMATE";hfx.shooterWeapon=-1;hfx.srcTag="DSHK";
        const auto def=dshkWeaponDef();const float damage=dshk::DAMAGE*weaponPartMul(def,mult)*weaponFalloff(def,hit)*dshkDamageMul();
        if(enemies[enemy].pvpBotId&&pvpOn())pvpDamage(owner,enemies[enemy].pvpBotId,damage,mult>2,muzzle,PVP_DSHK_WEAPON);
        else damageEnemy(enemies[enemy],damage,mult>2,end,false,PVP_DSHK_WEAPON);
        creditKill=credit;hfx.shooter.clear();hfx.shooterWeapon=-1;hfx.srcTag=nullptr;
    } else if(blocked)addImpact(end,normal,false);
    addTracer(muzzle,end,.025f);addWeaponFlash(muzzle,direction,2);
    audio.playAt(SND_RIFLE,muzzle,cameraPos(),cameraRight(),.9f,.55f);
}
void Game::dshkNetPump() {
    if(!net.active())return;
    const float dt=std::max(0.f,std::min(.1f,frameTime));const int me=net.myId();
    if(net.isHost()) {
        const int match=gameMode==MODE_EXTRACTION?ex.epoch:mapIndex*8+gameMode;
        if(!dshkEpoch||dshkMatchEpoch!=match){dshkEpoch=int((GetTickCount64()>>2)&0x3fffffff)+1;dshkMatchEpoch=match;dshkSequence=0;dshkRemotes.clear();dshkSync=0;}
        if(auto* own=net.findById(me))if(dshk.life!=own->pvpLife){dshk.life=own->pvpLife;dshkSync=0;}
        for(const auto& peer:net.players())if(!peer.local) {
            auto inserted=dshkRemotes.emplace(peer.id,DshkState());auto& gun=inserted.first->second;
            if(inserted.second||gun.life!=peer.pvpLife){gun=DshkState();gun.life=peer.pvpLife;gun.charges=dshk::CHARGES;dshkSync=0;}
            if(gun.deployed){gun.t=std::max(0.f,gun.t-dt);gun.fireCd=std::max(0.f,gun.fireCd-dt);gun.flash=std::max(0.f,gun.flash-dt);gun.kick*=std::exp(-dt*12);gun.heat=std::max(0.f,gun.heat-dshk::COOLING*dt);if(gun.heat<=dshk::RESUME_HEAT)gun.overheated=false;if(gun.t<=0||gun.health<=0){gun.deployed=gun.on=false;dshkSync=0;}}
            if(gun.on){gun.aimYaw=gun.yaw+clampf(std::remainder(peer.yaw-gun.yaw,2*PI),-dshk::ARC_YAW,dshk::ARC_YAW);gun.pitch=clampf(peer.pitch,dshk::PITCH_MIN,dshk::PITCH_MAX);
                Vec3 expected=gun.pos+Vec3(std::sin(gun.aimYaw)*dshk::STANDOFF,0,std::cos(gun.aimYaw)*dshk::STANDOFF);expected.y=groundHeightAt(expected.x,expected.z,.36f,peer.y+.2f,.4f);
                if(!peer.alive||peer.disconnected||length(Vec3(peer.x,peer.y,peer.z)-expected)>.85f||circleBlocked(expected.x,expected.z,expected.y,.36f,1.25f,.3f)){gun.on=false;dshkSync=0;}else gun.anchor=expected;
            }
        }
        for(auto& gun:dshkRemotes)if(!net.findById(gun.first)&&(gun.second.on||gun.second.deployed)){gun.second.on=gun.second.deployed=false;dshkSync=0;}
        for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
            if(it->line.rfind("MI DSK ",0)!=0){++it;continue;}
            const auto event=*it;it=net.evModeIn.erase(it);
            std::istringstream input(event.line);std::string mi,tag,op,extra;int epoch,life,request;float yaw,pitch;
            if(!(input>>mi>>tag>>epoch>>life>>request>>op>>yaw>>pitch)||(input>>extra)||epoch!=dshkEpoch||!std::isfinite(yaw+pitch)||request<1)continue;
            const auto* peer=net.findById(event.player);if(!peer||!peer->alive||peer->disconnected||peer->pvpLife!=life||!dshkAvailable()||(gameMode==MODE_EXTRACTION&&!extractionActive(event.player)))continue;
            auto found=dshkRemotes.find(event.player);if(found==dshkRemotes.end())continue;auto& gun=found->second;
            if(gun.life!=life||request<=gun.request)continue;gun.request=request;
            const Vec3 body(peer->x,peer->y,peer->z);
            if(op=="D"&&!gun.deployed&&gun.charges>0&&!circleBlocked(body.x,body.z,body.y,.36f,1.8f,.3f)) {
                const int charges=gun.charges;const float floor=groundHeightAt(body.x,body.z,.3f,body.y+.3f,.6f);
                if(std::fabs(body.y-floor)<.2f&&dshkPlace(gun,body,peer->yaw))gun.charges=charges-1;
            } else if(op=="M"&&gun.deployed&&gun.t>0&&length(body-gun.anchor)<1.8f)gun.on=true;
            else if(op=="L")gun.on=false;
            else if(op=="F"&&gun.on&&gun.deployed&&gun.ammo>0&&!gun.overheated&&gun.fireCd<=.015f&&length(body-gun.anchor)<.85f) {
                const float delta=std::remainder(yaw-gun.yaw,2*PI);
                if(std::fabs(delta)>dshk::ARC_YAW+.02f||pitch<dshk::PITCH_MIN||pitch>dshk::PITCH_MAX)continue;
                gun.aimYaw=gun.yaw+delta;gun.pitch=pitch;gun.ammo--;gun.heat=std::min(1.f,gun.heat+dshk::HEAT_SHOT);gun.overheated=gun.heat>=1;gun.fireCd=60.f/dshk::RPM;gun.flash=.065f;gun.kick=1;dshkRemoteFire(event.player,gun);
            }
            dshkSync=0;
        }
        dshkSync-=dt;
        if(dshkSync<=0) {
            // Gameplay mutations set dshkSync=0, so deploy/fire/damage/expiry,
            // joins and life changes still publish immediately. Undeployed
            // equipment only needs a slow repair heartbeat for lost UDP state.
            const bool deployed=dshk.deployed||std::any_of(dshkRemotes.begin(),dshkRemotes.end(),[](const auto& entry){return entry.second.deployed;});
            dshkSync=deployed?.1f:1.f;
            // Net::update splits newline-delimited datagrams before dispatch.
            // Keep the same XD records/sequence validation and the transport's
            // 1000-byte payload limit, rather than one UDP packet per owner.
            std::string packet;
            auto flush=[&](){if(!packet.empty()){net.sendExtraction(packet,false);packet.clear();}};
            auto send=[&](int owner,const DshkState& gun){std::ostringstream out;out<<"XD "<<dshkEpoch<<' '<<++dshkSequence<<' '<<owner<<' '<<gun.life<<' '<<gun.request<<' '<<gun.deployed<<' '<<gun.on<<' '<<gun.t<<' '<<gun.pos.x<<' '<<gun.pos.y<<' '<<gun.pos.z<<' '<<gun.anchor.x<<' '<<gun.anchor.y<<' '<<gun.anchor.z<<' '<<gun.yaw<<' '<<gun.aimYaw<<' '<<gun.pitch<<' '<<gun.health<<' '<<gun.ammo<<' '<<gun.heat<<' '<<gun.overheated<<' '<<gun.charges;
                const std::string line=out.str();if(!packet.empty()&&packet.size()+1+line.size()>1000)flush();if(!packet.empty())packet+='\n';packet+=line;};
            send(me,dshk);for(const auto& gun:dshkRemotes)send(gun.first,gun.second);
            flush();
        }
    } else {
        for(auto it=net.evExtraction.begin();it!=net.evExtraction.end();) {
            if(it->rfind("XD ",0)!=0){++it;continue;}const std::string line=*it;it=net.evExtraction.erase(it);
            std::istringstream input(line);std::string tag,extra;int epoch,seq,owner,deployed,on,hot;DshkState gun;
            if(!(input>>tag>>epoch>>seq>>owner>>gun.life>>gun.request>>deployed>>on>>gun.t>>gun.pos.x>>gun.pos.y>>gun.pos.z>>gun.anchor.x>>gun.anchor.y>>gun.anchor.z>>gun.yaw>>gun.aimYaw>>gun.pitch>>gun.health>>gun.ammo>>gun.heat>>hot>>gun.charges)||(input>>extra)||epoch<1||seq<1||owner<1||owner>65535||gun.life<0||deployed<0||deployed>1||on<0||on>1||hot<0||hot>1||!std::isfinite(gun.t+gun.pos.x+gun.pos.y+gun.pos.z+gun.anchor.x+gun.anchor.y+gun.anchor.z+gun.yaw+gun.aimYaw+gun.pitch+gun.health+gun.heat)||gun.t<0||gun.t>dshk::SECONDS+.1f||gun.health<0||gun.health>dshk::HEALTH||gun.ammo<0||gun.ammo>dshk::BELT||gun.heat<0||gun.heat>1||gun.charges<0||gun.charges>dshk::CHARGES)continue;
            if(epoch<dshkEpoch)continue;if(epoch!=dshkEpoch){dshkEpoch=epoch;dshkRemotes.clear();dshkSequence=0;dshkRequest=0;dshk.pending=false;dshk.sequence=0;}
            if(owner==me){if(seq<=dshk.sequence)continue;const auto* own=net.findById(me);if(own&&gun.life<own->pvpLife)continue;}
            else {auto old=dshkRemotes.find(owner);if(old!=dshkRemotes.end()&&seq<=old->second.sequence)continue;}
            gun.deployed=deployed;gun.on=on;gun.overheated=hot;gun.sequence=seq;
            dshkSequence=std::max(dshkSequence,seq);
            if(owner==me) {
                if(dshkMatchEpoch==-2){gun.ammo=std::min(gun.ammo,dshk.ammo);gun.charges=std::min(gun.charges,dshk.charges);gun.health=std::min(gun.health,dshk.health);gun.t=std::min(gun.t,dshk.t);gun.heat=std::max(gun.heat,dshk.heat);dshkMatchEpoch=-1;}
                if(gun.on&&!dshk.on){cancelReload();player.pos=gun.anchor;player.vel={};player.recoilPitch=player.recoilYaw=0;clearGameplayInput();}
                if(!gun.on&&dshk.on){clearGameplayInput();player.recoilPitch=player.recoilYaw=0;weapons[curWeapon].cooldown=std::max(.25f,weapons[curWeapon].cooldown);}
                gun.flash=dshk.flash;gun.kick=dshk.kick;gun.fireCd=dshk.fireCd;gun.pending=dshk.pending&&gun.request<dshkRequest;
                dshkRequest=std::max(dshkRequest,gun.request);
                dshk=gun;
            } else {
                auto old=dshkRemotes.find(owner);
                if(old!=dshkRemotes.end()&&gun.ammo<old->second.ammo) {
                    gun.flash=.065f;gun.kick=1;const float cp=std::cos(gun.pitch);const Vec3 direction(-std::sin(gun.aimYaw)*cp,std::sin(gun.pitch),-std::cos(gun.aimYaw)*cp);
                    const Vec3 muzzle=gun.pos+Vec3(0,.98f,0)+direction*1.65f;float hit=0;Vec3 normal;const bool blocked=rayWorld(muzzle,direction,100,hit,normal);
                    addTracer(muzzle,muzzle+direction*(blocked?hit:100),.025f);addWeaponFlash(muzzle,direction,2);audio.playAt(SND_RIFLE,muzzle,cameraPos(),cameraRight(),.9f,.55f);
                }
                dshkRemotes[owner]=gun;
            }
        }
    }
}
