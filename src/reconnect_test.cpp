// Real UDP fault-injection coverage. Lease timestamps are advanced explicitly
// rather than making every regression wait 27 seconds for a disconnected body.
#include "game.h"
#include <memory>
#include <cmath>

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
    client.net.m_lastHost-=8.1f;host.update(0);client.net.update(0);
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
    body=host.find(id);body->lastHeard-=28.f;body->disconnected=true;host.update(0);
    check("expired grace releases the reserved slot and invalidates its credential",!host.find(id)&&host.m_resumeKeys.find(id)==host.m_resumeKeys.end()&&forged(credential));

    // Explicit leave is distinct from a recoverable link interruption.
    Net guest;guest.beginJoin(ntohs(address.sin_port),"127.0.0.1","EXPLICIT_LEAVE");
    DWORD stop=GetTickCount()+500;do{host.update(0);guest.update(0);Sleep(3);}while(static_cast<int>(stop-GetTickCount())>0);
    const int guestId=guest.myId();const auto oldKey=guest.m_resumeToken;guest.leave();pump(150,3);
    check("explicit BYE removes its body immediately and cannot reclaim it",guestId>0&&!oldKey.empty()&&!host.find(guestId)&&forged(oldKey));
    closesocket(stranger);client.net.leave();host.leave();
    logLine("[reconnect] %d passed, %d failed (loopback UDP; no physical two-PC claim)",passed,failed);
    return failed;
}
