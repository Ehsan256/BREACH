#include "game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace {
bool finiteDirection(const Vec3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&length2(v)>.98f&&length2(v)<1.02f;}
bool projectileBounds(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::fabs(p.x)<=CHRISTMAS_WORLD_HALF_X&&p.y>=-5&&p.y<=65&&p.z>=-CHRISTMAS_WORLD_HALF_Z&&p.z<=CHRISTMAS_WORLD_MAX_Z;}
bool gunAccess(const ChristmasState& s,const ChristmasPlayer& p){return p.connected&&p.status==CHRISTMAS_ALIVE&&!s.isSanta(p.id)&&s.phase==CHRISTMAS_ACTIVE&&!s.paused&&s.stage!=CHRISTMAS_KINGDOM&&(s.stage==CHRISTMAS_SIEGE||p.arrived);}
bool santaIntersect(const Vec3& origin,const Vec3& direction,const Vec3& pos,float radius,float maximum,float& distance){
    // Upright body capsule: three overlapping spheres avoid shooting the
    // empty corners of a box and work for both bullets and swept projectiles.
    bool hit=false;distance=maximum;
    for(float y:{.42f,1.f,1.58f}){float at=0;if(raySphere(origin,direction,pos+Vec3(0,y,0),radius,at)&&at>=0&&at<distance){distance=at;hit=true;}}
    return hit;
}
}
bool Game::christmasWeaponAllowed(int id,int weapon)const{
    if(!christmasSanta(id)||weapon<0||weapon>=WEAPON_COUNT||isHiddenWeapon(weapon))return false;
    return christmas.stage==CHRISTMAS_HUNT||weapon==(christmas.stage==CHRISTMAS_SIEGE?W_M4:W_DEAGLE);
}

bool Game::christmasRemoteHit(int shooter,int target,float damage,bool head,int weapon){
    if(!christmasOn()||(net.active()&&!net.isHost())||!christmasCanFire(shooter))return false;
    const auto* source=christmas.find(shooter);const auto* victim=christmas.find(target);
    if(!source||!victim||!source->connected||!victim->connected||source->status!=CHRISTMAS_ALIVE||
       victim->status!=CHRISTMAS_ALIVE||target==shooter)return false;
    if(christmas.stage!=CHRISTMAS_HUNT&&!christmasWeaponAllowed(shooter,weapon))return false;
    // The transport validates ownership and at-fire aim. The mode additionally
    // validates current cover and the deliberately slower ground-stage cadence.
    const auto* peer=net.findById(shooter);
    const float eye=christmas.stage==CHRISTMAS_HUNT?1.25f:(peer&&(peer->presentation.flags&WP_CROUCH)?1.12f:1.7f);
    const Vec3 origin=source->pos+Vec3(0,eye,0);
    if(weapon>=WEAPON_COUNT||(weapon>=0&&WEAPONS[weapon].kind==2))return false;
    const float maximum=weapon<0?3.5f:WEAPONS[weapon].range+1.f;
    if(length2(victim->pos-source->pos)>maximum*maximum)return false;
    const auto* targetPeer=net.findById(target);
    const bool crouched=target==pvpLocalId()?player.crouched:(targetPeer&&(targetPeer->presentation.flags&WP_CROUCH));
    bool visible=false;
    for(float height:{.35f,crouched?.75f:1.f,crouched?1.12f:1.78f})if(lineOfSight(origin,victim->pos+Vec3(0,height,0))){visible=true;break;}
    if(!visible)return false;
    if(christmas.stage!=CHRISTMAS_HUNT){
        auto at=christmasRt.remoteShotReady.find(shooter);
        if(at!=christmasRt.remoteShotReady.end()&&christmas.clock+.015f<at->second)return false;
        christmasRt.remoteShotReady[shooter]=christmas.clock+(christmas.stage==CHRISTMAS_SIEGE?.25f:.42f);
    }
    return pvpDamage(shooter,target,damage,head,origin,weapon);
}

