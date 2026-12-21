#include "game.h"
#include "melee_contact.h"
#include "infection_shape.h"

bool Game::meleePlayerContact(int shooter,int victim,float yaw,float pitch,bool checkArc,float reachOverride,float coneDegOverride) {
    const auto* sp=net.findById(shooter);const auto* tp=net.findById(victim);
    const auto* sm=pvpm.find(shooter);const auto* tm=pvpm.find(victim);
    if((!sp&&!sm)||(!tp&&!tm))return false;
    const Vec3 origin=shooter==pvpLocalId()?player.pos:sp?Vec3(sp->x,sp->y,sp->z):sm->pos;
    const Vec3 target=victim==pvpLocalId()?player.pos:tp?Vec3(tp->x,tp->y,tp->z):tm->pos;
    const float eyeHeight=infectionStalker(shooter)?INFECTION_STALKER_EYE:infectionFlying(shooter)?infectionHarpyEye(sp&&(sp->presentation.flags&WP_HARPY_AIR)):sp&&((sp->presentation.flags&(WP_CROUCH|WP_SLIDE))||(sp->hasLoco&&sp->loco.state==Loco::Slide))?1.05f:1.65f;
    const float height=infectionStalker(victim)?INFECTION_STALKER_HEIGHT:infectionFlying(victim)?infectionHarpyHeight(tp&&(tp->presentation.flags&WP_HARPY_AIR)):gunshipOperator(victim)?1.1f:actorTop(victim);
    const Vec3 forward(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
    const float cone=checkArc?std::cos(deg2rad(coneDegOverride>0?coneDegOverride:infectionInfected(shooter)?44.f:55.f)):-1.f;
    const bool teleporter=infectionInfected(shooter)&&sm&&sm->infection.kind==INFECTION_TELEPORTER;
    const float reach=reachOverride>0?reachOverride:teleporter?INFECTION_TELEPORT_REACH:2.85f;
    auto clear=[&](const Vec3& from,const Vec3& to) {
        Vec3 contact;const Vec3 eye=from+Vec3(0,eyeHeight,0);
        if(!meleeCapsuleContact(eye,forward,to,height,reach,cone,contact))return false;
        const Vec3 delta=contact-eye;const float distance=length(delta);float wall;Vec3 normal;
        return distance<.01f || !rayBallistic(eye,delta/distance,std::max(0.f,distance-.04f),wall,normal);
    };
    if(clear(origin,target))return true;
    if(!net.isHost()||!sp||!tp)return false;
    // Match the target position shown by interpolation, plus at most half RTT.
    // Use only recorded host positions, cap rewind at 250ms and displacement at
    // two metres. Every candidate traces its own cover; a floor/wall still wins.
    const float window=teleporter&&sm->infection.teleportLife==sm->life?
        std::min(netxRewindFor(float(std::max(0,sp->ping))),std::max(0.f,pvpm.t-sm->infection.teleportAt)):
        netxRewindFor(float(std::max(0,sp->ping)));
    for(float age=.05f;age<=window+.001f;age+=.05f) {
        Vec3 oldTarget,oldOrigin;
        if(!net.rewindPos(victim,age,oldTarget.x,oldTarget.y,oldTarget.z)||length2(oldTarget-target)>4.f)continue;
        if(clear(origin,oldTarget))return true;
        if(net.rewindPos(shooter,age,oldOrigin.x,oldOrigin.y,oldOrigin.z)&&length2(oldOrigin-origin)<=4.f&&clear(oldOrigin,oldTarget))return true;
    }
    return false;
}
