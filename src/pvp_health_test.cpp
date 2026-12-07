// Actual Game health handlers with a small deterministic roster. Wire parser
// cases use a synthetic client role; live sockets are tested by pvp_net_test.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <windows.h>
#define private public
#include "game.h"
#undef private

int runPvpHealthTests(Game&) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[pvphealthtest] %s %s",ok?"PASS":"FAIL",name);};
    const auto savedProfile=prog::g_prof;const bool savedDirty=prog::g_profDirty,savedReadOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    PvpRules rules;rules.scoreLimit[PVP_TDM]=10000;rules.timeLimit[PVP_TDM]=0;
    auto reset=[&](){
        g.net.m_role=NET_OFF;g.net.m_id=1;g.net.evModeIn.clear();
        g.pvpm=PvpMatch();g.pvpm.active=true;g.pvpm.mode=PVP_TDM;g.pvpm.epoch=77;g.pvpm.rules=&rules;g.pvpm.pl.reserve(3);
        g.pvpm.addPlayer(1,0,"LOCAL");g.pvpm.addPlayer(2,1,"ENEMY");g.pvpm.addPlayer(3,0,"ALLY");
        for(auto& p:g.pvpm.pl){p.life=1;p.health=100;p.armor=0;p.alive=true;p.pos={float(p.id*4),0,0};}
        g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;g.player.health=100;g.player.armor=0;g.player.pos={};g.player.vel={};
        g.spawnShield=0;g.player.deathTimer=0;g.pvpAppliedLife=1;g.pvpApplyingVitals=false;g.pvpKillSeq=0;g.pvpDamageRequest=0;
        g.pvpGrant=false;g.liveLoadout.perks={};g.gameTime=10;g.hudFxReset();
    };
    const Vec3 source(4,0,0);
    reset();g.pvpm.find(1)->protectUntil=3;
    check("protection rejects enemy self and world damage before armor or feedback",!g.pvpDamage(2,1,50,false,source)&&!g.pvpDamage(1,1,50,false,source)&&!g.pvpDamage(-1,1,50,false,source)&&g.player.health==100&&g.pvpm.find(1)->vitalSeq==0);
    reset();check("friendly hit cannot change health score or hit feedback",!g.pvpDamage(3,1,500,true,source)&&g.player.health==100&&g.pvpm.find(3)->kills==0&&g.hfx.hmT==0);
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    check("nonfinite negative zero and extreme damage fail without mutation",!g.pvpDamage(2,1,nan,false,source)&&!g.pvpDamage(2,1,inf,false,source)&&!g.pvpDamage(2,1,0,false,source)&&!g.pvpDamage(2,1,-1,false,source)&&!g.pvpDamage(2,1,50001,false,source)&&!g.pvpDamage(2,1,10,false,{nan,0,0})&&g.player.health==100);
    reset();g.pvpm.find(1)->armor=g.player.armor=50;
    check("world damage resolves authoritative armor and absolute local health",g.pvpDamage(-1,1,20,false,source)&&std::fabs(g.player.health-92)<.001f&&std::fabs(g.player.armor-38)<.001f&&g.pvpm.find(1)->lastDamage==0);
    reset();g.pvpm.find(1)->armor=g.player.armor=100;
    check("self damage uses armor without awarding a kill",g.pvpDamage(1,1,100,false,source)&&std::fabs(g.player.health-60)<.001f&&std::fabs(g.player.armor-40)<.001f&&g.pvpm.find(1)->kills==0);
    reset();g.pvpm.find(2)->armor=100;
    check("raw lethal-looking enemy hit remains nonlethal after armor",g.pvpDamage(1,2,100,true,source)&&std::fabs(g.pvpm.find(2)->health-60)<.001f&&std::fabs(g.pvpm.find(2)->armor-40)<.001f&&g.pvpm.find(2)->alive&&g.hfx.pvpKill.newest==0&&g.hfx.hmHead&&!g.hfx.hmKill);
    check("resolved lethal hit credits once after the final armor absorption",g.pvpDamage(1,2,100,true,source)&&g.pvpm.find(1)->kills==1&&g.pvpm.find(2)->deaths==1&&!g.pvpm.find(2)->alive&&g.hfx.pvpKill.newest==1&&g.hfx.hmKill);
    check("spent target cannot emit another damage event or kill confirmation",!g.pvpDamage(1,2,100,true,source)&&g.pvpm.find(1)->kills==1&&g.hfx.pvpKill.newest==1);
    reset();g.pvpm.find(1)->alive=false;g.pvpm.find(1)->health=0;
    check("trusted projectile impact can credit its owner after owner death",g.pvpDamage(1,2,150,false,source)&&g.pvpm.find(1)->kills==1&&!g.pvpm.find(2)->alive);
    check("posthumous trusted impact still rejects a teammate",!g.pvpDamage(1,3,150,false,source)&&g.pvpm.find(3)->health==100);
    reset();check("unknown attacker cannot inject a trusted enemy hit",!g.pvpDamage(999,2,50,false,source)&&g.pvpm.find(2)->health==100);
    reset();g.player.health=0;g.killPlayer();
    check("kill-volume prezero still reaches the authoritative lethal path",g.state==ST_DEAD&&g.pvpm.find(1)->health==0&&!g.pvpm.find(1)->alive&&g.pvpm.find(1)->deaths==1);
    reset();g.player.health=g.pvpm.find(1)->health=50;g.pvpm.find(1)->lastDamage=0;
    for(int i=0;i<49;i++)g.pvpTickVitals(.1f);
    check("host regeneration does not heal before its five-second delay",g.player.health==50);
    g.pvpm.find(1)->lastDamage=4.95f;g.pvpTickVitals(.1f);
    check("delay boundary heals only the eligible half-frame",std::fabs(g.player.health-50.8f)<.002f);
    g.pvpm.find(1)->lastDamage=5;g.pvpTickVitals(.1f);
    check("ordinary PvP regeneration is sixteen health per second",std::fabs(g.player.health-52.4f)<.002f);
    g.liveLoadout.perks={{0,PERK_REGEN,0}};g.pvpTickVitals(.1f);
    check("host regeneration perk applies its advertised double rate",std::fabs(g.player.health-55.6f)<.002f);
    g.pvpm.find(1)->health=g.player.health=99.5f;g.pvpTickVitals(.1f);
    check("regeneration clamps to the normal health cap",g.player.health==100);
    reset();g.player.health=g.pvpm.find(1)->health=50;g.net.m_role=NET_CLIENT;g.pvpTickVitals(.1f);
    check("client vital tick never heals locally",g.player.health==50&&g.pvpm.find(1)->health==50);
    reset();g.net.m_role=NET_HOST;
    g.net.evModeIn.push_back({2,"MI R 77 1 8 0 0 0"});g.pvpWorldRequests();
    g.pvpm.find(2)->health=50;g.pvpm.find(2)->lastDamage=5;g.pvpTickVitals(.1f);
    check("remote declared regeneration perk uses the same host-owned rate",g.pvpm.find(2)->regenPerk==PERK_REGEN&&std::fabs(g.pvpm.find(2)->health-53.2f)<.002f);
    g.net.evModeIn.push_back({2,"MI R 77 1 0 0 0 0"});g.pvpWorldRequests();
    check("same-life perk declaration cannot switch after acceptance",g.pvpm.find(2)->regenPerk==PERK_REGEN);
    g.pvpm.find(2)->health=100;g.net.evModeIn.push_back({2,"MI H 77 1 1 20"});g.net.evModeIn.push_back({2,"MI H 77 1 1 20"});g.pvpWorldRequests();
    check("duplicate environmental request applies exactly once",g.pvpm.find(2)->health==80&&g.pvpm.find(2)->lastWorldRequest==1);
    g.net.evModeIn.push_back({2,"MI H 76 1 2 20"});g.net.evModeIn.push_back({2,"MI H 77 0 2 20"});g.net.evModeIn.push_back({2,"MI H 77 1 2 nan"});g.pvpWorldRequests();
    check("stale epoch life or malformed world requests preserve health",g.pvpm.find(2)->health==80&&g.pvpm.find(2)->lastWorldRequest==1);
    reset();g.net.m_role=NET_CLIENT;
    check("valid PH applies absolute health and armor for current local life",g.pvpReadVitals("PH 77 1 1 1 80 10 4 0")&&g.player.health==80&&g.player.armor==10);
    const float damageTaken=g.hfx.stats.damageTaken;
    check("duplicate PH cannot reapply damage feedback or replace totals",!g.pvpReadVitals("PH 77 1 1 1 20 0 4 0")&&g.player.health==80&&g.hfx.stats.damageTaken==damageTaken);
    const char* bad[]={"PH 76 1 1 2 40 0 4 0","PH 77 1 2 2 40 0 4 0","PH 77 1 1 0 40 0 4 0","PH 77 1 1 2 nan 0 4 0","PH 77 1 1 2 101 0 4 0","PH 77 1 1 2 80 251 4 0","PH 77 1 1 2 80 0 inf 0","PH 77 1 1 2 80 0 4 0 extra"};
    bool atomic=true;for(const auto* line:bad)atomic&=!g.pvpReadVitals(line)&&g.player.health==80&&g.player.armor==10&&g.pvpm.find(1)->vitalSeq==1;
    check("malformed stale and wrong-life PH reject atomically",atomic);
    g.hfx.stats.shotsFired=1;
    check("valid PF adds one confirmed hit marker without touching health",g.pvpReadVitals("PF 77 1 2 1 5 1 1")&&g.hfx.hmT>0&&g.hfx.hmHead&&!g.hfx.hmKill&&g.hfx.stats.shotsHit==1&&g.player.health==80);
    g.hfx.hmT=.07f;
    check("PF replay cannot restart the marker or duplicate accuracy",!g.pvpReadVitals("PF 77 1 2 1 5 1 1")&&g.hfx.hmT==.07f&&g.hfx.stats.shotsHit==1);
    check("friendly stale and malformed PF cannot create feedback",!g.pvpReadVitals("PF 77 1 3 1 6 0 0")&&!g.pvpReadVitals("PF 76 1 2 1 6 0 0")&&!g.pvpReadVitals("PF 77 1 2 2 6 0 0")&&!g.pvpReadVitals("PF 77 1 2 1 6 2 0")&&g.hfx.hmT==.07f);
    g.pvpm.find(2)->alive=false;g.pvpm.find(2)->health=0;g.hudFxPvpKill(1,"ENEMY",true,true);const float killMarker=g.hfx.hmT;
    check("late nonlethal PF cannot replace known-dead victim kill feedback",!g.pvpReadVitals("PF 77 1 2 1 6 0 0")&&g.hfx.hmKill&&g.hfx.hmT==killMarker&&g.pvpm.find(2)->hitFeedbackSeq==5);
    g.pvpm.find(2)->life=2;g.pvpm.find(2)->alive=true;g.pvpm.find(2)->health=100;g.hfx.hmT=0;g.hfx.stats.shotsFired=2;
    check("new life accepts a newer confirmed hit while old-life feedback stays rejected",g.pvpReadVitals("PF 77 1 2 2 7 0 0")&&!g.pvpReadVitals("PF 77 1 2 1 8 0 0")&&g.pvpm.find(2)->hitFeedbackSeq==7&&g.hfx.stats.shotsHit==2);
    check("lethal PH drives the actual local death exactly once",g.pvpReadVitals("PH 77 1 1 2 0 0 4 0")&&g.state==ST_DEAD&&g.player.health==0&&!g.pvpm.find(1)->alive);
    check("newer same-life positive health cannot resurrect a confirmed dead player",!g.pvpReadVitals("PH 77 1 1 3 100 100 4 0")&&g.state==ST_DEAD&&g.player.health==0&&g.pvpm.find(1)->health==0);
    auto staleAlive=g.pvpm.snapshot();for(auto& p:staleAlive.pl)if(p.id==1)p.alive=true;g.pvpm.apply(staleAlive);
    check("same-life live snapshot cannot undo a PH death",!g.pvpm.find(1)->alive&&g.player.health==0);
    for(int mode:{PVP_TDM,PVP_CHRISTMAS}){
        reset();g.net.m_role=NET_CLIENT;g.pvpm.mode=mode;
        auto* local=g.pvpm.find(1);local->vitalSeq=31;local->hitFeedbackSeq=29;local->impactSeq=31;local->impactLife=1;local->health=0;local->alive=false;
        auto nextLife=g.pvpm.snapshot();for(auto& p:nextLife.pl)if(p.id==1){p.life=2;p.alive=true;}
        // Reproduce UDP ordering: PV advances the life before CX/PS applies
        // its body. The old life's high sequence must not reject PH(2,1).
        g.pvpm.apply(nextLife);g.pvpAppliedLife=2;g.state=ST_PLAY;g.player.health=100;
        if(mode==PVP_CHRISTMAS){g.christmas.reset(77,1);g.christmas.start({1,2,3});g.christmas.find(1)->life=2;g.christmasReconcile();}
        const bool accepted=g.pvpReadVitals("PH 77 1 2 1 75 0 4 0");
        logLine("[pvphealthtest] life reorder mode=%d accepted=%d health=%.1f seq=%d life=%d",mode,int(accepted),g.player.health,g.pvpm.find(1)->vitalSeq,g.pvpm.find(1)->life);
        check(mode==PVP_CHRISTMAS?"PV before CX accepts the first health packet of a new Christmas life":"PV accepts a new-life health sequence below the previous-life sequence",accepted&&g.player.health==75&&g.pvpm.find(1)->health==75&&g.pvpm.find(1)->vitalSeq==1);
        const float feedback=g.hfx.stats.damageTaken;
        check(mode==PVP_CHRISTMAS?"Christmas old-life and duplicate health packets cannot undo new damage":"ordinary PvP old-life and duplicate health packets remain rejected",!g.pvpReadVitals("PH 77 1 1 99 100 0 4 0")&&!g.pvpReadVitals("PH 77 1 2 1 100 0 4 0")&&g.player.health==75&&g.hfx.stats.damageTaken==feedback);
        g.pvpm.apply(nextLife);
        check(mode==PVP_CHRISTMAS?"repeated Christmas life snapshots cannot reopen spent health sequences":"repeated ordinary life snapshots cannot reopen spent health sequences",!g.pvpReadVitals("PH 77 1 2 1 100 0 4 0")&&g.pvpm.find(1)->vitalSeq==1&&g.player.health==75);
    }
    reset();g.net.m_role=NET_CLIENT;g.pvpm.find(1)->vitalSeq=31;g.pvpm.find(1)->impactSeq=31;g.pvpm.find(1)->impactLife=1;
    g.pvpGrant=true;g.pvpGrantLife=2;g.pvpSpawn={{0,0,0},0};g.pvpApplyLocalSpawn();
    check("a local spawn grant before PV resets the health sequence once",g.pvpReadVitals("PH 77 1 2 1 70 0 4 0")&&g.player.health==70&&g.pvpm.find(1)->impactLife==0);
    reset();g.net.m_role=NET_CLIENT;g.pvpm.mode=PVP_CHRISTMAS;g.pvpm.find(1)->vitalSeq=31;g.pvpm.find(1)->hitFeedbackSeq=29;g.pvpm.find(1)->impactSeq=31;g.pvpm.find(1)->impactLife=1;
    g.christmas.reset(77,1);g.christmas.start({1,2,3});g.christmas.find(1)->life=2;g.pvpAppliedLife=2;g.christmasReconcile();
    check("CX before PV clears health hit-marker and impact metadata for the new life",g.pvpReadVitals("PH 77 1 2 1 65 0 4 0")&&g.player.health==65&&g.pvpm.find(1)->hitFeedbackSeq==0&&g.pvpm.find(1)->impactLife==0);
    g.net.m_role=NET_OFF;g.pvpStop();
    prog::g_prof=savedProfile;prog::g_profDirty=savedDirty;prog::g_profReadOnly=savedReadOnly;
    logLine("[pvphealthtest] end: %d pass, %d fail",pass,fail);return fail;
}
