#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>

int runPvpEvolutionGameTests(Game&);

int runPvpEvolutionTests(Game& testGame) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[evolutiontest] %s %s",ok?"PASS":"FAIL",name);};
    std::set<int> arsenal;
    for(int stage=0;stage<PVP_EVOLUTION_STAGES;stage++)arsenal.insert(pvpEvolutionWeapon(stage));
    check("ladder showcases every real weapon exactly once, with katana last",
          arsenal.size()==MODERN_WEAPON_COUNT&&*arsenal.begin()==0&&*arsenal.rbegin()==MODERN_WEAPON_COUNT-1&&pvpEvolutionWeapon(PVP_EVOLUTION_STAGES-1)==4);
    check("stage validation rejects out-of-bounds progression",!pvpEvolutionValidStage(-1)&&!pvpEvolutionValidStage(PVP_EVOLUTION_STAGES));
    PvpRules r;r.protectTime=2;r.respawnDelay=2;
    for(int i=0;i<10;i++){PvpSpawn s;s.pos={float(i*8-36),0,float(i%2?20:-20)};r.ffa.push_back(s);r.fallback.push_back(s);r.team[i%2].push_back(s);}
    PvpMatch m;m.addPlayer(1,0,"RACER");m.addPlayer(2,0,"SAME BLUE");m.start(r,PVP_EVOLUTION);
    auto los=[](const Vec3&,const Vec3&){return false;};
    m.spawnNow(1,los);m.spawnNow(2,los);m.t=3;
    check("Evolution treats same-colored players as enemies and uses individual rules",!m.teamMode()&&m.canDamage(1,2)&&m.timeLeft==0);
    auto wrong=m.kill(1,2,false,4);
    check("an unearned katana cannot kill or advance a rifle stage",!wrong.valid&&m.find(2)->alive&&m.find(1)->score==0);
    bool steps=true,duplicates=true,wire=true;
    for(int stage=0;stage<PVP_EVOLUTION_STAGES;stage++) {
        const int weapon=pvpEvolutionWeapon(stage);
        auto result=m.kill(1,2,stage%2!=0,weapon);
        steps &= result.valid&&result.credited&&m.find(1)->score==stage+1&&m.find(1)->kills==stage+1&&
                 m.find(1)->evolutionStage==std::min(stage+1,PVP_EVOLUTION_STAGES-1);
        auto repeat=m.kill(1,2,false,weapon);
        duplicates &= !repeat.valid&&m.find(1)->score==stage+1;
        auto snap=m.snapshot();snap.seq=stage+1;PvpSnapshot decoded;
        wire &= pvpDecodeState(pvpEncodeState(snap).c_str(),decoded);
        PvpMatch mirror;mirror.active=true;mirror.rules=&r;mirror.apply(decoded);
        wire &= mirror.find(1)&&mirror.find(1)->evolutionStage==m.find(1)->evolutionStage&&mirror.find(1)->score==stage+1;
        if(stage+1<PVP_EVOLUTION_STAGES){steps&=!m.over;m.spawnNow(2,los);m.t+=3;}
    }
    check("all fourteen valid weapon kills progress once and only final katana wins",steps&&m.over&&m.winnerPlayer==1&&m.winnerTeam==-1);
    check("replayed deaths never skip weapon stages",duplicates);
    check("every weapon promotion and final result survive full snapshot encoding",wire);
    check("Evolution kill streaks cannot grant combat rewards",m.ms.pls.empty()&&!m.ms.useStreak(m,1,STK_SENTRY,{},0));
    auto summary=m.summary();check("end card identifies the individual winner",summary.headline=="RACER WINS"&&summary.rows[0].id==1&&summary.rows[0].team==-1);
    m.start(r,PVP_EVOLUTION);m.spawnNow(1,los);m.spawnNow(2,los);m.t=3;
    check("rematch preserves chosen identity but resets all previous kills and stages",m.find(1)->name=="RACER"&&m.find(1)->team==0&&m.find(1)->kills==0&&m.find(1)->deaths==0&&m.find(1)->score==0&&m.find(1)->evolutionStage==0);
    m.kill(1,2,false,0);m.spawnNow(2,los);m.t+=3;
    m.kill(1,1,false,-1);const int retainedStage=m.find(1)->evolutionStage;
    check("suicide cannot promote or roll back the current stage",retainedStage==1&&m.find(1)->score==1&&m.find(1)->deaths==1);
    m.tick(1.99f,los);check("Evolution retains the two-second death delay",!m.find(1)->alive);
    m.tick(.02f,los);check("respawn keeps the earned weapon stage",m.find(1)->alive&&m.find(1)->evolutionStage==retainedStage);
    const int scoreBefore=m.find(1)->score;
    check("late previous-weapon projectiles cannot advance a promoted player",!m.kill(1,2,false,0).valid&&m.find(1)->score==scoreBefore&&m.find(2)->alive);
    auto bad=m.snapshot();bad.pl[0].evolutionStage=PVP_EVOLUTION_STAGES;PvpSnapshot decoded;
    check("malformed stage in the network snapshot is rejected",!pvpDecodeState(pvpEncodeState(bad).c_str(),decoded));

    struct Restore {prog::Profile p=prog::g_prof;bool dirty=prog::g_profDirty,ro=prog::g_profReadOnly;Settings s=g_set;decltype(g_upgLocal) upgrades=g_upgLocal;~Restore(){g_upgLocal=upgrades;prog::g_prof=p;prog::g_profDirty=dirty;prog::g_profReadOnly=ro;g_set=s;}} restore;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    const auto* map=mapDefByKey("foundry");
    if(map) {
        g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.playerName="RESET HOST";
        bool hosted=g.net.host(0,false,map->id,g.playerName.c_str());
        check("reset fixture starts a real host session",hosted);
        if(hosted) {
            g.netKills=98;g.netDeaths=87;g.kills=76;g.headshots=65;g.score=54;g.hfx.stats.shotsFired=43;g.hfx.stats.shotsHit=32;
            g.net.pushLocal(0,0,0,0,0,100,true,0,98,87);g.net.setLocalStats(65,43,32,54);
            for(auto& p:g.net.players()){p.kills=98;p.deaths=87;p.headshots=65;p.shots=43;p.hits=32;p.score=54;}
            const int career=prog::g_prof.kills;
            bool started=g.pvpStart(PVP_EVOLUTION);const auto* lp=g.pvpm.find(g.net.myId());
            bool peersClean=true;for(const auto& p:g.net.players())peersClean&=p.kills==0&&p.deaths==0&&p.shots==0&&p.hits==0&&p.headshots==0&&p.score==0;
            check("new match clears local, network, and match kill/stat counters",started&&peersClean&&lp&&lp->kills==0&&lp->shots==0&&g.netKills==0&&g.netDeaths==0&&g.kills==0&&g.headshots==0&&g.score==0&&g.hfx.stats.shotsFired==0);
            g.net.update(0);peersClean=true;for(const auto& p:g.net.players())peersClean&=p.kills==0&&p.deaths==0;
            check("network's cached pre-round kills do not reappear on its next tick",peersClean&&prog::g_prof.kills==career);
            auto& victim=g.pvpm.addPlayer(99,0,"TARGET");victim.protectUntil=0;victim.life=1;
            const int shooter=g.net.myId();
            bool rejected=!g.pvpDamage(shooter,99,100,false,{},4)&&!g.pvpDamage(shooter,99,100,false,{},-1);
            check("wrong weapon and unattributed hits are rejected before health mutation",rejected&&victim.health==100&&victim.alive&&g.pvpm.find(shooter)->score==0);
            check("assigned firearm damage reaches authoritative health",g.pvpDamage(shooter,99,30,false,{},0)&&victim.health==70);
            victim.regenPerk=PERK_REGEN;victim.perkLife=1;victim.lastDamage=6;
            g.pvpTickVitals(.1f);
            check("Evolution uses ordinary regeneration even if a peer reports a perk",std::fabs(victim.health-71.6f)<.001f);
            g.pvpStop();g.net.leave();
        }
    } else check("registered PvP map exists for lifecycle verification",false);
    check("real Evolution input, loadout, drone and inventory regressions",runPvpEvolutionGameTests(testGame)==0);
    logLine("[evolutiontest] ---- %d pass, %d fail ----",passed,failed);
    return failed;
}
