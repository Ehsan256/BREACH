#include "game.h"
#include "evolution_decoy.h"
#include <cmath>
#include <cstdlib>
#include <string>

// Explicit capture fixtures only. All deployment, movement and shatter state
// comes from the production gadget/shot paths; normal sessions never enter.
void evolutionDecoyNativeProbe(Game& g,float) {
    const char* option=std::getenv("MW4_EVO_DECOY_PROBE");
    if(!option||!*option||!g.demo||g.shotPath.empty())return;
    static Game* owner=nullptr;static bool placed=false,launched=false,shot=false,reported=false;
    static Vec3 source,camera;static int subject=2;
    if(owner&&owner!=&g)return;owner=&g;const std::string scene=option;
    if(!placed&&g.frameNo>=2) {
        g.pvpStop();g.net.leave();g.gameMode=MODE_PRACTICE;g.demoStatic=true;g.hostilesEnabled=false;g.enemies.clear();g.clearGameplayInput();g.state=ST_PLAY;
        if(!g.pvpStart(PVP_EVOLUTION)){logLine("[evolution-decoy-probe] FAIL map does not support Evolution");return;}
        bool found=false;
        for(int z=int(g.bounds.minZ)+12;z<int(g.bounds.maxZ)-6&&!found;z+=3)for(int x=int(g.bounds.minX)+6;x<int(g.bounds.maxX)-8&&!found;x+=3) {
            Vec3 at(float(x),0,float(z));at.y=g.groundHeightAt(at.x,at.z,.4f,3,.5f);
            Vec3 eye=at+Vec3(3,1.6f,4);bool clear=true;
            for(int i=0;i<10;i++) {
                const Vec3 p=at+Vec3(0,0,-float(i));
                if(g.circleBlocked(p.x,p.z,at.y,.4f,1.9f,0)||std::fabs(g.groundHeightAt(p.x,p.z,.4f,at.y,.4f)-at.y)>.2f||
                   !g.lineOfSight(eye,p+Vec3(0,.12f,0))||!g.lineOfSight(eye,p+Vec3(0,1.4f,0)))clear=false;
            }
            if(clear&&g.lineOfSight(eye,at+Vec3(0,1,0))&&!g.circleBlocked(eye.x,eye.z,at.y,.4f,1.9f,0)){source=at;camera=eye-Vec3(0,1.6f,0);found=true;}
        }
        if(!found){logLine("[evolution-decoy-probe] FAIL no clear showcase corridor");return;}
        g.player.pos=camera;g.player.vel={};g.player.health=100;g.player.onGround=true;g.freecam=false;g.spawnShield=0;
        if(auto* p=g.pvpm.find(g.pvpLocalId()))p->pos=camera;
        auto& p=g.pvpm.addPlayer(subject,1,"ECHO RUNNER");p.life=1;p.pos=source;p.health=100;p.alive=true;
        g.evoDecoyUpdate(0);g.deployFade=0;placed=true;
        logLine("[evolution-decoy-probe] initialized scene=%s map=%d source=%.2f/%.2f/%.2f",option,g.mapIndex,source.x,source.y,source.z);
    }
    if(!placed)return;
    g.player.pos=camera;g.player.vel={};g.mouseDown[0]=g.mouseDown[1]=false;
    const int launchFrame=g.shotFrame-(scene=="launch"?8:scene=="held"?200:scene=="shatter"?70:50);
    if(scene=="held") {
        g.grenadeType=GT_DECOY;g.cooking=true;g.cookT=.2f;g.keys[g_set.key[ACT_GRENADE]]=true;
    } else if(!launched&&g.frameNo>=launchFrame) {
        launched=g.evoDecoyActivate(subject,1,1);
        logLine("[evolution-decoy-probe] scene=%s deployment frame=%d success=%d",option,g.frameNo,int(launched));
    }
    if(launched) {
        auto& d=g.evoDecoy.owners[subject];const Vec3 direction=d.visualPos+Vec3(0,1.05f,0)-g.cameraPos();
        g.player.yaw=std::atan2(-direction.x,-direction.z);g.player.pitch=std::atan2(direction.y,std::sqrt(direction.x*direction.x+direction.z*direction.z));
        if(scene=="shatter"&&!shot&&g.frameNo>=g.shotFrame-10) {
            g.evoDecoyShot(g.cameraPos(),normalize(d.pos+Vec3(0,1.05f,0)-g.cameraPos()),100,0,1);shot=true;
        }
    } else {
        const Vec3 direction=source+Vec3(0,1,0)-g.cameraPos();g.player.yaw=std::atan2(-direction.x,-direction.z);g.player.pitch=std::atan2(direction.y,std::sqrt(direction.x*direction.x+direction.z*direction.z));
    }
    if(!reported&&g.frameNo>=g.shotFrame-1) {
        reported=true;const auto& d=g.evoDecoy.owners[subject];
        const bool capture=scene=="held"?g.vm.handling.droneOn&&g.cooking&&g.grenadeType==GT_DECOY:
            scene=="shatter"?!d.active&&d.brokenBy>0:d.active&&d.serial>0;
        logLine("[evolution-decoy-probe] scene=%s capture=%d active=%d serial=%d brokenBy=%d age=%.3f pos=%.2f/%.2f/%.2f life=%d",option,int(capture),int(d.active),d.serial,d.brokenBy,g.pvpm.t-d.started,d.pos.x,d.pos.y,d.pos.z,d.life);
    }
}
