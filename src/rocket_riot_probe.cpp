#include "game.h"
#include "level_rocket_riot.h"
#include <cstdlib>
#include <cmath>

// Explicit deterministic scenes exercise the normal renderer and gameplay
// systems on a private capture desktop. They are not human playtests.
void rocketRiotNativeProbe(Game& g,float dt) {
    const char* requested=std::getenv("MW4_RIOT_PROBE");if(!requested||!*requested||!g.demo)return;
    static Game* instance=nullptr;static int frame=0;if(instance!=&g){instance=&g;frame=0;}++frame;
    const std::string scene=requested;
    int event=RIOT_EVENT_NONE;
    if(scene.rfind("blackout-",0)==0||scene=="event-warning")event=RIOT_EVENT_BLACKOUT;
    if(scene=="event-gravity")event=RIOT_EVENT_LOW_GRAVITY;
    if(scene=="event-speed")event=RIOT_EVENT_SPEED_DEMON;
    if(scene=="event-quake")event=RIOT_EVENT_EARTHQUAKE;
    if(scene=="event-reverse")event=RIOT_EVENT_REVERSE_CONTROLS;
    if(scene=="event-bouncy")event=RIOT_EVENT_BOUNCY_WORLD;
    if(scene=="event-double")event=RIOT_EVENT_DOUBLE_EXPLOSIONS;
    if(scene=="event-rain")event=RIOT_EVENT_ROCKET_RAIN;
    if(scene=="event-slow")event=RIOT_EVENT_SLOW_MOTION;
    if(scene=="event-instant")event=RIOT_EVENT_INSTANT_RELOAD;
    if(frame==1) {
        if(g.mapIndex!=rocketRiotMapId()){g.mapIndex=rocketRiotMapId();g.buildLevel();}
        if(!g.net.host(0,false,g.mapIndex,"RIOT_TEST")){logLine("[riotnative] FAIL private host bind");return;}
        g.net.setPassword("CAPTURE_"+std::to_string(GetTickCount64()));
        for(int id:{2,3}){NetPlayer p;p.id=id;p.name=id==2?"BREAKER":"RIVAL";p.skin=id-1;p.team=0;g.net.players().push_back(p);}
        if(!g.pvpStart(PVP_ROCKET_RIOT)){logLine("[riotnative] FAIL mode start");return;}
        for(int id:{2,3})g.pvpm.spawnNow(id,{});
        g.demoStatic=true;g.hostilesEnabled=false;g.toSpawn=0;g.enemies.clear();g.deployFade=0;g.freecam=false;
        g.player.pos=scene=="roof"?Vec3(-20,3.5f,7):scene=="scoring"?Vec3(0,0,1):Vec3(8,0,11);
        const Vec3 target=scene=="roof"?Vec3(2,1,-6):scene=="fire"?Vec3(0,5,0):Vec3(0,1,0),delta=target-(g.player.pos+Vec3(0,1.7f,0));
        g.player.yaw=std::atan2(-delta.x,-delta.z);g.player.pitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));
        g.pvpm.find(1)->kills=g.pvpm.find(1)->score=12;
        g.pvpm.find(2)->kills=g.pvpm.find(2)->score=11;
        g.pvpm.find(3)->kills=g.pvpm.find(3)->score=8;g.pvpm.timeLeft=154;
        if(scene=="contested") {for(auto& p:g.pvpm.pl)p.kills=p.score=12;g.pvpm.timeLeft=0;g.pvpm.riotOvertime=true;}
        g.rocketRiotLoadout();
        if(event) {
            // Freeze the selected fixture's schedule origin, then let the
            // production event clock advance, fade and expire normally.
            auto& e=g.riotEvents;e.epoch=g.pvpm.epoch;e.enabled=true;e.waiting=false;
            e.serial=1;e.kind=event;e.warningAt=12;e.beginsAt=15;e.endsAt=33;e.nextAt=39;
            e.clock=scene=="blackout-day"?0:scene=="event-warning"?12.4f:scene=="blackout-recovered"?32.f:18.f;
            e.rain.clear();e.nextRainAt=e.clock+.2f;
        }
        logLine("[riotnative] %s initialized real multiplayer actor rendering",requested);
    }
    if(!g.rocketRiotOn())return;
    if(scene.rfind("blackout-",0)==0) {
        // The four comparison images use exactly the same camera. Camera
        // impulses and UI hit tint would obscure surface-lighting evidence.
        g.player.shake=0;g.player.camRoll=0;g.vmKick=g.vmFlash=0;
    }
    for(int id:{1,2,3}) {
        Vec3 at=id==1?g.player.pos:id==2?Vec3(-2,0,-1):Vec3(6,0,-7);
        if(scene=="scoring")at=id==1?g.player.pos:Vec3(id==2?-12:12,0,-10);
        if(scene=="contested")at=id==1?g.player.pos:id==2?Vec3(-2,0,-1):Vec3(2,0,1);
        if(auto* p=g.pvpm.find(id)){p->pos=at;p->protectUntil=0;}
        if(auto* p=g.net.findById(id)) {p->x=p->rx=at.x;p->y=p->ry=at.y;p->z=p->rz=at.z;p->yaw=p->rYaw=0;p->weapon=RIOT_WEAPON;p->pvpLife=p->ownerLife=g.pvpm.find(id)->life;p->health=g.pvpm.find(id)->health;p->alive=g.pvpm.find(id)->alive;}
    }
    if(frame==70&&scene=="breach") {
        const auto& cover=rocketRiotCoverLayout();
        if(!cover.empty()) {
            const Vec3 at=cover[0].center+Vec3(0,0,cover[0].size.z*.5f+.12f);
            g.riotCoverBlast(at,RIOT_BLAST_RADIUS,RIOT_ENEMY_DAMAGE,1);g.explodeFx(at,RIOT_BLAST_RADIUS);
            g.player.pos=at+Vec3(7,0,9);g.player.pos.y=0;
            const Vec3 delta=at-g.cameraPos();g.player.yaw=std::atan2(-delta.x,-delta.z);g.player.pitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));
            logLine("[riotnative] %s breach removes collider",g.riotCover.items[0].stage==2?"PASS":"FAIL");
        }
    }
    if(scene=="scoreboard")g.keys[VK_TAB]=true;
    // Capture the real reload near its midpoint, including when --frames changes.
    const int reloadLead=std::max(1,(int)std::lround(RIOT_RELOAD_TIME*.5f/std::max(dt,.001f)));
    if(scene=="reload"&&g.frameNo==g.shotFrame-reloadLead) {g.weapons[RIOT_WEAPON].mag=0;g.startReload();}
    if(scene=="fire"&&g.frameNo==g.shotFrame-8)g.tryFire();
    if(scene=="blackout-blast"&&g.frameNo==g.shotFrame+3) {
        g.rpgBlastFx({2,0,5},RIOT_BLAST_RADIUS,{0,-1,0},false);
        g.player.shake=0;
    }
    if(g.frameNo==g.shotFrame-1) {
        int rockets=0;for(const auto& round:g.grenadesList)if(round.rocket)++rockets;
        const auto& launcher=g.weapons[RIOT_WEAPON];
        const bool good=g.rocketRiotOn()&&g.curWeapon==RIOT_WEAPON&&g.riotCover.items.size()==16&&
            (scene!="reload"||launcher.reloading)&&(scene!="fire"||(rockets==1&&launcher.mag==0));
        logLine("[riotnative] %s final mode=%d kills=%d weapon=%d cover=%u rockets=%d reload=%d event=%d phase=%d blackout=%.4f",good?"PASS":"FAIL",g.pvpm.mode,g.pvpm.find(1)->kills,g.curWeapon,(unsigned)g.riotCover.items.size(),rockets,launcher.reloading?1:0,g.riotEvents.kind,g.riotEvents.phase(),g.rocketRiotBlackoutBlend());
    }
    if(g.frameNo==g.shotFrame+5&&scene.rfind("blackout-",0)==0) {
        const float blend=g.rocketRiotBlackoutBlend();
        const bool shouldBeDark=scene=="blackout-dark"||scene=="blackout-blast";
        const bool valid=shouldBeDark?blend>.99f:blend<.01f;
        logLine("[riotnative] %s blackout fixture scene=%s blend=%.5f uploadedLights=%d worldLights=%d quality=%d",valid?"PASS":"FAIL",requested,blend,g.sceneFrame.pc,g.pointCount,g.gfxQuality);
        if(scene=="blackout-blast")logLine("[riotnative] %s explosion has real world point lighting",g.sceneFrame.pc>0?"PASS":"FAIL");
    }
    g.mouseDown[0]=g.mouseDown[1]=false;
}
