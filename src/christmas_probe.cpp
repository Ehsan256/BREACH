#include "game.h"
#include "level_christmas.h"
#include "level_kit.h"
#include "christmas_structure.h"
#include <cstdlib>
#include <cmath>

bool christmasLanSoakProbe(Game&,float);
// Explicit visual fixtures. Gameplay claims come from the state/game/network
// tests; these views inspect the production renderer, meshes and snow-hit FX.
void christmasNativeProbe(Game& g,float dt){
    if(christmasLanSoakProbe(g,dt))return;
    const char* selected=std::getenv("MW4_CHRISTMAS_PROBE");if(!selected||!*selected||!g.demo)return;
    static Game* active=nullptr;static int frame=0;static bool launched=false,damaged=false;static int damageGroup=-1,requests=0;
    if(active!=&g){active=&g;frame=0;launched=damaged=false;damageGroup=-1;requests=0;}++frame;
    const std::string scene=selected;
    const bool fps=scene=="santa-fps"||scene=="blur-clear"||scene=="blur-hit";
    const bool gunView=scene=="siege-blaster"||scene=="siege-repeater"||scene=="siege-launcher"||scene=="siege-reload";
    const bool siegeView=gunView||scene=="siege-santa"||scene=="siege-house";
    const bool kingdomView=scene=="kingdom"||scene=="kingdom-gate"||scene=="kingdom-lake"||scene=="kingdom-win";
    const bool cookieView=scene=="cookie-route"||scene=="cookie-powers"||gunView||scene=="kingdom"||scene=="kingdom-lake"||scene=="arrival";
    const bool structureView=scene=="shelter-intact"||scene=="shelter-bullets"||scene=="shelter-rpg"||scene=="shelter-destroyed";
    const int santa=fps||structureView?1:2;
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
        g.feeds.clear();g.deployFade=0;g.spawnShield=0;g.state=ST_PLAY;g.freecam=!(fps||cookieView);
        g.curWeapon=W_M4;g.weapons[W_M4].mag=WEAPONS[W_M4].magSize;g.weapons[W_M4].reserve=WEAPONS[W_M4].maxReserve;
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
    if(structureView){eye={-52,18,-325};look={-28,6.8f,-300};cookie={-28,0,-300};other={-12,0,-335};sleigh={-18,32,-320};}
    if(scene=="freight"){eye={-25,6,-399};look={-73,3,-367};cookie={-48,0,-365};other={-58,0,-388};sleigh={-70,33,-370};}
    if(scene=="market"){eye={16,5,7};look={61,3,61};cookie={51,0,52};other={30,0,14};sleigh={45,32,40};}
    if(scene=="mill"){eye={54,4,-298};look={87,5,-263};cookie={78,0,-275};other={65,0,-292};sleigh={75,32,-260};}
    if(cookieView){eye={0,1.7f,-406};look={-28,1.2f,-300};other={0,0,-406};cookie={-2,0,-399};sleigh={-18,32,-395};}
    eye=christmasStretchZ(eye);look=christmasStretchZ(look);sleigh=christmasStretchZ(sleigh);cookie=christmasStretchZ(cookie);other=christmasStretchZ(other);
    if(siegeView){eye={2,1.7f,556};look={0,1.4f,544};cookie={-5,0,550};other={2,0,556};sleigh={0,0,544};}
    if(scene=="siege-santa"){eye={-4,1.8f,546};look={0,1.2f,552};sleigh={0,0,552};cookie={-6,0,558};other={7,0,550};}
    if(scene=="siege-house"){eye={-27,11,522};look={0,4,550};sleigh={0,0,534};cookie={-5,0,546};other={7,0,554};}
    if(kingdomView){eye={-5,1.7f,680};look={8,3,745};sleigh={-15,0,666};cookie={8,0,693};other={-5,0,680};}
    if(scene=="kingdom-gate"){eye={0,2.2f,561};look={0,3,607};sleigh={-5,0,550};cookie={3,0,580};other={-3,0,578};}
    if(scene=="kingdom-lake"||scene=="kingdom-win"){eye={0,1.7f,936};look={0,2,965};sleigh={-12,0,910};cookie={7,0,960};other={0,0,936};}
    if(scene=="arrival"){eye={0,1.7f,551};look={-7,1,544};sleigh={30,33,510};cookie={-3,0,533};other={0,0,535};if(g.frameNo>=g.shotFrame-15){cookie={-3,0,548};other={0,0,551};}}
    auto& s=g.christmas;s.phase=CHRISTMAS_ACTIVE;s.phaseLeft=248;s.paused=false;s.santaId=santa;
    s.stage=kingdomView?CHRISTMAS_KINGDOM:siegeView?CHRISTMAS_SIEGE:CHRISTMAS_HUNT;s.stageSerial=s.stage+1;s.prepLeft=0;s.santaHealth=s.stage==CHRISTMAS_HUNT?1000:820;
    if(siegeView)s.phaseLeft=135;if(kingdomView)s.phaseLeft=scene=="kingdom-lake"?22:101;
    s.sleighPos=s.renderSleigh=sleigh;s.sleighVel={};s.sleighYaw=0;s.flightTarget=sleigh;s.nextFlight=s.clock+50;
    if(scene!="blur-hit")s.blur=s.snowHitPulse=0;
    for(auto& cp:s.players){
        // Preserve a real escaped status after first arrival. Resetting it
        // every frame would manufacture repeated escape scores in this fixture.
        cp.connected=true;cp.pos=cp.id==santa?sleigh:cp.id==3?cookie:other;cp.respawn=0;
        if(siegeView&&cp.id!=santa){cp.arrived=true;cp.cookieOwned=7;cp.cookieGun=scene=="siege-repeater"?2:scene=="siege-launcher"?3:1;cp.lootMask=63;cp.materials=4;for(int i=0;i<3;++i){cp.cookieMag[i]=christmasGun(i+1).capacity;cp.cookieReserve[i]=christmasGun(i+1).reserve;}cp.gunReload=scene=="siege-reload"?.8f:0;}
        if(scene=="kingdom-lake"&&cp.id==3&&g.frameNo>=g.shotFrame-8)cp.status=CHRISTMAS_ESCAPED;
        if(cp.id==1){g.player.pos=cp.pos;g.player.vel={};g.player.health=100;}
        if(auto* q=g.pvpm.find(cp.id)){q->pos=cp.pos;q->present=q->connected=q->alive=true;q->health=cp.id==santa?s.santaHealth:100;q->protectUntil=0;q->life=cp.life;}
        if(auto* p=g.net.findById(cp.id)){
            // Injected render actors have no socket. Refresh their heartbeat
            // on the same wall clock as production peers, even after a shader
            // compile, so a long native capture does not silently lose roles.
            if(cp.id!=1){p->lastHeard=netSnapshotAge(0);p->disconnected=false;}
            p->x=p->rx=cp.pos.x;p->y=p->ry=cp.pos.y;p->z=p->rz=cp.pos.z;
            p->yaw=p->rYaw=0;p->weapon=W_M4;p->pvpLife=p->ownerLife=cp.life;p->health=cp.id==santa?s.santaHealth:100;p->alive=true;
        }
        g.christmasRt.renderPositions[cp.id]=cp.pos;
    }
    if(scene=="kingdom-win"){s.phase=CHRISTMAS_INTERMISSION;s.phaseLeft=4;s.roundWinner=0;for(auto& cp:s.players)if(cp.id!=santa){cp.status=CHRISTMAS_ESCAPED;cp.score=150;cp.escapes=1;}}
    const Vec3 delta=look-eye;const float yaw=std::atan2(-delta.x,-delta.z),pitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));
    g.freecam=!(fps||cookieView);g.freecamPos=eye;g.freecamYaw=yaw;g.freecamPitch=pitch;
    g.player.yaw=yaw;g.player.pitch=pitch;g.player.recoilYaw=g.player.recoilPitch=0;g.player.shake=g.player.camRoll=g.player.camBob=0;
    g.christmasRt.announcement=0;g.mouseDown[0]=g.mouseDown[1]=false;
    if(scene=="cookie-powers"&&!launched&&frame>=20){
        for(int id:{1,3}){auto* cp=s.find(id);if(cp){s.useAbility(id,cp->lastRequest+1,3);}}
        launched=true;
    }
    if(structureView&&!damaged&&frame>=8){
        const auto& defs=christmasStructureLayout();const Vec3 target=christmasStretchZ({-28,6.1f,-300});
        Vec3 shot=normalize(target-eye);float distance=100;int cell=g.structureRay(eye,shot,100,distance);
        if(cell>=0)damageGroup=defs[cell].shelter;
        if(scene=="shelter-bullets"){
            // Real authoritative firearm requests drill three neighboring
            // openings. Advance the firing clock, not damage/health directly.
            for(float offset:{-1.3f,0.f,1.3f})for(int attempt=0;attempt<7;attempt++){
                Vec3 direction=normalize(target+Vec3(offset,0,0)-eye);float at=100;int hit=g.structureRay(eye,direction,100,at);if(hit<0||defs[hit].shelter!=damageGroup)break;
                g.gameTime+=.25f;g.structureShot(1,g.airLife(1),++requests,hit,0,eye,direction);
            }
        }else if(scene=="shelter-rpg"&&cell>=0){
            // The normal blast path samples occlusion before breaking cells,
            // leaving deeper layers and distant walls standing after impact.
            g.structureBlast(eye+shot*std::max(0.f,distance-.04f),rpg::config().radius,rpg::config().damage,1,W_RPG);
        }else if(scene=="shelter-destroyed"&&damageGroup>=0){
            // Explicit final-stage inspection: clear this building through
            // production damage calls. This is not a claim that one shot
            // destroys a shelter; the bullet/RPG fixtures verify progression.
            for(size_t i=0;i<defs.size();i++)if(defs[i].shelter==damageGroup)g.structureDamage((int)i,defs[i].health+1,eye);
        }
        damaged=true;
    }
    if(scene=="blur-hit"&&!launched&&g.frameNo>=g.shotFrame-8){
        // Seed a projectile immediately before a genuine swept collision.
        // This intentionally bypasses the long throw setup for a reproducible
        // close-up; snowball launch/ownership/range are tested independently.
        ChristmasSnowball b;b.id=s.nextBall++;b.owner=3;b.life=s.find(3)->life;b.pos=sleigh+Vec3(0,1,-3.5f);b.vel={0,0,65};s.balls.push_back(b);launched=true;
    }
    if(g.frameNo==g.shotFrame-1){
        const bool hit=scene!="blur-hit"||(s.blur>1.5f&&s.lastSnowHit==3);
        const bool clear=scene!="blur-clear"||s.blur==0;
        size_t destroyed=0,total=0;const auto& defs=christmasStructureLayout();
        for(size_t i=0;i<defs.size()&&i<g.christmasStructures.items.size();i++)if(defs[i].shelter==damageGroup){++total;destroyed+=g.christmasStructures.items[i].health<=0;}
        const Vec3 hub=CHRISTMAS_SHELTERS[0];const bool covered=!g.lineOfSight(hub+Vec3(0,32,0),hub+Vec3(0,1,0));
        bool structureOk=!structureView||(damageGroup>=0&&total>0);
        if(scene=="shelter-intact")structureOk&=destroyed==0&&covered;
        if(scene=="shelter-bullets"||scene=="shelter-rpg")structureOk&=destroyed>0&&destroyed<total;
        if(scene=="shelter-destroyed")structureOk&=destroyed==total&&!covered;
        if(structureView)logLine("[christmasnative] structure scene=%s group=%d destroyed=%zu total=%zu overheadCover=%d requests=%d",selected,damageGroup,destroyed,total,int(covered),requests);
        const auto* cp=s.find(1);const bool powers=scene!="cookie-powers"||(cp&&g.christmas.moveScale(cp->id)==CHRISTMAS_RUSH_SPEED&&cp->guardLeft>0&&cp->guardHealth>0);
        const bool arrival=scene!="arrival"||(cp&&cp->arrived&&cp->arrivalSerial>0);
        const bool good=arrival&&g.christmasOn()&&g.mapIndex==christmasMapId()&&s.connectedCount()==3&&(s.fighting()||scene=="kingdom-win")&&s.santaId==santa&&hit&&clear&&structureOk&&powers;
        logLine("[christmasnative] %s final mode=%d map=%d santa=%d participants=%d phase=%d paused=%d blur=%.4f snowHit=%d chunks=%zu lamps=%zu scene=%s",
            good?"PASS":"FAIL",g.pvpm.mode,g.mapIndex,s.santaId,s.connectedCount(),s.phase,int(s.paused),s.blur,s.lastSnowHit,g_levelChunks.size(),g.lamps.size(),selected);
    }
    (void)dt;
}
