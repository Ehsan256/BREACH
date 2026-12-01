#include "game.h"
#include "level_knockout.h"
#include <cstdlib>
#include <cmath>

// Opt-in deterministic fixtures use the production arena, renderer, ball
// simulation, goal detection and RPG effects. They are not human playtests.
void knockoutNativeProbe(Game& g,float dt) {
    const char* requested=std::getenv("MW4_KNOCKOUT_PROBE");if(!requested||!*requested||!g.demo)return;
    static Game* instance=nullptr;static int frame=0;static bool launchedGoal=false;
    if(instance!=&g){instance=&g;frame=0;launchedGoal=false;}++frame;
    const std::string scene=requested;int event=RIOT_EVENT_NONE;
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
        if(g.mapIndex!=knockoutMapId()){g.mapIndex=knockoutMapId();g.buildLevel();}
        if(!g.net.host(0,false,g.mapIndex,"KNOCKOUT_TEST")){logLine("[knockoutnative] FAIL private host bind");return;}
        g.net.setPassword("CAPTURE_"+std::to_string(GetTickCount64()));
        for(int id:{2,3}){NetPlayer p;p.id=id;p.name=id==2?"RED STRIKER":"BLUE WING";p.skin=id-1;p.team=id==2?1:0;p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
        if(!g.pvpStart(PVP_KNOCKOUT)){logLine("[knockoutnative] FAIL mode start");return;}
        for(int id:{1,2,3}){if(auto* p=g.pvpm.find(id)){p->team=id==2?1:0;if(!p->life)g.pvpm.spawnNow(id,{});}}
        g.demoStatic=true;g.hostilesEnabled=false;g.toSpawn=0;g.enemies.clear();g.deployFade=0;g.freecam=false;
        g.player.pos=scene=="stadium"?Vec3(24,8,23):scene=="ball-close"?Vec3(1.35f,0,3.3f):scene=="goal"?Vec3(13,0,23):scene=="scoreboard"?Vec3(3,2,16):Vec3(8,0,12);
        const Vec3 target=scene=="stadium"?Vec3(-4,1,-9):scene=="ball-close"?Vec3(0,.85f,0):scene=="goal"?Vec3(0,2,33):scene=="scoreboard"?Vec3(0,11.6f,42):Vec3(0,2,-12);
        const Vec3 delta=target-(g.player.pos+Vec3(0,1.7f,0));g.player.yaw=std::atan2(-delta.x,-delta.z);g.player.pitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));
        g.pvpm.timeLeft=154;g.pvpm.knockoutTick(0);g.knockoutUpdate(0);g.knockout.kickoff=0;
        g.rocketRiotLoadout();
        if(scene=="scoreboard") {
            // Display-only score fixture; actual scoring is separately
            // exercised by the goal scene and the native regression suite.
            g.pvpm.teamScore[0]=17;g.pvpm.teamScore[1]=12;
            g.knockout.teamScore[0]=17;g.knockout.teamScore[1]=12;g.knockout.goals[0]=2;g.knockout.goals[1]=1;
            g.knockout.goalSerial=3;g.knockout.resetSerial=4;
        }
        if(event) {
            auto& e=g.riotEvents;e.epoch=g.pvpm.epoch;e.enabled=true;e.waiting=false;
            e.serial=1;e.kind=event;e.warningAt=12;e.beginsAt=15;e.endsAt=33;e.nextAt=39;
            e.clock=scene=="blackout-day"?0:scene=="event-warning"?12.4f:scene=="blackout-recovered"?32.f:18.f;
            e.rain.clear();e.nextRainAt=e.clock+.2f;
        }
        logLine("[knockoutnative] %s initialized production stadium and ball renderer",requested);
    }
    if(!g.knockoutOn())return;
    for(int id:{1,2,3}) {
        const Vec3 at=id==1?g.player.pos:id==2?Vec3(-4,0,-8):Vec3(8,0,-3);
        if(auto* p=g.pvpm.find(id)){p->pos=at;p->protectUntil=0;}
        if(auto* p=g.net.findById(id)){
            // Capture actors have no socket that can send heartbeats. Their
            // injected poses count as fixture traffic on the same wall clock
            // as Net::update, even if shader work makes this scene slow.
            if(id!=1){p->lastHeard=netSnapshotAge(0);p->disconnected=false;}
            p->x=p->rx=at.x;p->y=p->ry=at.y;p->z=p->rz=at.z;p->yaw=p->rYaw=0;p->weapon=RIOT_WEAPON;p->pvpLife=p->ownerLife=g.pvpm.find(id)->life;p->health=g.pvpm.find(id)->health;p->alive=g.pvpm.find(id)->alive;
        }
    }
    if(scene=="goal"&&!launchedGoal&&g.frameNo>=g.shotFrame-50&&!g.knockoutWaiting()) {
        g.knockout.pos=g.knockout.renderPos={0,KNOCKOUT_BALL_RADIUS,31};g.knockout.vel={0,0,12};g.knockout.lastTouch=1;g.knockout.lastTouchTeam=0;g.knockout.touchAge=0;launchedGoal=true;
    }
    if(scene.rfind("blackout-",0)==0){g.player.shake=0;g.player.camRoll=0;g.vmKick=g.vmFlash=0;}
    if(scene=="blackout-blast"&&g.frameNo==g.shotFrame+3){g.rpgBlastFx({2,0,6},4.5f,{0,-1,0},false);g.player.shake=0;}
    if(g.frameNo==g.shotFrame-1) {
        const auto& b=g.knockout;const bool bounded=b.pos.x*b.pos.x+b.pos.z*b.pos.z<=KNOCKOUT_ARENA_RADIUS*KNOCKOUT_ARENA_RADIUS&&b.pos.y>=KNOCKOUT_BALL_RADIUS-.01f&&b.pos.y<=KNOCKOUT_BALL_CEILING;
        const bool goal=scene!="goal"||(b.goals[0]==1&&b.goals[1]==0&&g.pvpm.teamScore[0]==5&&b.goalPulse>0);
        const int blue=g.pvpm.knockoutParticipants(0),red=g.pvpm.knockoutParticipants(1);
        const bool activeTeams=blue>0&&red>0&&!b.waiting&&!g.pvpm.riotWaiting;
        const bool good=g.knockoutOn()&&g.curWeapon==RIOT_WEAPON&&bounded&&goal&&activeTeams;
        logLine("[knockoutnative] %s final mode=%d map=%d weapon=%d goals=%d:%d score=%d:%d ball=%.2f,%.2f,%.2f event=%d phase=%d blackout=%.4f teams=%d:%d waiting=%d",good?"PASS":"FAIL",g.pvpm.mode,g.mapIndex,g.curWeapon,b.goals[0],b.goals[1],g.pvpm.teamScore[0],g.pvpm.teamScore[1],b.pos.x,b.pos.y,b.pos.z,g.riotEvents.kind,g.riotEvents.phase(),g.rocketRiotBlackoutBlend(),blue,red,b.waiting?1:0);
    }
    if(g.frameNo==g.shotFrame+5&&scene.rfind("blackout-",0)==0) {
        const float blend=g.rocketRiotBlackoutBlend();const bool dark=scene=="blackout-dark"||scene=="blackout-blast";
        logLine("[knockoutnative] %s blackout fixture scene=%s blend=%.5f uploadedLights=%d worldLights=%d quality=%d",(dark?blend>.99f:blend<.01f)?"PASS":"FAIL",requested,blend,g.sceneFrame.pc,g.pointCount,g.gfxQuality);
        if(scene=="blackout-blast")logLine("[knockoutnative] %s explosion has real world point lighting",g.sceneFrame.pc>0?"PASS":"FAIL");
    }
    g.mouseDown[0]=g.mouseDown[1]=false;
    (void)dt;
}
