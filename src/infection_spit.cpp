#include "game.h"
#include "swept_sphere.h"
#include <algorithm>
#include <cmath>
#include <sstream>

bool Game::infectionSpitWorld(const Vec3& origin,const Vec3& direction,float distance,float& hit,Vec3& normal) const {
    const float radius=INFECTION_SPIT_RADIUS;float nearest=distance;bool found=false;
    if(ballisticWorld.ready())found=ballisticWorld.sphereSweep(origin,direction,radius,nearest,nearest,normal);
    else for(const auto& solid:colliders){
        if(solid.flags&CF_NO_BULLET)continue;
        AABB expanded{solid.mn-Vec3(radius),solid.mx+Vec3(radius)};float enter,leave;
        if(rayAABB(origin,direction,expanded,enter,leave)&&leave>=0&&enter<=nearest){
            nearest=std::max(0.f,enter);normal=hitNormal(solid,origin+direction*nearest);found=true;
        }
    }
    // Dynamic doors, destruction, ramps and terrain retain the existing world
    // policy. Static visible triangles above use an exact sphere sweep.
    for(Vec3 offset:{Vec3(),Vec3(radius,0,0),Vec3(-radius,0,0),Vec3(0,radius,0),Vec3(0,-radius,0),Vec3(0,0,radius),Vec3(0,0,-radius)}){
        float wall;Vec3 n;if(rayBallistic(origin+offset,direction,nearest,wall,n)&&wall<=nearest){nearest=wall;normal=n;found=true;}
    }
    if(found)hit=nearest;return found;
}

bool Game::infectionSpitOrigin(int id,const Vec3& toward,Vec3& origin,Vec3& forward) const {
    const auto* actor=pvpm.find(id);const auto* peer=net.findById(id);if(!actor)return false;
    const bool local=id==pvpLocalId();const Vec3 feet=local?player.pos:peer?Vec3(peer->x,peer->y,peer->z):actor->pos; // bots have no peer
    const bool crouched=local?player.crouched:peer&&(peer->presentation.flags&WP_CROUCH)!=0;
    const Vec3 eye=feet+Vec3(0,crouched?.98f:1.45f,0);float wall;Vec3 normal;
    forward=normalize(toward-eye);origin=eye+forward*.32f;
    return !infectionSpitWorld(eye,forward,.32f,wall,normal);
}

// Flat-arc launch velocity from the mouth through the aimed point.
static Vec3 spitVelocity(const Vec3& from,const Vec3& to,const Vec3& fallback) {
    const Vec3 delta=to-from;const double v=INFECTION_SPIT_SPEED,g=INFECTION_SPIT_GRAVITY,h=delta.y,d=std::sqrt(double(delta.x)*delta.x+double(delta.z)*delta.z);
    if(dot(delta,fallback)<=0)return fallback*INFECTION_SPIT_SPEED; // point closer than the mouth
    if(d<.01)return Vec3(0,h<0?-float(v):float(v),0);
    const double slope=(v*v-std::sqrt(std::max(0.,v*v*v*v-g*(g*d*d+2*h*v*v))))/(g*d),flat=v/std::sqrt(1+slope*slope);
    return Vec3(float(delta.x/d*flat),float(slope*flat),float(delta.z/d*flat));
}

void Game::infectionSpitReply(int id,int life,int request,int result) {
    auto* p=pvpm.find(id);if(!p||p->life!=life)return;
    if(p->infection.spitRequest==request)p->infection.spitResult=result;
    std::ostringstream out;out<<"IX "<<pvpm.epoch<<" P "<<id<<' '<<life<<' '<<request<<' '<<result<<' '
        <<std::lround(p->infection.nextSpit*1000)<<' '<<std::lround(p->infection.spitAt*1000);
    if(id==pvpLocalId())infectionSpitRead(out.str());else net.sendToPlayer(id,out.str());
    pvpSyncT=0;
}

