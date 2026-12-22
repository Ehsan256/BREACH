#include "game.h"
#include "gfx_perf.h"
#include "death_race_rush.h"
#include "death_race_hazards.h"
#include <cstdlib>
#include <cmath>

void deathRaceNativeProbe(Game& g,float){
    const char* requested=std::getenv("MW4_DEATH_RACE_PROBE");
    const bool benchmark=benchActive();
    if(!requested||!g.demo||(!benchmark&&g.shotPath.empty())||!isDeathRaceMap(g.mapIndex)||g.frameNo<2)return;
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
    const int branch=mode=="ice-lake"?0:mode=="timber"?1:mode=="ridge"?2:mode=="rooftop"?3:mode=="subway"?4:-1;
    const bool spectacle=mode=="grapple"||mode=="oil"||mode=="revenge"||mode=="potato"||mode=="madness";
    const bool rail=mode=="freight";
    if(branch>=0||spectacle||rail){
        const float d=branch>=0?circuit::routes()[branch].begin+(branch==1?46:branch==3?143:92):
            rail?circuit::train(0,0).rail.distance-22:520;
        g.race.time=rail?9.96f:mode=="madness"?68:12;g.race.potato.next=500;
        for(int j=0;j<2;++j){
            auto& subject=g.race.cars[j];
            const float at=d+j*(spectacle?17:160);
            const auto road=!j&&branch>=0?circuit::branch(branch,at):deathRaceTrackAt(at);
            subject.pos=road.pos;subject.yaw=std::atan2(-road.tangent.x,-road.tangent.z);
            subject.passed=int(at*DEATH_RACE_GATES/deathRaceTrackLength());
            subject.rush.route=j?-1:branch;subject.rush.planks=0;
            subject.speed=rail?0:28;subject.vel=road.tangent*subject.speed;
            if(mode=="madness"){subject.passed+=DEATH_RACE_GATES;subject.rush.finalLap=true;}
        }
        if(mode=="potato"){g.race.potato.carrier=0;g.race.potato.fuse=2.56f;}
        if(mode=="madness"){g.race.finalAt=66;g.raceRt.finalBanner=1.85f;}
        if(mode=="grapple"){c.rush.hook=2;c.rush.hookCooldown=23;}
        if(mode=="oil"){c.rush.skid=1.18f;g.race.cars[1].rush.slicks[0]={deathRaceTrackAt(d+7).pos,8};}
        if(mode=="revenge"){c.rush.revenge=7;g.raceRt.revengeBanner=1.3f;}
    }
    if(cockpit){c.speed=mode=="cockpit-brake"?8:24;c.acceleratorPedal=mode=="cockpit-brake"?0:1;c.brakePedal=mode=="cockpit-brake"?1:0;c.steer=mode=="cockpit-brake"?-.65f:.65f;c.nitro=65;c.braking=mode=="cockpit-brake";}
    // Sunscorch scenes: behind the wheel on the road, in the storm, under a trap, finish card.
    const bool canyon=mode=="canyon"||mode=="storm"||mode=="trap"||mode=="stats";
    if(canyon){
        const float d=mode=="trap"?hazard::zone(0).distance-30:mode=="storm"?520.f:130.f;
        for(int j=0;j<2;++j){auto& subject=g.race.cars[j];const auto road=deathRaceTrackAt(d+j*13);
            subject.pos=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*(j?2.6f:-2.6f);subject.yaw=std::atan2(-road.tangent.x,-road.tangent.z);subject.speed=0;subject.vel={};subject.passed=int(d*DEATH_RACE_GATES/deathRaceTrackLength());}
        g.race.time=30;
        if(mode=="storm"){const float len=deathRaceTrackLength();g.race.time=std::fmod(d+90-len*.5f+len,len)/hazard::stormSpeed;g.raceRt.storm=1;}
        if(mode=="trap"){g.race.trapAt[0]=g.race.time-1.4f;}
        if(mode=="stats"){g.race.phase=DR_FINISHED;g.race.winner=0;g.race.cars[0].stats={39.5f,1284,96.4f,0,57,3};g.race.cars[1].stats={37.1f,902,101.2f,0,41,2};}
    }
    g.raceRt.visual=g.race.cars;
    g.freecam=!canyon&&mode!="driver"&&mode!="gunner"&&mode!="window"&&!cockpit&&!arcade&&!rail&&branch!=1&&branch!=4&&mode!="madness";
    if(g.freecam){
        const Mat4 transform=Mat4::translation(c.pos)*Mat4::rotationY(c.yaw);
        Vec3 offset=mode=="overview"?Vec3(0,85,-95):mode=="rear"||mode=="boost"||mode=="brake"?Vec3(7,4,9):mode=="ice"?Vec3(-8,11,-12):Vec3(-7,4,-8);
        if(mode=="rollover")offset={-5.6f,1.95f,.5f};
        if(spectacle||branch>=0)offset={-4,5,7};
        if(mode=="grapple"||mode=="oil")offset={-6,5,6};
        const auto forward=transform.transformDir({0,0,-1});
        const Vec3 focus=mode=="pickups"?deathRacePickups()[0].pos:c.pos+Vec3(0,1,0)+forward*(spectacle||branch>=0?4.f:0.f);
        g.freecamPos=mode=="pickups"?focus+Vec3(4,3,5):transform.transformPoint(offset);Vec3 look=normalize(focus-g.freecamPos);
        g.freecamYaw=std::atan2(-look.x,-look.z);g.freecamPitch=std::asin(look.y);
    }else{
        if(mode=="gunner"&&g.race.roleOf(g.pvpLocalId())!=DR_GUNNER){g.race.swap(g.pvpLocalId());g.race.cars[0].swap=0;g.raceRt.visual=g.race.cars;}
        g.player.yaw=c.yaw+(mode=="window"?PI:0);g.player.pitch=mode=="pedals"?-1.15f:cockpit?-.60f:-.05f;g.deathRaceAnchor();
    }
}
