#include "game.h"
#include "mapdef.h"
#include "wooden_palace.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

int runCastelTests(Game&) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[castel] %s %s",ok?"PASS":"FAIL",name);};
    PvpRules r;r.modeMask|=1u<<PVP_CASTEL;r.castleAuthored=true;
    for(int team=0;team<2;team++) {
        float side=team?1.f:-1.f;r.castleFlag[team]={side*20,15,0};
        r.castleHomeMin[team]={team?10.f:-30.f,0,-10};r.castleHomeMax[team]={team?30.f:-10.f,20,10};
        for(int i=0;i<4;i++){PvpSpawn sp;sp.pos={side*20,0,float(i*3-4)};r.team[team].push_back(sp);r.ffa.push_back(sp);}
    }
    r.fallback.push_back({{0,0,0},0});
    auto clear=[](const Vec3&,const Vec3&){return true;};auto blocked=[](const Vec3&,const Vec3&){return false;};
    auto setup=[&](PvpMatch& m){m.addPlayer(1,0,"BLUE RUNNER");m.addPlayer(2,1,"RED RUNNER");m.start(r,PVP_CASTEL);m.spawnNow(1,blocked);m.spawnNow(2,blocked);m.t=3;};
    PvpMatch m;setup(m);
    check("Castel retains its tombstoned mode ID",PVP_WW2==7&&PVP_CASTEL==8&&PVP_COUNT>=9&&pvpModeRemoved(PVP_CASTEL));
    check("no map offers removed Castel, even explicitly authored ones",!r.supports(PVP_CASTEL)&&!PvpRules().supports(PVP_CASTEL));
    m.setPos(1,r.castleFlag[0]);m.tick(.01f,clear);
    check("own fourth-floor flag cannot be stolen",m.castleCarrier[0]<0&&m.castleCarrier[1]<0&&!m.over);
    m.setPos(1,r.castleFlag[1]+Vec3(1.6f,0,0));m.tick(.01f,clear);
    check("outside physical touch radius cannot steal",m.castleCarrier[1]<0);
    m.setPos(1,r.castleFlag[1]-Vec3(0,5,0));m.tick(.01f,clear);
    check("same horizontal position on floor three cannot steal upstairs",m.castleCarrier[1]<0);
    m.setPos(1,r.castleFlag[1]);m.tick(.01f,blocked);
    check("walls and cover block physical pickup",m.castleCarrier[1]<0);
    m.find(1)->alive=false;m.find(1)->respawnAt=-1;m.tick(.01f,clear);
    check("dead spectator cannot take the flag",m.castleCarrier[1]<0);
    m.find(1)->alive=true;m.find(1)->health=0;m.tick(.01f,clear);
    check("zero-health players cannot take the flag before death dispatch",m.castleCarrier[1]<0);
    m.find(1)->health=100;m.find(1)->life=0;m.tick(.01f,clear);
    check("undeployed late joiner cannot take a flag",m.castleCarrier[1]<0);
    m.find(1)->life=1;m.tick(.01f,clear);
    check("enemy flag is carried but pickup alone does not win",m.castleCarrier[1]==1&&!m.over&&m.teamScore[0]==0);
    PvpSnapshot decoded;auto snapshot=m.snapshot();
    check("carried flag round-trips through actual snapshot codec",pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded)&&decoded.castleCarrier[1]==1);
    PvpMatch mirror;mirror.rules=&r;mirror.active=true;mirror.apply(decoded);
    check("late state adoption retains the host carrier",mirror.castleCarrier[1]==1&&mirror.find(1)&&mirror.find(1)->life==1&&!mirror.over);
    m.setPos(1,r.castleFlag[0]-Vec3(0,5,0));m.tick(.01f,clear);
    check("returning beneath the home fourth floor cannot win",!m.over&&m.castleCarrier[1]==1);
    m.setPos(1,r.castleFlag[0]);m.tick(.01f,blocked);
    check("returning through a wall cannot win",!m.over);
    m.tick(.01f,clear);
    check("physical delivery to home floor four wins immediately for whole team",m.over&&m.winnerTeam==0&&m.winnerPlayer==1&&m.teamScore[0]==1&&m.find(1)->objective==1);
    auto summary=m.summary();check("end card awards winning team and names its runner",summary.headline=="BLUE WINS"&&summary.rows.front().name=="BLUE RUNNER"&&summary.rows.front().winnerSide);
    bool finalWire=pvpDecodeState(pvpEncodeState(m.snapshot()).c_str(),decoded);if(finalWire)mirror.apply(decoded);
    check("client final snapshot retains the winner and objective credit",finalWire&&mirror.over&&mirror.winnerTeam==0&&mirror.find(1)&&mirror.find(1)->objective==1);
    const auto score=m.find(1)->score;m.tick(10,clear);
    check("one delivery cannot score twice",m.find(1)->score==score&&m.find(1)->objective==1);
    m.start(r,PVP_CASTEL);m.spawnNow(1,blocked);m.spawnNow(2,blocked);m.t=3;
    check("restart resets both flags, team result, kills and objectives",!m.over&&m.winnerPlayer<0&&m.castleCarrier[0]<0&&m.castleCarrier[1]<0&&m.teamScore[0]==0&&m.find(1)->objective==0&&m.find(1)->kills==0);
    m.setPos(1,r.castleFlag[1]);m.tick(.01f,clear);m.kill(2,1,false,0);
    check("carrier death immediately resets flag to enemy castle",m.castleCarrier[1]<0&&!m.find(1)->alive&&!m.over);
    m.tick(1.99f,clear);check("Castel retains two-second respawn delay",!m.find(1)->alive);
    m.tick(.02f,clear);check("respawn returns dead runner strictly to their home castle",m.find(1)->alive&&r.castleHome(0,m.find(1)->pos)&&m.castleCarrier[1]<0);
    m.setPos(1,r.castleFlag[1]);m.tick(.01f,clear);m.removePlayer(1);
    check("disconnect immediately returns the stolen flag",m.castleCarrier[1]<0&&!m.find(1));
    m.addPlayer(1,0,"RETURNING RUNNER");m.spawnNow(1,blocked);m.setPos(1,r.castleFlag[1]);m.tick(.01f,clear);m.find(1)->team=1;m.tick(.01f,clear);
    check("team switch cannot retain enemy flag ownership",m.castleCarrier[1]<0);
    m.find(1)->team=0;m.setPos(1,r.castleFlag[1]);m.setPos(2,r.castleFlag[0]);m.tick(.01f,clear);
    check("both teams can simultaneously carry opposing flags",m.castleCarrier[1]==1&&m.castleCarrier[0]==2&&!m.over);
    m.setPos(1,r.castleFlag[0]);m.tick(.01f,clear);
    check("delivery wins even while own flag is carried away",m.over&&m.winnerTeam==0);
    m.start(r,PVP_CASTEL);m.spawnNow(1,blocked);m.spawnNow(2,blocked);
    for(int i=0;i<10;i++){m.t+=3;m.kill(1,2,false,0);m.spawnNow(2,blocked);}
    m.tick(9999,clear);
    check("kills and elapsed time cannot substitute for a flag return",!m.over&&m.find(1)->kills==10&&m.teamScore[0]==0&&m.timeLeft==0);
    PvpSpawnHistory history;bool allHome=true;
    std::vector<Vec3> invaders;for(const auto& sp:r.team[0])invaders.push_back(sp.pos);
    for(int i=0;i<12;i++){auto spawn=pvpPickSpawn(r,PVP_CASTEL,0,invaders,{},clear,history);allHome&=spawn.index>=0&&r.castleHome(0,spawn.spawn.pos);}
    check("even every threatened spawn remains inside the team's own castle",allHome);
    auto invalid=r;invalid.team[0]={{{0,0,0},0},{{20,0,0},0}};
    auto noHome=pvpPickSpawn(invalid,PVP_CASTEL,0,{}, {},clear,history);
    check("bad authored spawn candidates never fall back to courtyard or enemy",noHome.index<0);
    auto malformed=m.snapshot();malformed.castleCarrier[0]=1;
    check("snapshot codec rejects carrying own flag",!pvpDecodeState(pvpEncodeState(malformed).c_str(),decoded));
    malformed=m.snapshot();malformed.castleCarrier[0]=9999;
    check("snapshot codec rejects nonexistent carrier",!pvpDecodeState(pvpEncodeState(malformed).c_str(),decoded));
    malformed=m.snapshot();malformed.mode=PVP_TDM;malformed.castleCarrier[1]=1;
    check("other modes cannot import Castel flag state",!pvpDecodeState(pvpEncodeState(malformed).c_str(),decoded));

    struct Restore {prog::Profile p=prog::g_prof;bool dirty=prog::g_profDirty,ro=prog::g_profReadOnly;Settings s=g_set;~Restore(){prog::g_prof=p;prog::g_profDirty=dirty;prog::g_profReadOnly=ro;g_set=s;}} restore;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    const int map=woodenPalaceMapId();check("Wooden Palace registered for full Game checks",map>=0);
    if(map>=0) {
        g.mapIndex=map;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.demo=false;g.clearGameplayInput();
        check("full Game refuses removed Castel",!g.pvpStart(PVP_CASTEL)&&!g.castelOn()&&!g.pvpOn());
        check("Wooden Palace map stays playable in Team Deathmatch",g.pvpStart(PVP_TDM)&&g.pvpOn()&&!g.castelOn());
        g.pvpStop();
        // A stale selection (old save / shelf / config) must migrate, never start Castel.
        g.pvpBotCount=0;g.netMode=0;g.netChoice=0;g.gameMode=MODE_DEATHMATCH;g.pvpSel=pvpSanitizeMode(PVP_CASTEL);g.mapIndex=map;
        check("stale Castel selection migrates to Team Deathmatch",g.pvpSel==PVP_TDM);
        g.deploy();
        check("deployment starts the migrated mode, not Castel",g.pvpOn()&&g.pvpm.mode==PVP_TDM&&!g.castelOn());
        g.pvpStop();g.net.leave();
    }
    logLine("[castel] ---- %d pass, %d fail ----",pass,fail);return fail;
}