bool Game::infectionLaunchSpit(int id,int epoch,int life,int request,const Vec3* target,const Vec3* from) {
    if(infectionOn()&&pvpm.infectionStunned(id))return false;
    if(!net.isHost()||!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||epoch!=pvpm.epoch||request<1||request>10000000)return false;
    auto* p=pvpm.find(id);const auto* peer=net.findById(id);
    const bool bot=!peer&&id!=pvpLocalId();
    if(!p||(bot&&!target)||!p->connected||!p->alive||p->life!=life||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_SPITTER)return false;
    auto& stats=p->infection;
    if(request<stats.spitRequest)return false;
    if(request==stats.spitRequest){infectionSpitReply(id,life,request,stats.spitResult);return false;}
    stats.spitRequest=request;
    int result=IP_WINDUP;Vec3 origin,forward,aim;
    if(peer&&peer->ownerLife!=life)result=IP_UNAVAILABLE;
    else if(pvpm.infectionSilenced(id))result=IP_UNAVAILABLE;
    else if(pvpm.t+.0001f<stats.nextSpit)result=IP_RECHARGING;
    else if(pvpm.isProtected(id))result=IP_PROTECTED;
    else if(pvpm.infection.spit.size()>=8)result=IP_BUSY;
    else {
        const bool local=id==pvpLocalId();const Vec3 feet=local?player.pos:peer?Vec3(peer->x,peer->y,peer->z):p->pos;
        const bool crouched=local?player.crouched:peer&&(peer->presentation.flags&WP_CROUCH)!=0;
        const Vec3 eye=feet+Vec3(0,crouched?.98f:1.45f,0);
        // The aim ray: the thrower's camera (only if it is plausibly on that body), a bot's line to its
        // target, or the body's look direction when no aim was supplied.
        Vec3 start=eye,dir;float reach=200.f,wall;Vec3 normal;
        if(target&&from){
            dir=normalize(*target-*from);const Vec3 offset=*from-eye;const float away=length(offset);
            if(away<=2.5f&&(away<.01f||!rayBallistic(eye,offset/away,away,wall,normal)))start=*from;
        }else if(target){dir=normalize(*target-eye);reach=length(*target-eye)+.3f;}
        else{
            const float yaw=local?player.yaw:peer->yaw,pitch=local?player.pitch:peer->pitch;
            dir={-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
        }
        float nearest=reach;bool found=rayBallistic(start,dir,reach,wall,normal)&&wall<=reach;
        if(found){nearest=wall;if(dot(normal,dir)>0)normal=normal*-1.f;}
        for(const auto& human:pvpm.pl)if(human.present&&human.connected&&human.alive&&human.team==INFECTION_SURVIVOR){
            const auto* other=net.findById(human.id);
            const Vec3 base=human.id==pvpLocalId()?player.pos:other?Vec3(other->x,other->y,other->z):human.pos;
            const bool low=human.id==pvpLocalId()?player.crouched:other&&(other->presentation.flags&WP_CROUCH)!=0;
            const Vec3 a=base+Vec3(0,.36f,0),b=base+Vec3(0,(low?1.25f:1.8f)-.36f,0);float contact;
            if(!sweep::capsule(start,dir,a,b,.36f,nearest,contact)||contact>=nearest)continue;
            nearest=contact;found=true;const Vec3 at=start+dir*contact;normal=normalize(at-sweep::segmentPoint(at,a,b));
        }
        // The glob is a sphere: its centre must end one radius off the surface to touch the aimed point.
        const Vec3 point=found?start+dir*nearest:target&&!from?*target:start+dir*INFECTION_SPIT_RANGE;
        aim=found?point+normal*INFECTION_SPIT_RADIUS:point;
        if(length((target&&!from?*target:point)-eye)>INFECTION_SPIT_RANGE+.01f)result=IP_OUT_OF_RANGE;
        else if((found&&length(point-eye)<.6f)||!infectionSpitOrigin(id,aim,origin,forward))result=IP_BLOCKED; // wall in the face
    }
    if(result!=IP_WINDUP){infectionSpitReply(id,life,request,result);return false;}
    InfectionSpit shot;shot.id=++pvpm.infection.spitSerial;shot.owner=id;shot.life=life;shot.request=request;
    shot.released=false;shot.pos=aim; // pending: pos holds the aimed point until release
    shot.born=pvpm.t+INFECTION_SPIT_WINDUP;shot.simulated=pvpm.t;
    pvpm.infection.spit.push_back(shot);stats.nextSpit=pvpm.t+INFECTION_SPIT_RECHARGE;stats.spitAt=pvpm.t;
    infectionSpitReply(id,life,request,IP_WINDUP);pvpm.noteFire(id,false,false);infectionBroadcastState();return true;
}

bool Game::infectionSpitDamage(int owner,int victim,float damage,const Vec3& source) {
    infectionApplyingPoison=true;const bool applied=pvpDamage(owner,victim,damage,false,source,INFECTION_POISON_WEAPON);infectionApplyingPoison=false;
    auto* actor=pvpm.find(owner);if(!applied||!actor)return false;
    const int sequence=++actor->infection.spitHitSerial;
    const std::string line="IX "+std::to_string(pvpm.epoch)+" Q "+std::to_string(owner)+" "+std::to_string(actor->life)+" "+std::to_string(sequence);
    if(owner==pvpLocalId())infectionSpitRead(line);else net.sendToPlayer(owner,line);
    return true;
}

void Game::infectionPoisonUpdate(float from,float to) {
    if(to<=from)return;
    for(auto& human:pvpm.pl){
        auto& exposure=infectionPoisonExposure[human.id];
        if(exposure.life!=human.life){exposure={};exposure.life=human.life;}
        if(!human.present||!human.connected||!human.alive||human.team!=INFECTION_SURVIVOR||pvpm.isProtected(human.id)){exposure.damage=0;continue;}
        const auto* peer=net.findById(human.id);const Vec3 feet=human.id==pvpLocalId()?player.pos:peer?Vec3(peer->x,peer->y,peer->z):human.pos;
        struct Interval { float begin,end;const InfectionSpit* pool; };std::vector<Interval> covered;
        for(const auto& pool:pvpm.infection.spit){
            if(pool.impact<0)continue;
            const float begin=std::max(from,pool.impact),end=std::min(to,pool.impact+INFECTION_POISON_SECONDS);
            if(end<=begin||std::fabs(feet.y-pool.pos.y)>.8f||length2(Vec3(feet.x-pool.pos.x,0,feet.z-pool.pos.z))>=INFECTION_POISON_RADIUS*INFECTION_POISON_RADIUS)continue;
            const auto* owner=pvpm.find(pool.owner);if(!owner||!owner->connected||!owner->alive||owner->life!=pool.life)continue;
            const Vec3 delta=feet+Vec3(0,.65f,0)-(pool.pos+Vec3(0,.14f,0));const float distance=length(delta);float wall;Vec3 n;
            if(distance>.01f&&rayBallistic(pool.pos+Vec3(0,.14f,0),delta/distance,std::max(0.f,distance-.04f),wall,n))continue;
            covered.push_back({begin,end,&pool});
        }
        std::sort(covered.begin(),covered.end(),[](const auto& a,const auto& b){return a.begin!=b.begin?a.begin<b.begin:a.pool->id<b.pool->id;});
        // Union the time intervals: overlapping pools never multiply the DPS.
        float seconds=0,end=from;
        for(const auto& span:covered){seconds+=std::max(0.f,span.end-std::max(end,span.begin));end=std::max(end,span.end);}
        if(seconds>0){
            const auto& pool=*covered.front().pool;
            if(exposure.owner!=pool.owner||exposure.ownerLife!=pool.life){
                if(exposure.damage>.001f)infectionSpitDamage(exposure.owner,human.id,exposure.damage,exposure.source);
                exposure.damage=0;exposure.owner=pool.owner;exposure.ownerLife=pool.life;
            }
            exposure.source=pool.pos;exposure.damage+=seconds*INFECTION_POISON_DPS;
        }
        bool ending=covered.empty();
        if(!covered.empty()){ending=true;for(const auto& span:covered)if(span.pool->impact+INFECTION_POISON_SECONDS>to+.0001f){ending=false;break;}}
        // Batch health messages at 2Hz; flush earned fractional damage when
        // leaving/expiring, so brief visits cannot evade damage by resetting a timer.
        if(exposure.damage>=5.f-.005f||ending){
            const auto* owner=pvpm.find(exposure.owner);
            const float amount=ending?exposure.damage:std::min(exposure.damage,5.f*std::floor((exposure.damage+.005f)/5.f));
            if(amount>.001f&&owner&&owner->life==exposure.ownerLife)infectionSpitDamage(exposure.owner,human.id,amount,exposure.source);
            exposure.damage=std::max(0.f,exposure.damage-amount);
        }
        if(pvpm.over)break;
    }
}

void Game::infectionSpitUpdate(float dt) {
    auto& shots=pvpm.infection.spit;
    if(infectionPoisonEpoch!=pvpm.epoch){infectionPoisonEpoch=pvpm.epoch;infectionPoisonClock=pvpm.t-std::max(0.f,dt);infectionPoisonExposure.clear();infectionSpitVisuals.clear();}
    if(infectionPoisonClock<0)infectionPoisonClock=pvpm.t-std::max(0.f,dt); // First authoritative frame after host transfer.
    if(pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE){shots.clear();infectionPoisonExposure.clear();return;}
    for(auto& shot:shots){
        const auto* owner=pvpm.find(shot.owner);
        if(!owner||!owner->connected||!owner->alive||owner->life!=shot.life||owner->infection.kind!=INFECTION_SPITTER){shot.born=-100;continue;}
        if(!shot.released){
            if(pvpm.t+.00001f<shot.born)continue;
            Vec3 origin,forward;const Vec3 aim=shot.pos;
            if(!infectionSpitOrigin(shot.owner,aim,origin,forward)){
                pvpm.find(shot.owner)->infection.nextSpit=0;
                infectionSpitReply(shot.owner,shot.life,shot.request,IP_BLOCKED);shot.born=-100;continue;
            }
            shot.pos=origin;shot.velocity=spitVelocity(origin,aim,forward);shot.released=true;shot.born=shot.simulated=pvpm.t;
            infectionSpitReply(shot.owner,shot.life,shot.request,IP_RELEASED);continue;
        }
        if(shot.impact>=0)continue;
        const float frame=clampf(pvpm.t-std::max(shot.simulated,shot.born),0,.25f);
        const int count=std::max(1,int(std::ceil(frame/.015f)));const float sub=frame/count;
        for(int step=0;step<count&&shot.impact<0&&sub>0;++step){
            const Vec3 delta=shot.velocity*sub+Vec3(0,-.5f*INFECTION_SPIT_GRAVITY*sub*sub,0);const float span=length(delta);if(span<1e-7f)break;
            const Vec3 direction=delta/span;float nearest=span;Vec3 normal;bool hit=infectionSpitWorld(shot.pos,direction,span,nearest,normal);int victim=0;
            for(const auto& human:pvpm.pl)if(human.present&&human.connected&&human.alive&&human.team==INFECTION_SURVIVOR){
                const auto* peer=net.findById(human.id); // bot survivors have none
                const Vec3 feet=human.id==pvpLocalId()?player.pos:peer?Vec3(peer->x,peer->y,peer->z):human.pos;
                const bool crouched=human.id==pvpLocalId()?player.crouched:peer&&(peer->presentation.flags&WP_CROUCH)!=0;
                const float height=crouched?1.25f:1.8f;float contact;
                if(!sweep::capsule(shot.pos,direction,feet+Vec3(0,.36f,0),feet+Vec3(0,height-.36f,0),.36f+INFECTION_SPIT_RADIUS,nearest,contact)||contact>=nearest)continue;
                const Vec3 center=shot.pos+direction*contact,axis=sweep::segmentPoint(center,feet+Vec3(0,.36f,0),feet+Vec3(0,height-.36f,0));
                const Vec3 body=axis+normalize(center-axis)*.36f,ray=body-shot.pos;const float lengthToBody=length(ray);float wall;Vec3 n;
                if(lengthToBody>.001f&&rayBallistic(shot.pos,ray/lengthToBody,std::max(0.f,lengthToBody-.005f),wall,n))continue;
                nearest=contact;victim=human.id;hit=true;
            }
            for(const auto& p:pvpm.pl)if(p.infection.heart.human(pvpm.t)){ // it splashes on a fake human like on a real one
                float heading,contact;const Vec3 feet=infectionHeartFeet(p.infection.heart,heading);
                if(!sweep::capsule(shot.pos,direction,feet+Vec3(0,.36f,0),feet+Vec3(0,1.44f,0),.36f+INFECTION_SPIT_RADIUS,nearest,contact)||contact>=nearest)continue;
                nearest=contact;victim=0;hit=true;
            }
            shot.pos+=direction*nearest;shot.velocity.y-=INFECTION_SPIT_GRAVITY*sub;
            shot.simulated=std::max(shot.simulated,shot.born)+sub;
            if(hit){
                shot.impact=shot.simulated;shot.velocity={};
                if(victim)infectionSpitDamage(shot.owner,victim,30,shot.pos);
                shot.pos-=direction*.015f;
                shot.pos.y=groundHeightAt(shot.pos.x,shot.pos.z,.05f,shot.pos.y,.2f)+.06f;pvpSyncT=0;
            }
        }
    }
    shots.erase(std::remove_if(shots.begin(),shots.end(),[](const auto& s){return s.born<0;}),shots.end());
    infectionPoisonUpdate(std::min(infectionPoisonClock,pvpm.t),pvpm.t);infectionPoisonClock=pvpm.t;
    shots.erase(std::remove_if(shots.begin(),shots.end(),[&](const auto& s){return (s.impact<0&&pvpm.t-s.born>8.f)||(s.impact>=0&&pvpm.t-s.impact>=INFECTION_POISON_SECONDS);}),shots.end());
}
