#include "game.h"
#include "gfx_perf.h"
#include <cstdlib>
#include <cmath>

void deathRaceNativeProbe(Game& g,float){
    const char* requested=std::getenv("MW4_DEATH_RACE_PROBE");
    const bool benchmark=benchActive();
    if(!requested||!g.demo||(!benchmark&&g.shotPath.empty())||g.mapIndex!=deathRaceMapId()||g.frameNo<2)return;
    static bool initialized=false;static std::string mode;
    if(!initialized){
        initialized=true;mode=requested;g.demoStatic=true;g.clearGameplayInput();g.hostilesEnabled=false;g.pvpBotCount=0;g.enemies.clear();
        g.net.setPreferredTeam(0);if(!benchmark&&!g.net.host(25993,false,g.mapIndex,"RACE REVIEW"))return;
        if(benchmark)g.net.players().clear();
        for(int i=2;i<=4;i++){NetPlayer p;p.id=i;p.team=i==4?0:1;p.name=i==2?"RED DRIVER":i==3?"RED GUNNER":"BLUE GUNNER";p.alive=true;p.health=100;p.skin=i%4;p.weapon=W_AK;p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
        if(!g.pvpStart(PVP_DEATH_RACE)){logLine("[death-race-probe] FAIL start");return;}
        if(benchmark)for(const auto& p:g.net.players()){g.pvpm.addPlayer(p.id,p.team,p.name);g.pvpm.spawnNow(p.id,{});}
        g.state=ST_PLAY;g.player.health=100;g.deployFade=0;g.deathRaceUpdate(0);g.race.phase=DR_RACING;g.raceRt.visual=g.race.cars;g.raceRt.ready=true;
        g.hfx=HudFx();g.dmgInds.clear();g.bannerTimer=0;g.waveClear=false;
        logLine("[death-race-probe] mode=%s capture=%d benchmark=%d transport=%s",requested,!benchmark,benchmark,benchmark?"none":"local render fixture");
    }
    for(auto& p:g.net.players())p.lastHeard=netSnapshotAge(0);
    g.race.phase=DR_RACING;
    const bool cockpit=mode.rfind("cockpit",0)==0||mode=="pedals";
    const bool dynamic=mode=="boost"||mode=="drift"||mode=="brake"||mode=="jump";
    const int team=mode=="red"||dynamic?1:0;auto& c=g.race.cars[team];
    if(dynamic||mode=="ice"||mode=="pickups"){
        const float distance=mode=="ice"?deathRaceTrackLength()*.25f:mode=="pickups"?deathRaceTrackLength()*.09f-9:300;
        const auto road=deathRaceTrackAt(distance);c.pos=road.pos;c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);c.speed=dynamic?30.f:0;c.vel=road.tangent*c.speed;c.nitro=75;
        if(mode=="drift"){c.yaw+=.25f;c.slip=-.25f;c.drifting=true;}
        if(mode=="jump"){c.pos.y+=2.2f;c.vel.y=-1;c.grounded=false;}
        if(dynamic){auto& lease=g.raceRt.leases[c.driver];lease.input={};lease.input.throttle=1;lease.input.nitro=mode=="boost";lease.input.brake=mode=="drift"||mode=="brake";lease.input.steer=mode=="drift"?.4f:0;lease.life=g.airLife(c.driver);lease.revision=c.revision;lease.until=g.raceRt.age+.5f;}
    }
    if(mode=="damage"){c.health=g.race.config.health*.2f;c.tires[0]=c.tires[2]=0;c.zones[0]=c.zones[2]=0;c.zones[1]=50;}
    if(mode=="rollover"){c.rollover=g.race.config.rollRecovery*.5f;c.roll=PI;c.speed=0;c.vel={};}
    if(cockpit){c.speed=mode=="cockpit-brake"?8:24;c.acceleratorPedal=mode=="cockpit-brake"?0:1;c.brakePedal=mode=="cockpit-brake"?1:0;c.steer=mode=="cockpit-brake"?-.65f:.65f;c.nitro=65;c.braking=mode=="cockpit-brake";}
    g.raceRt.visual=g.race.cars;
    g.freecam=mode!="driver"&&mode!="gunner"&&mode!="window"&&!cockpit;
    if(g.freecam){
        const Mat4 transform=Mat4::translation(c.pos)*Mat4::rotationY(c.yaw);
        Vec3 offset=mode=="overview"?Vec3(0,85,-95):mode=="rear"||mode=="boost"||mode=="brake"?Vec3(7,4,9):mode=="ice"?Vec3(-8,11,-12):Vec3(-7,4,-8);
        const Vec3 focus=mode=="pickups"?deathRacePickups()[0].pos:mode=="rollover"?c.pos+Vec3(0,2,0):c.pos+Vec3(0,1,0);
        g.freecamPos=mode=="pickups"?focus+Vec3(4,3,5):transform.transformPoint(offset);Vec3 look=normalize(focus-g.freecamPos);
        g.freecamYaw=std::atan2(-look.x,-look.z);g.freecamPitch=std::asin(look.y);
    }else{
        if(mode=="gunner"&&g.race.roleOf(g.pvpLocalId())!=DR_GUNNER){g.race.swap(g.pvpLocalId());g.race.cars[0].swap=0;g.raceRt.visual=g.race.cars;}
        g.player.yaw=c.yaw+(mode=="window"?PI:0);g.player.pitch=mode=="pedals"?-1.15f:cockpit?-.60f:-.05f;g.deathRaceAnchor();
    }
}
