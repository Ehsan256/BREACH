#include "death_race.h"
#include "new_modes.h"
#include <algorithm>
#include <cmath>

// The simulation, track markings and pickup renderer all use this layout.
const std::array<DeathRacePickup,DEATH_RACE_PICKUPS>& deathRacePickups(){
    static std::array<DeathRacePickup,DEATH_RACE_PICKUPS> sets[circuit::circuitCount];
    static bool ready[circuit::circuitCount]={};
    const int id=circuit::active();auto& out=sets[id];
    if(!ready[id]){
        for(int i=0;i<DEATH_RACE_PICKUPS;++i){const auto road=deathRaceTrackAt(deathRaceTrackLength()*circuit::def().pickups[i]);
            out[i].pos=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*(i%2?2.7f:-2.7f);out[i].kind=i%3;}
        ready[id]=true;
    }
    return out;
}
int deathRaceSurface(const Vec3& pos){
    float side;const auto road=deathRaceProject(pos,&side);const float u=road.distance/deathRaceTrackLength();
    for(const auto& span:circuit::def().slippery)if(u>span.from&&u<span.to)return 1;
    for(const auto& span:circuit::def().drifted)if(u>span.from&&u<span.to&&std::fabs(side)>3.8f)return 2;
    return 0;
}
bool DeathRaceState::collect(int team,int index){
    if(phase!=DR_RACING||team<0||team>=carCount||index<0||index>=DEATH_RACE_PICKUPS||cars[team].pickupTimers[index]>0)return false;
    auto& c=cars[team];
    if(derby){   // arena nitro + repair pads, respawning on the pickup timer
        if(index>=newmodes::DERBY_NITRO_COUNT+newmodes::DERBY_REPAIR_COUNT||!c.driverAlive||c.health<=0||c.respawn>0||c.rollover>0)return false;
        if(index>=newmodes::DERBY_NITRO_COUNT){
            // Repair pad: heal 40% hull plus partial zones/tires. Per-car
            // timer like nitro, so one car cannot deny the pad to everyone.
            const Vec3 at=newmodes::derbyRepair(index-newmodes::DERBY_NITRO_COUNT);
            const Vec3 offset=c.pos-at;if(offset.x*offset.x+offset.z*offset.z>3.4f*3.4f)return false;
            if(c.health>=config.health)return false;
            c.health=std::min(config.health,c.health+newmodes::DERBY_REPAIR_HEAL);
            for(auto& health:c.zones)health=std::min(config.zoneHealth,health+newmodes::DERBY_REPAIR_HEAL*.5f);
            for(auto& health:c.tires)health=std::min(config.tireHealth,health+config.tireHealth*.5f);
            c.pickupTimers[index]=20;c.lastPickup=DR_REPAIR;++c.pickupEvent;++event;return true;
        }
        const Vec3 at=newmodes::derbyNitro(index);
        const Vec3 offset=c.pos-at;if(offset.x*offset.x+offset.z*offset.z>2.4f*2.4f)return false;
        if(c.nitro>=config.nitroCapacity)return false;
        c.nitro=std::min(config.nitroCapacity,c.nitro+config.pickupNitro);
        c.pickupTimers[index]=15;c.lastPickup=DR_NITRO;++c.pickupEvent;++event;return true;
    }
    const auto& item=deathRacePickups()[index];
    if(!c.driverAlive||c.health<=0||c.respawn>0||c.rollover>0||std::fabs(c.pos.y-item.pos.y)>1.8f)return false;
    const float radius=c.arcade.trackEvent==DR_MAGNET?10.f:2.4f;
    const Vec3 offset=c.pos-item.pos;if(offset.x*offset.x+offset.z*offset.z>radius*radius)return false;
    // Only consume this crew's copy, and only when it can help.
    if(item.kind==DR_NITRO){if(c.nitro>=config.nitroCapacity)return false;c.nitro=std::min(config.nitroCapacity,c.nitro+config.pickupNitro);}
    else if(item.kind==DR_REPAIR){
        const auto worst=std::min_element(c.tires.begin(),c.tires.end());const auto zone=std::min_element(c.zones.begin(),c.zones.end());
        if(c.health>=config.health&&*worst>=config.tireHealth&&*zone>=config.zoneHealth)return false;
        c.health=std::min(config.health,c.health+config.repairHealth);*worst=config.tireHealth;
        for(auto& health:c.zones)health=std::min(config.zoneHealth,health+config.repairHealth*.35f);
    }else{if(c.shield>0)return false;c.shield=config.shieldSeconds;}
    c.pickupTimers[index]=config.pickupSeconds;c.lastPickup=item.kind;++c.pickupEvent;++event;return true;
}
