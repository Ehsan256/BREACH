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
        g.pvpm.find(1)->score=32;g.pvpm.find(2)->score=29;g.pvpm.find(3)->score=24;g.pvpm.timeLeft=154;
        for(int id:{1,2,3})g.pvpm.find(id)->objective=g.pvpm.find(id)->score;
        if(scene=="roof"){g.pvpm.riotZone=1;g.pvpm.riotEvent++;}
        g.rocketRiotLoadout();
        logLine("[riotnative] %s initialized real multiplayer actor rendering",requested);
    }
    if(!g.rocketRiotOn())return;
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
    if(g.frameNo==g.shotFrame-1) {
        int rockets=0;for(const auto& round:g.grenadesList)if(round.rocket)++rockets;
        const auto& launcher=g.weapons[RIOT_WEAPON];
        const bool good=g.rocketRiotOn()&&g.curWeapon==RIOT_WEAPON&&g.riotCover.items.size()==16&&
            (scene!="reload"||launcher.reloading)&&(scene!="fire"||(rockets==1&&launcher.mag==0));
        logLine("[riotnative] %s final mode=%d zone=%d score=%d weapon=%d cover=%u rockets=%d reload=%d",good?"PASS":"FAIL",g.pvpm.mode,g.pvpm.riotZone,g.pvpm.find(1)->score,g.curWeapon,(unsigned)g.riotCover.items.size(),rockets,launcher.reloading?1:0);
    }
    g.mouseDown[0]=g.mouseDown[1]=false;
}
