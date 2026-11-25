#include "game.h"
#include "rocket_riot_game.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
bool bounded(const Vec3& v,float maximum) {
    return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&length2(v)<=maximum*maximum;
}
Vec3 addImpulse(Vec3 velocity,const Vec3& push,bool knockout=false) {
    velocity+=push;
    const float horizontal=std::sqrt(velocity.x*velocity.x+velocity.z*velocity.z);
    const float maxHorizontal=knockout?KNOCKOUT_MAX_HORIZONTAL:RIOT_MAX_HORIZONTAL;
    if(horizontal>maxHorizontal){velocity.x*=maxHorizontal/horizontal;velocity.z*=maxHorizontal/horizontal;}
    velocity.y=clampf(velocity.y,-40.f,knockout?KNOCKOUT_MAX_VERTICAL:RIOT_MAX_VERTICAL);
    return velocity;
}
}

rpg::Config rocketRiotRocketConfig() {
    rpg::Config config;
    config.radius=RIOT_BLAST_RADIUS;
    config.damage=config.enemyDamage=RIOT_ENEMY_DAMAGE;
    config.reloadTime=RIOT_RELOAD_TIME;
    return config;
}

Vec3 rocketRiotImpulse(const Vec3& blast,const Vec3& base,bool self,float radius,bool knockout) {
    const Vec3 delta=base+Vec3(0,.7f,0)-blast;
    const float impulseRadius=knockout&&self?std::max(radius,RIOT_BLAST_RADIUS):radius;
    const float k=clampf(1-length(delta)/std::max(.1f,impulseRadius),0,1);
    if(k<=0)return {};
    Vec3 flat(delta.x,0,delta.z);const float lengthFlat=length(flat);
    if(lengthFlat>.01f)flat=flat/lengthFlat;
    else flat={};
    // A floor shot provides enough lift to clear the 3.4 m balconies. Side
    // shots emphasize displacement; a ceiling shot never grants an upward jump.
    // RPG impacts sit about .3 m off the struck surface. Retain full floor-shot
    // lift for the shooter despite that clearance; blasts above the torso
    // still cannot turn a ceiling hit into a rocket jump.
    const float below=clampf((base.y+(self?1.f:.7f)-blast.y)/.7f,0,1);
    const float horizontal=knockout?18.f:self?11.5f:13.f;
    const float vertical=knockout?(self?24.f:14.f):(self?16.5f:9.f);
    return flat*(horizontal*k)+Vec3(0,vertical*k*below,0);
}

