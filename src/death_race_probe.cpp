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
    const bool arcade=mode=="fork"||mode=="ring"||mode=="pursuit"||mode=="pulse"||mode=="launch";
    const bool dynamic=mode=="boost"||mode=="drift"||mode=="brake"||mode=="jump";
    const int team=mode=="red"||mode=="rollover"||dynamic?1:0;auto& c=g.race.cars[team];
    if(dynamic||mode=="ice"||mode=="pickups"){
        const float distance=mode=="ice"?deathRaceTrackLength()*.25f:mode=="pickups"?deathRaceTrackLength()*.09f-9:300;
        const auto road=deathRaceTrackAt(distance);c.pos=road.pos;c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);c.speed=dynamic?30.f:0;c.vel=road.tangent*c.speed;c.nitro=75;
        if(mode=="drift"){c.yaw+=.25f;c.slip=-.25f;c.drifting=true;}
        if(mode=="jump"){c.pos.y+=2.2f;c.vel.y=-1;c.grounded=false;}
        if(dynamic){auto& lease=g.raceRt.leases[c.driver];lease.input={};lease.input.throttle=1;lease.input.nitro=mode=="boost";lease.input.brake=mode=="drift"||mode=="brake";lease.input.steer=mode=="drift"?.4f:0;lease.life=g.airLife(c.driver);lease.revision=c.revision;lease.until=g.raceRt.age+.5f;}
    }
    if(mode=="damage"){c.health=g.race.config.health*.2f;c.tires[0]=c.tires[2]=0;c.zones[0]=c.zones[2]=0;c.zones[1]=50;}
    if(mode=="rollover"){
        // Show both remote occupants near the maximum lean, including a
        // late on-foot tumble flag from before they were assigned a seat.
        const auto road=deathRaceTrackAt(300);
        c.pos=road.pos;c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);
        c.rollover=g.race.config.rollRecovery*.70f;c.rollDirection=-1;c.roll=-.36f;c.speed=0;c.vel={};
        for(auto& p:g.net.players())if(p.id==c.driver||p.id==c.gunner){
            p.presentation.flags|=WP_LAUNCHED;
            p.yaw=p.rYaw=c.yaw+(p.id==c.driver?.4f:2.35f);
        }
    }
    if(arcade){
        const float distance=mode=="ring"?deathRaceHoop(0).distance-23:
            mode=="fork"?2*deathRaceTrackLength()/DEATH_RACE_GATES-27:mode=="launch"?2:590;
        for(int i=0;i<2;++i){
            auto& car=g.race.cars[i];
            const auto road=deathRaceTrackAt(distance+i*(mode=="launch"?0.f:22.f));
            const float lane=mode=="launch"?(i?2.6f:-2.6f):mode=="ring"?i*3.f:mode=="fork"?i*3.5f-1.6f:0.f;
            car.pos=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*lane;
            car.yaw=std::atan2(-road.tangent.x,-road.tangent.z);
            car.passed=int(road.distance*DEATH_RACE_GATES/deathRaceTrackLength());
            car.speed=mode=="launch"?0:29;car.vel=road.tangent*car.speed;
        }
        g.race.time=mode=="launch"?0:20;
        c.arcade.trackEvent=deathRaceWindow(g.race.epoch,g.race.time).active;
        c.arcade.pursuit=mode=="launch"?0:.34f;
        if(mode=="pursuit")c.arcade.draft=.64f;
        if(mode=="pulse"){c.arcade.warning=.89f;g.race.cars[1].arcade.pulseCooldown=17.6f;}
        if(mode=="launch"){g.race.phase=DR_COUNTDOWN;g.race.countdown=.42f;}
    }
    if(cockpit){c.speed=mode=="cockpit-brake"?8:24;c.acceleratorPedal=mode=="cockpit-brake"?0:1;c.brakePedal=mode=="cockpit-brake"?1:0;c.steer=mode=="cockpit-brake"?-.65f:.65f;c.nitro=65;c.braking=mode=="cockpit-brake";}
    g.raceRt.visual=g.race.cars;
    g.freecam=mode!="driver"&&mode!="gunner"&&mode!="window"&&!cockpit&&!arcade;
    if(g.freecam){
        const Mat4 transform=Mat4::translation(c.pos)*Mat4::rotationY(c.yaw);
        Vec3 offset=mode=="overview"?Vec3(0,85,-95):mode=="rear"||mode=="boost"||mode=="brake"?Vec3(7,4,9):mode=="ice"?Vec3(-8,11,-12):Vec3(-7,4,-8);
        if(mode=="rollover")offset={-5.6f,1.95f,.5f};
        const Vec3 focus=mode=="pickups"?deathRacePickups()[0].pos:c.pos+Vec3(0,1,0);
        g.freecamPos=mode=="pickups"?focus+Vec3(4,3,5):transform.transformPoint(offset);Vec3 look=normalize(focus-g.freecamPos);
        g.freecamYaw=std::atan2(-look.x,-look.z);g.freecamPitch=std::asin(look.y);
    }else{
        if(mode=="gunner"&&g.race.roleOf(g.pvpLocalId())!=DR_GUNNER){g.race.swap(g.pvpLocalId());g.race.cars[0].swap=0;g.raceRt.visual=g.race.cars;}
        g.player.yaw=c.yaw+(mode=="window"?PI:0);g.player.pitch=mode=="pedals"?-1.15f:cockpit?-.60f:-.05f;g.deathRaceAnchor();
    }
}
