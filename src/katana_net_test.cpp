#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private

int runKatanaNetTests(Game&) {
    int failed=0,passed=0;Net net;std::vector<int> applied;bool cover=true;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[katananet] %s %s",ok?"PASS":"FAIL",name);};
    auto reset=[&]() {
        net.m_role=NET_HOST;net.m_status=NET_READY;net.m_id=1;net.m_coop=false;net.m_ffa=false;net.pvpHealth=true;net.pvpEpoch=9;
        net.m_players.clear();net.m_peers.clear();net.m_cleave.clear();net.m_hist.clear();applied.clear();cover=true;
        for(int id=1;id<=5;id++) {
            NetPlayer player;player.id=id;player.team=id==2||id==4?0:1;player.local=id==1;
            player.pvpLife=id==2?3:5;player.alive=true;player.health=100;player.weapon=id==2?W_KATANA:W_M4;
            player.addr.sin_family=AF_INET;player.addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);player.addr.sin_port=htons((u_short)(30000+id));
            player.x=id==1?2.f:id==3?-2.f:0.f;player.z=id==2?0.f:-1.5f;
            net.m_players.push_back(player);
            if(!player.local)net.m_peers.push_back(player.addr); // Authenticate the fixture through the real admission gate.
        }
        net.meleeCover=[&](int,int){return cover;};
        net.hitGate=[&](int,int target,float,bool,int){applied.push_back(target);return false;};
    };
    armory::WeaponConfig katana;katana.weapon=W_KATANA;const auto token=netArmoryEncode(katana);
    auto report=[&](int victim,float now,bool cleave=true,int sourceLife=3,int targetLife=5,float damage=220,int head=0,bool spoof=false) {
        char line[160];snprintf(line,sizeof line,"HP 2 %d %.1f %d 9 %d %d %d %d %s",victim,damage,head,sourceLife,targetLife,cleave?1:0,W_KATANA,token.c_str());
        sockaddr_in sender=net.find(2)->addr;if(spoof)sender.sin_port=htons(31000);
        net.handle(line,sender,now);
    };
    reset();report(1,100);
    check("owned katana cleave accepts a lateral enemy within the full frontal sweep",applied.size()==1&&applied[0]==1);
    report(1,100.05f);
    check("duplicate victim is rejected within one cleave",applied.size()==1);
    report(3,100.1f);
    check("one cleave can hit a second enemy rather than using the firearm aim line",applied.size()==2&&applied[1]==3);
    report(5,100.4f);report(5,104.99f);
    check("additional contacts after the attack window wait for the five-second cooldown",applied.size()==2);
    report(1,105.01f);
    check("a new cleave can hit the same victim after cooldown",applied.size()==3);
    net.find(2)->pvpLife=4;report(3,105.1f,true,4);
    check("a new authoritative life does not inherit a previous life attack window",applied.size()==4);

    reset();report(1,100,true,3,5,220,0,true);
    check("a different UDP sender cannot report another owner's cleave",applied.empty());
    reset();report(1,100,true,2);report(1,100,true,3,4);
    check("stale shooter and target lives are rejected",applied.empty());
    reset();net.pvpEpoch=10;report(1,100);
    check("stale match epoch is rejected",applied.empty());
    reset();cover=false;report(1,100);
    check("host terrain cover rejects a cleave even when distance and cone pass",applied.empty());
    cover=true;report(1,100.1f);
    check("a rejected covered hit does not consume a legitimate attack window",applied.size()==1);
    reset();net.meleeCover=nullptr;report(1,100);
    check("remote katana damage fails closed without a host cover validator",applied.empty());
    reset();net.find(2)->weapon=W_M4;report(1,100);
    check("a firearm owner cannot request katana area damage",applied.empty());
    reset();report(1,100,true,3,5,221);report(1,100,true,3,5,220,1);
    check("excess cleave damage and invented headshots are rejected",applied.empty());
    reset();net.find(1)->x=0;net.find(1)->z=3;report(1,100);
    check("targets behind the fixed frontal arc are rejected",applied.empty());
    reset();net.find(1)->x=0;net.find(1)->z=-7;report(1,100);
    check("targets beyond the dash and sword reach are rejected",applied.empty());
    reset();net.find(1)->y=3;report(1,100);
    check("cleave cannot reach a different storey",applied.empty());
    reset();report(4,100);
    check("team protection remains active for the area attack",applied.empty());
    reset();net.find(2)->alive=false;report(1,100);
    check("a dead owner cannot request a cleave",applied.empty());
    reset();report(1,100,false,3,5,85);
    check("ordinary katana accepts a lateral melee contact without a narrow hitscan test",applied.size()==1);
    reset();net.find(1)->x=0;net.find(1)->z=-5;report(1,100,false,3,5,85);
    check("ordinary katana retains its shorter melee reach",applied.empty());
    reset();net.evHitBots.clear();sockaddr_in owner=net.find(2)->addr;
    net.handle(("HB 2 77 220 0 1 "+std::to_string(W_KATANA)+" 9 3 "+token).c_str(),owner,100);net.handle(("HB 2 78 85 0 0 "+std::to_string(W_KATANA)+" 9 3 "+token).c_str(),owner,100);
    check("bot hit transport retains explicit weapon, life and cleave flags",net.evHitBots.size()==2&&net.evHitBots[0].cleave&&!net.evHitBots[1].cleave&&net.evHitBots[0].weapon==W_KATANA&&net.evHitBots[0].life==3&&net.evHitBots[0].epoch==9);
    net.evHitBots.clear();net.handle(("HB 2 77 221 0 1 "+std::to_string(W_KATANA)+" 9 3 "+token).c_str(),owner,100);net.handle(("HB 2 77 220 1 1 "+std::to_string(W_KATANA)+" 9 3 "+token).c_str(),owner,100);
    sockaddr_in stranger=owner;stranger.sin_port=htons(32000);net.handle(("HB 2 77 220 0 1 "+std::to_string(W_KATANA)+" 9 3 "+token).c_str(),stranger,100);
    check("bot cleave rejects excess damage, headshot flags and foreign senders",net.evHitBots.empty());
    reset();bool negativeTarget=false;net.meleeCover=[&](int,int target){negativeTarget|=target<0;return true;};
    bool first=net.katanaBotAccept(2,77,{2,0,-1.5f},220),duplicate=net.katanaBotAccept(2,77,{2,0,-1.5f},220);
    bool second=net.katanaBotAccept(2,78,{-2,0,-1.5f},220);
    check("bot victims share cleave cooldown/dedup and resolve cover with negative target IDs",first&&!duplicate&&second&&negativeTarget);
    reset();report(1,100);net.leave();
    check("leaving clears cleave windows and the host cover callback",net.m_cleave.empty()&&!net.meleeCover);
    net.m_role=NET_OFF;
    logLine("[katananet] ---- %d pass, %d fail ----",passed,failed);return failed;
}