bool Game::christmasCombatRequest(int sender,const std::string& line){
    if(line.rfind("MI CG ",0)!=0)return false;
    if(!christmasOn()||(net.active()&&!net.isHost()))return true;
    std::istringstream in(line);std::string mi,cg,extra;int epoch,life,stage,request,kind,index;Vec3 direction;
    if(!(in>>mi>>cg>>epoch>>life>>stage>>request>>kind>>index>>direction.x>>direction.y>>direction.z)||in>>extra||epoch!=christmas.epoch||stage!=christmas.stageSerial)return true;
    auto* cp=christmas.find(sender);auto* body=pvpm.find(sender);
    if(!cp||!body||!body->alive||body->life!=life||cp->life!=life||!gunAccess(christmas,*cp)||request<=cp->lastRequest||request>10000000||!finiteDirection(direction))return true;
    // Consume even a refused current-life request. Reliable retransmission or
    // an old empty-magazine click must never turn into a later valid shot.
    cp->lastRequest=request;
    if(kind==2){
        const auto& pickups=christmasGunPickups();
        if(index<0||index>=int(pickups.size())||(cp->lootMask&(1<<index)))return true;
        const auto& pickup=pickups[index];if(length(cp->pos-pickup.pos)>2.8f||!lineOfSight(cp->pos+Vec3(0,1.3f,0),pickup.pos+Vec3(0,.8f,0)))return true;
        const int gun=pickup.gun,slot=gun-1;const auto& def=christmasGun(gun);
        cp->lootMask|=1<<index;
        if(!(cp->cookieOwned&(1<<slot))){cp->cookieOwned|=1<<slot;cp->cookieMag[slot]=def.capacity;cp->cookieReserve[slot]=def.reserve;}
        else cp->cookieReserve[slot]=std::min(def.reserve*2,cp->cookieReserve[slot]+def.reserve);
        cp->cookieGun=gun;cp->gunReload=0;++christmas.event;return true;
    }
    if(kind==3){if(index>=0&&index<=3&&(index==0||(cp->cookieOwned&(1<<(index-1))))){cp->cookieGun=index;cp->gunReload=0;cp->gunCooldown=std::max(.2f,cp->gunCooldown);++christmas.event;}return true;}
    if(cp->cookieGun<1||cp->cookieGun>3)return true;
    const int gun=cp->cookieGun,slot=gun-1;const auto& def=christmasGun(gun);
    if(kind==1){if(cp->gunReload<=0&&cp->cookieMag[slot]<def.capacity&&cp->cookieReserve[slot]>0){cp->gunReload=def.reload;++christmas.event;}return true;}
    if(kind!=0||christmas.stage!=CHRISTMAS_SIEGE||christmas.prepLeft>0||!christmas.fighting()||cp->gunCooldown>0||cp->gunReload>0||cp->cookieMag[slot]<=0)return true;
    if(gun==3&&christmas.marshmallows.size()>=8)return true;
    --cp->cookieMag[slot];cp->gunCooldown=def.interval;++cp->gunShot;cp->gunHit=0;
    const Vec3 origin=cp->pos+Vec3(0,1.4f,0);
    const unsigned seed=hashU(unsigned(cp->id*7919+request*31+christmas.turn*101));
    Vec3 right=normalize(cross(direction,{0,1,0}));if(length2(right)<.1f)right={1,0,0};
    const Vec3 up=normalize(cross(right,direction));
    direction=normalize(direction+right*((hashf(seed)*2-1)*def.spread)+up*((hashf(seed+1)*2-1)*def.spread));
    cp->gunFrom=origin;cp->gunTo=origin+direction*80;
    if(gun==3){ChristmasMarshmallow ball;ball.id=christmas.nextBall++;ball.owner=sender;ball.life=life;ball.stageSerial=stage;ball.pos=origin;ball.vel=direction*38;christmas.marshmallows.push_back(ball);}
    else {
        float world=80;Vec3 normal;rayBallistic(origin,direction,80,world,normal);
        float hit=world;const auto* santa=christmas.find(christmas.santaId);
        if(santa&&santaIntersect(origin,direction,santa->pos,.48f,world,hit)){
            cp->gunTo=origin+direction*hit;
            if(pvpDamage(sender,christmas.santaId,CHRISTMAS_COOKIE_DAMAGE,false,origin,CHRISTMAS_COOKIE_WEAPON))cp->gunHit=1;
        }else cp->gunTo=origin+direction*world;
    }
    ++christmas.event;return true;
}

