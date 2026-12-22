// Museum-grounded cadence with explicit game belt/heat/lifetime limits.
#include "dshk.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <iomanip>

float Game::dshkDamageMul() const {
    if(pvpOn()||gameMode==MODE_EXTRACTION)return 1.f;
    return gunDamageMul()/std::max(.001f,upgDamageMul(curWeapon));
}

std::string Game::dshkCheckpointEncode() const {
    std::ostringstream out;out<<std::setprecision(9)<<"D1 "<<dshk.charges<<' '<<dshk.deployed<<' '<<dshk.ammo<<' '<<dshk.health<<' '<<dshk.heat<<' '<<dshk.t<<' '<<dshk.yaw<<' '<<dshk.aimYaw<<' '<<dshk.pitch<<' '<<dshk.pos.x<<' '<<dshk.pos.y<<' '<<dshk.pos.z<<' '<<dshk.anchor.x<<' '<<dshk.anchor.y<<' '<<dshk.anchor.z<<' '<<dshk.overheated;
    return out.str();
}
bool Game::dshkCheckpointRestore(const std::string& data) {
    std::istringstream in(data);std::string version,extra;DshkState gun;int deployed,hot;
    if(!(in>>version>>gun.charges>>deployed>>gun.ammo>>gun.health>>gun.heat>>gun.t>>gun.yaw>>gun.aimYaw>>gun.pitch>>gun.pos.x>>gun.pos.y>>gun.pos.z>>gun.anchor.x>>gun.anchor.y>>gun.anchor.z>>hot)||(in>>extra)||version!="D1"||deployed<0||deployed>1||hot<0||hot>1||gun.charges<0||gun.charges>dshk::CHARGES||gun.ammo<0||gun.ammo>dshk::BELT||!std::isfinite(gun.health+gun.heat+gun.t+gun.yaw+gun.aimYaw+gun.pitch+gun.pos.x+gun.pos.y+gun.pos.z+gun.anchor.x+gun.anchor.y+gun.anchor.z)||gun.health<0||gun.health>dshk::HEALTH||gun.heat<0||gun.heat>1||gun.t<0||gun.t>dshk::SECONDS||gun.pitch<dshk::PITCH_MIN||gun.pitch>dshk::PITCH_MAX||std::fabs(std::remainder(gun.aimYaw-gun.yaw,2*PI))>dshk::ARC_YAW+.001f)return false;
    if(deployed&&(gun.health<=0||gun.t<=0||gun.pos.x<bounds.minX+.4f||gun.pos.x>bounds.maxX-.4f||gun.pos.z<bounds.minZ+.4f||gun.pos.z>bounds.maxZ-.4f||circleBlocked(gun.pos.x,gun.pos.z,gun.pos.y,.42f,1.7f,.2f)||length(gun.anchor-gun.pos)>2.f))return false;
    gun.deployed=deployed;gun.overheated=hot;gun.on=gun.pending=false;dshk=gun;dshkSync=0;return true;
}

