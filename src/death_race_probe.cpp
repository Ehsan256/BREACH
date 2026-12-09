#include "game.h"
#include <cstdlib>
#include <cmath>

void deathRaceNativeProbe(Game& g,float){
    const char* requested=std::getenv("MW4_DEATH_RACE_PROBE");
    if(!requested||!g.demo||g.shotPath.empty()||g.mapIndex!=deathRaceMapId()||g.frameNo<2)return;
    static bool initialized=false;static std::string mode;
    if(!initialized){
        initialized=true;mode=requested;g.demoStatic=true;g.clearGameplayInput();g.hostilesEnabled=false;g.pvpBotCount=0;g.enemies.clear();
        g.net.setPreferredTeam(0);if(!g.net.host(25993,false,g.mapIndex,"RACE REVIEW"))return;
        for(int i=2;i<=4;i++){NetPlayer p;p.id=i;p.team=i==4?0:1;p.name=i==2?"RED DRIVER":i==3?"RED GUNNER":"BLUE GUNNER";p.alive=true;p.health=100;p.skin=i%4;p.weapon=W_AK;p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
        if(!g.pvpStart(PVP_DEATH_RACE)){logLine("[death-race-probe] FAIL start");return;}
        g.state=ST_PLAY;g.player.health=100;g.deployFade=0;g.deathRaceUpdate(0);g.race.phase=DR_RACING;g.raceRt.visual=g.race.cars;g.raceRt.ready=true;
        g.hfx=HudFx();g.dmgInds.clear();g.bannerTimer=0;g.waveClear=false;
        logLine("[death-race-probe] mode=%s capture=1",requested);
    }
    for(auto& p:g.net.players())p.lastHeard=netSnapshotAge(0);
    g.race.phase=DR_RACING;g.raceRt.visual=g.race.cars;
    const int team=mode=="red"?1:0;const auto& c=g.race.cars[team];
    g.freecam=mode!="driver"&&mode!="gunner";
    if(g.freecam){
        const Mat4 transform=Mat4::translation(c.pos)*Mat4::rotationY(c.yaw);
        Vec3 offset=mode=="overview"?Vec3(0,85,-95):mode=="rear"?Vec3(7,5,9):Vec3(-7,4,-8);
        g.freecamPos=transform.transformPoint(offset);Vec3 look=normalize(c.pos+Vec3(0,1,0)-g.freecamPos);g.freecamYaw=std::atan2(-look.x,-look.z);g.freecamPitch=std::asin(look.y);
    }else{
        if(mode=="gunner"&&g.race.roleOf(g.pvpLocalId())!=DR_GUNNER){g.race.swap(g.pvpLocalId());g.race.cars[0].swap=0;g.raceRt.visual=g.race.cars;}
        g.player.yaw=c.yaw;g.player.pitch=-.05f;g.deathRaceAnchor();
    }
}