void Game::christmasCombatControls(float dt){
    christmasRt.triggerWait=std::max(0.f,christmasRt.triggerWait-dt);
    const auto* cp=christmas.find(pvpLocalId());if(!cp||!gunAccess(christmas,*cp)||state!=ST_PLAY)return;
    auto submit=[&](int kind,int index){char line[220];const Vec3 d=cameraForward();std::snprintf(line,sizeof line,"MI CG %d %d %d %d %d %d %.6f %.6f %.6f",christmas.epoch,cp->life,christmas.stageSerial,++christmasRt.request,kind,index,d.x,d.y,d.z);if(net.active()&&!net.isHost())net.sendModeInput(line);else christmasCombatRequest(pvpLocalId(),line);};
    if(pressed['F'])for(size_t i=0;i<christmasGunPickups().size();++i)if(!(cp->lootMask&(1<<i))&&length(player.pos-christmasGunPickups()[i].pos)<2.8f){submit(2,int(i));break;}
    for(int i=0;i<=3;++i)if(pressed[i?'0'+i:'4'])submit(3,i);
    if(cp->cookieGun>0){
        if(actPressed(ACT_RELOAD))submit(1,0);
        const auto& def=christmasGun(cp->cookieGun);
        const bool trigger=cp->cookieGun==2?mouseDown[0]:mousePressed[0];
        if(trigger&&christmasRt.triggerWait<=0&&cp->gunReload<=0&&christmas.stage==CHRISTMAS_SIEGE&&christmas.prepLeft<=0){
            if(cp->cookieMag[cp->cookieGun-1]>0){submit(0,0);christmasRt.triggerWait=def.interval;player.pitch=clampf(player.pitch+(cp->cookieGun==2?.012f:.007f),-1.5f,1.5f);}
            else {submit(1,0);christmasRt.triggerWait=.3f;}
        }
    }
}

void Game::christmasCombatUpdate(float dt){
    if(!christmasOn())return;
    if((!net.active()||net.isHost())&&christmas.fighting()&&christmas.stage==CHRISTMAS_SIEGE){
        const int steps=std::max(1,int(std::ceil(std::min(dt,.25f)/.02f)));const float step=std::min(dt,.25f)/steps;
        // Resolve impacts after moving the bounded pool. A lethal hit clears
        // projectiles through endTurn(), so never mutate it while iterating.
        std::vector<int> hits;
        for(auto& ball:christmas.marshmallows){
            if(ball.stageSerial!=christmas.stageSerial||!projectileBounds(ball.pos)){ball.age=10;continue;}
            for(int i=0;i<steps&&ball.age<4;++i){
                ball.vel.y-=2.5f*step;const Vec3 delta=ball.vel*step;const float distance=length(delta);if(distance<=0)continue;
                const Vec3 direction=delta/distance;float world=distance;Vec3 normal;const bool blocked=rayBallistic(ball.pos,direction,distance,world,normal);
                const auto* santa=christmas.find(christmas.santaId);float hit=world;
                if(santa&&santaIntersect(ball.pos,direction,santa->pos,.68f,world,hit)){
                    if(auto* owner=christmas.find(ball.owner)){if(owner->life==ball.life){hits.push_back(ball.owner);owner->gunHit=1;owner->gunTo=ball.pos+direction*hit;}}
                    ball.age=10;break;
                }
                if(blocked){ball.age=10;break;}ball.pos+=delta;ball.age+=step;
                // The wire format shares the map's finite projectile bounds.
                // An upward shot through a broken roof must not invalidate
                // every campaign snapshot until its natural lifetime ends.
                if(!projectileBounds(ball.pos)){ball.age=10;break;}
            }
        }
        auto& balls=christmas.marshmallows;balls.erase(std::remove_if(balls.begin(),balls.end(),[](const auto& b){return b.age>=4;}),balls.end());
        for(int owner:hits)if(const auto* cp=christmas.find(owner))if(pvpDamage(owner,christmas.santaId,CHRISTMAS_COOKIE_DAMAGE,false,cp->pos,CHRISTMAS_COOKIE_WEAPON)&&christmas.fighting())christmas.santaFreeze=std::max(christmas.santaFreeze,.35f);
    }
    if(!net.active()||net.isHost())if(const auto* santa=pvpm.find(christmas.santaId))christmas.santaHealth=santa->health;
    for(const auto& cp:christmas.players){
        int& seen=christmasRt.shotsSeen[cp.id];if(cp.gunShot<=seen)continue;seen=cp.gunShot;
        if(cp.cookieGun!=3)addTracer(cp.gunFrom,cp.gunTo);
        audio.playAt(cp.cookieGun==3?SND_SHOTGUN:SND_PISTOL,cp.gunFrom,cameraPos(),cameraRight(),.62f);
    }
}
