#include "game.h"
#include <cmath>
#include <limits>
#include <string>

int runRocketRiotTests() {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[riot-test] %s %s",ok?"PASS":"FAIL",name);};
    const PvpLosFn clear=[](const Vec3&,const Vec3&){return true;};
    const PvpLosFn blocked=[](const Vec3&,const Vec3&){return false;};
    PvpRules rules;rules.modeMask=1u<<PVP_ROCKET_RIOT;rules.riotAuthored=true;
    rules.points={{{0,0,0},4.4f,'A'},{{-20,3.5f,0},4.4f,'B'},{{0,0,-18},4.4f,'C'},{{20,3.5f,0},4.4f,'D'},{{0,0,18},4.4f,'E'}};
    for(int i=0;i<16;++i) {
        PvpSpawn s;s.pos=Vec3(float(i%8*6-21),0,i<8?-25.f:25.f);
        rules.ffa.push_back(s);rules.fallback.push_back(s);rules.team[i%2].push_back(s);
    }
    auto ready=[&](PvpMatch& m,int count=3) {
        m=PvpMatch();m.epoch=9;
        for(int id=1;id<=count;++id)m.addPlayer(id,id%2,"RIOT "+std::to_string(id));
        m.start(rules,PVP_ROCKET_RIOT);
        for(int id=1;id<=count;++id){m.spawnNow(id,blocked);m.find(id)->protectUntil=0;m.find(id)->pos=Vec3(21,0,21-id*2.f);}
        m.tick(0,clear);
    };
    auto decode=[](const PvpSnapshot& s){PvpSnapshot out;return pvpDecodeState(pvpEncodeState(s).c_str(),out);};
    check("mode IDs append without moving Juggernaut or older modes",PVP_ROCKET_RIOT==13&&PVP_JUGGERNAUT==12&&PVP_COUNT==14);
    check("individual mode has five-minute clock and 75 holding-point target",pvpIndividualMode(PVP_ROCKET_RIOT)&&rules.timeLimit[PVP_ROCKET_RIOT]==300&&rules.scoreLimit[PVP_ROCKET_RIOT]==75&&!pvpDronesInMode(PVP_ROCKET_RIOT));
    std::string error;
    check("authored Riot-only arena validates without pretending to be TDM",pvpValidateRules(rules,error));
    pvpRegisterRules(913,rules);const auto* registered=pvpRulesForMap(913);
    check("exclusive arena does not silently gain legacy modes",registered&&registered->modeMask==(1u<<PVP_ROCKET_RIOT)&&registered->supports(PVP_ROCKET_RIOT)&&!registered->supports(PVP_JUGGERNAUT));
    auto invalid=rules;invalid.riotAuthored=false;pvpRegisterRules(914,invalid);
    check("unauthored maps cannot select Riot even with an all-mode mask",!pvpRulesForMap(914)->supports(PVP_ROCKET_RIOT));
    invalid=rules;invalid.points.clear();check("missing objective volumes cannot start Riot",!invalid.supports(PVP_ROCKET_RIOT));
    invalid=rules;invalid.points[0].radius=0;check("zero-radius zones are rejected",!invalid.supports(PVP_ROCKET_RIOT));
    invalid=rules;invalid.riotRotate=std::numeric_limits<float>::quiet_NaN();check("non-finite rotation time is rejected",!invalid.supports(PVP_ROCKET_RIOT));
    pvpClearRules(913);pvpClearRules(914);

    PvpMatch m;ready(m,1);m.find(1)->pos={0,0,0};m.tick(40,clear);
    check("solo player cannot farm score or advance the zone and match clocks",m.riotWaiting&&m.find(1)->score==0&&m.timeLeft==300&&m.riotZone==0&&m.riotZoneLeft==25);
    m.addPlayer(2,1,"JOINER");m.tick(4,clear);
    check("unspawned joiner cannot start the contest",m.riotWaiting&&m.timeLeft==300);
    m.spawnNow(2,blocked);m.find(2)->pos={20,0,20};m.tick(.45f,clear);m.tick(.54f,clear);
    check("fractional holding cannot award a premature point",!m.riotWaiting&&m.riotOccupant==1&&m.find(1)->score==0);
    m.tick(.02f,clear);
    check("one full uncontested second awards exactly one objective point",m.find(1)->score==1&&m.find(1)->objective==1&&std::fabs(m.riotProgress-.01f)<.001f);
    m.tick(.8f,clear);m.find(2)->protectUntil=0;m.find(2)->pos={1,0,0};m.tick(.1f,clear);
    check("contest blocks points and clears the previous partial second",m.riotContested&&m.riotOccupant==-1&&m.riotProgress==0&&m.find(1)->score==1);
    m.find(2)->pos={20,0,20};m.tick(.3f,clear);
    check("clearing contest starts a fresh continuous holding second",m.find(1)->score==1&&std::fabs(m.riotProgress-.3f)<.001f);
    m.find(1)->pos={20,0,20};m.find(2)->pos={0,0,0};m.tick(.7f,clear);
    check("ownership handover cannot inherit the previous occupant's fraction",m.riotOccupant==2&&m.find(2)->score==0&&std::fabs(m.riotProgress-.7f)<.001f);

    ready(m);m.find(1)->pos={0,0,0};m.find(1)->protectUntil=2;m.tick(3,clear);
    check("spawn protection expires inside a frame before scoring begins",m.find(1)->score==1&&m.riotOccupant==1);
    ready(m);m.find(1)->pos={0,0,0};m.find(2)->pos={1,0,0};m.find(2)->protectUntil=10;m.tick(1,clear);
    check("protected players cannot contest while invulnerable",m.find(1)->score==1&&!m.riotContested);
    ready(m);m.find(1)->pos={0,0,0};m.tick(2,blocked);
    check("a wall between player and zone prevents through-wall capture",m.find(1)->score==0&&m.riotOccupant==-1);
    ready(m);m.find(1)->pos={0,2,0};m.tick(2,clear);
    check("standing on another floor does not hold a zone underneath",m.find(1)->score==0&&m.riotOccupant==-1);
    m.find(1)->pos={4.5f,0,0};m.tick(2,clear);
    check("players beyond the actual authored radius cannot score",m.find(1)->score==0);
    m.find(1)->pos={4.3f,0,0};m.tick(1,clear);
    check("edge of the valid floor volume remains capturable",m.find(1)->score==1);

    ready(m);m.find(1)->pos={0,0,0};m.tick(26,clear);
    check("long frame splits at rotation instead of scoring old zone for its full duration",m.find(1)->score==25&&m.riotZone==1&&m.riotEvent==1&&std::fabs(m.riotZoneLeft-24)<.001f&&m.timeLeft==274);
    ready(m);m.find(1)->pos={0,0,0};m.riotZoneLeft=.2f;m.riotOccupant=1;m.riotProgress=.9f;m.tick(.5f,clear);
    check("rotation discards remainder after the final complete old-zone point",m.find(1)->score==1&&m.riotZone==1&&m.riotProgress==0&&std::fabs(m.riotZoneLeft-24.7f)<.001f);
    ready(m);m.tick(76,clear);
    check("multiple rotations in one tick preserve order and remaining phase time",m.riotZone==3&&m.riotEvent==3&&m.riotZoneLeft==24&&m.timeLeft==224);
    m.find(2)->connected=m.find(3)->connected=false;const float pauseLeft=m.timeLeft,phaseLeft=m.riotZoneLeft;m.tick(30,clear);
    check("reserved disconnected bodies cannot advance the active clock",m.riotWaiting&&m.timeLeft==pauseLeft&&m.riotZoneLeft==phaseLeft);
    m.find(2)->connected=true;m.tick(1,clear);
    check("reclaim resumes the current zone without resetting the match",!m.riotWaiting&&m.riotZone==3&&m.timeLeft==pauseLeft-1);

    ready(m);m.find(2)->teamwork.incoming.push_back({3,60,m.t});
    const auto kill=m.kill(1,2,false,RIOT_WEAPON);
    check("launcher elimination gives kill credit but no match points, assists or streaks",kill.valid&&kill.credited&&kill.killerScore==0&&kill.medals.empty()&&m.find(1)->kills==1&&m.find(1)->score==0&&m.find(3)->score==0&&m.ms.st(1).kills==0);
    check("duplicate corpse callback cannot give another kill",!m.kill(1,2,false,RIOT_WEAPON).valid&&m.find(1)->kills==1);
    m.find(2)->respawnRequested=false;m.tick(1.99f,clear);
    check("death delay is a full two seconds even with abundant ammunition",!m.find(2)->alive);
    m.tick(.02f,clear);
    check("automatic respawn needs no keypress and grants a new protected life",m.find(2)->alive&&m.find(2)->life==2&&m.find(2)->health==100&&m.isProtected(2));
    check("spawn protection rejects hostile attributed launcher deaths",!m.kill(1,2,false,RIOT_WEAPON).valid&&m.find(2)->alive);
    m.find(2)->protectUntil=0;
    check("non-launcher kills are rejected instead of granting a hidden secondary weapon",!m.kill(1,2,false,0).valid&&!m.kill(1,2,false,6).valid&&!m.kill(1,2,false,-2).valid&&m.find(2)->alive);
    ready(m);m.find(1)->score=9;m.kill(1,1,false,RIOT_WEAPON);
    check("self death preserves earned objective points",m.find(1)->score==9&&!m.find(1)->alive);
    check("a legitimate in-flight projectile remains lethal after its shooter dies",m.kill(1,2,false,RIOT_WEAPON).credited&&m.find(1)->score==9);
    ready(m);m.find(1)->pos={0,0,0};m.tick(.6f,clear);m.removePlayer(1);
    check("disconnecting the occupant immediately clears fractional score",m.riotOccupant==-1&&m.riotProgress==0&&!m.riotWaiting);

    ready(m);m.find(1)->pos={0,0,0};m.find(1)->score=74;m.tick(10,clear);
    check("first to 75 ends exactly on the scoring second without awarding the rest of a long frame",m.over&&m.winnerPlayer==1&&m.find(1)->score==75&&std::fabs(m.timeLeft-299)<.001f);
    const int won=m.find(1)->score;
    check("post-victory callbacks cannot change the result",!m.kill(2,1,false,RIOT_WEAPON).valid&&m.find(1)->score==won);
    ready(m);m.find(1)->kills=99;m.find(1)->score=10;m.find(2)->score=12;m.timeLeft=.25f;m.tick(2,clear);
    check("timeout selects most holding points regardless of kill count",m.over&&m.winnerPlayer==2&&m.timeLeft==0);
    const auto summary=m.summary();
    check("individual results show correct winner and holding points",!summary.draw&&summary.winnerPlayer==2&&summary.rows.front().id==2&&summary.headline=="RIOT 2 WINS");
    ready(m);m.find(1)->score=m.find(2)->score=10;m.find(1)->kills=100;m.timeLeft=.1f;m.tick(.1f,clear);
    check("tied timeout enters sudden death instead of using kills as a tiebreaker",!m.over&&m.riotOvertime&&m.timeLeft==0);
    m.find(2)->pos={0,0,0};m.tick(.99f,clear);
    check("sudden death still requires a complete holding second",!m.over&&m.find(2)->score==10);
    m.tick(.02f,clear);
    check("first unique overtime leader wins through the same objective",m.over&&m.winnerPlayer==2&&m.find(2)->score==11&&m.riotOvertime);
    m.start(rules,PVP_ROCKET_RIOT);
    check("rematch resets score, kills, zone, partial progress and overtime",!m.over&&!m.riotOvertime&&m.riotZone==0&&m.riotEvent==0&&m.riotProgress==0&&m.find(2)->score==0&&m.find(1)->kills==0&&m.timeLeft==300);

    ready(m);m.find(1)->pos={0,0,0};m.tick(1.25f,clear);
    auto state=m.snapshot();state.seq=3;state.map=28;PvpSnapshot decoded;
    const auto line=pvpEncodeState(state);
    check("bounded RR1 snapshot carries objective, score, phase and fractional progress",line.size()<1000&&pvpDecodeState(line.c_str(),decoded)&&decoded.riotOccupant==1&&decoded.riotZone==0&&decoded.pl[0].score==1&&std::fabs(decoded.riotProgress-.25f)<.001f);
    PvpMatch mirror;mirror.active=true;mirror.rules=&rules;mirror.apply(decoded);mirror.find(1)->health=33;mirror.apply(decoded);
    check("client snapshots preserve independent authoritative vitals",mirror.riotOccupant==1&&mirror.find(1)->score==1&&mirror.find(1)->objective==1&&mirror.find(1)->health==33);
    auto next=decoded;next.riotZone=1;next.riotEvent=1;next.riotOccupant=-1;next.riotProgress=0;mirror.apply(next);mirror.apply(decoded);
    check("older rotation events cannot roll back a client",mirror.riotZone==1&&mirror.riotEvent==1);
    next.riotZone=7;next.riotEvent=2;mirror.apply(next);
    check("even a syntactically valid zone cannot exceed the local authored layout",mirror.riotZone==1);
    auto bad=state;bad.riotZone=8;check("out-of-range network zone is rejected",!decode(bad));
    bad=state;bad.riotEvent=-1;check("negative objective event is rejected",!decode(bad));
    bad=state;bad.riotZoneLeft=301;check("unbounded phase duration is rejected",!decode(bad));
    bad=state;bad.riotProgress=-.5f;check("negative fractional capture is rejected",!decode(bad));
    bad=state;bad.riotOccupant=77;check("unknown capturer cannot be invented by a packet",!decode(bad));
    bad=state;bad.pl[0].alive=false;check("dead player cannot be the network capturer",!decode(bad));
    bad=state;bad.pl[0].protect=1;check("protected player cannot be the network capturer",!decode(bad));
    bad=state;bad.riotContested=true;check("contested state cannot also claim a scoring occupant",!decode(bad));
    bad=state;bad.riotWaiting=true;check("waiting state cannot claim active objective progress",!decode(bad));
    bad=state;bad.riotOvertime=true;check("overtime cannot run before the round clock expires",!decode(bad));
    bad=state;bad.pl[1].id=bad.pl[0].id;check("duplicate player IDs are rejected",!decode(bad));
    auto version=line;version.replace(version.find(" RR 1 "),6," RR 2 ");
    check("missing, unknown-version and trailing extension data are rejected",!pvpDecodeState(line.substr(0,line.find(" RR ")).c_str(),decoded)&&!pvpDecodeState(version.c_str(),decoded)&&!pvpDecodeState((line+" EXTRA").c_str(),decoded));
    ready(m,16);state=m.snapshot();state.map=1024;state.seq=state.epoch=1000000;state.riotEvent=1000000;
    for(auto& p:state.pl){p.id+=999900;p.kills=p.deaths=p.life=100000;p.score=1000000;p.protect=60;p.respawn=60;}
    check("sixteen maximum-sized legal player rows fit the existing UDP payload",pvpEncodeState(state).size()<1000&&decode(state));
    ready(m);const float before=m.t,clock=m.timeLeft;m.tick(-1,clear);m.tick(std::numeric_limits<float>::quiet_NaN(),clear);
    check("invalid simulation deltas cannot poison clocks or objective state",m.t==before&&m.timeLeft==clock);
    PvpRules legacy=rules;legacy.modeMask=3;PvpMatch ordinary;ordinary.addPlayer(1,0,"A");ordinary.addPlayer(2,1,"B");ordinary.start(legacy,PVP_TDM);ordinary.spawnNow(1,blocked);ordinary.spawnNow(2,blocked);ordinary.t=3;
    check("ordinary TDM retains kill-based scoring",ordinary.kill(1,2,false,0).credited&&ordinary.find(1)->score==1&&ordinary.teamScore[0]==1);
    check("ordinary snapshots never append a Riot payload",pvpEncodeState(ordinary.snapshot()).find(" RR ")==std::string::npos&&decode(ordinary.snapshot()));
    logLine("[riot-test] %d passed, %d failed",passed,failed);
    return failed?1:0;
}
