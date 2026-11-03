#include "net.h"
#include "lobby.h"
#include <cstdio>
#include <cmath>

void logLine(const char* fmt,...);

int runTeamSelectionTests() {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[teamtest] %s %s",ok?"PASS":"FAIL",name);};
    Net host,red,blue;
    const int port=25984;
    check("invalid team values do not become a preference",!host.setPreferredTeam(-2)&&!host.setPreferredTeam(2)&&host.preferredTeam()==-1);
    check("both colors can be selected before hosting or joining",host.setPreferredTeam(1)&&red.setPreferredTeam(1)&&blue.setPreferredTeam(0));
    if(!host.host(port,false,11,"REDHOST")) {
        check("UDP host binds on the team test port",false);
        return failed;
    }
    check("host starts on the explicitly chosen red team",host.myTeam()==1&&host.findById(1)&&host.findById(1)->team==1);
    host.setTestImpairment(.08f,.12f,405);
    red.setTestImpairment(.08f,.15f,813);
    blue.setTestImpairment(.08f,.10f,811);
    red.beginJoin(port,"127.0.0.1","REDFRIEND");
    blue.beginJoin(port,"127.0.0.1","BLUEFRIEND");
    auto pump=[&](){host.update(0);red.update(0);blue.update(0);Sleep(4);};
    auto wait=[&](const std::function<bool()>& done,double seconds=4.0){double start=lobbyClock();while(lobbyClock()-start<seconds){pump();if(done())return true;}return done();};
    bool joined=wait([&](){return red.status()==NET_READY&&blue.status()==NET_READY&&host.players().size()==3;},6);
    check("two clients join over impaired real UDP",joined);
    if(!joined){host.leave();red.leave();blue.leave();return failed;}
    const int rid=red.myId(),bid=blue.myId();
    check("red friends stay together despite an uneven team count",red.myTeam()==1&&host.findById(rid)->team==1&&blue.myTeam()==0&&host.findById(bid)->team==0);
    check("lobby host can change its own side without disconnecting friends",host.setPreferredTeam(0)&&host.myTeam()==0&&host.peerCount()==3);
    check("lobby side change is visible to both peers",wait([&](){auto* r=red.findById(1);auto* b=blue.findById(1);return r&&b&&r->team==0&&b->team==0;}));
    host.setPreferredTeam(1);
    check("connected client cannot silently switch sides",!red.setPreferredTeam(0)&&red.myTeam()==1&&red.preferredTeam()==1);
    host.pvpHealth=red.pvpHealth=blue.pvpHealth=true;
    host.pvpEpoch=red.pvpEpoch=blue.pvpEpoch=77;
    wait([&](){return red.findById(bid)&&blue.findById(rid);});
    for(Net* n:{&host,&red,&blue})for(auto& p:n->players())p.pvpLife=p.ownerLife=3;
    check("active host cannot switch team or reset life by changing preference",!host.setPreferredTeam(0)&&host.myTeam()==1&&host.findById(1)->pvpLife==3);
    check("friendly-fire and enemy classification follow chosen sides",!host.blastEligible(1,rid)&&host.blastEligible(1,bid));

    // Authenticated owner packets cannot replace the host's chosen team.
    host.setTestImpairment(0,0);red.setTestImpairment(0,0);blue.setTestImpairment(0,0);
    char packet[320];
    const auto token=netArmoryEncode(armory::WeaponConfig());
    auto* rp=host.findById(rid);
    const unsigned spoofSeq=rp->moveSeq+100;
    snprintf(packet,sizeof packet,"P %d 0 0 0 0 0 0 100 1 0 0 0 REDFRIEND 0 %u %.6f 77 3 0 0 0 0 0 0 0 %s",rid,spoofSeq,rp->moveTime+.1,token.c_str());
    red.sendTo(red.m_hostAddr,packet);
    double before=lobbyClock();while(lobbyClock()-before<.15)pump();
    check("an owner movement is accepted without changing the authoritative team",host.findById(rid)->team==1&&host.findById(rid)->moveSeq==spoofSeq);
    snprintf(packet,sizeof packet,"S %d 99 99 99 9999 1 77 3",bid);
    red.sendTo(red.m_hostAddr,packet);
    before=lobbyClock();while(lobbyClock()-before<.12)pump();
    check("a connected peer cannot replace another player's scoreboard",host.findById(bid)->score!=9999&&host.findById(bid)->headshots!=99);

    for(Net* n:{&host,&red,&blue}) {
        n->pushLocal(0,0,0,0,0,100,true,0,25,8);
        n->setLocalStats(12,40,30,2500);
        for(auto& p:n->players()){p.kills=25;p.deaths=8;p.headshots=12;p.shots=40;p.hits=30;p.score=2500;}
        n->resetMatchStats();
    }
    bool clear=true,identity=true;
    for(Net* n:{&host,&red,&blue}) {
        clear&=n->m_localKills==0&&n->m_localDeaths==0;
        for(int s:n->m_localStats)clear&=s==0;
        for(auto& p:n->players())clear&=p.kills==0&&p.deaths==0&&p.headshots==0&&p.shots==0&&p.hits==0&&p.score==0;
        identity&=n->myTeam()==(n==&blue?0:1)&&!n->findById(n->myId())->name.empty();
    }
    check("new round clears every local cache and replicated counter",clear);
    check("round reset preserves team, identity and connected roster",identity&&host.peerCount()==3);
    snprintf(packet,sizeof packet,"S %d 77 88 66 7777 2 76 3",rid);
    red.sendTo(red.m_hostAddr,packet);
    before=lobbyClock();while(lobbyClock()-before<.1)pump();
    check("late scoreboard packets from previous epoch cannot restore old stats",host.findById(rid)->score==0&&host.findById(rid)->headshots==0);
    snprintf(packet,sizeof packet,"S %d 77 88 66 7777 2 77 2",rid);
    red.sendTo(red.m_hostAddr,packet);
    before=lobbyClock();while(lobbyClock()-before<.1)pump();
    check("late scoreboard packets from previous life are ignored",host.findById(rid)->score==0);
    snprintf(packet,sizeof packet,"P %d 1 0 0 0 0 0 100 1 0 999 999 REDFRIEND 0 999999 %.6f 76 3 0 0 0 0 0 0 0 %s",rid,lobbyClock(),token.c_str());
    if(auto* p=host.findById(bid))host.sendTo(p->addr,packet);
    before=lobbyClock();while(lobbyClock()-before<.1)pump();
    check("late host roster packets cannot restore previous-round kills",blue.findById(rid)&&blue.findById(rid)->kills==0&&blue.findById(rid)->deaths==0);
    snprintf(packet,sizeof packet,"S %d 2 9 4 300 2 77 3",rid);
    red.sendTo(red.m_hostAddr,packet);
    check("current authenticated scoreboard packet still updates",wait([&](){return host.findById(rid)->score==300&&host.findById(rid)->headshots==2;},.3));
    host.leave();red.leave();blue.leave();
    check("team preferences survive a leave or map rotation",host.preferredTeam()==1&&red.preferredTeam()==1&&blue.preferredTeam()==0);

    // Password proof is still parsed after the additional HELLO team field.
    host.setPassword("TEAMCHECK");red.setJoinPassword("TEAMCHECK");
    bool reopened=host.host(port,false,11,"LOCKEDHOST");
    red.beginJoin(port,"127.0.0.1","REDFRIEND");
    check("password-protected handshake retains an explicit team",reopened&&wait([&](){return red.status()==NET_READY&&host.findById(red.myId())&&host.findById(red.myId())->team==1;},4));
    host.leave();red.leave();
    bool coop=host.host(port,true,11,"COOPHOST");
    check("co-op hosting keeps its existing team semantics",coop&&host.myTeam()==0&&host.preferredTeam()==1);
    host.leave();
    logLine("[teamtest] ---- %d pass, %d fail ----",passed,failed);
    return failed;
}