bool Game::rocketRiotOn() const {return pvpOn()&&pvpm.mode==PVP_ROCKET_RIOT;}
bool Game::rocketArenaOn() const {return rocketRiotOn()||knockoutOn();}
void Game::rocketRiotReset() {riot=RocketRiotRuntime();riotEvents=RiotEventState();riotMovement=RiotMovementState();}
void Game::rocketRiotLoadout() {
    if(!rocketArenaOn())return;
    for(int w=0;w<WEAPON_COUNT;++w){reloadCancel(weapons[w]);weapons[w]=WeaponState();}
    auto& launcher=weapons[RIOT_WEAPON];launcher.mag=1;launcher.reserve=32;
    launcher.configuration=armory::fromLegacy(RIOT_WEAPON,-1,false,false);launcher.armoryConfigured=true;
    curWeapon=lastWeapon=RIOT_WEAPON;actQueue=ActionQueue();aiming=adsLatch=false;adsT=scopeFade=0;
    meleeTimer=throwTimer=0;cooking=false;cookT=0;wpnMenuOpen=false;vm.poseValid=false;
    grenades=flashGren=smokeGren=pvpDroneCharges=0;
    knives=0;knifeAiming=false;knifeThrowT=0;
    const auto* me=pvpm.find(pvpLocalId());riot.life=me?me->life:0;riot.epoch=pvpm.epoch;
    riot.impulseSeen.clear();riot.jumpFlash=0;
}
void Game::rocketRiotUpdate(float dt) {
    if(!rocketArenaOn())return;
    const auto* me=pvpm.find(pvpLocalId());
    if(me&&me->alive&&(riot.epoch!=pvpm.epoch||riot.life!=me->life||curWeapon!=RIOT_WEAPON))rocketRiotLoadout();
    auto& weapon=weapons[RIOT_WEAPON];weapon.reserve=32;weapon.mag=std::min(1,weapon.mag);
    if(rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD)) {
        if(weapon.reloading)reloadCancel(weapon);
        weapon.mag=1;weapon.cooldown=std::min(weapon.cooldown,RIOT_INSTANT_FIRE_INTERVAL);
    }
    riot.jumpFlash=std::max(0.f,riot.jumpFlash-std::max(0.f,dt));
    grenades=flashGren=smokeGren=pvpDroneCharges=knives=0;
}
void Game::rocketRiotLaunchLocal(const Vec3& impulse) {
    if(!rocketArenaOn()||pvpm.over||(state!=ST_PLAY&&!(state==ST_PAUSE&&net.active()))||player.health<=0||!bounded(impulse,30))return;
    player.vel=addImpulse(player.vel,impulse,knockoutOn());
    if(player.vel.y>.5f){player.onGround=false;player.mantleT=0;player.mantleCd=.2f;}
    player.sprinting=false;sprintLatch=false;
    player.shake=std::min(.45f,player.shake+.12f);riot.jumpFlash=.6f;riot.launches++;
    audio.play(SND_JUMP,.4f,0,1.1f);
}
void Game::rocketRiotBlast(Grenade& grenade) {
    if(!rocketArenaOn()||pvpm.over||(net.active()&&!net.isHost())||!grenade.impact||!grenade.rocket)return;
    const bool environmental=grenade.owner!=0;
    const int owner=environmental?-1:grenade.throwOwner?grenade.throwOwner:pvpLocalId();
    if(!environmental&&!pvpm.find(owner))return;
    const float radius=clampf(grenade.radius,.1f,(knockoutOn()?KNOCKOUT_RPG_RADIUS:RIOT_BLAST_RADIUS)*2);
    if(knockoutOn())knockoutBlast(grenade.pos,radius,owner,grenade.throwId);
    riot.blasts++;
    for(auto& participant:pvpm.pl) {
        if(!participant.present||!participant.alive||participant.health<=0||pvpm.isProtected(participant.id))continue;
        const bool local=participant.id==pvpLocalId();Enemy* body=nullptr;
        if(!local)for(auto& enemy:enemies)if(enemy.pvpBotId==participant.id){body=&enemy;break;}
        Vec3 base=local?player.pos:body?body->pos:participant.pos;
        // The PvP row retains the assigned spawn until movement acknowledges
        // that life; raw peer coordinates can still describe its previous corpse.
        const float distance=length(base+Vec3(0,.7f,0)-grenade.pos);
        if(distance>=radius)continue;
        // Evaluate against intact geometry. Nearby players behind a wall are
        // neither damaged nor pushed, including self-blasts beside a barricade.
        const Vec3 blast=grenade.pos+Vec3(0,.08f,0);
        if(!lineOfSight(blast,base+Vec3(0,.65f,0))&&!lineOfSight(blast,base+Vec3(0,1.45f,0)))continue;
        const bool self=participant.id==owner;
        const float damage=(self?RIOT_SELF_DAMAGE:RIOT_ENEMY_DAMAGE)*(1-distance/radius);
        if(!pvpDamage(owner,participant.id,damage,false,grenade.pos,RIOT_WEAPON))continue;
        if(!participant.alive||participant.health<=0)continue;
        const Vec3 impulse=rocketRiotImpulse(grenade.pos,base,self,radius,knockoutOn());
        if(length2(impulse)<.01f)continue;
        if(local)rocketRiotLaunchLocal(impulse);
        else if(body){body->vel=addImpulse(body->vel,impulse,knockoutOn());body->health=participant.health;body->hurtT=.25f;}
        else if(net.isHost()){
            std::ostringstream out;out.setf(std::ios::fixed);out.precision(4);
            out<<"RI "<<pvpm.epoch<<' '<<throwEpoch<<' '<<grenade.throwId<<' '<<participant.id<<' '<<participant.life<<' '<<++riot.serial
               <<' '<<impulse.x<<' '<<impulse.y<<' '<<impulse.z;
            net.sendThrowable(out.str(),true,participant.id);
        }
    }
    riotCoverBlast(grenade.pos,radius,RIOT_ENEMY_DAMAGE,owner);
}
bool Game::rocketRiotRead(int sender,const std::string& line) {
    if(line.rfind("RI ",0)!=0)return false;
    if(!rocketArenaOn()||!net.active()||net.isHost()||sender!=0||line.size()>200||(state!=ST_PLAY&&state!=ST_PAUSE))return false;
    int epoch=0,throwRound=0,projectile=0,victim=0,life=0,seq=0;Vec3 push;std::string tag,extra;
    std::istringstream in(line);
    if(!(in>>tag>>epoch>>throwRound>>projectile>>victim>>life>>seq>>push.x>>push.y>>push.z)||in>>extra)return false;
    if(epoch!=pvpm.epoch||throwRound!=throwEpoch||projectile<1||projectile>10000000||seq<1||seq>10000000||victim!=pvpLocalId()||life!=pvpAppliedLife||life<1||!bounded(push,30)||push.y<0||push.y>(knockoutOn()?24.f:16.5f))return false;
    // PS establishes the new local body before a delayed PH updates the
    // scoreboard row. Its previous corpse health must not discard a valid
    // impulse for the already-applied, living spawn.
    const auto* me=pvpm.find(victim);if(!me||!me->alive||player.health<=0||me->life!=life||riot.impulseSeen.count(projectile))return false;
    riot.impulseSeen[projectile]=seq;
    while(riot.impulseSeen.size()>256)riot.impulseSeen.erase(riot.impulseSeen.begin());
    rocketRiotLaunchLocal(push);return true;
}