bool Game::dshkAvailable() const {return !skyfallOn()&&!christmasOn()&&!rocketArenaOn()&&!huntOn()&&!pvpEvolutionOn()&&!worldWarOn()&&!knifeModeOn()&&!(pvpOn()&&pvpm.over)&&!(gameMode==MODE_EXTRACTION&&ex.result);}
void Game::dshkReset() {
    dshk=DshkState();dshk.charges=dshk::CHARGES;dshk.health=dshk::HEALTH;dshk.ammo=dshk::BELT;dshkRequest=0;
    if(!net.active()||state!=ST_DEAD){dshkRemotes.clear();dshkEpoch=dshkSequence=0;dshkMatchEpoch=-1;}
}
bool Game::dshkPlace(DshkState& gun,const Vec3& anchor,float yaw) {
    const Vec3 forward(-std::sin(yaw),0,-std::cos(yaw));float distance=dshk::STANDOFF,hit=0;Vec3 normal;
    if(rayWorld(anchor+Vec3(0,.95f,0),forward,distance+1.55f,hit,normal))distance=hit-1.55f;
    if(distance<dshk::STANDOFF-.01f)return false;
    const Vec3 at=anchor+forward*distance;const float ground=groundHeightAt(at.x,at.z,.3f,anchor.y+.3f,.6f);
    if(at.x<bounds.minX+.7f||at.x>bounds.maxX-.7f||at.z<bounds.minZ+.7f||at.z>bounds.maxZ-.7f)return false;
    if(std::fabs(ground-anchor.y)>.45f||circleBlocked(at.x,at.z,ground,.42f,1.7f,.2f))return false;
    for(Vec3 foot:{Vec3(-.5f,0,.25f),Vec3(.5f,0,.25f),Vec3(0,0,-.5f)})if(std::fabs(groundHeightAt(at.x+foot.x,at.z+foot.z,.06f,ground+.2f,.4f)-ground)>.3f)return false;
    gun.pos={at.x,ground,at.z};gun.anchor=anchor;gun.yaw=gun.aimYaw=yaw;gun.pitch=0;gun.deployed=gun.on=true;
    gun.t=dshk::SECONDS;gun.health=dshk::HEALTH;gun.ammo=dshk::BELT;gun.heat=0;gun.overheated=false;gun.fireCd=.3f;gun.kick=gun.flash=0;return true;
}
bool Game::dshkDeploy() {
    if(!dshkAvailable()||state!=ST_PLAY||player.health<=0||dshk.on||dshk.pending)return false;
    if(!player.onGround||player.mantleT>0||katanaDashT>0||gunshipOperator(gunshipLocalId())||antiAirHandsBusy()||player.rootT>0)return false;
    const bool remount=dshk.deployed&&dshk.t>0&&dshk.health>0;
    if(remount&&(length(player.pos-dshk.anchor)>1.8f||circleBlocked(dshk.anchor.x,dshk.anchor.z,dshk.anchor.y,.36f,1.8f,.3f))){addFeed("RETURN BEHIND YOUR DSHK TO MOUNT",{.9f,.7f,.35f});return false;}
    if(!remount&&dshk.charges<=0)return false;
    if(net.active()&&!net.isHost()) {
        if(!dshkEpoch){addFeed("WAITING FOR HOST EQUIPMENT STATE",{.9f,.7f,.35f});return false;}
        const int life=net.findById(net.myId())?net.findById(net.myId())->pvpLife:0;
        net.sendModeInput("MI DSK "+std::to_string(dshkEpoch)+" "+std::to_string(life)+" "+std::to_string(++dshkRequest)+" "+(remount?"M":"D")+" "+std::to_string(player.yaw)+" "+std::to_string(player.pitch));dshk.pending=true;return true;
    }
    if(!remount){const int charges=dshk.charges;if(!dshkPlace(dshk,player.pos,player.yaw)){addFeed("NO STABLE CLEAR POSITION FOR DSHK",{.95f,.45f,.3f});return false;}dshk.charges=charges-1;}
    else {dshk.on=true;player.pos=dshk.anchor;}
    cancelReload();clearGameplayInput();aiming=false;adsLatch=false;adsT=scopeFade=0;cooking=false;cookT=0;meleeTimer=throwTimer=0;wpnMenuOpen=wpnMenuSticky=false;crouchLatch=sprintLatch=false;
    player.vel={};player.recoilPitch=player.recoilYaw=0;weapons[curWeapon].cooldown=.3f;dshkSync=0;
    audio.play(SND_EQUIP,.75f,0,.65f);addFeed(remount?"DSHK MOUNTED / BELT AND HEAT PRESERVED":"DSHK DEPLOYED / 150 ROUND BELT / BURST TO MANAGE HEAT",{.98f,.74f,.3f});return true;
}
void Game::dshkDismount(bool announce) {
    if(!dshk.on)return;dshk.on=false;player.recoilPitch=player.recoilYaw=0;player.vel={};weapons[curWeapon].cooldown=std::max(weapons[curWeapon].cooldown,.25f);dshkSync=0;
    if(net.active()&&!net.isHost()){const int life=net.findById(net.myId())?net.findById(net.myId())->pvpLife:0;net.sendModeInput("MI DSK "+std::to_string(dshkEpoch)+" "+std::to_string(life)+" "+std::to_string(++dshkRequest)+" L 0 0");}
    if(announce){audio.play(SND_EQUIP,.5f,0,.8f);addFeed("DSHK DISMOUNTED / F TO RETURN",{.75f,.9f,.7f});}
}
void Game::dshkClampLook() {
    player.yaw=dshk.yaw+clampf(std::remainder(player.yaw-dshk.yaw,2*PI),-dshk::ARC_YAW,dshk::ARC_YAW);
    auto behind=[&](float yaw){Vec3 at=dshk.pos+Vec3(std::sin(yaw)*dshk::STANDOFF,0,std::cos(yaw)*dshk::STANDOFF);at.y=groundHeightAt(at.x,at.z,.36f,player.pos.y+.2f,.4f);return at;};
    Vec3 desired=behind(player.yaw);
    if(circleBlocked(desired.x,desired.z,desired.y,.36f,1.25f,.3f)||std::fabs(desired.y-player.pos.y)>.45f){player.yaw=dshk.aimYaw;desired=behind(player.yaw);}
    player.pos=desired;dshk.anchor=desired;
    player.pitch=clampf(player.pitch,dshk::PITCH_MIN,dshk::PITCH_MAX);dshk.aimYaw=player.yaw;dshk.pitch=player.pitch;
    const float delta=std::remainder(player.yaw-dshk.yaw,2*PI);
    player.recoilYaw=clampf(player.recoilYaw,-dshk::ARC_YAW-delta,dshk::ARC_YAW-delta);
    player.recoilPitch=clampf(player.recoilPitch,dshk::PITCH_MIN-player.pitch,dshk::PITCH_MAX-player.pitch);
}
void Game::dshkShot() {
    dshk.ammo=std::max(0,dshk.ammo-1);dshk.heat=std::min(1.f,dshk.heat+dshk::HEAT_SHOT);dshk.overheated=dshk.heat>=1;
    dshk.flash=.065f;dshk.kick=1;dshk.fireCd=60.f/dshk::RPM;dshkSync=0;
}
bool Game::dshkTick(float dt) {
    if(dshk.deployed) {
        dshk.t=std::max(0.f,dshk.t-dt);dshk.flash=std::max(0.f,dshk.flash-dt);dshk.kick*=std::exp(-dt*12);dshk.fireCd=std::max(0.f,dshk.fireCd-dt);
        dshk.heat=std::max(0.f,dshk.heat-dt*dshk::COOLING);if(dshk.overheated&&dshk.heat<=dshk::RESUME_HEAT)dshk.overheated=false;
        if(dshk.t<=0||dshk.health<=0){dshkDismount(false);dshk.deployed=false;dshkSync=0;}
    }
    if(!dshk.on){if(dshk.deployed&&state==ST_PLAY&&pressed['F']&&length(player.pos-dshk.anchor)<1.8f){pressed['F']=false;keys['F']=false;return dshkDeploy();}return false;}
    if(player.health<=0||state!=ST_PLAY||!dshkAvailable()||(gameMode==MODE_EXTRACTION&&(!exReceived||ex.result))){dshkDismount(false);return false;}
    if(actPressed(ACT_GRENADE)||actPressed(ACT_FIELD_UPGRADE)){pressed[g_set.key[ACT_FIELD_UPGRADE]]=false;dshkDismount(true);return true;}
    dshkClampLook();aiming=mouseDown[1];adsT=aiming?std::min(1.f,adsT+dt*7):std::max(0.f,adsT-dt*9);scopeFade=0;
    if(weapons[curWeapon].reloading)reloadCancel(weapons[curWeapon]);
    if(mouseDown[0]&&!upg.open&&weapons[curWeapon].cooldown<=.0001f&&dshk.fireCd<=.0001f&&dshk.ammo>0&&!dshk.overheated) {
        if(net.active()&&!net.isHost()) {
            const int life=net.findById(net.myId())?net.findById(net.myId())->pvpLife:0;
            net.sendModeInput("MI DSK "+std::to_string(dshkEpoch)+" "+std::to_string(life)+" "+std::to_string(++dshkRequest)+" F "+std::to_string(player.yaw+player.recoilYaw)+" "+std::to_string(player.pitch+player.recoilPitch));
            dshk.fireCd=60.f/dshk::RPM;weapons[curWeapon].cooldown=dshk.fireCd;dshk.flash=.065f;dshk.kick=1;hfx.stats.shotsFired++;player.recoilPitch+=dshk::KICK;player.shake=std::min(1.f,player.shake+dshk::SHAKE);audio.play(SND_RIFLE,.9f,0,.55f);
        } else tryFire();
    }
    return true;
}
float Game::dshkRay(const Vec3& origin,const Vec3& direction,float maxT,int& owner) const {
    float best=maxT+1;owner=0;
    auto test=[&](int id,const DshkState& gun){if(!gun.deployed||gun.health<=0||gun.t<=0||id==dshkRayIgnore||(id==(net.active()?net.myId():1)&&dshk.on))return;
        const Mat4 inverse=Mat4::rotationY(-gun.aimYaw);const Vec3 local=inverse.transformDir(origin-(gun.pos+Vec3(0,.98f,0))),ray=inverse.transformDir(direction);float enter=0,exit=0;
        if(rayAABB(local,ray,{{-.30f,-.38f,-.64f},{.26f,.30f,.38f}},enter,exit)&&exit>.01f&&std::max(0.f,enter)<best){best=std::max(0.f,enter);owner=id;}};
    test(net.active()?net.myId():1,dshk);for(const auto& entry:dshkRemotes)test(entry.first,entry.second);return best;
}
bool Game::dshkDamage(int owner,float damage,int attacker) {
    if((net.active()&&!net.isHost())||!std::isfinite(damage)||damage<=0||damage>50000)return false;
    auto* gun=owner==(net.active()?net.myId():1)?&dshk:nullptr;if(!gun){auto found=dshkRemotes.find(owner);if(found!=dshkRemotes.end())gun=&found->second;}
    if(!gun||!gun->deployed||gun->health<=0)return false;
    if(pvpOn()&&attacker>0&&attacker!=owner){const auto* from=pvpm.find(attacker);const auto* to=pvpm.find(owner);if(from&&to&&pvpm.sameSide(*from,*to)&&!pvpm.friendlyFire)return false;}
    if(net.active()&&net.coop()&&attacker>0&&attacker!=owner&&!matchApplied.friendlyFire)return false;
    gun->health=std::max(0.f,gun->health-damage);dshkSync=0;
    if(gun->health<=0){gun->deployed=gun->on=false;if(gun==&dshk){player.recoilPitch=player.recoilYaw=0;clearGameplayInput();addFeed("DSHK DESTROYED",{.95f,.4f,.25f});}explodeFx(gun->pos+Vec3(0,.9f,0),1.1f);audio.playAt(SND_IMPACT_METAL,gun->pos,cameraPos(),cameraRight(),.9f,.6f);}
    return true;
}
void Game::dshkBlast(const Vec3& at,float radius,float damage,int attacker) {
    if(radius<=0||!std::isfinite(radius+damage)||damage<=0||(net.active()&&!net.isHost()))return;
    auto hit=[&](int owner,const DshkState& gun){const Vec3 centre=gun.pos+Vec3(0,.95f,0);const float dist=length(centre-at);if(gun.deployed&&dist<radius&&lineOfSight(at,centre))dshkDamage(owner,damage*(1-dist/radius),attacker);};
    hit(net.active()?net.myId():1,dshk);for(const auto& entry:dshkRemotes)hit(entry.first,entry.second);
}
