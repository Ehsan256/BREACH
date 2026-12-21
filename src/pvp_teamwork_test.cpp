#include "game.h"
#include "mapdef.h"
#include <memory>
#include <limits>

int runPvpTeamworkTests(Game&) {
    int passed=0,failed=0;auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[teamworktest] %s %s",ok?"PASS":"FAIL",label);};
    PvpRules rules;rules.timeLimit[PVP_TDM]=600;PvpMatch m;
    auto setup=[&](int mode=PVP_TDM){
        m=PvpMatch();m.start(rules,mode);m.epoch=19;
        m.addPlayer(1,0,"FINISHER");m.addPlayer(2,0,"SUPPORT");m.addPlayer(3,1,"OPPONENT");m.addPlayer(4,1,"OTHER");
        for(auto& p:m.pl){p.life=1;p.protectUntil=0;}m.t=10;
    };
    setup();pvpRecordContribution(m,2,3,35);auto kill=m.kill(1,3,false);
    check("20+ confirmed damage earns one 50-point assist",kill.credited&&m.find(2)->teamwork.assists==1&&m.find(2)->teamwork.bonus==50);
    check("assists never increment kills or the match win score",m.find(2)->kills==0&&m.find(2)->score==0&&m.teamScore[0]==1);
    m.kill(1,3,false);check("duplicate lethal callbacks do not award again",m.find(2)->teamwork.assists==1);
    setup();pvpRecordContribution(m,2,3,19);m.kill(1,3,false);check("tiny damage does not farm assists",m.find(2)->teamwork.assists==0);
    setup();pvpRecordContribution(m,2,3,35);m.t+=8.01f;m.kill(1,3,false);check("damage contributions expire after eight seconds",m.find(2)->teamwork.assists==0);
    setup();pvpRecordContribution(m,2,3,35);m.spawnNow(3,{});m.find(3)->protectUntil=0;m.kill(1,3,false);check("respawning clears prior-life contributions",m.find(2)->teamwork.assists==0);
    setup();pvpRecordContribution(m,1,3,40);m.kill(1,3,false);check("killer cannot assist their own kill",m.find(1)->teamwork.assists==0);
    setup();pvpRecordContribution(m,4,3,40);m.kill(1,3,false);check("friendly damage never earns assist credit",m.find(4)->teamwork.assists==0);
    setup();pvpRecordContribution(m,2,3,35);m.removePlayer(2);m.kill(1,3,false);check("departed players do not collect assists",m.pl[1].teamwork.assists==0);
    setup();pvpRecordContribution(m,2,3,35);m.kill(-1,3,false);check("world deaths do not award enemy-kill medals",m.find(2)->teamwork.assists==0);
    setup();auto* scout=m.find(2);scout->droneLife=1;scout->droneStarted=9;scout->droneUntil=13;scout->droneTargets={{3,1}};
    pvpRecordContribution(m,2,3,30);kill=m.kill(1,3,false);
    check("a scanned teammate kill gives one recon award alongside damage assist",m.find(2)->teamwork.recon==1&&m.find(2)->teamwork.bonus==75&&kill.medals.size()==2);
    setup();scout=m.find(2);scout->droneLife=1;scout->droneStarted=6;scout->droneUntil=10;scout->droneTargets={{3,1}};m.kill(1,3,false);
    check("scan expiry is exclusive",m.find(2)->teamwork.recon==0);
    setup();scout=m.find(2);scout->droneLife=1;scout->droneStarted=9;scout->droneUntil=13;scout->droneTargets={{3,2}};m.kill(1,3,false);
    check("scan must identify the current victim life",m.find(2)->teamwork.recon==0);
    setup();m.kill(3,1,false);m.spawnNow(1,{});m.kill(1,3,false);
    check("killing the last enemy who killed you awards revenge",m.find(1)->teamwork.revenge==1&&m.find(1)->teamwork.lastKiller==0);
    m.spawnNow(3,{});m.kill(1,3,false);check("revenge cannot repeat without another death",m.find(1)->teamwork.revenge==1);
    setup();m.find(2)->health=30;pvpRecordContribution(m,3,2,70);m.kill(1,3,false);
    check("saving a hurt teammate under recent attack awards savior",m.find(1)->teamwork.savior==1&&m.find(1)->teamwork.bonus==75);
    setup();m.find(2)->health=30;pvpRecordContribution(m,3,2,70);m.t+=3.01f;m.kill(1,3,false);
    check("savior requires a threat within three seconds",m.find(1)->teamwork.savior==0);
    setup();m.find(2)->health=70;pvpRecordContribution(m,3,2,30);m.kill(1,3,false);check("healthy teammates do not produce false savior medals",m.find(1)->teamwork.savior==0);
    setup(PVP_FFA);pvpRecordContribution(m,2,3,30);m.kill(1,3,false);check("FFA damage assists work without team rewards changing victory",m.find(2)->teamwork.assists==1&&m.find(1)->score==1&&m.find(2)->score==0);
    setup(PVP_EVOLUTION);pvpRecordContribution(m,2,3,40);m.kill(1,3,false,m.evolutionWeapon(0));
    check("Evolution assists are recognized without feeding stage progression",m.find(2)->teamwork.assists==1&&m.find(2)->teamwork.bonus==50&&m.find(2)->evolutionStage==0&&m.find(1)->evolutionStage==1);
    setup();m.find(2)->teamwork.bonus=50;m.find(2)->teamwork.assists=1;m.over=true;m.winnerTeam=0;
    check("MVP recognizes support contributions",m.summary().mvpId==2);
    m.start(rules,PVP_TDM);check("new rounds reset all medals and support points",m.find(2)->teamwork.bonus==0&&m.find(2)->teamwork.assists==0);
    auto game=std::make_unique<Game>();auto& g=*game;const auto* map=mapDefByKey("foundry");
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;g.pvpStart(PVP_TDM);
    g.pvpm.addPlayer(2,1,"VICTIM");g.pvpm.addPlayer(3,0,"HELPER");
    for(auto& p:g.pvpm.pl){p.protectUntil=0;p.life=1;}
    check("real health path records post-armor damage",g.pvpDamage(3,2,30,false,{})&&g.pvpm.find(2)->teamwork.incoming.size()==1);
    g.pvpm.find(2)->protectUntil=10;g.pvpDamage(3,2,30,false,{});
    check("rejected protected hits do not inflate contribution",g.pvpm.find(2)->teamwork.incoming[0].damage==30);
    g.pvpDamage(3,2,std::numeric_limits<float>::quiet_NaN(),false,{});check("non-finite damage cannot earn rewards",g.pvpm.find(2)->teamwork.incoming[0].damage==30);
    g.pvpStop();logLine("[teamworktest] ---- %d pass, %d fail ----",passed,failed);return failed;
}

