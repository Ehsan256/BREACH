// Real UDP fault-injection coverage. Lease timestamps are advanced explicitly
// rather than making every regression wait 45 seconds for a disconnected body.
#include "game.h"
#include "mapdef.h"
#include "menu_layout.h"
#include <memory>
#include <cmath>
#include <cstring>
#include <functional>

int runReconnectTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[reconnect] %s %s",ok?"PASS":"FAIL",label);};
    Net host;auto fixture=std::make_unique<Game>();Game& client=*fixture;
    if(!host.host(0,true,0,"RECONNECT_HOST")){check("bind ephemeral reconnect host",false);return failed;}
    sockaddr_in address{};int addressBytes=sizeof(address);
    getsockname(host.m_sock,reinterpret_cast<sockaddr*>(&address),&addressBytes);
    address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    host.setTestImpairment(.25f,.25f,311);client.net.setTestImpairment(.25f,.25f,991);
    client.net.beginJoin(ntohs(address.sin_port),"127.0.0.1","RECONNECT_PLAYER");
    auto pump=[&](int milliseconds,int tick){DWORD stop=GetTickCount()+milliseconds;do{host.update(0);client.net.update(0);client.netReconnectApply();Sleep(tick);}while(static_cast<int>(stop-GetTickCount())>0);};
    DWORD handshakeEnd=GetTickCount()+4000;
    do{pump(35,3);}while(client.net.status()!=NET_READY&&static_cast<int>(handshakeEnd-GetTickCount())>0);
    check("lossy duplicated initial UDP handshake issues a private host resume credential",client.net.status()==NET_READY&&!client.net.m_resumeToken.empty());
    if(client.net.status()!=NET_READY){client.net.leave();host.leave();return failed;}
    const int id=client.net.myId();const std::string credential=client.net.m_resumeToken;
    host.setTestImpairment(0,0);client.net.setTestImpairment(0,0);
    // A delayed HELLO may arrive after the connection is already healthy.
    // Inspect the host before the client can send RCA and hide a reservation.
    const int joinsBeforeRetry=host.m_joinedTotal;
    const std::string retry="HELLO RECONNECT_PLAYER "+std::to_string(NET_PROTO)+" -1 - "+credential+netRosterTag();
    const int retrySent=sendto(client.net.m_sock,retry.c_str(),static_cast<int>(retry.size()),0,reinterpret_cast<sockaddr*>(&address),sizeof(address));
    host.update(0);
    check("late authenticated HELLO cannot reserve a healthy body or count another join",retrySent==static_cast<int>(retry.size())&&host.find(id)&&!host.find(id)->disconnected&&host.m_joinedTotal==joinsBeforeRetry);
    pump(120,3);
    client.state=ST_PLAY;client.gameMode=MODE_ZOMBIE;client.player.health=43;client.player.pos={3,0,-4};
    client.curWeapon=W_M4;client.weapons[W_M4].mag=7;client.weapons[W_M4].reserve=11;client.grenades=1;
    client.weapons[W_M4].configuration.weapon=W_M4;client.weapons[W_M4].configuration.skin=8;client.weapons[W_M4].armoryConfigured=true;
    client.upg.table[id].lvl[W_M4]=3;
    client.net.pushLocal(3,0,-4,0,0,43,true,0,0,0);pump(120,3);
    host.setTestImpairment(1,0);client.net.setTestImpairment(1,0);
    host.update(0);client.net.update(0); // Drain any already-buffered packets before advancing silence leases.
    auto* body=host.find(id);body->health=43;body->alive=true;body->lastHeard-=12.1f;
    client.net.m_lastHost-=NET_HOST_SILENCE+.1f;host.update(0);client.net.update(0);
    check("packet outage reserves the existing vulnerable body and client enters reconnect",body->disconnected&&host.find(id)&&client.net.status()==NET_LOST);
    host.damageClient(id,13,0,0);
    check("disconnected co-op body takes host damage without free healing",body->health==30&&body->alive);
    client.net.setTestImpairment(0,0);
    client.net.sendModeInput("MI PING 0 0 1 0 0 0 0");
    client.net.hitPlayer(host.myId(),10,false,false,0);
    host.update(0);
    check("reserved bodies cannot submit stale gameplay inputs or firearm hits",host.evModeIn.empty()&&host.evDamage.empty()&&host.find(host.myId())->health==100);
    check("client can replace UDP transport without leaving or redeploying",client.net.reconnectTransport());
    client.net.m_reconnectNext=0; // fault-injected old connection has already exceeded the guard interval
    host.setTestImpairment(.25f,.25f,442);client.net.setTestImpairment(.25f,.25f,772);
    pump(2200,16);body=host.find(id);
    logLine("[reconnect] recovery status=%d id=%d body=%d reserved=%d localHP=%.1f hostHP=%.1f",client.net.status(),client.net.myId(),body?1:0,body&&body->disconnected?1:0,client.player.health,body?body->health:-1);
    check("loss and duplicate packets resume the same slot at different update rates",client.net.status()==NET_READY&&client.net.myId()==id&&body&&!body->disconnected&&host.peerCount()==2);
    check("reclaim restores damaged body health and position without respawn",client.player.health==30&&client.state==ST_PLAY&&length(client.player.pos-Vec3(3,0,-4))<.01f);
    check("reclaim preserves carried ammo gadgets upgrades and configured gun",client.weapons[W_M4].mag==7&&client.weapons[W_M4].reserve==11&&client.grenades==1&&client.upg.table[id].lvl[W_M4]==3&&client.weapons[W_M4].armoryConfigured&&client.weapons[W_M4].configuration.skin==8);

    host.setTestImpairment(0,0);client.net.setTestImpairment(0,0);
    SOCKET stranger=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);u_long nonblocking=1;ioctlsocket(stranger,FIONBIO,&nonblocking);
    auto forged=[&](const std::string& key){
        const auto line="HELLO RECONNECT_PLAYER "+std::to_string(NET_PROTO)+" -1 - "+key+netRosterTag();
        sendto(stranger,line.c_str(),static_cast<int>(line.size()),0,reinterpret_cast<sockaddr*>(&address),sizeof(address));
        pump(120,3);
        char response[128]={};int got=recv(stranger,response,sizeof(response)-1,0);
        return got>0&&std::string(response).find("DENY resume")==0;
    };
    check("a matching name and forged credential cannot steal an existing slot",forged(std::string(48,'f'))&&host.find(id)&&host.peerCount()==2);
    body=host.find(id);body->lastHeard-=12.1f;body->disconnected=true;
    host.damageClient(id,999,0,0);
    check("the disconnected body can die before its owner returns",!body->alive&&body->health==0);
    auto notices=[&](){int count=0;const auto expected="EV "+std::to_string(NETEV_DEATH)+" "+std::to_string(id)+" ";for(const auto& channel:host.m_rel)for(const auto& item:channel.tx.q)if(item.payload.rfind(expected,0)==0)count++;return count;};
    const int deathNotices=notices();host.damageClient(id,999,0,0);
    check("repeated lethal splash cannot announce a disconnected death twice",deathNotices==1&&notices()==deathNotices);
    client.net.reconnectTransport();client.net.m_reconnectNext=0;
    pump(1100,33);
    logLine("[reconnect] dead recovery status=%d state=%d health=%.1f id=%d ammo=%d/%d",client.net.status(),client.state,client.player.health,client.net.myId(),client.weapons[W_M4].mag,client.weapons[W_M4].reserve);
    check("reclaiming a dead body cannot grant movement a new life or ammunition",client.net.status()==NET_READY&&client.state==ST_DEAD&&client.player.health==0&&client.net.myId()==id&&client.weapons[W_M4].mag==7&&client.weapons[W_M4].reserve==11);
    body=host.find(id);body->lastHeard-=NET_SLOT_GRACE+1;body->disconnected=true;host.update(0);
    check("expired grace releases the reserved slot and invalidates its credential",!host.find(id)&&host.m_resumeKeys.find(id)==host.m_resumeKeys.end()&&forged(credential));

    // A crashed game comes back with no resume key: same PC and name take over the silent seat, a talking player is never replaced.
    {
        auto wait=[&](Net& g,int ms){const DWORD stop=GetTickCount()+ms;do{host.update(0);g.update(0);Sleep(3);}while(static_cast<int>(stop-GetTickCount())>0);};
        const int capacity=host.m_maxPlayers;host.m_maxPlayers=2;
        Net crashed,restarted,third;crashed.beginJoin(ntohs(address.sin_port),"127.0.0.1","CRASHED");wait(crashed,500);
        const int oldId=crashed.myId();third.beginJoin(ntohs(address.sin_port),"127.0.0.1","CRASHED");wait(third,500);
        check("a full match still refuses a namesake while the player is connected",crashed.status()==NET_READY&&third.status()==NET_FAILED&&host.find(oldId)&&host.peerCount()==2);
        crashed.setTestImpairment(1,0);host.find(oldId)->lastHeard-=NET_PEER_SILENCE+.1f;host.update(0);
        restarted.beginJoin(ntohs(address.sin_port),"127.0.0.1","CRASHED");wait(restarted,500);
        const auto* again=host.find(restarted.myId());
        check("a restarted game gets its seat and name back in a full match",restarted.status()==NET_READY&&restarted.myId()!=oldId&&!host.find(oldId)&&host.peerCount()==2&&again&&again->name=="CRASHED");
        restarted.leave();wait(crashed,60);crashed.leave();third.leave();host.m_maxPlayers=capacity;
        host.setPassword("RIGHT");Net guest;guest.setJoinPassword("OLD");g_netNeedPassword=false;
        guest.beginJoin(ntohs(address.sin_port),"127.0.0.1","LOCKED_OUT");wait(guest,600);
        check("a password left over from another host is dropped and asked for again",guest.status()==NET_FAILED&&guest.m_joinPw.empty()&&g_netNeedPassword&&host.peerCount()==1);
        g_netNeedPassword=false;guest.leave();host.setPassword("");
    }

    // Explicit leave is distinct from a recoverable link interruption.
    Net guest;guest.beginJoin(ntohs(address.sin_port),"127.0.0.1","EXPLICIT_LEAVE");
    DWORD stop=GetTickCount()+500;do{host.update(0);guest.update(0);Sleep(3);}while(static_cast<int>(stop-GetTickCount())>0);
    const int guestId=guest.myId();const auto oldKey=guest.m_resumeToken;guest.leave();pump(150,3);
    check("explicit BYE removes its body immediately and cannot reclaim it",guestId>0&&!oldKey.empty()&&!host.find(guestId)&&forged(oldKey));
    closesocket(stranger);client.net.leave();host.leave();

    // The host goes away for good. Every case must end in the main menu of the same
    // process, with nothing left that stops the next host or join.
    if(const MapDef* arena=mapDefByKey("foundry")) {
        auto hostGame=std::make_unique<Game>(),secondGame=std::make_unique<Game>(),guestGame=std::make_unique<Game>();
        Game& h=*hostGame;Game& n=*secondGame;Game& c=*guestGame;
        for(Game* g:{&h,&n,&c}){g->mute=true;g->demo=false;g->hostilesEnabled=false;g->mapIndex=arena->id;g->buildLevel();g->resetGame();g->state=ST_MENU;}
        auto run=[&](Game* server,float dt,int frames,const std::function<bool()>& done){
            const DWORD start=GetTickCount(); // a condition gets real time: handshakes and level builds do not follow dt
            for(int i=0;i<frames||(done&&GetTickCount()-start<10000);i++) {
                for(Game* g:{server,&c})if(g){g->frameTime=dt;g->update(dt);std::memset(g->pressed,0,sizeof(g->pressed));g->clicked=false;}
                Sleep(2);
                if(done&&done())return true;
            }
            return !done;
        };
        auto serve=[&](Game& g,bool started){
            g.pvpStop();g.net.leave();g.net.setTestImpairment(0,0);g.resetGame();
            g.pvpSel=PVP_TDM;g.pvpBotCount=0;g.netMode=1;g.gameMode=started?MODE_PRACTICE:MODE_DEATHMATCH;g.state=started?ST_PLAY:ST_MENU;
            if(!g.net.host(0,false,arena->id,"LEAVING_HOST"))return false;
            g.net.configureSession(arena->id,false,0,MODE_DEATHMATCH,PVP_TDM,DIFF_REGULAR,0,started,g.matchApplied);
            return !started||g.pvpStart(PVP_TDM);
        };
        // The same path the server browser uses: join, adopt the session, deploy, enter the match.
        auto enter=[&](Game& g){
            c.lobbyJoin("127.0.0.1",g.net.hostPort());
            return run(&g,.02f,400,[&]{return c.net.status()==NET_READY&&c.state!=ST_MENU&&c.pvpOn()&&c.pvpm.epoch==g.pvpm.epoch;});
        };
        auto finish=[&](Game& g){g.pvpm.forceEnd();return run(&g,.02f,400,[&]{return c.pvpOn()&&c.pvpm.over&&c.pvpPost.open;});};
        auto home=[&]{return c.state==ST_MENU&&c.mu.page==PG_MAIN&&!c.net.active()&&c.net.status()==NET_IDLE&&!c.pvpOn()&&!c.pvpm.over&&c.pvpm.epoch==0&&
            !c.mouseCaptured&&!c.netAutoDeploy&&c.netChoice==0&&!c.armoryVisible();};

        check("a client joins, plays and reaches the results screen",serve(h,true)&&enter(h)&&finish(h));
        h.net.leave();run(nullptr,.02f,10,nullptr);
        check("a host leaving after the match is announced at once and the results stay readable",
            c.net.status()==NET_FAILED&&c.net.sessionEnded()&&c.state!=ST_MENU&&c.pvpm.over&&c.sessionEndLeft()>0);
        c.inputKey(VK_ESCAPE,true,false);run(nullptr,.02f,1,nullptr);
        check("Escape on the results screen returns to a clean main menu",home()&&!c.menuNotice.empty());

        check("the same process joins a different host and enters its match",serve(n,true)&&enter(n));
        check("the second match also reaches its results",finish(n));
        n.net.setTestImpairment(1,0);n.net.leave();n.net.setTestImpairment(0,0); // crash or pulled cable: no goodbye
        c.net.m_lastHost-=NET_HOST_SILENCE+.1f;run(nullptr,.02f,3,nullptr);
        check("silence after the match is shown as a lost link, not as the end",c.net.status()==NET_LOST&&c.state!=ST_MENU&&c.sessionEndLeft()<0);
        c.inputKey(VK_RETURN,true,false);run(nullptr,.02f,1,nullptr);
        check("Enter leaves the results without waiting for the reconnect grace",home());

        check("a third session starts after a timeout",serve(h,true)&&enter(h)&&finish(h));
        c.armoryOpen();const bool editing=c.pvpPost.loadouts;
        h.net.leave();run(nullptr,.1f,40,nullptr);const bool waited=c.state!=ST_MENU;run(nullptr,.1f,80,nullptr);
        check("an idle player with Loadouts open is returned automatically",editing&&waited&&home());

        check("a fourth session is live",serve(n,true)&&enter(n)&&!c.pvpm.over);
        n.net.setTestImpairment(1,0);n.net.leave();n.net.setTestImpairment(0,0);
        c.net.m_lastHost-=NET_HOST_SILENCE+.1f;run(nullptr,.02f,3,nullptr);const bool reconnecting=c.net.status()==NET_LOST;
        run(nullptr,.1f,60,nullptr);const bool held=c.net.status()==NET_LOST&&c.state!=ST_MENU;
        c.net.m_reconnectStarted-=20.1f;run(nullptr,.1f,60,nullptr);
        check("a live match keeps the reconnect grace, then returns to the menu",reconnecting&&held&&home());

        const bool lobbyUp=serve(h,false);c.lobbyJoin("127.0.0.1",h.net.hostPort());
        const bool seatedInLobby=run(&h,.02f,400,[&]{return c.net.status()==NET_READY&&c.mu.page==PG_MULTI;});
        c.net.m_lastHost-=NET_HOST_SILENCE+.1f;c.net.m_status=NET_LOST;
        if(auto* seat=h.net.find(c.net.myId())){seat->lastHeard-=NET_PEER_SILENCE+.1f;}
        const bool relinked=run(&h,.02f,400,[&]{return c.net.status()==NET_READY&&!c.net.reconnectPending&&h.net.peerCount()==2&&!h.net.find(c.net.myId())->disconnected;});
        check("a short dropout in the lobby leaves the player in the lobby",lobbyUp&&seatedInLobby&&relinked&&c.state==ST_MENU&&c.mu.page==PG_MULTI);
        c.net.leave();run(&h,.02f,20,nullptr);

        const bool ended=serve(h,true);h.pvpm.forceEnd();
        const bool shown=ended&&run(&h,.02f,60,[&]{return h.pvpPost.open;});
        c.lobbyJoin("127.0.0.1",h.net.hostPort());
        const bool late=run(&h,.02f,400,[&]{return c.net.status()==NET_READY&&c.state!=ST_MENU&&c.pvpOn()&&c.pvpm.over&&c.pvpPost.open&&c.pvpPost.lobby.p.size()==2;});
        check("a player who joins during the results reaches the results screen",shown&&late&&h.pvpPost.lobby.p.size()==2);
        const int before=h.pvpm.epoch;h.pvpPostAction(0,1);c.pvpPostAction(0,1);
        const bool rematch=late&&run(&h,.05f,400,[&]{return !h.pvpm.over&&h.pvpm.epoch!=before&&c.pvpm.epoch==h.pvpm.epoch&&!c.pvpm.over&&c.pvpAppliedLife>0;});
        check("and can ready up for the rematch",rematch);
        c.pvpStop();c.net.leave();c.resetGame();c.state=ST_MENU;c.netChoice=0;run(&h,.02f,20,nullptr);

        const bool lobbyOpen=serve(h,false);c.lobbyJoin("127.0.0.1",h.net.hostPort());
        const bool waiting=run(&h,.02f,400,[&]{return c.net.status()==NET_READY&&c.mu.page==PG_MULTI;});
        h.net.leave();run(nullptr,.02f,10,nullptr);
        check("a host closing the lobby sends its guests to the main menu",lobbyOpen&&waiting&&home()&&!c.menuNotice.empty());

        const bool opened=serve(c,false);n.net.beginJoin(c.net.hostPort(),"127.0.0.1","FORMER_HOST");
        for(int i=0;i<300&&n.net.status()!=NET_READY;i++){c.net.update(0);n.net.update(0);Sleep(2);}
        check("a player whose host left can host the next session",opened&&n.net.status()==NET_READY&&c.net.peerCount()==2);
        for(Game* g:{&h,&n,&c}){g->pvpStop();g->net.leave();}

        // A dedicated server only rebuilds its socket between maps; its clients rejoin by themselves.
        Net server,guest;server.host(0,false,arena->id,"ROTATION");guest.beginJoin(server.hostPort(),"127.0.0.1","ROTATING");
        auto both=[&](int turns){for(int i=0;i<turns;i++){server.update(0);guest.update(0);Sleep(2);}};
        for(int i=0;i<20&&guest.status()!=NET_READY;i++)both(50);
        const bool seated=guest.status()==NET_READY;
        server.announceNextMap(arena->id);both(60);server.leave();both(20);
        check("an announced map change is not mistaken for the host leaving",seated&&guest.status()==NET_READY&&guest.evNextMap==arena->id);
        guest.leave();
    } else check("host departure arena is available",false);
    logLine("[reconnect] %d passed, %d failed (loopback UDP; no physical two-PC claim)",passed,failed);
    return failed;
}
