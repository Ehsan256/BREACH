#include "game.h"
#include "rocket_riot_movement.h"
#include <algorithm>
#include <cmath>

float Game::rocketRiotMoveScale() const {
    return rocketRiotEventActive(RIOT_EVENT_SPEED_DEMON)?2.f:
        rocketRiotEventActive(RIOT_EVENT_SLOW_MOTION)?.5f:1.f;
}
float Game::rocketRiotGravityScale() const {
    return rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY)?(knockoutOn()?.5f:.35f):1.f;
}
float Game::rocketRiotJumpSpeed() const {
    return knockoutOn()?9.f:rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY)?8.f:7.f;
}
float Game::rocketRiotBounceImpulse(int id,int life,const Vec3& feet,bool grounded) {
    if(!rocketRiotEventActive(RIOT_EVENT_BOUNCY_WORLD)||!grounded||
       (state!=ST_PLAY&&!(state==ST_PAUSE&&net.active())))return 0;
    const auto* participant=pvpm.find(id);
    if(!participant||!participant->present||!participant->alive||participant->health<=0||participant->life!=life)return 0;
    if(id==pvpLocalId()&&(player.health<=0||player.rootT>0||player.mantleT>0))return 0;
    // A low roof suppresses the automatic hop instead of repeatedly hammering
    // the capsule into the ceiling. Crouch cannot bypass standing clearance.
    if(ceilingHeightAt(feet.x,feet.z,.36f,feet.y+.05f)<feet.y+2.15f)return 0;
    if(riotMovement.epoch!=pvpm.epoch||riotMovement.serial!=riotEvents.serial) {
        riotMovement=RiotMovementState();riotMovement.epoch=pvpm.epoch;riotMovement.serial=riotEvents.serial;
    }
    auto& lease=riotMovement.bounce[id];
    if(lease.life==life&&riotEvents.clock<lease.next)return 0;
    lease.life=life;lease.next=riotEvents.clock+.22f;
    while(riotMovement.bounce.size()>64)riotMovement.bounce.erase(riotMovement.bounce.begin());
    return knockoutOn()?10.5f:8.8f;
}
Vec3 Game::rocketRiotQuakeVelocity() const {
    if(!rocketRiotEventActive(RIOT_EVENT_EARTHQUAKE))return {};
    const float t=riotEvents.clock-riotEvents.beginsAt;
    const float envelope=smoothstepf(0,.45f,t)*smoothstepf(0,.45f,riotEvents.endsAt-riotEvents.clock);
    // Oscillating support motion is applied through a separate capsule sweep,
    // never accumulated into velocity. End/leave/death therefore leaves no
    // artificial slide or stored impulse behind.
    return Vec3(.48f*std::sin(t*5.2f)+.14f*std::sin(t*8.6f),0,
                .38f*std::sin(t*6.1f)+.12f*std::sin(t*10.2f))*envelope*(knockoutOn()?3.f:1.f);
}
float Game::rocketRiotQuakeRoll() const {
    if(player.health<=0||!player.onGround||(state!=ST_PLAY&&state!=ST_PAUSE))return 0;
    if(!rocketRiotEventActive(RIOT_EVENT_EARTHQUAKE))return 0;
    const float t=riotEvents.clock-riotEvents.beginsAt;
    const float envelope=smoothstepf(0,.45f,t)*smoothstepf(0,.45f,riotEvents.endsAt-riotEvents.clock);
    return (.012f*std::sin(t*12.f)+.005f*std::sin(t*21.f))*envelope*(knockoutOn()?3.f:1.f);
}