int runPvpPostMatchTests(Game&) {
    int passed=0,failed=0;auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[postmatchtest] %s %s",ok?"PASS":"FAIL",label);};
    auto game=std::make_unique<Game>();auto& g=*game;const auto* map=mapDefByKey("foundry");
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;g.pvpStart(PVP_TDM);
    const int ep=g.pvpm.epoch;g.pvpPostUpdate(0);
    check("results controls cannot open in a live match",!g.pvpPost.open&&!g.pvpPostRequest(1,ep,1,0,1));
    g.pvpm.over=true;g.pvpm.winnerTeam=0;g.pvpPostUpdate(0);
    check("completed match offers current arena and two compatible choices",g.pvpPost.open&&g.pvpPost.lobby.maps.size()==3&&g.pvpPost.lobby.maps[0]==map->id);
    bool compatible=true;for(int id:g.pvpPost.lobby.maps)compatible&=pvpRulesForMap(id)&&pvpRulesForMap(id)->supports(PVP_TDM);check("vote list contains supported maps",compatible);
    check("choices reject stale epochs, spoofed IDs and invalid values",!g.pvpPostRequest(1,ep-1,1,0,1)&&!g.pvpPostRequest(999,ep,1,0,1)&&!g.pvpPostRequest(1,ep,1,1,999)&&!g.pvpPostRequest(1,ep,1,2,2));
    check("team choice is staged for next round",g.pvpPostRequest(1,ep,1,2,1)&&g.pvpPost.lobby.p[0].team==1&&g.pvpm.find(1)->team==0&&g.pvpm.summary().winnerTeam==0);
    check("a participant can ready for rematch",g.pvpPostRequest(1,ep,2,0,1));g.pvpPostUpdate(.05f);
    check("all ready begins five-second countdown",g.pvpPost.lobby.countdown==5);
    check("repeated input cannot toggle readiness",!g.pvpPostRequest(1,ep,2,0,0)&&g.pvpPost.lobby.p[0].ready);
    g.pvpPostRequest(1,ep,3,1,1);check("changing a vote cancels readiness and countdown",!g.pvpPost.lobby.p[0].ready&&g.pvpPost.lobby.countdown<0);
    auto& lobby=g.pvpPost.lobby;lobby.add(2,0);lobby.setReady(1,true);lobby.update(.1f);check("one unready player prevents starting",lobby.countdown<0);
    lobby.setReady(2,true);lobby.update(.1f);lobby.setReady(2,false);lobby.update(.1f);check("unready cancels an active countdown",lobby.countdown<0);
    lobby.vote(1,1);lobby.vote(2,2);lobby.rotIndex=2;check("tied map votes use deterministic rotation",lobby.winner()==2);
    g.pvpPost.sequence=12;PvpPostMatch mirror;const auto packet=pvpEncodePost(g.pvpPost);
    check("results roster, votes and teams round-trip",pvpDecodePost(packet.c_str(),mirror)&&mirror.lobby.p.size()==2&&mirror.lobby.p[0].team==1&&mirror.lobby.winner()==2);
    check("malformed results state is rejected",!pvpDecodePost((packet+" trailing").c_str(),mirror)&&!pvpDecodePost("PL 1 1 500 0 1 0 0",mirror)&&!pvpDecodePost("PL 1 1 -1 0 1 0 2 1 0 0 -1 1 1 0 -1",mirror));
    bool layout=true;for(auto size:{std::pair<int,int>{1280,720},{1920,1080},{1024,768},{2560,1080}}){auto l=pvpPostLayout(size.first,size.second);layout&=l.x>=0&&l.y>=0&&l.x+l.w<=size.first&&l.y+l.h<=size.second&&l.tableY+l.rows*l.row<l.voteY&&l.readyY+43*l.ui<l.y+l.h;}
    check("scoreboard and controls fit supported aspect ratios",layout);
    g.pvpPost.lobby.remove(2);g.pvpPost.age=1;g.pvpPost.request=3;
    g.pressed['B']=true;g.pvpPostInput();g.clearGameplayInput();
    check("results keyboard team button reaches the validated request path",g.pvpPost.lobby.p[0].team==0&&!g.pvpPost.lobby.p[0].ready);
    g.pressed[VK_RETURN]=true;g.pvpPostInput();g.clearGameplayInput();
    check("results Enter button toggles ready",g.pvpPost.lobby.p[0].ready);
    g.pvpStop();
    int legacy=-1;for(int id=0;id<mapDefCount();id++)if(!mapDef(id).hidden&&!pvpRulesForMap(id)){legacy=id;break;}
    if(legacy>=0&&g.net.host(0,false,legacy,"LEGACY_HOST")) {
        g.mapIndex=(MapId)legacy;g.buildLevel();g.resetGame();g.state=ST_PLAY;
        const bool start=g.pvpStart(PVP_EVOLUTION);g.pvpm.over=true;
        check("existing legacy LAN Evolution arenas can rematch",start&&g.pvpLaunchRematch(legacy,PVP_EVOLUTION,{{1,false,-1,0}})&&g.pvpEvolutionOn());
        g.net.leave();
    } else check("legacy LAN fixture is available",false);
    g.pvpStop();logLine("[postmatchtest] ---- %d pass, %d fail ----",passed,failed);return failed;
}
