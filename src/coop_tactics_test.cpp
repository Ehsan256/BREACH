#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#define private public
#include "game.h"
#undef private

int runCoopTacticsTests(Game&) {
    int failed=0;auto check=[&](bool ok,const char* text){logLine("[coop-tactics] %s %s",ok?"PASS":"FAIL",text);if(!ok)failed++;};
    const Settings saved=g_set;
    auto fixture=std::make_unique<Game>();Game&g=*fixture;g.gameMode=MODE_ZOMBIE;g.state=ST_PLAY;g.demo=false;g.wave=6;g.waveScaling=false;g.player.health=100;g.player.pos=g.playerSpawn={0,0,0};g.bounds={-30,30,-30,30};g.buildCollisionGrid();g.buildNavGrid();g.waveSupportReset();g.coopTacticsReset();g.coopTactics.epoch=g.waveSupport.epoch;g.score=3000;
    auto request=[&](int seq,int action,const Vec3&p=Vec3(),int target=0){std::ostringstream out;out<<"MI CT "<<g.coopTactics.epoch<<" 0 "<<seq<<' '<<action<<' '<<p.x<<' '<<p.y<<' '<<p.z<<' '<<target<<" 0";return g.coopTacticsRequest(0,out.str());};
    int bot=g.msAddBot(0,2);check(bot==20&&request(1,tactics::DEFEND,{10,0,0}),"host validates a defend order for real companion actors");
    Enemy* ally=nullptr;for(auto&e:g.enemies)if(e.coopBotId==bot)ally=&e;
    if(ally){ally->pos={0,0,0};for(int i=0;i<100;i++)g.zombieCompanionThink(*ally,.05f);}
    check(ally&&ally->pos.x>3,"defend order changes the companion's actual movement destination");
    g.coopTactics.clock+=1;Enemy enemy=g.makeZombie(ZK_SHAMBLER,{0,0,-12});int focus=enemy.netId;g.enemies.push_back(enemy);
    check(request(2,tactics::FOCUS,{0,0,-12},focus)&&g.coopTactics.target==focus,"focus order accepts a living visible hostile");
    g.coopTactics.clock+=1;check(!request(3,tactics::FOCUS,{0,0,-12},99999),"invalid focus identity cannot redirect the squad");
    g.coopTactics.clock+=1;reviveDown(g.revive[1]);g.revivePos[1]={8,0,0};
    check(request(4,tactics::COVER)&&g.coopTactics.destination.x==8,"cover order chooses a real downed teammate rather than an arbitrary client point");
    g.coopTactics.clock+=1;check(!request(4,tactics::REGROUP)&&!request(5,tactics::DEFEND,{1000,0,0}),"replay and remote destination are rejected");
    g.enemies.clear();g.botRoster.clear();g.coopTactics.clock+=1;
    check(request(6,4)&&g.score==2650&&g.coopTactics.builds.size()==1,"barricade placement spends team points and creates a physical build");
    const auto barrier=g.coopTactics.builds.front();Vec3 moving(0,0,0);g.moveCircle(moving,.34f,{0,0,-6},1.82f,.5f);
    check(moving.z>-2.1f&&!g.lineOfSight({0,1,0},{0,1,-6}),"barricade stops swept movement and blocks sight");
    std::vector<Vec3> route;g.nav.findPath({0,0,0},{0,0,-8},route);bool detour=false;for(const auto&p:route)detour|=std::fabs(p.x)>1.5f;
    check(detour&&!g.nav.lastPathPartial(),"navigation routes around the built barricade instead of walking into it");
    g.coopTactics.builds[0].hp=70;g.coopTactics.clock+=2;
    check(request(7,6,{},barrier.id)&&g.score==2500&&g.coopTactics.builds[0].hp==220,"repair charges points and restores nearby barricade durability");
    g.coopTactics.clock+=2;check(request(8,7,{},barrier.id),"a trapped squad can clear its own nearby barricade without a fee");g.coopTacticsUpdate(.1f);
    moving={0,0,0};g.moveCircle(moving,.34f,{0,0,-6},1.82f,.5f);check(moving.z<-5.9f,"cleared barricade releases the route immediately");
    g.coopTactics.clock+=2;check(request(9,5)&&g.score==2000,"arc trap uses the same authoritative shared economy");
    Enemy runner=g.makeZombie(ZK_RUNNER,g.coopTactics.builds[0].pos);runner.health=runner.maxHealth=1000;g.enemies.push_back(runner);g.coopTacticsUpdate(.1f);
    check(g.enemies[0].health<1000&&g.enemies[0].legHitT>2,"arc trap damages and slows an entering hostile");
    g.enemies.clear();g.coopTactics.builds.clear();g.buildNavGrid();
    Enemy boss;boss.type=ET_BOSS;boss.netId=990;boss.pos={0,0,-8};boss.health=boss.maxHealth=1000;
    check(g.coopBossDamage(boss,20,false)==16&&boss.maxHealth==1000,"boss plates add modest body protection without inflating maximum health");
    g.coopBossDamage(boss,50,true);boss.atkT=1;boss.tele=.5f;g.coopBossDamage(boss,30,true);
    check(g.coopTactics.bosses[990].armor==0&&boss.atkT==0&&g.coopTactics.bosses[990].stagger>0,"breaking armor exposes a headshot interrupt window during attack windup");
    boss.health=450;g.coopBossSource(boss);int source=g.coopTactics.bosses[990].source;
    check(source>0&&g.coopTactics.builds.size()==1&&g.coopTactics.builds[0].kind==2,"second phase creates a visible destructible summon source");
    g.curWeapon=W_M4;g.player.pos={0,0,0};
    for(int i=0;i<8&&g.coopTactics.builds[0].hp>0;i++){g.coopTactics.clock+=1;Vec3 direction=normalize(g.coopTactics.builds[0].pos+Vec3(0,1,0)-(g.player.pos+Vec3(0,1.5f,0)));request(20+i,8,direction,source);}
    g.coopBossThink(boss,.1f);check(g.coopTactics.bosses[990].source==0&&g.coopTactics.bosses[990].stagger>0,"shooting the source stops summoning and staggers the boss");
    g.enemies.push_back(boss);g.coopTactics.sequence=3;std::string snapshot=g.coopTacticsEncode();auto restore=std::make_unique<Game>();restore->gameMode=MODE_ZOMBIE;restore->demo=false;restore->bounds=g.bounds;restore->buildCollisionGrid();
    check(snapshot.size()<=1000&&restore->coopTacticsDecode(snapshot,true)&&restore->coopTactics.bosses.count(990)==1,"checkpoint snapshot atomically preserves orders, builds and boss phases within transport bounds");
    const auto before=restore->coopTactics.builds.size();check(!restore->coopTacticsDecode(snapshot+" junk",true)&&restore->coopTactics.builds.size()==before,"malformed checkpoint cannot partially mutate defenses");
    g.gameMode=MODE_EXTRACTION;check(!g.coopTacticsRequest(0,"MI CT 1 0 99 4 0 0 0 0 0")&&!g.coopBuildBlocked(barrier.pos,.34f,1.82f,.5f),"Extraction retains its own AI and collision rules");
    g.gameMode=MODE_ZOMBIE;g_set=Settings();g_set.key[ACT_COOP_COMMAND]='L';g.keys['P']=true;g.coopTacticsInput();check(!g.coopTactics.wheel,"command wheel respects a rebound key rather than hardcoding P");g.keys['P']=false;g.keys['L']=true;g.coopTacticsInput();check(g.coopTactics.wheel,"rebound command key opens the companion wheel");g.keys['L']=false;g.coopTactics.wheel=false;

    auto host=std::make_unique<Game>(),client=std::make_unique<Game>();Game&h=*host;Game&c=*client;
    for(Game*p:{&h,&c}){p->gameMode=MODE_ZOMBIE;p->demo=false;p->state=ST_PLAY;p->player.health=100;p->player.pos=p->playerSpawn={0,0,0};p->wave=6;p->waveScaling=false;p->bounds={-25,25,-25,25};p->buildCollisionGrid();p->buildNavGrid();p->waveSupportReset();}
    bool bound=false;int port=26051;for(;port<26061&&!bound;port++)bound=h.net.host(port,true,0,"TACTICS_HOST");port--;check(bound,"real UDP tactics host binds");
    if(bound){h.waveSupportStart();h.coopTactics.epoch=h.waveSupport.epoch;h.score=2000;h.msAddBot(0,1);c.net.beginJoin(port,"127.0.0.1","TACTICS_CLIENT");
        auto pump=[&](int ms){auto end=GetTickCount64()+ms;do{Sleep(2);for(Game*p:{&h,&c}){p->netPushLocal();p->net.update(0);p->coopTacticsUpdate(.002f);}}while(GetTickCount64()<end);};
        pump(500);check(c.net.status()==NET_READY&&c.coopTactics.received,"real client receives current command/build state");
        if(c.net.status()==NET_READY){c.coopTacticsSend(tactics::DEFEND,{10,0,0});pump(350);check(h.coopTactics.order==tactics::DEFEND&&c.coopTactics.destination.x==10,"client defend command is host validated and replicated back");
            h.coopTactics.clock+=2;c.coopTacticsSend(4,{});pump(450);check(h.score==1650&&h.coopTactics.builds.size()==1&&c.coopTactics.builds.size()==1&&c.coopBuildBlocked(h.coopTactics.builds[0].pos,.34f,1.82f,0),"paid remote build creates matching physical defense on both peers");
            const std::string duplicate="MI CT "+std::to_string(h.coopTactics.epoch)+" "+std::to_string(h.net.findById(c.net.myId())->pvpLife)+" "+std::to_string(c.coopTactics.request)+" 4 0 0 0 0 0";c.net.sendModeInput(duplicate);pump(250);check(h.score==1650&&h.coopTactics.builds.size()==1,"duplicated client build request cannot charge or spawn twice");
            h.coopTactics.clock+=2;c.coopTacticsSend(7,{},h.coopTactics.builds[0].id);pump(300);
            Enemy raid;raid.type=ET_BOSS;raid.netId=991;raid.pos={0,0,-12};raid.health=400;raid.maxHealth=1000;h.enemies.push_back(raid);h.coopTactics.bosses[991].armor=0;h.coopBossSource(h.enemies.back());pump(350);
            int conduit=h.coopTactics.bosses[991].source;check(conduit>0&&c.coopTactics.bosses.count(991)&&c.coopTactics.bosses[991].source==conduit,"real UDP snapshot shares the boss summon-source phase");
            auto sourceAt=std::find_if(h.coopTactics.builds.begin(),h.coopTactics.builds.end(),[&](const tactics::Build&b){return b.id==conduit;});
            if(sourceAt!=h.coopTactics.builds.end()) {
                const Vec3 point=sourceAt->pos;c.player.pos=point+normalize(point-raid.pos)*5; pump(220);
                for(int shot=0;shot<8;shot++){h.coopTactics.clock+=.2f;const Vec3 direction=normalize(point+Vec3(0,1,0)-(c.player.pos+Vec3(0,1.5f,0)));c.coopTacticsSend(8,direction,conduit);pump(130);}
                for(auto&e:h.enemies)if(e.netId==991)h.coopBossThink(e,.01f);pump(300);
                check(h.coopTactics.bosses[991].source==0&&c.coopTactics.bosses[991].source==0&&c.coopTactics.bosses[991].stagger>0,"client gun requests destroy the host source and replicate the boss stagger");
            } else check(false,"host source exists before its client gun test");
            auto encoded=c.coopTacticsEncode();check(!c.coopTacticsDecode(encoded),"duplicate network snapshot cannot rewind a client command");}
        h.net.leave();c.net.leave();}
    g_set=saved;return failed;
}
