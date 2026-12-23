#include "game.h"
#include "mapdef.h"
#include <memory>
#include <cmath>

int runPvpSocialNetTests(Game&) {
    int passed=0,failed=0;auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[socialnettest] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),support=std::make_unique<Game>(),enemy=std::make_unique<Game>();auto& h=*host;auto& s=*support;auto& e=*enemy;
    auto cleanup=[&](){for(auto* g:{&h,&s,&e}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;};
    const auto* map=mapDefByKey("foundry");if(!map){check("test map registered",false);cleanup();return failed;}
    for(auto* g:{&h,&s,&e}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();g->net.setPreferredTeam(g==&e?1:0);}
    h.playerName="LEADER";s.playerName="SCOUT";e.playerName="RIVAL";
    constexpr int port=25977;
    if(!h.net.host(port,false,map->id,h.playerName.c_str())){check("bind UDP session",false);cleanup();return failed;}
    h.net.setPassword("REMATCH");s.net.setJoinPassword("REMATCH");e.net.setJoinPassword("REMATCH");
    s.net.beginJoin(port,"127.0.0.1",s.playerName.c_str());e.net.beginJoin(port,"127.0.0.1",e.playerName.c_str());
    DWORD end=GetTickCount()+1100;do{for(auto* g:{&h,&s,&e})g->net.update(0);Sleep(2);}while((int)(end-GetTickCount())>0);
    check("three participants complete password-protected UDP handshake",s.net.status()==NET_READY&&e.net.status()==NET_READY&&h.net.peerCount()==3);
    if(s.net.status()!=NET_READY||e.net.status()!=NET_READY){cleanup();return failed;}
    const int hid=h.net.myId(),sid=s.net.myId(),eid=e.net.myId();
    check("chosen teams reach the host",h.net.findById(sid)->team==0&&h.net.findById(eid)->team==1);
    h.pvpStart(PVP_TDM);PvpRules oneKill=*h.pvpm.rules;oneKill.scoreLimit[PVP_TDM]=1;h.pvpm.rules=&oneKill;
    auto step=[&](float dt){for(auto* g:{&h,&s,&e}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD until=GetTickCount()+ms;do{step(0);}while((int)(until-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.05f);i++)step(.05f);drain(250);};
    drain(700);advance(2.2f);
    check("all peers enter the real match",s.pvpOn()&&e.pvpOn()&&s.pvpAppliedLife>0&&e.pvpAppliedLife>0);
    Vec3 lane;bool found=false;
    for(int z=-32;z<=32&&!found;z+=4)for(int x=-32;x<=32&&!found;x+=4){Vec3 from((float)x,0,(float)z),target=from+Vec3(0,0,-6);if(!h.circleBlocked(from.x,from.z,0,.4f,1.9f,0)&&!h.circleBlocked(target.x,target.z,0,.4f,1.9f,0)&&h.lineOfSight(from+Vec3(0,1.6f,0),target+Vec3(0,1.6f,0))){lane=from;found=true;}}
    check("real map has a valid shooting lane",found);if(!found){cleanup();return failed;}
    h.player.pos=s.player.pos=lane;e.player.pos=lane+Vec3(0,0,-6);h.player.yaw=s.player.yaw=0;e.player.yaw=PI;
    for(auto* g:{&h,&s,&e}){g->player.pitch=0;g->player.vel={};g->netPushLocal();}
    drain(400);
    for(auto* g:{&h,&s,&e})g->net.setTestImpairment(.06f,.12f,31+g->net.myId());
    s.grenadeType=GT_DRONE;s.throwGrenade();drain(600);
    check("support drone activation arrives through real UDP",h.pvpm.find(sid)->droneUntil>h.pvpm.t);
    for(int shot=0;shot<2;++shot)s.net.hitPlayer(eid,15,false,false,0);drain(600);
    check("remote confirmed damage records contribution and lowers health",std::fabs(h.pvpm.find(eid)->health-70)<.01f&&std::fabs(e.player.health-70)<.01f);
    for(int shot=0;shot<5;++shot)h.net.hitPlayer(eid,14,false,false,0);drain(1200);
    check("finishing hit ends the round exactly once",h.pvpm.over&&s.pvpm.over&&e.pvpm.over&&h.pvpm.find(hid)->kills==1&&h.pvpm.teamScore[0]==1);
    check("damage and recon assists synchronize to every peer",h.pvpm.find(sid)->teamwork.assists==1&&h.pvpm.find(sid)->teamwork.recon==1&&s.pvpm.find(sid)->teamwork.bonus==75&&e.pvpm.find(sid)->teamwork.bonus==75);
    check("remote supporter sees two small medal cards, not a kill",s.hfx.pvpMedals.cards.size()==2&&s.hfx.pvpKill.newest==0);
    const size_t medalCount=s.hfx.pvpMedals.cards.size();
    h.net.sendPvp("PTM "+std::to_string(h.pvpm.epoch)+" 1 "+std::to_string(sid)+" 0",true);drain(400);
    check("replayed medal event cannot duplicate presentation",s.hfx.pvpMedals.cards.size()==medalCount);
    check("host-owned damage totals and MVP agree on all peers",h.pvpm.summary().mvpId==s.pvpm.summary().mvpId&&s.pvpm.summary().mvpId==e.pvpm.summary().mvpId&&e.pvpm.find(sid)->damage==30);
    check("results keep the complete group connected",h.pvpPost.open&&s.pvpPost.open&&e.pvpPost.open&&s.pvpPost.lobby.p.size()==3&&h.net.peerCount()==3);
    const int oldEpoch=h.pvpm.epoch,nextMap=h.pvpPost.lobby.maps[1];
    h.pvpPostAction(1,1);s.pvpPostAction(1,1);e.pvpPostAction(1,0);s.pvpPostAction(2,1);e.pvpPostAction(2,0);drain(600);
    check("voting selects next arena without changing current map",h.pvpPost.lobby.winner()==1&&s.pvpPost.lobby.winner()==1&&h.mapIndex==map->id);
    int selectedTeam=-1;for(const auto& p:s.pvpPost.lobby.p)if(p.id==sid)selectedTeam=p.team;
    check("next-round team choice does not rewrite finished scoreboard",s.net.myTeam()==0&&s.pvpm.find(sid)->team==0&&selectedTeam==1);
    h.pvpPostAction(0,1);s.pvpPostAction(0,1);drain(400);
    check("unready opponent blocks automatic rematch",h.pvpPost.lobby.countdown<0);
    e.pvpPostAction(0,1);drain(450);check("all ready starts shared countdown",h.pvpPost.lobby.countdown>=4.9f&&s.pvpPost.lobby.countdown>=4.9f);
    e.pvpPostAction(0,0);drain(500);check("remote cancellation stops countdown everywhere",h.pvpPost.lobby.countdown<0&&s.pvpPost.lobby.countdown<0);
    e.pvpPostAction(0,1);drain(400);advance(5.5f);drain(1000);
    check("new arena loads on host and both clients",h.mapIndex==nextMap&&s.mapIndex==nextMap&&e.mapIndex==nextMap);
    check("rematch preserves sockets, identities and password",h.net.peerCount()==3&&s.net.myId()==sid&&e.net.myId()==eid&&h.net.locked()&&s.net.status()==NET_READY&&e.net.status()==NET_READY);
    check("host and clients agree on fresh epoch and cleared scoreboard",h.pvpm.epoch>oldEpoch&&h.pvpm.epoch==s.pvpm.epoch&&s.pvpm.epoch==e.pvpm.epoch&&!h.pvpm.over&&!s.pvpm.over&&s.pvpm.find(sid)->teamwork.bonus==0&&h.pvpm.find(hid)->kills==0);
    check("team choices take effect only in the new round",s.net.myTeam()==1&&e.net.myTeam()==0&&h.pvpm.find(sid)->team==1&&s.pvpm.find(sid)->team==1);
    check("all participants receive fresh health and spawn grants",h.player.health==100&&s.player.health==100&&e.player.health==100&&s.pvpAppliedLife>0&&e.pvpAppliedLife>0&&s.state==ST_PLAY&&e.state==ST_PLAY);
    s.net.sendModeInput("MI L "+std::to_string(oldEpoch)+" 999 2 0");h.net.sendPvp("PTM "+std::to_string(oldEpoch)+" 999 "+std::to_string(sid)+" 0",true);drain(500);
    check("old-round choices and medals cannot leak into the rematch",s.net.myTeam()==1&&s.hfx.pvpMedals.cards.empty()&&!h.pvpPost.open);
    // A real disconnect removes the player from the next results ready quorum.
    h.pvpm.timeLeft=0;h.pvpm.checkEnd();h.pvpSyncT=0;drain(700);
    const auto resultRows=h.pvpm.summary().rows.size();   // humans and the bots that filled the round
    s.net.leave();drain(800);
    check("disconnect updates ready roster without discarding results",h.pvpPost.lobby.p.size()==2&&resultRows>=3&&h.pvpm.summary().rows.size()==resultRows&&h.pvpm.find(sid));
    h.pvpPostAction(0,1);e.pvpPostAction(0,1);drain(500);advance(5.4f);drain(800);
    check("remaining group can rematch on the same map",!h.pvpm.over&&!e.pvpm.over&&h.mapIndex==nextMap&&e.mapIndex==nextMap&&h.net.peerCount()==2);
    cleanup();logLine("[socialnettest] ---- %d pass, %d fail ----",passed,failed);return failed;
}
