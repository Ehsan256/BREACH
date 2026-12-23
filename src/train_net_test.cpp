#include "game.h"
#include <cmath>
#include <iomanip>
#include <memory>
#include <sstream>

int runTrainNetTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[train-net] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;bool observerJoined=false;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;};
    const int map=trainMapId();check("train map exists for real UDP fixture",map>=0);if(map<0){cleanup();return fail;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->demo=false;g->pvpBotCount=0;g->clearGameplayInput();}
    h.playerName="TRAIN_ENGINEER";c.playerName="TRAIN_RAIDER";o.playerName="TRAIN_BACKUP";
    h.net.setPreferredTeam(1);c.net.setPreferredTeam(0);o.net.setPreferredTeam(0);
    constexpr int port=25984;
    check("host binds real train UDP session",h.net.host(port,false,map,h.playerName.c_str()));if(!h.net.active()){cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1",c.playerName.c_str());DWORD joinUntil=GetTickCount()+900;
    do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(joinUntil-GetTickCount())>0);
    check("real handshake preserves opposing selected teams",c.net.status()==NET_READY&&h.net.myTeam()==1&&c.net.myTeam()==0);
    if(c.net.status()!=NET_READY){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId();
    check("host starts The Train through existing PvP lifecycle",h.pvpStart(PVP_TRAIN));
    auto step=[&](float dt){for(auto* g:{&h,&c}){g->frameTime=dt;g->update(dt);}if(observerJoined){o.frameTime=dt;o.update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD until=GetTickCount()+ms;do{step(0);}while((int)(until-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++)step(.02f);drain(160);};
    auto place=[&](Game& g,const Vec3& p){g.clearGameplayInput();g.player.pos=p;g.player.vel={};g.player.onGround=true;g.netPushLocal();drain(300);};
    auto wire=[](const TrainMatch& s,int epoch,int sequence){std::ostringstream out;out<<std::setprecision(9)<<"QS "<<epoch<<' '<<sequence<<' '<<s.clock<<' '<<s.brake<<' '<<s.latched<<' '<<s.routeProgress<<' '<<s.resetProgress<<' '<<s.started<<' '<<s.routeArmed<<' '<<s.contested<<' '<<s.operatorId<<' '<<s.winner<<' '<<s.outcome;return out.str();};
    drain(800);advance(.3f);
    const bool ready=c.trainOn()&&c.pvpm.epoch==h.pvpm.epoch&&c.pvpAppliedLife>0;
    check("client adopts Train epoch and side-specific initial deployment",ready&&TrainLayout::insideHome(h.player.pos,1)&&TrainLayout::insideHome(c.player.pos,0));
    check("host and client share the moving-train start and clock",h.train.started&&c.train.started&&h.train.epoch==c.train.epoch&&std::fabs(h.train.clock-c.train.clock)<.3);
    if(!ready){cleanup();return fail;}
    const int firstLife=c.pvpAppliedLife;place(c,{8.5f,TrainLayout::deckY,118});advance(.1f);
    check("host detects a remote player leaving the hull and replicates the fall death",c.state==ST_DEAD&&h.pvpm.find(cid)&&!h.pvpm.find(cid)->alive&&h.pvpm.find(cid)->deaths==1);
    advance(1.7f);check("remote fall cannot bypass the ordinary respawn countdown",c.state==ST_DEAD&&c.pvpAppliedLife==firstLife);
    c.inputKey(VK_SPACE,true,false);step(.02f);c.inputKey(VK_SPACE,false,false);c.pressed[VK_SPACE]=false;
    advance(.4f);check("remote fall respawn returns to the rear without repeating the fall",c.state==ST_PLAY&&c.pvpAppliedLife>firstLife&&TrainLayout::insideHome(c.player.pos,0)&&h.pvpm.find(cid)->deaths==1);
    advance(2.5f);const Vec3 console=trainControlPosition();place(h,console);h.keys['F']=true;advance(3.2f);h.keys['F']=false;
    check("host F operation arms the route and replicates it over UDP",h.train.routeArmed&&c.train.routeArmed&&h.train.routeProgress==1&&c.train.routeProgress==1);
    const std::string oldWire=h.trainSnapshot();
    place(h,{0,TrainLayout::deckY,-122});place(c,console);c.keys['F']=true;advance(3.2f);c.keys['F']=false;
    check("remote held F earns authoritative braking and a replicated milestone",h.train.brake>.25f&&h.train.latched==.25f&&c.train.latched==.25f&&std::fabs(c.train.brake-h.train.brake)<.04f);
    const double observed=c.train.clock;h.net.sendThrowable(oldWire,true);drain(220);
    check("delayed older QS cannot rewind clock or latched progress",c.train.clock>=observed&&c.train.latched==.25f&&c.train.routeArmed);
    const int sequence=c.trainRt.seen+100;
    TrainMatch malformed=c.train;malformed.winner=0;
    check("unfinished winner and unauthorized snapshot sender are rejected",!c.trainRead(0,wire(malformed,c.pvpm.epoch,sequence))&&!c.trainRead(cid,h.trainSnapshot()));
    malformed=c.train;malformed.clock=0;check("even a newer snapshot cannot rewind authoritative time",!c.trainRead(0,wire(malformed,c.pvpm.epoch,sequence)));
    malformed=c.train;malformed.latched=0;check("even a newer snapshot cannot erase a locked brake stage",!c.trainRead(0,wire(malformed,c.pvpm.epoch,sequence)));
    malformed=c.train;malformed.outcome=TRAIN_CRASHED;malformed.winner=1;
    check("a premature crash snapshot is not a valid result",!c.trainRead(0,wire(malformed,c.pvpm.epoch,sequence)));
    malformed=c.train;malformed.started=false;check("a waiting snapshot cannot contain elapsed match time",!c.trainRead(0,wire(malformed,c.pvpm.epoch,sequence)));
    const int currentEpoch=c.pvpm.epoch;const double currentClock=c.train.clock;
    check("future-epoch QS waits for the associated PvP epoch",!c.trainRead(0,wire(c.train,currentEpoch+1,1))&&!c.trainRt.pending.empty()&&c.pvpm.epoch==currentEpoch&&c.train.clock==currentClock);c.trainRt.pending.clear();
    // Bypass the client's ordinary throwable-tag whitelist to send an actual
    // forged authenticated UDP payload; the receiving host must still reject it.
    c.net.sendModeInput("QS "+std::to_string(h.pvpm.epoch)+" 100000 600 1 1 1 0 1 1 0 -1 0 1");drain(200);
    check("client-authored result cannot override the host over UDP",!h.train.finished()&&!h.pvpm.over&&h.train.latched==.25f);

    place(c,{0,TrainLayout::deckY,118});const float beforeFar=h.train.brake;
    c.net.sendThrowable("QR "+std::to_string(h.pvpm.epoch)+" "+std::to_string(++c.trainRt.request)+" "+std::to_string(c.pvpAppliedLife)+" 1",true);drain(180);advance(.3f);
    check("forged remote F from the rear cannot operate the front controls",!h.trainRt.leases[cid].held&&h.train.brake<=beforeFar+.0001f);
    place(c,console+Vec3(1.2f,0,0));const size_t colliders=h.colliders.size();
    h.colliders.push_back({console+Vec3(.45f,.9f,-.55f),console+Vec3(.7f,2,.55f)});h.buildCollisionGrid();
    c.net.sendThrowable("QR "+std::to_string(h.pvpm.epoch)+" "+std::to_string(++c.trainRt.request)+" "+std::to_string(c.pvpAppliedLife)+" 1",true);drain(200);
    check("host rejects remote control through an actual solid wall",!h.trainRt.leases[cid].held);
    h.colliders.resize(colliders);h.buildCollisionGrid();place(c,console);
    observerJoined=true;o.net.beginJoin(port,"127.0.0.1",o.playerName.c_str());drain(950);advance(.4f);
    check("late peer receives active route brake stage and its own rear deployment",o.net.status()==NET_READY&&o.trainOn()&&o.train.epoch==h.train.epoch&&o.train.routeArmed&&o.train.latched==.25f&&TrainLayout::insideHome(o.player.pos,0));
    if(auto* target=h.pvpm.find(cid)){target->protectUntil=0;target->armor=0;}
    const int oldLife=c.pvpAppliedLife;check("host damage can kill the remote control operator",h.pvpDamage(hid,cid,150,false,h.player.pos,0));drain(300);
    check("remote death stops objective use and replicates the dead state",!h.pvpm.find(cid)->alive&&c.state==ST_DEAD);
    advance(1.7f);check("client cannot respawn before two seconds",c.state==ST_DEAD&&c.pvpAppliedLife==oldLife);
    c.inputKey(VK_SPACE,true,false);step(.02f);c.inputKey(VK_SPACE,false,false);c.pressed[VK_SPACE]=false;
    advance(.5f);check("remote respawn grants a new life strictly at the Blue rear",c.state==ST_PLAY&&c.pvpAppliedLife>oldLife&&TrainLayout::insideHome(c.player.pos,0));
    const int accepted=h.trainRt.leases[cid].request;
    c.net.sendThrowable("QR "+std::to_string(h.pvpm.epoch)+" "+std::to_string(accepted+100)+" "+std::to_string(oldLife)+" 1",true);drain(200);
    check("previous-life control packets cannot refresh a respawned player's lease",h.trainRt.leases[cid].request==accepted&&!h.trainRt.leases[cid].held);
    advance(2.2f);place(c,console);c.keys['F']=true;
    auto delayedPv=h.pvpm.snapshot();delayedPv.map=map;
    advance(7.9f);c.keys['F']=false;
    check("remote braking wins consistently for host client and late peer",h.train.outcome==TRAIN_BRAKED&&c.train.outcome==TRAIN_BRAKED&&o.train.outcome==TRAIN_BRAKED&&h.pvpm.over&&c.pvpm.over&&o.pvpm.over&&h.pvpm.winnerTeam==0&&c.pvpm.winnerTeam==0&&o.pvpm.winnerTeam==0);
    // The independent PV/QS channels can reorder. An unseen old PV must not
    // reopen a result already sealed by QS, even before another QS arrives.
    const int sealedSequence=c.trainRt.seen,observerSealedSequence=o.trainRt.seen;
    delayedPv.seq=++h.pvpSnapshotSeq;h.net.sendPvp(pvpEncodeState(delayedPv),true);drain(250);
    check("delayed pre-result PV cannot reopen the completed match without another QS",c.trainRt.seen==sealedSequence&&o.trainRt.seen==observerSealedSequence&&c.pvpm.over&&o.pvpm.over&&c.pvpm.winnerTeam==0&&o.pvpm.winnerTeam==0&&c.pvpm.winnerPlayer==-1&&o.pvpm.winnerPlayer==-1&&c.pvpm.teamScore[0]==1&&o.pvpm.teamScore[0]==1&&c.pvpm.teamScore[1]==0&&o.pvpm.teamScore[1]==0);
    const int previousEpoch=h.pvpm.epoch;check("host can start a network Train rematch",h.pvpStart(PVP_TRAIN));
    // Force the opposite channel ordering before ordinary network draining:
    // validated future QS, client mode initialization, then matching PV.
    h.train.reset(h.pvpm.epoch);h.train.started=true;h.train.clock=.125;h.trainRt.sequence=3;
    const std::string earlyState=h.trainSnapshot();
    const bool staged=!c.trainRead(0,earlyState)&&c.trainRt.pending==earlyState;
    c.trainRead(0,wire(h.train,h.pvpm.epoch,2));
    check("future-epoch queue keeps the newest validated QS sequence",staged&&c.trainRt.pending==earlyState);
    const bool initialized=c.pvpStart(PVP_TRAIN);auto nextPv=h.pvpm.snapshot();nextPv.map=map;nextPv.seq=++h.pvpSnapshotSeq;
    c.pvpm.apply(nextPv);c.net.pvpEpoch=c.pvpm.epoch;c.trainUpdate(0);
    check("future QS survives client pvpStart and applies with its matching PV at zero delta",initialized&&c.train.epoch==h.pvpm.epoch&&c.trainRt.seen==3&&c.train.started&&std::fabs(c.train.clock-.125)<.000001&&c.trainRt.pending.empty());
    drain(850);advance(.4f);
    const DWORD spawnUntil=GetTickCount()+5000;
    auto spawned=[&](){for(auto* peer:{&c,&o}){const auto* p=h.pvpm.find(peer->net.myId());const auto* np=h.net.findById(peer->net.myId());if(!p||!np||peer->pvpm.epoch!=h.pvpm.epoch||peer->pvpAppliedLife!=p->life||np->ownerLife!=p->life||peer->state!=ST_PLAY||!TrainLayout::insideHome(peer->player.pos,0))return false;}return true;};
    while(!spawned()&&(int)(spawnUntil-GetTickCount())>0)step(0);advance(.3f);
    check("rematch resets Train state on all peers and retains chosen team homes",spawned()&&h.pvpm.epoch>previousEpoch&&c.train.epoch==h.pvpm.epoch&&o.train.epoch==h.pvpm.epoch&&!h.train.finished()&&!c.train.finished()&&!o.train.finished()&&!h.train.routeArmed&&h.train.brake==0&&c.train.brake==0&&o.train.brake==0);
    h.net.sendThrowable(oldWire,true);drain(200);check("old-round reliable state cannot restore prior progress",c.train.epoch==h.pvpm.epoch&&c.train.brake==0&&!c.train.routeArmed);
    h.train.clock=599.8;h.train.routeArmed=true;h.train.routeProgress=1;h.trainRt.syncT=0;advance(.4f);
    check("accelerated ten-minute crash produces one identical Red result everywhere",h.train.outcome==TRAIN_CRASHED&&c.train.outcome==TRAIN_CRASHED&&o.train.outcome==TRAIN_CRASHED&&h.train.clock==600&&c.train.clock==600&&o.train.clock==600&&h.pvpm.winnerTeam==1&&c.pvpm.winnerTeam==1&&o.pvpm.winnerTeam==1);
    malformed=c.train;malformed.outcome=TRAIN_DIVERTED;malformed.winner=0;malformed.routeArmed=false;malformed.routeProgress=0;
    check("a later packet cannot replace an established result",!c.trainRead(0,wire(malformed,c.pvpm.epoch,c.trainRt.seen+1))&&c.train.outcome==TRAIN_CRASHED);
    cleanup();logLine("[train-net] ---- %d pass, %d fail ----",pass,fail);return fail;
}
