#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <sstream>
#define private public
#include "game.h"
#undef private

int runHostHandoffTests(Game&) {
 int passed=0,failed=0;auto check=[&](bool ok,const char* name){(ok?passed:failed)++;logLine("[hosthandoff] %s %s",ok?"PASS":"FAIL",name);};
 const Settings settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;const auto upgrades=g_upgLocal;prog::g_profReadOnly=true;
 auto hptr=std::make_unique<Game>(),aptr=std::make_unique<Game>(),bptr=std::make_unique<Game>();Game& h=*hptr;Game& a=*aptr;Game& b=*bptr;
 auto configure=[&](Game& g,bool lobby){g.net.leave();g.resetGame();g.gameMode=MODE_SURVIVAL;g.mapIndex=0;g.state=lobby?ST_MENU:ST_PLAY;g.player.health=100;g.player.onGround=true;g.wave=lobby?0:6;g.waveClear=!lobby;g.waveClearTimer=7;g.toSpawn=0;g.pendingSpawns.clear();g.enemies.clear();g.eProjs.clear();g.grenadesList.clear();g.hostHandoffTick();};
 auto pump=[&](int milliseconds,bool candidate=true){const auto end=GetTickCount64()+milliseconds;do{for(Game* g:{&h,&a,&b}){if(g==&a&&!candidate)continue;g->netPushLocal();g->net.update(0);g->hostHandoffTick();}Sleep(2);}while(GetTickCount64()<end);};
 auto join=[&](bool lobby){for(Game* g:{&h,&a,&b})configure(*g,lobby);bool okay=h.net.host(0,true,0,"HANDOFF_HOST");if(!okay)return false;const int port=h.net.hostPort();a.net.beginJoin(port,"127.0.0.1","HANDOFF_A");b.net.beginJoin(port,"127.0.0.1","HANDOFF_B");pump(700);return a.net.status()==NET_READY&&b.net.status()==NET_READY;};
 auto start=[&](){for(int i=0;i<30;i++){if(h.hostHandoffBegin(a.net.myId()))return true;pump(20);}return false;};
 check(join(true),"three real UDP participants join an unstarted co-op lobby");
 if(a.net.status()==NET_READY&&b.net.status()==NET_READY){const int aid=a.net.myId(),bid=b.net.myId();a.weapons[W_M4].mag=7;b.weapons[W_M4].mag=11;
  check(h.hostHandoffSafe()&&start(),"only the current host starts a transfer to an existing connected participant");
  // A prepare arriving inside the ordinary menu pump must stop the rest of
  // that same frame before session settings or a deploy action can run.
  a.net.sessionFresh=true;a.net.sessionMode=MODE_ZOMBIE;a.net.sessionDifficulty=DIFF_REGULAR;
  h.net.update(0);a.updateMenu(.016f);
  check(a.net.handoffBusy()&&a.net.sessionFresh&&a.gameMode==MODE_SURVIVAL,"prepare received by the normal menu pump freezes the same frame before session or deploy actions");a.net.sessionFresh=false;
  const auto transaction=h.net.m_handoff.transaction;const auto before=h.net.m_handoff.phase;sockaddr_in attacker{};attacker.sin_family=AF_INET;attacker.sin_addr.s_addr=htonl(INADDR_LOOPBACK);attacker.sin_port=htons(1);
  h.net.handoffHandle(("NHD "+transaction+" "+std::to_string(aid)+" invalid").c_str(),attacker,0);
  check(h.net.m_handoff.phase==before,"spoofed sender and invalid proof cannot abort an authenticated transfer");pump(2200);
  check(a.net.isHost()&&a.net.myId()==aid&&b.net.role()==NET_CLIENT&&b.net.myId()==bid&&!h.net.active(),"prepare acknowledge commit preserves IDs and retires the original coordinator");
  check(a.weapons[W_M4].mag==7&&b.weapons[W_M4].mag==11,"lobby handoff never deploys or refills either participant's private weapon");
  check(a.net.players().size()==2&&b.net.players().size()==2&&a.net.findById(bid)&&!a.net.findById(1),"new coordinator owns the canonical remaining-member roster");
  auto newcomer=std::make_unique<Game>();newcomer->gameMode=MODE_SURVIVAL;newcomer->state=ST_MENU;const auto endpoint="127.0.0.1:"+std::to_string(a.net.hostPort());newcomer->net.beginJoin(25900,endpoint.c_str(),"HANDOFF_NEW");
  const auto end=GetTickCount64()+700;do{a.net.update(0);b.net.update(0);newcomer->net.update(0);Sleep(2);}while(GetTickCount64()<end);
  check(newcomer->net.status()==NET_READY&&newcomer->net.myId()>std::max(aid,bid),"explicit IPv4 port join reaches the promoted socket with a fresh noncolliding ID");newcomer->net.leave();
 }
 check(join(false),"fresh real UDP co-op participants join the intermission fixture");
 if(a.net.status()==NET_READY&&b.net.status()==NET_READY){
  const int aid=a.net.myId(),bid=b.net.myId();h.net.sessionStarted=a.net.sessionStarted=b.net.sessionStarted=true;
  h.score=1700;h.kills=35;h.headshots=9;h.gunUpgradeTier=2;h.difficulty=DIFF_REGULAR;h.gameTime=180;h.hfx.runT0=10;
  static_cast<pve::Plan&>(h.pveBalance)=pve::plan(6,false,3,1,.94f,nullptr);h.pveBalance.wave=6;h.pveBalance.mode=MODE_SURVIVAL;h.pveBalance.seq=3;h.pveBalance.result.seconds=48;h.pveBalance.result.damage=140;h.pveBalance.result.downs=1;h.pveBalance.result.budget=15;h.pveBalance.result.humans=3;
  h.botRoster={{20,0,2}};Enemy ally;ally.netId=77;ally.coopBotId=20;ally.health=75;ally.maxHealth=150;ally.pos={2,0,2};ally.operatorId=0;ally.operatorWeapon=W_M4;h.enemies={ally};h.nextEnemyNetId=144;h.throwNext=211;h.throwRequests[aid]=12;a.throwDead[1]=1;a.throwDead[210]=1;
  h.air.spentLife[aid]=1;h.gunship.usage[aid]={1,1};AntiAirUnit launcher;launcher.owner=aid;launcher.life=1;launcher.ammo=1;h.antiAir.units[aid]=launcher;
  a.player.health=74;a.player.armor=21;a.weapons[W_M4].mag=5;a.weapons[W_M4].reserve=11;b.weapons[W_M4].mag=13;b.weapons[W_M4].reserve=17;a.dshk.charges=1;a.dshk.ammo=37;a.dshk.health=123;
  h.dshkRemotes[aid]=a.dshk;h.dshkRemotes[aid].life=1;h.dshkRemotes[aid].ammo=31;h.dshkRemotes[aid].health=110;h.dshkEpoch=120;
  pump(250);h.waveClear=false;check(!h.hostHandoffSafe()&&!h.hostHandoffBegin(aid),"combat cannot initiate authority transfer");h.waveClear=true;
  a.upg.pendingT=1;check(!a.hostHandoffReady(),"a participant with an unresolved purchase cannot acknowledge preparation");a.upg.pendingT=0;
  const auto payload=h.hostHandoffEncode();check(a.hostHandoffValidate(payload)&&!a.hostHandoffValidate(payload+" garbage"),"authoritative handoff snapshot validates atomically and rejects trailing data");
  check(start(),"safe cleared intermission begins the authenticated transfer");
  a.net.sendModeInput("MI DSK 120 1 99 F 0 0");a.net.sendRel(a.net.m_hostAddr,"UP B 0 0");pump(80);
  check(h.score==1700&&h.net.evModeIn.empty()&&h.net.evUpg.empty(),"gameplay and purchase intents cannot advance while transfer authority is frozen");pump(2120);
  check(a.net.isHost()&&!h.net.active()&&b.net.myId()==bid&&a.wave==6&&a.waveClear&&a.score==1700&&a.kills==35&&a.gunUpgradeTier==2,"promoted host continues exact wave points kills upgrades and intermission");
  check(a.player.health==74&&a.player.armor==21&&a.weapons[W_M4].mag==5&&a.weapons[W_M4].reserve==11&&b.weapons[W_M4].mag==13&&b.weapons[W_M4].reserve==17,"promotion and follower endpoint change preserve depleted private health armor and ammunition");
  check(a.enemies.size()==1&&a.enemies[0].coopBotId==20&&a.enemies[0].health==75&&!a.enemies[0].passive&&a.enemies[0].speed==3.8f&&a.nextEnemyNetId==144,"friendly companion becomes authoritative without healing or duplicating its identity");
  check(a.air.spentLife[aid]==1&&a.gunship.usage[aid].used==1&&a.antiAir.units[aid].ammo==1&&a.dshk.charges==1&&a.dshk.ammo==31&&a.dshk.health==110,"per-life aircraft launcher and mounted-gun resource ledgers survive promotion");
  check(a.throwNext==211&&a.throwRequests[aid]==12&&a.throwDead.count(a.throwNext)==0,"projectile identity and request serials advance beyond retained explosion tombstones");
  check(a.pveBalance.humans==3&&std::fabs(a.pveBalance.result.damage-140)<.01f&&a.pveBalance.result.downs==1,"frozen adaptive plan and performance history survive until the next wave recalculation");
 }
 check(join(true),"fresh lobby joins for precommit timeout validation");
 if(a.net.status()==NET_READY&&b.net.status()==NET_READY){check(start(),"timeout scenario enters prepare");pump(8300,false);check(h.net.isHost()&&!h.net.handoffBusy()&&h.net.players().size()==3,"unreachable candidate aborts before commit while original authority and members remain intact");}
 if(h.net.isHost()){h.net.m_handoff.phase=2;h.net.m_handoff.deadline=h.net.m_lastNow-1;h.net.handoffTick(h.net.m_lastNow);check(!h.net.active()&&h.net.handoffRetired,"postcommit outage ends the session safely instead of freezing indefinitely");}
 for(Game* g:{&h,&a,&b})g->net.leave();g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_upgLocal=upgrades;
 logLine("[hosthandoff] ---- %d pass, %d fail ----",passed,failed);return failed;
}
