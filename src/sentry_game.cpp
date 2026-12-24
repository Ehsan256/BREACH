#include "game.h"
#include "dshk.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <sstream>

namespace {
bool finite(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
}
int Game::sentryRay(const Vec3& origin,const Vec3& direction,float maximum,float& hit) const {
    int target=0;float closest=maximum;
    if(pvpOn())for(const auto& sentry:pvpm.ms.sentries) {
        float distance;if(pvpm.t<sentry.expire&&sentryBodyRay(sentry,origin,direction,closest,distance)){target=sentry.id;closest=distance;}
    }
    if(waveSupportActive()&&waveSupport.placed&&waveSupport.clock<waveSupport.defense.expire) {
        float distance;if(sentryBodyRay(waveSupport.defense,origin,direction,closest,distance)){target=-1;closest=distance;}
    }
    int mountOwner=0;const float mountDistance=dshkRay(origin,direction,closest,mountOwner);
    if(mountDistance<closest){target=-100-mountOwner;closest=mountDistance;}
    if(target)hit=closest;return target;
}
bool Game::sentryShot(int owner,int epoch,int life,int request,int target,int weapon,int kind,int pellet,const Vec3& origin,const Vec3& direction) {
    if((net.active()&&!net.isHost())||state==ST_MENU||(pvpOn()&&pvpm.over)||epoch!=throwEpoch||life!=airLife(owner)||
       request<=0||request>10000000||weapon<0||weapon>=WEAPON_COUNT||kind<0||kind>1||pellet<0||pellet>=32||!finite(origin)||!finite(direction)||
       length2(direction)<.96f||length2(direction)>1.04f||gunshipOperator(owner)||antiAirOperator(owner))return false;
    Vec3 eye,forward;int held;
    if(net.active()) {
        const auto* source=net.findById(owner);if(!source||!source->alive||source->health<=0)return false;
        eye={source->x,source->y+1.6f,source->z};held=source->weapon;
        forward={-std::sin(source->yaw)*std::cos(source->pitch),std::sin(source->pitch),-std::cos(source->yaw)*std::cos(source->pitch)};
    }else{if(owner!=gunshipLocalId()||state!=ST_PLAY||player.health<=0)return false;eye=cameraPos();forward=cameraForward(false);held=curWeapon;}
    if(held!=weapon||length2(origin-eye)>2.5f*2.5f||dot(direction,forward)<.90f)return false;
    if(pvpOn()){const auto* source=pvpm.find(owner);if(!source||!source->present||!source->alive)return false;}
    armory::WeaponConfig config;config.weapon=weapon;
    if(owner==gunshipLocalId())config=armoryAppearance(weapons[weapon],weapon);
    else if(const auto* source=net.findById(owner))if(source->armoryConfigured)config=source->armoryConfig;
    const auto def=armory::resolveWeapon(config);
    if((kind==0&&(def.kind!=0||pellet>=std::max(1,def.pellets)))||(kind==1&&pellet!=0))return false;
    auto& shot=sentryRuntime.shooters[owner];const bool same=shot.epoch==epoch&&shot.life==life;
    const bool continuation=same&&request==shot.sequence&&weapon==shot.weapon&&kind==shot.kind;
    const float cadence=kind==1?(weapon==W_KATANA?.30f:.45f):60.f/std::max(60.f,def.rpm)*.7f;
    if(same&&(request<shot.sequence||(continuation&&(shot.pellets&(1u<<pellet)))||(!continuation&&(request==shot.sequence||gameTime-shot.firedAt<cadence))))return false;
    float maximum=kind==1?(weapon==W_KATANA?4.1f:2.9f):def.range,world;Vec3 normal;
    if(rayBallistic(origin,direction,maximum,world,normal))maximum=world;
    float distance=maximum;
    if(sentryRay(origin,direction,maximum+.002f,distance)!=target)return false;
    if(pvpOn())for(const auto& p:pvpm.pl)if(p.id!=owner&&p.present&&p.alive) {
        float a,b;if(rayAABB(origin,direction,{p.pos+Vec3(-.32f,0,-.32f),p.pos+Vec3(.32f,1.85f,.32f)},a,b)&&a>.025f&&a<distance)return false;
    }
    for(const auto& enemy:enemies)if(enemy.alive&&!enemy.coopBotId) {
        float a,b;if(rayAABB(origin,direction,{enemy.pos+Vec3(-.27f,.1f,-.27f),enemy.pos+Vec3(.27f,1.8f,.27f)},a,b)&&a>.025f&&a<distance)return false;
    }
    if(!continuation){shot={};shot.epoch=epoch;shot.life=life;shot.sequence=request;shot.weapon=weapon;shot.kind=kind;shot.firedAt=gameTime;}
    shot.pellets|=1u<<pellet;
    const float damage=kind==1?(weapon==W_KATANA?85.f:55.f):std::min(160.f,def.damage)*chargeShotMul(owner,weapon)*weaponFalloff(def,distance);
    const bool changed=sentryApply(target,damage,owner);
    if(changed){const Vec3 point=origin+direction*distance;addImpact(point,-direction,false);audio.playAt(SND_IMPACT_METAL,point,cameraPos(),cameraRight(),.45f);}
    return changed;
}
bool Game::sentryApply(int target,float damage,int owner) {
    if((net.active()&&!net.isHost())||!std::isfinite(damage)||damage<=0||damage>25000)return false;
    if(target<=-100)return dshkDamage(-100-target,damage,owner);
    if(target==-1) {
        // Co-op equipment shares the team's protection policy with companions.
        if((owner<0||matchApplied.friendlyFire)&&waveSupport.defense.hp>0){waveSupport.defense.hp=std::max(0.f,waveSupport.defense.hp-damage);waveSupportSync(true);return true;}
    }else for(auto& sentry:pvpm.ms.sentries)if(sentry.id==target) {
        const float before=sentry.hp;
        if(owner<0)sentry.hp=std::max(0.f,sentry.hp-damage);else pvpm.ms.damageSentry(target,damage,owner,pvpm);
        if(sentry.hp<before){modeSyncT=0;if(net.isHost())net.sendPvp(modeEncode(pvpm),true);return true;}break;
    }
    return false;
}
bool Game::sentrySubmit(int target,int weapon,int kind,int pellet,int request,const Vec3& origin,const Vec3& direction) {
    const int owner=gunshipLocalId();
    if(weapon==PVP_DSHK_WEAPON) {
        // DShK fire is simulated by the host. A client cannot publish a special
        // weapon claim through the ordinary emplacement damage request.
        return (!net.active()||net.isHost())&&dshk.on&&sentryApply(target,dshk::DAMAGE,owner);
    }
    if(net.active()&&!net.isHost()) {
        std::ostringstream out;out<<std::setprecision(7)<<"MI ST "<<throwEpoch<<' '<<airLife(owner)<<' '<<request<<' '<<target<<' '<<weapon<<' '<<kind<<' '<<pellet<<' '
            <<origin.x<<' '<<origin.y<<' '<<origin.z<<' '<<direction.x<<' '<<direction.y<<' '<<direction.z;
        net.sendModeInput(out.str());return true;
    }
    return sentryShot(owner,throwEpoch,airLife(owner),request,target,weapon,kind,pellet,origin,direction);
}
void Game::sentryNetPump() {
    if(!net.active()||!net.isHost())return;
    for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
        if(it->line.rfind("MI SD ",0)==0) {
            std::istringstream in(it->line);std::string a,b,extra;int epoch,life,request;Vec3 pos;float yaw;
            if((in>>a>>b>>epoch>>life>>request>>pos.x>>pos.y>>pos.z>>yaw)&&!(in>>extra))sentryDeploy(it->player,epoch,life,request,pos,yaw);
            it=net.evModeIn.erase(it);continue;
        }
        if(it->line.rfind("MI ST ",0)!=0){++it;continue;}
        std::istringstream in(it->line);std::string a,b,extra;int epoch,life,sequence,target,weapon,kind,pellet;Vec3 origin,dir;
        if((in>>a>>b>>epoch>>life>>sequence>>target>>weapon>>kind>>pellet>>origin.x>>origin.y>>origin.z>>dir.x>>dir.y>>dir.z)&&!(in>>extra))
            sentryShot(it->player,epoch,life,sequence,target,weapon,kind,pellet,origin,dir);
        it=net.evModeIn.erase(it);
    }
}
bool Game::sentryDeploy(int owner,int epoch,int life,int request,const Vec3& pos,float yaw) {
    if(rocketArenaOn()||christmasOn()||deathRaceOn())return false;
    if(!pvpOn()||(net.active()&&!net.isHost())||epoch!=throwEpoch||life!=airLife(owner)||life<=0||request<=0||request>10000000||!finite(pos)||!std::isfinite(yaw))return false;
    const auto* p=pvpm.find(owner);if(!p||!p->alive||!p->present||pvpm.over||length2(p->pos-pos)>3.5f*3.5f||pos.x<bounds.minX||pos.x>bounds.maxX||pos.z<bounds.minZ||pos.z>bounds.maxZ)return false;
    if(circleBlocked(pos.x,pos.z,pos.y,.35f,1.6f,0)||std::fabs(pos.y-groundHeightAt(pos.x,pos.z,.35f,pos.y))>.35f||!lineOfSight(p->pos+Vec3(0,1.5f,0),pos+Vec3(0,1,0)))return false;
    auto& deploy=sentryRuntime.deployments[owner];
    if(deploy.epoch!=epoch||deploy.life!=life){deploy=SentryDeployment();deploy.epoch=epoch;deploy.life=life;}
    if(request<=deploy.request||deploy.charges<=0)return false;
    if(!pvpm.ms.deploySentry(pvpm,owner,pos,yaw))return false;
    deploy.request=request;deploy.charges--;modeSyncT=0;return true;
}
void Game::sentryBlast(const Vec3& pos,float radius,float damage,int owner) {
    if((net.active()&&!net.isHost())||!finite(pos)||!std::isfinite(radius+damage)||radius<=0||radius>50||damage<=0||damage>25000)return;
    dshkBlast(pos,radius,damage,owner);
    auto amount=[&](const ModeSentry& sentry){const Vec3 center=sentry.pos+Vec3(0,1,0);const float distance=length(center-pos);return distance<radius&&lineOfSight(pos,center)?damage*(1-distance/radius):0.f;};
    if(pvpOn())for(auto& sentry:pvpm.ms.sentries) {
        const float applied=amount(sentry);if(applied<=0)continue;
        if(owner<0)sentry.hp=std::max(0.f,sentry.hp-applied);else pvpm.ms.damageSentry(sentry.id,applied,owner,pvpm);
        modeSyncT=0;
    }
    if(waveSupportActive()&&waveSupport.defense.hp>0&&(owner<0||matchApplied.friendlyFire)) {
        const float applied=amount(waveSupport.defense);if(applied>0){waveSupport.defense.hp=std::max(0.f,waveSupport.defense.hp-applied);waveSupportSync(true);}
    }
}
void Game::sentryUpdate(float) {
    // Explicit read-only capture fixture: paid defense uses the production
    // targeting/update/renderer; ordinary matches never enter this branch.
    const char* scene=std::getenv("MW4_SENTRY_SHOT");
    if(!scene||!*scene||shotPath.empty()||!waveSupportActive()||frameNo<2)return;
    static bool initialized=false,reported=false;
    if(!initialized) {
        const Vec3 direction=cameraForward(false);Vec3 flat(direction.x,0,direction.z);if(length2(flat)<.1f)flat={0,0,-1};flat=normalize(flat);
        waveSupport.station=player.pos+flat*4.f;waveSupport.placed=true;
        auto& sentry=waveSupport.defense;sentry=ModeSentry();sentry.id=-1;sentry.owner=gunshipLocalId();sentry.pos=waveSupport.station;sentry.expire=waveSupport.clock+90;sentry.ammo=PAID_SENTRY_ROUNDS;
        Enemy enemy;enemy.pos=waveSupport.station-flat*7.f;enemy.pos.y=groundHeightAt(enemy.pos.x,enemy.pos.z,.3f,player.pos.y);enemy.zombie=true;enemy.passive=true;enemy.health=enemy.maxHealth=10000;enemy.netId=990991;enemy.reaction=1000;enemy.targetId=-2;
        if(std::string(scene)=="tracking")enemy.pos.y+=2.f;
        enemies.clear();if(std::string(scene)!="idle")enemies.push_back(enemy);sentry.yaw=std::atan2(-flat.z,-flat.x);hostilesEnabled=false;
        player.yaw=std::atan2(-flat.x,-flat.z);player.pitch=-.10f;bannerTimer=0;initialized=true;
    }
    bannerTimer=0;deployFade=0;player.health=100;player.vel={};
    if(!reported&&frameNo>=shotFrame-1){logLine("[sentry-probe] scene=%s capture=1 hp=%.0f ammo=%d shots=%d pitch=%.3f",scene,waveSupport.defense.hp,waveSupport.defense.ammo,waveSupport.defense.shots,waveSupport.defense.pitch);reported=true;}
}
