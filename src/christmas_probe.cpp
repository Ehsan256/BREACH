#include "game.h"
#include "level_christmas.h"
#include "level_kit.h"
#include <cstdlib>
#include <cmath>

// Explicit visual fixtures. Gameplay claims come from the state/game/network
// tests; these views inspect the production renderer, meshes and snow-hit FX.
void christmasNativeProbe(Game& g,float dt){
    const char* selected=std::getenv("MW4_CHRISTMAS_PROBE");if(!selected||!*selected||!g.demo)return;
    static Game* active=nullptr;static int frame=0;static bool launched=false;
    if(active!=&g){active=&g;frame=0;launched=false;}++frame;
    const std::string scene=selected;
    const bool fps=scene=="santa-fps"||scene=="blur-clear"||scene=="blur-hit";
    const int santa=fps?1:2;
    if(frame==1){
        if(g.mapIndex!=christmasMapId()){g.mapIndex=christmasMapId();g.buildLevel();}
        if(!g.net.host(0,false,g.mapIndex,"CHRISTMAS_CAPTURE")){logLine("[christmasnative] FAIL private host bind");return;}
        g.net.setPassword("CAPTURE_"+std::to_string(GetTickCount64()));
        for(int id:{2,3}){NetPlayer p;p.id=id;p.name=id==santa?"SANTA":"GINGER SNAP";p.team=id==santa?1:0;p.skin=id-1;p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
        if(!g.pvpStart(PVP_CHRISTMAS)){logLine("[christmasnative] FAIL mode start");return;}
        g.christmas.reset(g.pvpm.epoch,12345);g.christmas.start({1,2,3});
        g.christmas.santaId=santa;g.christmas.order={santa,santa==1?2:1,3};g.christmas.nextTurn=1;
        g.christmas.phase=CHRISTMAS_ACTIVE;g.christmas.phaseLeft=248;g.christmas.paused=false;
        for(auto& p:g.christmas.players){p.served=p.id==santa;p.status=CHRISTMAS_ALIVE;p.life=std::max(1,p.life);}
        g.christmasReconcile();g.demoStatic=true;g.hostilesEnabled=false;g.toSpawn=0;g.enemies.clear();g.botRoster.clear();g.pvpBotCount=0;
        g.deployFade=0;g.spawnShield=0;g.state=ST_PLAY;g.freecam=!fps;
        g.curWeapon=0;g.weapons[0].mag=WEAPONS[0].magSize;g.weapons[0].reserve=WEAPONS[0].maxReserve;
        g.christmasRt.announcement=0;g.christmasRt.throwAnim=0;
        logLine("[christmasnative] initialized scene=%s using original valley and real character renderers",selected);
    }
    if(!g.christmasOn())return;
    Vec3 eye(125,88,-355),look(-8,3,-155),sleigh(0,31,-380),cookie(0,0,-418),other(-3,0,-416);
    if(scene=="departure"){eye={8,2.2f,-403};look={-1,3,-422};}
    if(scene=="shelter"){eye={55,2.6f,-175};look={35,3,-143};cookie={35,0,-145};other={31,0,-158};sleigh={17,32,-164};}
    if(scene=="house-exterior"){eye={0,4.2f,382};look={0,6,425};cookie={1,0,405};other={-3,0,408};sleigh={20,34,390};}
    if(scene=="house-interior"){eye={1.5f,2.1f,417};look={0,2.1f,433.5f};cookie={4,0,420};other={-3,0,405};sleigh={20,34,390};}
    if(scene=="cookie-front"){eye={0,1.45f,-421.2f};look={0,1.05f,-418};other={-4,0,-414};}
    if(scene=="cookie-side"){eye={3.5f,1.45f,-418};look={0,1.05f,-418};other={-4,0,-414};}
    if(scene=="sleigh"){eye={10,32,-397};look={0,31,-378};cookie={0,0,-360};other={-4,0,-358};}
    if(scene=="santa-close"){eye={2.4f,32.2f,-383.2f};look={0,32.3f,-380};cookie={0,0,-360};other={-4,0,-358};}
    if(fps){sleigh={0,32,-385};eye=sleigh+Vec3(0,1.25f,0);look={0,0,-417};cookie={0,0,-417};other={-7,0,-413};}
    auto& s=g.christmas;s.phase=CHRISTMAS_ACTIVE;s.phaseLeft=248;s.paused=false;s.santaId=santa;
    s.sleighPos=s.renderSleigh=sleigh;s.sleighVel={};s.sleighYaw=0;s.flightTarget=sleigh;s.nextFlight=s.clock+50;
    if(scene!="blur-hit")s.blur=s.snowHitPulse=0;
    for(auto& cp:s.players){
        // Preserve a real escaped status after first arrival. Resetting it
        // every frame would manufacture repeated escape scores in this fixture.
        cp.connected=true;cp.pos=cp.id==santa?sleigh:cp.id==3?cookie:other;cp.respawn=0;
        if(cp.id==1){g.player.pos=cp.pos;g.player.vel={};g.player.health=100;}
        if(auto* q=g.pvpm.find(cp.id)){q->pos=cp.pos;q->present=q->connected=q->alive=true;q->health=100;q->protectUntil=0;q->life=cp.life;}
        if(auto* p=g.net.findById(cp.id)){
            // Injected render actors have no socket. Refresh their heartbeat
            // on the same wall clock as production peers, even after a shader
            // compile, so a long native capture does not silently lose roles.
            if(cp.id!=1){p->lastHeard=netSnapshotAge(0);p->disconnected=false;}
            p->x=p->rx=cp.pos.x;p->y=p->ry=cp.pos.y;p->z=p->rz=cp.pos.z;
            p->yaw=p->rYaw=0;p->weapon=0;p->pvpLife=p->ownerLife=cp.life;p->health=100;p->alive=true;
        }
        g.christmasRt.renderPositions[cp.id]=cp.pos;
    }
    const Vec3 delta=look-eye;const float yaw=std::atan2(-delta.x,-delta.z),pitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));
    g.freecam=!fps;g.freecamPos=eye;g.freecamYaw=yaw;g.freecamPitch=pitch;
    g.player.yaw=yaw;g.player.pitch=pitch;g.player.recoilYaw=g.player.recoilPitch=0;g.player.shake=g.player.camRoll=g.player.camBob=0;
    g.christmasRt.announcement=0;g.mouseDown[0]=g.mouseDown[1]=false;
    if(scene=="blur-hit"&&!launched&&g.frameNo>=g.shotFrame-8){
        // Seed a projectile immediately before a genuine swept collision.
        // This intentionally bypasses the long throw setup for a reproducible
        // close-up; snowball launch/ownership/range are tested independently.
        ChristmasSnowball b;b.id=s.nextBall++;b.owner=3;b.life=s.find(3)->life;b.pos=sleigh+Vec3(0,1,-3.5f);b.vel={0,0,65};s.balls.push_back(b);launched=true;
    }
    if(g.frameNo==g.shotFrame-1){
        const bool hit=scene!="blur-hit"||(s.blur>1.5f&&s.lastSnowHit==3);
        const bool clear=scene!="blur-clear"||s.blur==0;
        const bool good=g.christmasOn()&&g.mapIndex==christmasMapId()&&s.connectedCount()==3&&s.fighting()&&s.santaId==santa&&hit&&clear;
        logLine("[christmasnative] %s final mode=%d map=%d santa=%d participants=%d phase=%d paused=%d blur=%.4f snowHit=%d chunks=%zu lamps=%zu scene=%s",
            good?"PASS":"FAIL",g.pvpm.mode,g.mapIndex,s.santaId,s.connectedCount(),s.phase,int(s.paused),s.blur,s.lastSnowHit,g_levelChunks.size(),g.lamps.size(),selected);
    }
    (void)dt;
}
