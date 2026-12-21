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
    check("mode IDs append without moving Juggernaut or older modes",PVP_ROCKET_RIOT==13&&PVP_JUGGERNAUT==12&&PVP_INFECTION==16&&PVP_DEATH_RACE==17&&PVP_COUNT==24&&PVP_KNOCKOUT==14&&PVP_CHRISTMAS==15&&PVP_HVT==18);
    check("individual match uses a five-minute clock and no early score target",pvpIndividualMode(PVP_ROCKET_RIOT)&&rules.timeLimit[PVP_ROCKET_RIOT]==300&&rules.scoreLimit[PVP_ROCKET_RIOT]==0&&!pvpDronesInMode(PVP_ROCKET_RIOT));
    std::string error;
    check("authored Riot-only arena validates without pretending to be TDM",pvpValidateRules(rules,error));
    pvpRegisterRules(913,rules);const auto* registered=pvpRulesForMap(913);
    check("exclusive arena does not silently gain legacy modes",registered&&registered->modeMask==(1u<<PVP_ROCKET_RIOT)&&registered->supports(PVP_ROCKET_RIOT)&&!registered->supports(PVP_JUGGERNAUT));
    auto invalid=rules;invalid.riotAuthored=false;pvpRegisterRules(914,invalid);
    check("unauthored maps cannot select Riot even with an all-mode mask",!pvpRulesForMap(914)->supports(PVP_ROCKET_RIOT));
    invalid=rules;invalid.points.clear();check("missing authored arena landmarks are rejected",!invalid.supports(PVP_ROCKET_RIOT));
    invalid=rules;invalid.points[0].radius=0;check("zero-radius arena landmarks are rejected",!invalid.supports(PVP_ROCKET_RIOT));
    invalid=rules;invalid.riotRotate=std::numeric_limits<float>::quiet_NaN();check("non-finite legacy snapshot timing is rejected",!invalid.supports(PVP_ROCKET_RIOT));
    pvpClearRules(913);pvpClearRules(914);

    PvpMatch m;ready(m,1);m.find(1)->pos={0,0,0};m.tick(40,clear);
    check("solo player cannot farm points or consume the round clock",m.riotWaiting&&m.find(1)->score==0&&m.find(1)->kills==0&&m.timeLeft==300);
    m.addPlayer(2,1,"JOINER");m.tick(4,clear);
    check("an unspawned joiner cannot start the round clock",m.riotWaiting&&m.timeLeft==300);
    m.spawnNow(2,blocked);m.find(2)->protectUntil=0;m.find(2)->pos={20,0,20};m.tick(2,clear);
    check("second spawned participant starts time without granting occupancy points",!m.riotWaiting&&m.timeLeft==298&&m.find(1)->score==0&&m.find(1)->objective==0);
    m.find(2)->pos={1,0,0};m.tick(3,clear);
    check("players sharing a former capture volume receive no points or contest state",m.find(1)->score==0&&m.find(2)->score==0&&!m.riotContested&&m.riotOccupant==-1&&m.riotProgress==0);
    m.find(1)->pos={-20,3.5f,0};m.tick(2,blocked);
    check("rooftop and cover positions do not create passive score",m.find(1)->score==0&&m.find(1)->kills==0&&m.timeLeft==293);
    ready(m);m.find(1)->pos={0,0,0};m.tick(76,clear);
    check("a long tick advances only the round clock and never awards zone score",m.riotZone==0&&m.riotEvent==0&&m.riotProgress==0&&m.timeLeft==224&&m.find(1)->score==0);
    m.find(2)->connected=m.find(3)->connected=false;const float pauseLeft=m.timeLeft;m.tick(30,clear);
    check("disconnected reserved bodies cannot keep the round clock advancing",m.riotWaiting&&m.timeLeft==pauseLeft);
    m.find(2)->connected=true;m.tick(1,clear);
    check("reclaim resumes the remaining round time without resetting scores",!m.riotWaiting&&m.timeLeft==pauseLeft-1&&m.find(1)->score==0);

    ready(m);m.find(2)->teamwork.incoming.push_back({3,60,m.t});
    const auto kill=m.kill(1,2,false,RIOT_WEAPON);
    check("a valid RPG elimination awards one kill and one displayed point",kill.valid&&kill.credited&&kill.killerScore==1&&m.find(1)->kills==1&&m.find(1)->score==1);
    check("assists, medals and streak rewards cannot alter the kill leaderboard",kill.medals.empty()&&m.find(3)->score==0&&m.find(1)->objective==0&&m.ms.st(1).kills==0);
    check("duplicate corpse callbacks cannot award another kill or point",!m.kill(1,2,false,RIOT_WEAPON).valid&&m.find(1)->kills==1&&m.find(1)->score==1);
    m.find(2)->respawnRequested=false;m.tick(1.99f,clear);
    check("death delay remains a full two seconds",!m.find(2)->alive);
    m.tick(.02f,clear);
    check("automatic respawn grants a new protected life without clearing earned kills",m.find(2)->alive&&m.find(2)->life==2&&m.find(2)->health==100&&m.isProtected(2)&&m.find(1)->kills==1);
    check("spawn protection rejects hostile attributed RPG deaths",!m.kill(1,2,false,RIOT_WEAPON).valid&&m.find(2)->alive);
    m.find(2)->protectUntil=0;
    check("non-RPG deaths cannot grant hidden-secondary kill credit",!m.kill(1,2,false,0).valid&&!m.kill(1,2,false,6).valid&&!m.kill(1,2,false,-2).valid&&m.find(2)->alive);
    ready(m);m.find(1)->score=m.find(1)->kills=9;m.kill(1,1,false,RIOT_WEAPON);
    check("suicide preserves earned kills without awarding a new kill",m.find(1)->score==9&&m.find(1)->kills==9&&!m.find(1)->alive);
    check("a legitimate in-flight rocket earns its dead shooter one kill",m.kill(1,2,false,RIOT_WEAPON).credited&&m.find(1)->kills==10&&m.find(1)->score==10);
    ready(m);m.find(1)->score=m.find(1)->kills=3;const auto hazard=m.kill(-1,1,false,RIOT_WEAPON);
    check("environmental deaths never credit another player or remove prior kills",hazard.valid&&hazard.suicide&&!hazard.credited&&m.find(1)->kills==3&&m.find(1)->score==3&&m.find(2)->kills==0);
    ready(m);m.kill(1,2,false,RIOT_WEAPON);m.removePlayer(1);
    check("disconnect removes a leader cleanly while remaining competitors continue",!m.find(1)&&!m.riotWaiting&&m.riotOccupant==-1);

    ready(m);m.find(1)->score=m.find(1)->kills=100;m.tick(1,clear);
    check("a high kill streak cannot end the round before five minutes",!m.over&&m.timeLeft==299);
    ready(m);m.find(1)->kills=9;m.find(1)->score=999;m.find(2)->kills=12;m.find(2)->score=1;m.timeLeft=.25f;m.tick(2,clear);
    check("timeout selects most kills regardless of stale objective score",m.over&&m.winnerPlayer==2&&m.timeLeft==0);
    const auto summary=m.summary();
    check("results display the correct kill winner and kill-count score",!summary.draw&&summary.winnerPlayer==2&&summary.rows.front().id==2&&summary.rows.front().score==12&&summary.headline=="RIOT 2 WINS");
    check("post-victory deaths cannot change the result",!m.kill(1,2,false,RIOT_WEAPON).valid&&m.winnerPlayer==2&&m.find(2)->kills==12);
    ready(m);m.find(1)->kills=m.find(2)->kills=10;m.find(1)->score=100;m.find(2)->score=1;m.find(2)->deaths=50;m.timeLeft=.1f;m.tick(.1f,clear);
    check("tied kills enter overtime without using deaths, IDs or old points",!m.over&&m.riotOvertime&&m.timeLeft==0);
    m.find(2)->pos={0,0,0};m.tick(20,clear);
    check("standing in a former zone cannot win sudden death",!m.over&&m.find(2)->kills==10&&m.timeLeft==0);
    check("the first unique overtime kill leader wins immediately",m.kill(2,1,false,RIOT_WEAPON).credited&&m.over&&m.winnerPlayer==2&&m.find(2)->kills==11&&m.riotOvertime);
    m.start(rules,PVP_ROCKET_RIOT);
    check("rematch resets kills, scores, legacy zone fields and overtime",!m.over&&!m.riotOvertime&&m.riotZone==0&&m.riotEvent==0&&m.riotProgress==0&&m.find(2)->score==0&&m.find(1)->kills==0&&m.timeLeft==300);
    ready(m);m.find(1)->score=m.find(1)->kills=12;m.find(2)->score=m.find(2)->kills=4;m.addPlayer(4,0,"LATE");m.spawnNow(4,blocked);
    check("late joining does not reset established kills or the match clock",m.find(1)->kills==12&&m.find(2)->kills==4&&m.find(4)->kills==0&&m.timeLeft==300);
    m.find(1)->connected=false;m.timeLeft=.1f;m.tick(.1f,clear);
    check("a disconnected leader cannot win over active competitors",m.over&&m.winnerPlayer==2);
    ready(m);m.infiniteWarmup=true;m.tick(400,clear);
    check("infinite warmup cannot expire or declare a winner",!m.over&&m.timeLeft==300);

    ready(m);m.kill(1,2,false,RIOT_WEAPON);m.tick(2.5f,clear);
    auto state=m.snapshot();state.seq=3;state.map=28;PvpSnapshot decoded;
    const auto line=pvpEncodeState(state);
    check("bounded RR1 snapshot carries kill score and neutral legacy objective state",line.size()<1000&&pvpDecodeState(line.c_str(),decoded)&&decoded.riotOccupant==-1&&decoded.riotZone==0&&decoded.pl[0].kills==1&&decoded.pl[0].score==1&&decoded.riotProgress==0);
    PvpMatch mirror;mirror.active=true;mirror.rules=&rules;mirror.apply(decoded);mirror.find(1)->health=33;mirror.apply(decoded);
    check("client scoreboards mirror kills and retain independent authoritative vitals",mirror.find(1)->score==1&&mirror.find(1)->kills==1&&mirror.find(1)->objective==0&&mirror.find(1)->health==33);
    auto bad=state;bad.riotZone=8;check("out-of-range legacy network zone is rejected",!decode(bad));
    bad=state;bad.riotEvent=-1;check("negative legacy event is rejected",!decode(bad));
    bad=state;bad.riotZoneLeft=301;check("unbounded legacy phase duration is rejected",!decode(bad));
    bad=state;bad.riotProgress=-.5f;check("negative legacy fractional progress is rejected",!decode(bad));
    bad=state;bad.riotOccupant=77;check("unknown network occupants cannot be invented",!decode(bad));
    bad=state;bad.riotOccupant=bad.pl[0].id;bad.pl[0].alive=false;check("dead network occupant is rejected",!decode(bad));
    bad=state;bad.riotOccupant=bad.pl[0].id;bad.pl[0].protect=1;check("protected network occupant is rejected",!decode(bad));
    bad=state;bad.riotOccupant=bad.pl[0].id;bad.riotContested=true;check("contested packet cannot also claim an occupant",!decode(bad));
    bad=state;bad.riotOccupant=bad.pl[0].id;bad.riotWaiting=true;check("waiting packet cannot claim an occupant",!decode(bad));
    bad=state;bad.riotOvertime=true;check("overtime cannot run before the round clock expires",!decode(bad));
    bad=state;bad.pl[1].id=bad.pl[0].id;check("duplicate player IDs are rejected",!decode(bad));
    auto version=line;version.replace(version.find(" RR 1 "),6," RR 2 ");
    check("missing, unknown-version and trailing extension data are rejected",!pvpDecodeState(line.substr(0,line.find(" RR ")).c_str(),decoded)&&!pvpDecodeState(version.c_str(),decoded)&&!pvpDecodeState((line+" EXTRA").c_str(),decoded));
    ready(m,16);state=m.snapshot();state.map=1024;state.seq=state.epoch=1000000;state.riotEvent=1000000;
    for(auto& p:state.pl){p.id+=999900;p.kills=p.deaths=p.life=100000;p.score=100000;p.protect=60;p.respawn=60;}
    check("sixteen maximum-sized player rows fit the existing UDP payload",pvpEncodeState(state).size()<1000&&decode(state));
    ready(m);const float before=m.t,clock=m.timeLeft;m.tick(-1,clear);m.tick(std::numeric_limits<float>::quiet_NaN(),clear);
    check("invalid simulation deltas cannot poison clocks or scoring state",m.t==before&&m.timeLeft==clock);
    PvpRules legacy=rules;legacy.modeMask=3;PvpMatch ordinary;ordinary.addPlayer(1,0,"A");ordinary.addPlayer(2,1,"B");ordinary.start(legacy,PVP_TDM);ordinary.spawnNow(1,blocked);ordinary.spawnNow(2,blocked);ordinary.t=3;
    check("ordinary TDM retains kill-based scoring",ordinary.kill(1,2,false,0).credited&&ordinary.find(1)->score==1&&ordinary.teamScore[0]==1);
    check("ordinary snapshots never append a Riot payload",pvpEncodeState(ordinary.snapshot()).find(" RR ")==std::string::npos&&decode(ordinary.snapshot()));
    logLine("[riot-test] %d passed, %d failed",passed,failed);
    return failed?1:0;
}
