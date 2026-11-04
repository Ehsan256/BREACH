#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <windows.h>
// Match the existing headless PvP fixture's test-only access convention.
#define private public
#include "game.h"
#undef private
#include "mapdef.h"
#include "models.h"

int runThermalTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const std::string& label,bool ok){logLine("[thermaltest] %s %s",ok?"PASS":"FAIL",label.c_str());(ok?passed:failed)++;};
    // Initialize authored rules even when this fixture is invoked independently.
    const auto* arena=mapDefByKey("foundry");
    if(!arena){check("authored Foundry arena is registered",false);return failed;}
    const Settings savedSettings=g_set;const bool savedDirty=g_setDirty;
    const UpgLevels savedUpgrades=g_upgLocal;
    const auto savedProfile=prog::g_prof;const bool profileDirty=prog::g_profDirty,profileReadOnly=prog::g_profReadOnly;
    g_set=Settings();prog::g_profReadOnly=true;
    auto fixture=std::make_unique<Game>();auto& g=*fixture;PvpRules rules;rules.huntAuthored=true;rules.modeMask=(1u<<PVP_COUNT)-1;
    auto reset=[&](int mode=MODE_PRACTICE,int pvp=-1){
        g.gunship=GunshipState();g.pvpm=PvpMatch();g.hunt=HuntState();g.ex=ExtractionState();g.exLife=ExLifeState();
        g.gameMode=(GameMode)mode;g.mapIndex=(MapId)arena->id;g.state=ST_PLAY;g.player.health=100;g.player.pos={};g.player.vel={};
        g.freecam=g.prt.camOn=g.prt.kc.active=false;g.upg.open=g.wpnMenuOpen=g.wpnMenuSticky=false;
        g.thermalEnabled=false;g.gameTime=20;g.clearGameplayInput();g.colliders.clear();g.buildCollisionGrid();
        g.exLife.slots[1].present=true;g.exLife.slots[1].status=XL_ACTIVE;
        if(pvp>=0){g.pvpm.active=true;g.pvpm.mode=pvp;g.pvpm.epoch=13;g.pvpm.rules=&rules;auto& p=g.pvpm.addPlayer(1,0,"TEST");p.life=1;p.alive=true;p.health=100;}
        if(pvp==PVP_HUNT){
            g.pvpm.addPlayer(2,1,"HUNTER").life=1;g.pvpm.addPlayer(3,0,"ALLY").life=1;
            g.hunt.reset(13,HuntRules());g.hunt.start({1,2,3},g.huntRotation,*huntMapFor(g.mapIndex));
            g.hunt.hunterId=2;g.hunt.started=true;g.hunt.released=true;g.hunt.phase=HUNT_ACTIVE;g.hunt.clock=61;
            for(int id:{1,2,3}){auto* h=g.hunt.find(id);h->connected=h->admitted=true;h->status=HUNT_ALIVE;h->pos={float((id-1)*4),0,0};}
        }
    };
    auto tap=[&](){const int key=g_set.key[ACT_THERMAL];g.inputKey(key,true,false);g.thermalInput();g.inputKey(key,false,false);g.pressed[key]=false;};
    for(int mode=0;mode<MODE_COUNT;mode++) {
        reset(mode);tap();const bool enabled=g.thermalActive();g.gameTime+=36000;g.ex.elapsed+=36000;g.thermalInput();
        check("game mode "+std::to_string(mode)+" permits unlimited thermal without a timer",enabled&&g.thermalActive());
        tap();check("game mode "+std::to_string(mode)+" switches thermal off on a second press",!g.thermalEnabled&&!g.thermalActive());
    }
    for(int mode=0;mode<PVP_COUNT;mode++){
        reset(MODE_DEATHMATCH,mode);tap();check("PvP variant "+std::to_string(mode)+" supports the same thermal toggle",g.thermalActive());
    }
    reset();g.inputKey('T',true,false);g.thermalInput();g.pressed['T']=false;
    for(int i=0;i<120;i++){g.inputKey('T',true,true);g.thermalInput();}
    check("holding T and keyboard auto-repeat never retrigger the toggle",g.thermalEnabled&&g.thermalActive());
    g.inputKey('T',false,false);g.clearGameplayInput();
    check("clearing input preserves the chosen sensor state",g.thermalEnabled&&g.thermalActive());
    g.state=ST_PAUSE;tap();check("pause suppresses thermal without changing the chosen toggle",g.thermalEnabled&&!g.thermalActive());g.state=ST_PLAY;
    check("resuming returns to the chosen thermal view",g.thermalActive());
    for(int state:{ST_MENU,ST_DEAD}){reset();g.state=(GameState)state;tap();check("non-playing state "+std::to_string(state)+" ignores thermal input",!g.thermalEnabled&&!g.thermalActive());}
    reset();g.player.health=0;tap();check("zero health cannot activate thermal before death-state transition",!g.thermalEnabled&&!g.thermalActive());
    reset();g.freecam=true;tap();check("free camera cannot activate thermal",!g.thermalEnabled&&!g.thermalActive());
    reset();g.prt.camOn=true;tap();check("spectator camera cannot activate thermal",!g.thermalEnabled&&!g.thermalActive());
    reset();g.prt.kc.active=true;tap();check("killcam cannot activate thermal",!g.thermalEnabled&&!g.thermalActive());
    reset(MODE_DEATHMATCH,PVP_FFA);g.pvpm.over=true;tap();check("PvP results cannot activate thermal",!g.thermalEnabled&&!g.thermalActive());
    reset(MODE_EXTRACTION);g.ex.result=1;tap();check("Extraction results cannot activate thermal",!g.thermalEnabled&&!g.thermalActive());
    reset(MODE_EXTRACTION);g.exLife.slots[1].status=XL_DOWN;tap();check("a downed Extraction player cannot activate thermal",!g.thermalEnabled&&!g.thermalActive());
    reset();g.wpnMenuOpen=true;tap();check("weapon menu ignores thermal input",!g.thermalEnabled);g.wpnMenuOpen=false;g.upg.open=true;tap();check("upgrade menu ignores thermal input",!g.thermalEnabled);
    reset();tap();g.resetGame();check("a fresh game clears the old thermal toggle",!g.thermalEnabled&&!g.thermalActive());
    reset();tap();const bool began=g.pvpStart(PVP_FFA);check("a new PvP round clears the old thermal toggle",began&&!g.thermalEnabled);g.pvpStop();
    reset();GunshipFlight flight;flight.owner=1;flight.life=g.airLife(1);flight.id=1;flight.active=true;flight.health=GUNSHIP_HEALTH;g.gunship.flights[1]=flight;
    const bool aerial=g.gunshipActive()&&g.sceneThermalActive();tap();
    check("C130 keeps its own thermal sensor when portable thermal is off",aerial&&g.sceneThermalActive()&&!g.thermalEnabled&&!g.thermalActive());
    g.gunship.flights[1].active=false;check("leaving C130 restores the ordinary non-thermal view",!g.sceneThermalActive());
    reset(MODE_DEATHMATCH,PVP_HUNT);tap();const Vec3 hunter=g.hunt.find(2)->pos;
    check("a living Survivor can see an observed Hunter as warm",g.thermalActive()&&g.huntHeat(2,hunter)>0);
    g.hunt.hunterId=1;const Vec3 survivor=g.hunt.find(3)->pos;
    check("a living Hunter can see an observed Survivor as warm",g.thermalActive()&&g.huntHeat(3,survivor)>0);
    g.hunt.find(3)->jamUntil=g.hunt.clock+5;check("Hunt jamming still suppresses the target's thermal signature",g.huntHeat(3,survivor)==0);
    g.hunt.clock+=6;check("a target becomes warm again after its jammer expires",g.huntHeat(3,survivor)>0);
    g.hunt.find(1)->empUntil=g.hunt.clock+5;check("EMP temporarily suppresses the sensor without spending the toggle",g.thermalEnabled&&!g.thermalActive());
    g.hunt.clock+=6;check("thermal resumes after EMP without another charge or cooldown",g.thermalActive());
    g.hunt.overdriveUntil=g.hunt.clock+5;check("Hunt overdrive retains its thermal interference",g.thermalEnabled&&!g.thermalActive());g.hunt.clock+=6;
    g.hunt.thermalUntil=0;g.hunt.thermalReady=g.hunt.clock+1000;
    check("portable thermal ignores the retired ability's duration and recharge",g.thermalActive());
    const int sequence=g.hunt.localRequest;g.clearGameplayInput();g.inputKey('T',true,false);g.thermalInput();g.huntLocalControls(.01f);g.clearGameplayInput();
    check("Hunt handles T once without sending a legacy thermal request",!g.thermalEnabled&&g.hunt.localRequest==sequence);
    tap();g.hunt.find(3)->pos={100,0,0};check("Hunt thermal retains its sensor range limit",g.huntHeat(3,g.hunt.find(3)->pos)==0);
    g.hunt.find(3)->pos=survivor;g.colliders.push_back({{2,0,-2},{3,3,2}});g.buildCollisionGrid();
    check("Hunt thermal does not reveal a target behind real collision cover",!g.huntCanObserve(1,3)&&g.huntHeat(3,survivor)==0);
    g.hunt.find(1)->status=HUNT_DOWNED;check("Hunt downed state suppresses thermal",!g.thermalActive());
    g_set=savedSettings;g_setDirty=savedDirty;g_upgLocal=savedUpgrades;prog::g_prof=savedProfile;prog::g_profDirty=profileDirty;prog::g_profReadOnly=profileReadOnly;
    logLine("[thermaltest] ---- %d pass, %d fail ----",passed,failed);return failed;
}

