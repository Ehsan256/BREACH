#include "game.h"
#include <algorithm>
#include <memory>
#include <sstream>

int runSquadSupportTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](bool ok,const char* name){(ok?passed:failed)++;logLine("[squadtest] %s %s",ok?"PASS":"FAIL",name);};
    squad::State state;state.epoch=81;
    squad::Request q;q.epoch=81;q.life=4;q.sequence=1;q.kind=squad::AMMO;q.pos={0,1,0};
    auto accept=[&](const squad::Request& request,int id=2,bool active=true,bool down=false){return squad::accept(state,id,request,4,{},active,down,-36,36,-36,36);};
    check(accept(q),"valid current-life squad request is eligible");
    auto invalid=q;invalid.epoch=80;check(!accept(invalid),"previous deployment requests are rejected");
    invalid=q;invalid.life=3;check(!accept(invalid),"dead-life requests cannot create a new life marker");
    check(!accept(q,63,false,false)&&!accept(q,0),"dead senders and invalid owner ids are rejected");
    invalid=q;invalid.pos={999,0,0};check(!accept(invalid),"far-away and out-of-map positions are rejected");
    invalid=q;invalid.pos={10,0,0};check(!accept(invalid),"ammo requests cannot impersonate a remote supply location");
    invalid=q;invalid.kind=squad::HELP;check(accept(invalid,2,false,true),"downed players can request help without claiming to be alive");
    squad::Request decoded;
    check(squad::decodeRequest("MI PING 81 4 1 4 0 1 0",decoded)&&decoded.life==4,"strict request codec preserves life and marker location");
    check(!squad::decodeRequest("MI PING 81 4 1 4 nan 1 0",decoded)&&!squad::decodeRequest("MI PING 81 4 1 4 0 1 0 extra",decoded)&&!squad::decodeRequest("MI PING 81 4 -1 4 0 1 0",decoded),"NaN truncated extra-field and negative-sequence requests reject");
    squad::Ping ping;ping.owner=2;ping.sequence=1;ping.kind=squad::AMMO;ping.pos={0,1,0};
    check(squad::receive(state,81,ping)&&!squad::receive(state,81,ping),"a duplicated reliable marker is applied once");
    state.next[2]=state.clock+.85f;q.sequence=2;check(!accept(q),"host rate limit applies independently of request sequence");
    squad::expire(state,1);squad::expire(state,1);squad::expire(state,1);squad::expire(state,1);
    check(accept(q),"legitimate requests resume after cooldown");
    ping.sequence=2;ping.kind=squad::HELP;squad::receive(state,81,ping);
    check(state.pings.size()==1&&state.pings[0].kind==squad::HELP,"new requests replace one owner's marker instead of flooding HUD");
    int epoch,map,mode;squad::Ping wire;
    check(squad::decodePing(squad::encodePing(81,2,MODE_ZOMBIE,ping),epoch,map,mode,wire)&&epoch==81&&map==2&&mode==MODE_ZOMBIE&&wire.owner==2,"host snapshot round-trip includes deployment map mode and authenticated owner");
    state.generation=19;squad::Ping hello;squad::receive(state,82,hello);
    check(state.epoch==82&&state.generation==19&&state.pings.empty()&&!squad::receive(state,81,ping),"new host epoch clears markers but retains transport generation and rejects stale snapshots");
    ping.sequence=1;squad::receive(state,82,ping);for(int i=0;i<61;i++)squad::expire(state,.25f);
    check(state.pings.empty(),"help markers expire when their owner stops requesting assistance");
    check(squad::threatSound(ZK_SPITTER)!=squad::threatSound(ZK_TANK)&&squad::threatSound(ZK_TANK)!=squad::threatSound(ZK_VOLATILE)&&squad::threatSound(ZK_SHAMBLER)==-1,"special threats use distinct recognizable sound families while common zombies stay quiet");

    const auto saved=g_set;g_set=Settings();
    check(g_set.key[ACT_PING]==VK_MBUTTON&&std::string(actionName(ACT_PING)).find("PING")!=std::string::npos,"squad ping has a discoverable rebindable middle-mouse action");
    g_set=saved;
    auto host=std::make_unique<Game>();Game& h=*host;
    h.state=ST_PLAY;h.gameMode=MODE_PRACTICE;h.player.pos={};h.player.health=100;h.squadReset();
    h.pickups.push_back(Pickup());h.pickups.back().pos={0,0,-4};
    auto request=[&](int sequence,int kind,const Vec3& p,int life=0) {
        std::ostringstream out;out<<"MI PING "<<h.squadState.epoch<<' '<<life<<' '<<sequence<<' '<<kind<<' '<<p.x<<' '<<p.y<<' '<<p.z;return out.str();
    };
    check(h.squadInput(1,request(1,squad::ENEMY,{0,.2f,-4}))&&h.squadState.pings.back().kind==squad::SUPPLY,
        "world authority derives supply label even when request falsely labels an enemy");
    check(!h.squadInput(62,request(1,squad::AMMO,{0,1,0})),"a fabricated sender absent from the actual roster cannot ping");
    for(int i=0;i<4;i++)squad::expire(h.squadState,.25f);
    AABB wall;wall.mn={-2,0,-3};wall.mx={2,4,-2};h.colliders.push_back(wall);h.buildCollisionGrid();
    check(!h.squadInput(1,request(2,squad::OBJECTIVE,{0,1,-4})),"host world collision rejects contacts through solid cover");
    h.colliders.clear();h.buildCollisionGrid();
    // Actual UDP transport checks sender authentication and team-only host delivery.
    Net ally,rival;ally.setPreferredTeam(0);rival.setPreferredTeam(1);
    int port=26986;bool opened=false;
    for(int i=0;i<4&&!opened;i++){port=26986+i;opened=h.net.host(port,false,0,"SQUAD HOST");}
    check(opened,"squad regression opens a real UDP session");
    if(opened) {
        h.net.setPassword("SQUAD");ally.setJoinPassword("SQUAD");rival.setJoinPassword("SQUAD");
        ally.beginJoin(port,"127.0.0.1","ALLY");rival.beginJoin(port,"127.0.0.1","RIVAL");
        auto pump=[&](int milliseconds,bool requests) {
            const DWORD until=GetTickCount()+milliseconds;
            do{h.net.update(0);ally.update(0);rival.update(0);if(requests)h.squadNetPump();Sleep(2);}while((int)(until-GetTickCount())>0);
        };
        pump(850,false);
        const bool joined=ally.status()==NET_READY&&rival.status()==NET_READY&&h.net.peerCount()==3;
        check(joined,"both clients complete password-authenticated handshake");
        if(joined) {
            const int aid=ally.myId(),rid=rival.myId();h.net.setAssignedTeam(aid,0);h.net.setAssignedTeam(rid,1);
            auto* peer=h.net.findById(aid);peer->x=peer->y=peer->z=0;peer->alive=true;
            h.squadState.seen[aid]=0;h.squadState.next[aid]=0;
            ally.evPvp.clear();rival.evPvp.clear();
            const std::string line=request(1,squad::AMMO,{0,1,0},peer->pvpLife);
            ally.sendModeInput(line);pump(450,true);
            auto count=[](const Net& n){return std::count_if(n.evPvp.begin(),n.evPvp.end(),[](const std::string& s){return s.rfind("SQP ",0)==0;});};
            check(h.squadState.seen[aid]==1&&count(ally)==1,"real reliable client request resolves to its authenticated sender and returns one marker");
            check(count(rival)==0,"enemy team never receives teammate squad-marker traffic");
            const auto size=h.squadState.pings.size();ally.sendModeInput(line);pump(220,true);
            check(h.squadState.pings.size()==size&&count(ally)==1,"replayed reliable input cannot duplicate a visible marker");
            ally.sendModeInput(request(2,squad::AMMO,{1000,1,0},peer->pvpLife));pump(220,true);
            check(h.squadState.seen[aid]==1,"actual network request with impossible position cannot advance authoritative marker state");
            // A client cannot call the host-only publication API to forge SQP for another participant.
            rival.sendPvp(squad::encodePing(h.squadState.epoch,0,MODE_PRACTICE,ping),true);pump(180,true);
            check(count(ally)==1,"client-side host-publication attempts cannot spoof squad snapshots");
        }
        ally.leave();rival.leave();h.net.leave();
    }
    logLine("[squadtest] ---- %d pass, %d fail ----",passed,failed);return failed;
}