// Explicit native-renderer fixture; never entered during ordinary play.
void thermalNativeProbe(Game& g,float dt) {
    const char* requested=std::getenv("MW4_THERMAL_PROBE");
    if(!requested||!*requested||!g.demo||g.shotPath.empty()||g.frameNo<2)return;
    static Game* owner=nullptr;static bool initialized=false,reported=false;static std::string scene;
    static Vec3 camera,visible,covered;static int captureFrame=0;static bool coverFound=false;
    if(owner&&owner!=&g)return;
    if(!initialized){
        owner=&g;scene=requested;if(scene!="pvp-on"&&scene!="pvp-off"&&scene!="zombie-on"&&scene!="extraction-on"&&scene!="hunt-on")return;
        g.pvpStop();g.net.leave();g.clearGameplayInput();g.enemies.clear();g.pendingSpawns.clear();g.toSpawn=0;
        g.hostilesEnabled=false;g.demoStatic=true;g.pvpBotCount=0;g.freecam=g.prt.camOn=g.prt.kc.active=false;g.state=ST_PLAY;g.player.health=100;g.player.armor=0;
        g.gameMode=scene=="zombie-on"?MODE_ZOMBIE:scene=="extraction-on"?MODE_EXTRACTION:MODE_DEATHMATCH;
        bool started=true;if(scene=="pvp-on"||scene=="pvp-off")started=g.pvpStart(PVP_FFA);
        if(scene=="hunt-on"){
            started=g.pvpStart(PVP_HUNT);
            if(started){
                g.pvpm.addPlayer(2,1,"HUNTER");g.pvpm.addPlayer(3,0,"SURVIVOR");started=g.huntStart();g.huntUpdate(.01f);
                started=started&&g.hunt.started;g.hunt.clock=61;g.hunt.phase=HUNT_ACTIVE;g.hunt.phaseLeft=299;g.hunt.released=true;g.hunt.hunterId=2;
                for(auto& p:g.pvpm.pl){p.team=g.hunt.hunter(p.id)?1:0;p.health=g.huntMaxHealth(p.id);p.armor=0;g.huntApplyLoadout(p.id);}
            }
        }
        if(scene=="extraction-on"){g.ex.result=0;g.extractionLifeReset();g.exSpawnT=999;g.exBudget=0;}
        bool lane=false;
        const float minX=std::max(g.bounds.minX+3,-60.f),maxX=std::min(g.bounds.maxX-3,60.f);
        for(float z=g.bounds.maxZ-6;z>g.bounds.minZ+10&&!lane;z-=4)for(float x=minX;x<maxX&&!lane;x+=4){
            Vec3 a(x,0,z),b=a+Vec3(-2,0,-7);a.y=g.groundHeightAt(a.x,a.z,.4f,0,0);b.y=g.groundHeightAt(b.x,b.z,.4f,a.y,0);
            if(std::fabs(a.y-b.y)>.3f||g.circleBlocked(a.x,a.z,a.y,.4f,1.9f,0)||g.circleBlocked(b.x,b.z,b.y,.4f,1.9f,0)||!g.lineOfSight(a+Vec3(0,1.6f,0),b+Vec3(0,1.6f,0)))continue;
            camera=a;visible=b;lane=true;
            for(float distance=10;distance<=24&&!coverFound;distance+=2)for(float offset=-5;offset<=5&&!coverFound;offset+=2.5f){Vec3 c=a+Vec3(offset,0,-distance);c.y=g.groundHeightAt(c.x,c.z,.4f,a.y,0);if(std::fabs(c.y-a.y)<.3f&&!g.circleBlocked(c.x,c.z,c.y,.4f,1.9f,0)&&!g.lineOfSight(a+Vec3(0,1.6f,0),c+Vec3(0,1.6f,0))) {covered=c;coverFound=true;}}
        }
        if(!started||!lane){logLine("[thermal-probe] FAILED scene=%s started=%d lane=%d",scene.c_str(),started?1:0,lane?1:0);initialized=true;return;}
        g.player.pos=camera;g.player.yaw=g.player.pitch=0;g.player.vel={};g.player.onGround=true;g.player.health=100;g.state=ST_PLAY;
        g.deployFade=g.bannerTimer=g.player.damageFlash=g.player.shake=0;g.hitmarker=0;g.dmgInds.clear();g.hfx=HudFx();
        if(auto* p=g.pvpm.find(1)){p->pos=camera;p->alive=true;p->health=100;p->armor=0;p->protectUntil=0;}
        for(int index=0;index<(coverFound?2:1);index++){
            Enemy e;e.netId=9200+index;e.pos=index?covered:visible;e.yaw=PI;e.health=e.maxHealth=100;e.passive=true;e.speed=0;e.targetId=-2;e.type=ET_RIFLEMAN;e.seed=.3f+index;
            if(scene=="zombie-on")e.zombie=true;
            else if(scene=="extraction-on"){e.creature=XC_BRUTE;e.maxHealth=e.health=EX_CREATURES[XC_BRUTE].hp;e.scale=EX_CREATURES[XC_BRUTE].scale;}
            else{e.operatorId=index?1:0;e.operatorWeapon=0;}
            g.enemies.push_back(e);
            if(scene=="hunt-on"){const int id=index+2;auto* h=g.hunt.find(id);h->pos=e.pos;h->admitted=h->connected=true;h->status=HUNT_ALIVE;auto* p=g.pvpm.find(id);p->pos=e.pos;p->alive=true;p->health=100;}
        }
        if(scene=="hunt-on"){
            g.hunt.find(1)->pos=camera;g.hunt.find(1)->status=HUNT_ALIVE;
            // Keep the authoritative movement ledger aligned with this fixture's
            // camera so the first live update cannot snap it back to the prison.
            g.huntTeleport(1,{camera,0},false);
        }
        g.thermalEnabled=false;g.inputKey(g_set.key[ACT_THERMAL],true,false);g.thermalInput();g.inputKey(g_set.key[ACT_THERMAL],false,false);g.clearGameplayInput();
        if(scene=="pvp-off"){g.inputKey(g_set.key[ACT_THERMAL],true,false);g.thermalInput();g.inputKey(g_set.key[ACT_THERMAL],false,false);g.clearGameplayInput();}
        initialized=true;captureFrame=g.frameNo+48;g.shotFrame=captureFrame;
        logLine("[thermal-probe] initialized scene=%s input=1 visible=1 covered=%d",scene.c_str(),coverFound?1:0);
    }
    if(!captureFrame)return;
    g.clearGameplayInput();g.player.pos=camera;g.player.vel={};g.player.yaw=g.player.pitch=0;g.hostilesEnabled=false;g.toSpawn=0;
    for(size_t i=0;i<g.enemies.size();i++){auto& e=g.enemies[i];e.pos=i?covered:visible;e.speed=0;e.passive=true;e.attackT=e.swingT=0;enemyAnimUpdate(e,std::max(.001f,dt),g.gameTime);}
    if(!reported&&g.frameNo>=captureFrame-1){
        reported=true;const bool active=g.thermalActive(),expected=scene!="pvp-off";
        const bool targetVisible=!g.enemies.empty()&&g.enemies.front().alive&&g.lineOfSight(g.cameraPos(),g.enemies.front().pos+Vec3(0,1.6f,0));
        const bool phase=scene!="hunt-on"||(g.hunt.started&&g.hunt.phase==HUNT_ACTIVE&&g.hunt.hunterId==2&&g.hunt.live(1)&&g.hunt.live(2));
        const bool framed=length(g.cameraPos()-(camera+Vec3(0,g.player.eye,0)))<.25f;
        logLine("[thermal-probe] scene=%s capture=%d active=%d visible=%d covered=%d actors=%u phase=%d framed=%d",scene.c_str(),active==expected&&targetVisible&&phase&&framed?1:0,active?1:0,targetVisible?1:0,coverFound?1:0,(unsigned)g.enemies.size(),phase?1:0,framed?1:0);
    }
}
