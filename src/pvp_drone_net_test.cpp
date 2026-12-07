// Drone inventory and scan ownership over the production UDP/input paths.
#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

int runPvpDroneNetTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[dronenet] %s %s",ok?"PASS":"FAIL",label);};
    const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    const auto settings=g_set;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),scout=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*scout;Game& a=*observer;
    auto cleanup=[&](){for(auto* game:{&h,&c,&a}){game->pvpStop();game->net.leave();}prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;};
    const auto* map=mapDefByKey("foundry");
    check("real drone test arena exists",map!=nullptr);if(!map){cleanup();return failed;}
    for(auto* game:{&h,&c,&a}) {
        game->mapIndex=map->id;game->gameMode=MODE_PRACTICE;game->buildLevel();game->resetGame();
        game->state=ST_PLAY;game->hostilesEnabled=false;game->demo=false;game->clearGameplayInput();
    }
    constexpr int port=25973;
    if(!h.net.host(port,false,map->id,"DRONE_HOST")){check("open real drone UDP host",false);cleanup();return failed;}
    h.playerName="DRONE_HOST";c.playerName="RECON_SCOUT";a.playerName="DRONE_OBSERVER";
    c.net.beginJoin(port,"127.0.0.1","RECON_SCOUT");
    auto handshake=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* game:{&h,&c,&a})game->net.update(0);Sleep(2);}while((int)(end-GetTickCount())>0);};
    handshake(450);a.net.beginJoin(port,"127.0.0.1","DRONE_OBSERVER");handshake(450);
    check("two real peers join the drone match",c.net.status()==NET_READY&&a.net.status()==NET_READY&&h.net.peerCount()==3);
    if(c.net.status()!=NET_READY||a.net.status()!=NET_READY){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId(),aid=a.net.myId();
    check("host starts the shared TDM drone match",h.pvpStart(PVP_TDM));
    std::vector<std::string> events,explosions;
    auto step=[&](float dt){
        h.frameTime=dt;h.update(dt);
        c.net.update(c.gameTime);
        for(const auto& line:c.net.evPvp)if(line.rfind("PG ",0)==0&&std::find(events.begin(),events.end(),line)==events.end())events.push_back(line);
        for(const auto& event:c.net.evThrowable)if(event.line.rfind("TD ",0)==0&&std::find(explosions.begin(),explosions.end(),event.line)==explosions.end())explosions.push_back(event.line);
        for(auto* game:{&c,&a}){game->frameTime=dt;game->update(dt);}Sleep(2);
    };
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto until=[&](const auto& condition,int ms=2000){DWORD end=GetTickCount()+ms;while(!condition()&&(int)(end-GetTickCount())>0)step(0);return condition();};
    auto advance=[&](float seconds){const int ticks=(int)std::ceil(seconds/.02f);for(int i=0;i<ticks;i++)step(.02f);drain(75);};
    until([&]{return c.pvpOn()&&a.pvpOn()&&c.pvpAppliedLife>0&&a.pvpAppliedLife>0;});
    check("every initial life receives exactly three drones",h.pvpDroneCharges==3&&c.pvpDroneCharges==3&&a.pvpDroneCharges==3);
    const int key=g_set.key[ACT_GRENADE];
    c.grenadeType=GT_DRONE;c.throwTimer=0;c.meleeTimer=0;
    c.keys[key]=c.pressed[key]=true;c.updateGrenadeInput(.02f);c.pressed[key]=false;
    c.updateGrenadeInput(.8f);drain(100);
    check("holding the drone does not launch consume or expose",c.cooking&&c.pvpDroneCharges==3&&!c.pvpDroneScanning()&&h.pvpDroneExposedUntil<=h.pvpm.t);
    c.keys[key]=false;c.updateGrenadeInput(.02f);
    bool launched=until([&]{return c.pvpDroneCharges==2&&c.pvpDroneScanning()&&h.pvpDroneExposedUntil>h.pvpm.t;});
    check("releasing the real gadget input launches one authoritative scan",launched&&!c.cooking&&c.grenadesList.empty()&&h.grenadesList.empty()&&c.pvpDroneLaunchT>0);
    const float deadline=c.pvpDroneScanUntil;
    const int scanEvent=c.pvpDroneScanEvent;
    const bool observerEnemy=h.pvpm.find(aid)&&h.pvpm.find(cid)&&!h.pvpm.sameSide(*h.pvpm.find(cid),*h.pvpm.find(aid));
    check("scan warning names the actual launcher and reaches only opposing players",h.pvpDroneExposedBy=="RECON_SCOUT"&&c.pvpDroneExposedUntil<=c.pvpm.t&&((a.pvpDroneExposedUntil>a.pvpm.t)==observerEnemy));
    check("only the launching operator receives enemy-box authority",c.pvpDroneScanning()&&!h.pvpDroneScanning()&&!a.pvpDroneScanning()&&h.pvpDroneCharges==3&&a.pvpDroneCharges==3);
    check("authoritative reveal has a four-second deadline",deadline-c.pvpm.t>3.8f&&deadline-c.pvpm.t<=4.05f);
    c.throwTimer=0;c.throwGrenade();drain(150);
    check("an active scan cannot consume another drone or extend its deadline",c.pvpDroneCharges==2&&c.pvpDroneScanEvent==scanEvent&&std::fabs(c.pvpDroneScanUntil-deadline)<.001f);
    const int request=c.pvpDroneRequest;
    const std::string launchRequest="MI D "+std::to_string(c.pvpm.epoch)+" "+std::to_string(c.pvpAppliedLife)+" "+std::to_string(request);
    for(int i=0;i<3;i++)c.net.sendModeInput(launchRequest);
    c.net.sendModeInput("MI D "+std::to_string(c.pvpm.epoch)+" "+std::to_string(c.pvpAppliedLife)+" "+std::to_string(request+1));
    c.net.sendModeInput(launchRequest+" \"FORGED NAME\"");drain(350);
    check("duplicate new and malformed requests cannot spend the same life twice",h.pvpm.find(cid)&&h.pvpm.find(cid)->droneCharges==2&&h.pvpm.find(cid)->droneRequest==request+1&&h.pvpm.find(cid)->droneEvent==scanEvent&&std::fabs(h.pvpm.find(cid)->droneUntil-deadline)<.001f&&h.pvpDroneExposedBy=="RECON_SCOUT");
    const auto firstEvents=events;
    for(const auto& line:firstEvents)for(int i=0;i<3;i++)h.net.sendPvp(line,true);
    drain(350);
    check("duplicated real drone events cannot extend the deadline or refill inventory",!firstEvents.empty()&&c.pvpDroneScanEvent==scanEvent&&std::fabs(c.pvpDroneScanUntil-deadline)<.001f&&c.pvpDroneCharges==2);
    advance(3.7f);check("scan remains visible before its four-second deadline",c.pvpDroneScanning());
    advance(.4f);check("scan and enemy exposure warning expire after four seconds",!c.pvpDroneScanning()&&h.pvpDroneExposedUntil<=h.pvpm.t);
    for(const auto& line:firstEvents)h.net.sendPvp(line,true);drain(300);
    check("replaying an expired scan cannot restart the reveal",!c.pvpDroneScanning()&&c.pvpDroneCharges==2&&c.pvpDroneScanUntil==0&&c.pvpm.find(cid)&&std::fabs(c.pvpm.find(cid)->droneUntil-deadline)<.001f);
    c.net.sendModeInput("MI D "+std::to_string(c.pvpm.epoch)+" "+std::to_string(c.pvpAppliedLife)+" "+std::to_string(request+1));drain(150);
    check("an overlapping request rejected earlier cannot activate when replayed after expiry",c.pvpDroneCharges==2&&!c.pvpDroneScanning()&&h.pvpm.find(cid)&&h.pvpm.find(cid)->droneCharges==2);
    // The earlier malformed/overlapping wire probes bypassed the input allocator;
    // advance it past the deliberate, already rejected request before normal use.
    c.pvpDroneRequest=request+1;
    for(auto* game:{&h,&c,&a})game->net.setTestImpairment(.10f,.15f,1920+game->net.myId());
    for(int stock:{1,0}) {
        const int previous=c.pvpDroneScanEvent;
        c.throwTimer=0;c.pvpDroneScanUntil=c.pvpm.t-.01f;c.throwGrenade();c.pvpDroneUpdate(0);
        check("an expired prior scan deadline cannot clear a new pending launch",c.pvpDronePending>0&&c.pvpDroneCharges==stock);
        const bool nextScan=until([&]{return c.pvpDronePending==0&&c.pvpDroneCharges==stock&&c.pvpDroneScanning()&&c.pvpDroneScanEvent>previous;},3000);
        const float nextDeadline=c.pvpDroneScanUntil;
        const auto* serverScan=h.pvpm.find(cid);const auto* clientScan=c.pvpm.find(cid);
        logLine("[dronenet] stock=%d converged=%d hostTime=%.6f clientTime=%.6f hostStart=%.6f hostEnd=%.6f clientStart=%.6f clientEnd=%.6f deadline=%.6f pending=%d",
            stock,nextScan,h.pvpm.t,c.pvpm.t,serverScan?serverScan->droneStarted:-1,serverScan?serverScan->droneUntil:-1,clientScan?clientScan->droneStarted:-1,clientScan?clientScan->droneUntil:-1,nextDeadline,c.pvpDronePending);
        // PV clocks are quantized to 100ms; receipt-time remaining duration can
        // differ slightly. The authoritative start/end interval must be exactly
        // four seconds and both peers must agree on those unchanged timestamps.
        check(stock?"the second drone starts a full four-second scan under UDP impairment":"the third drone starts a full four-second scan under UDP impairment",nextScan&&serverScan&&clientScan&&serverScan->droneCharges==stock&&
            std::fabs(serverScan->droneUntil-serverScan->droneStarted-4.f)<.001f&&std::fabs(clientScan->droneStarted-serverScan->droneStarted)<.001f&&std::fabs(clientScan->droneUntil-serverScan->droneUntil)<.001f);
        for(const auto& line:firstEvents)h.net.sendPvp(line,true);
        h.net.sendToPlayer(cid,"PA "+std::to_string(c.pvpm.epoch)+" "+std::to_string(cid)+" "+std::to_string(c.pvpAppliedLife)+" "+std::to_string(request)+" 2 1 "+std::to_string((int)std::lround(deadline*1000.f)));drain(300);
        check("old accepted scan and acknowledgement cannot refund a later drone",c.pvpDroneCharges==stock&&c.pvpDroneScanEvent>previous&&std::fabs(c.pvpDroneScanUntil-nextDeadline)<.001f);
        advance(4.1f);
        check("each successive scan expires independently at four seconds",!c.pvpDroneScanning()&&c.pvpDroneCharges==stock);
    }
    for(auto* game:{&h,&c,&a})game->net.setTestImpairment(0,0);
    const int finalEvent=c.pvpDroneScanEvent;c.throwTimer=0;c.throwGrenade();drain(150);
    c.net.sendModeInput("MI D "+std::to_string(c.pvpm.epoch)+" "+std::to_string(c.pvpAppliedLife)+" "+std::to_string(c.pvpDroneRequest+1));drain(150);
    check("client input and a direct fourth request both fail with zero drones remaining",c.pvpDroneCharges==0&&!c.pvpDroneScanning()&&c.pvpDroneScanEvent==finalEvent&&h.pvpm.find(cid)&&h.pvpm.find(cid)->droneCharges==0);

    {
        // Kill resupply over the real wire: the scout has no drones left, so killing an enemy earns exactly one.
        const auto* shooter=h.pvpm.find(cid);int enemyId=0;
        for(int id:{hid,aid})if(!enemyId&&shooter&&h.pvpm.find(id)&&!h.pvpm.sameSide(*shooter,*h.pvpm.find(id)))enemyId=id;
        check("the empty-handed scout has a living opponent to eliminate",enemyId!=0&&c.pvpDroneCharges==0);
        if(enemyId) {
            h.pvpm.find(enemyId)->protectUntil=0;h.pvpm.find(cid)->protectUntil=0;
            h.pvpDamage(cid,enemyId,500,false,h.player.pos,0);
            const bool earned=until([&]{return c.pvpDroneCharges==1&&c.pvpm.find(cid)&&c.pvpm.find(cid)->droneCharges==1;});
            check("a client kill with no drones left earns exactly one drone over the wire",earned&&h.pvpm.find(cid)->droneCharges==1&&h.pvpm.find(cid)->droneGrant==1&&c.pvpm.find(cid)->droneGrant==1);
            check("only the killer's drone stock changes",h.pvpDroneCharges==3&&a.pvpDroneCharges==3&&c.pvpDroneCharges==1);
            const std::string resupply="PR "+std::to_string(c.pvpm.epoch)+" "+std::to_string(cid)+" "+std::to_string(c.pvpAppliedLife)+" 1 1";
            c.grenadeType=GT_DRONE;c.throwTimer=c.meleeTimer=0;c.pvpDroneRequest=std::max(c.pvpDroneRequest,h.pvpm.find(cid)->droneRequest);
            c.throwGrenade();
            const bool launchedEarned=until([&]{return c.pvpDroneCharges==0&&c.pvpDroneScanning()&&h.pvpm.find(cid)->droneCharges==0;});
            check("the host accepts the earned drone as a normal authoritative scan",launchedEarned);
            for(int i=0;i<3;i++)h.net.sendToPlayer(cid,resupply);drain(300);
            check("replaying the resupply packet cannot refund the launched drone",c.pvpDroneCharges==0&&c.pvpm.find(cid)->droneCharges==0&&h.pvpm.find(cid)->droneCharges==0);
            advance(4.2f);
            Game& eliminated=enemyId==hid?h:a;eliminated.pressed[VK_SPACE]=true;step(.02f);eliminated.pressed[VK_SPACE]=false;
            check("the eliminated opponent explicitly respawns before the blast fixture",until([&]{return h.pvpm.find(enemyId)&&h.pvpm.find(enemyId)->alive&&eliminated.state==ST_PLAY;},3000));
        }
    }
    const int oldLife=c.pvpAppliedLife;
    h.pvpDamage(h.net.myId(),cid,500,false,h.player.pos,0);until([&]{return c.state==ST_DEAD;});
    check("death does not leave the scanner active",c.state==ST_DEAD&&!c.pvpDroneScanning());
    // Ordinary PvP now waits for an explicit respawn key after the countdown.
    advance(2.1f);c.pressed[VK_SPACE]=true;step(.02f);c.pressed[VK_SPACE]=false;
    until([&]{return c.state==ST_PLAY&&c.pvpAppliedLife==oldLife+1;});
    check("one new life restores exactly three drones with no old reveal",c.state==ST_PLAY&&c.pvpDroneCharges==3&&!c.pvpDroneScanning()&&c.pvpAppliedLife==oldLife+1);
    for(const auto& line:firstEvents)h.net.sendPvp(line,true);
    h.net.sendToPlayer(cid,"PA "+std::to_string(c.pvpm.epoch)+" "+std::to_string(cid)+" "+std::to_string(oldLife)+" "+std::to_string(request)+" 2 1 "+std::to_string((int)std::lround(deadline*1000.f)));drain(250);
    check("old-life scan and acknowledgement packets cannot consume the new life's charges or re-expose enemies",c.pvpDroneCharges==3&&!c.pvpDroneScanning()&&h.pvpDroneExposedUntil<=h.pvpm.t);
    c.net.sendModeInput(launchRequest);drain(250);
    check("old-life launch requests cannot consume a respawned operator's drone",c.pvpDroneCharges==3&&h.pvpm.find(cid)&&h.pvpm.find(cid)->droneCharges==3&&!c.pvpDroneScanning());

    // Use a flat, unobstructed blast lane while retaining the real managed
    // match, client request, host grenade simulation and health replication.
    // Select the friendly pair from the actual roster, not assumed join teams.
    Game& bomber=a.net.myTeam()==h.net.myTeam()?a:c;
    Game& friendly=a.net.myTeam()==h.net.myTeam()?h:a;
    Game& victim=a.net.myTeam()==h.net.myTeam()?c:h;
    for(auto* game:{&h,&c,&a}) {
        game->colliders.clear();game->ramps.clear();game->buildCollisionGrid();
        game->player.vel={};game->player.armor=0;game->spawnShield=0;
        if(auto* state=game->pvpm.find(game->net.myId()))state->protectUntil=0;
    }
    for(auto& state:h.pvpm.pl){state.protectUntil=0;state.armor=0;}
    bomber.player.pos={0,0,2};friendly.player.pos={6,0,0};victim.player.pos={0,0,-6};
    for(auto* game:{&h,&c,&a})game->netPushLocal();drain(200);
    Grenade frag;frag.type=GT_FRAG;frag.pos={0,1,0};frag.vel={};frag.fuse=.6f;frag.dmg=165;frag.selfDmg=58;
    bomber.throwSubmit(frag);bomber.grenadesList.push_back(frag);
    const bool acceptedFrag=until([&]{for(const auto& grenade:h.grenadesList)if(grenade.throwOwner==bomber.net.myId()&&grenade.type==GT_FRAG)return true;return false;});
    // Move clear before the fuse advances; every human is six metres from the
    // eventual blast, so the test measures falloff without killing anyone.
    bomber.player.pos={0,0,6};bomber.netPushLocal();drain(150);advance(.8f);
    Vec3 impact;bool gotImpact=false;std::string fragPacket;
    for(const auto& line:explosions) {
        std::istringstream input(line);std::string op;int epoch,id,owner,soldier,type,launcher,seq,request;Vec3 at;
        if(input>>op>>epoch>>id>>owner>>soldier>>type>>launcher>>seq>>request>>at.x>>at.y>>at.z)
            if(owner==bomber.net.myId()&&type==GT_FRAG&&!soldier&&!launcher){impact=at;gotImpact=true;fragPacket=line;}
    }
    const float expectedLoss=58.f*2.5f*(1.f-length(victim.player.pos-impact)/7.f);
    const int victimId=victim.net.myId(),friendlyId=friendly.net.myId();
    bool matchingVitals=true;for(auto* game:{&h,&c,&a}) {
        const auto* enemy=game->pvpm.find(victimId);
        matchingVitals&=enemy&&std::fabs(enemy->health-victim.player.health)<.11f;
    }
    logLine("[dronenet] client frag owner=%d victim=%d friendly=%d impact=%.3f/%.3f/%.3f health=%.3f expectedLoss=%.3f",bomber.net.myId(),victimId,friendlyId,impact.x,impact.y,impact.z,victim.player.health,expectedLoss);
    check("a real client frag deals 2.5-times falloff damage with matching authoritative health",acceptedFrag&&gotImpact&&expectedLoss>1&&victim.player.health>0&&std::fabs(100.f-victim.player.health-expectedLoss)<.12f&&matchingVitals);
    check("the same managed PvP frag leaves the actual teammate unharmed",friendly.player.health==100&&h.pvpm.find(friendlyId)&&h.pvpm.find(friendlyId)->health==100);
    const float confirmedHealth=victim.player.health;const int detonations[]={h.throwDetonations,c.throwDetonations,a.throwDetonations};
    for(int repeat=0;repeat<3&&!fragPacket.empty();repeat++)h.net.sendThrowable(fragPacket,true);drain(200);
    check("replaying the frag detonation cannot duplicate damage or the blast",!fragPacket.empty()&&victim.player.health==confirmedHealth&&h.throwDetonations==detonations[0]&&c.throwDetonations==detonations[1]&&a.throwDetonations==detonations[2]);

    check("the live session can switch to FFA with clean drone state",h.pvpStart(PVP_FFA));
    until([&]{return c.pvpm.epoch==h.pvpm.epoch&&a.pvpm.epoch==h.pvpm.epoch&&c.pvpAppliedLife>0&&a.pvpAppliedLife>0;});
    h.grenadeType=GT_DRONE;h.throwTimer=h.meleeTimer=0;h.throwGrenade();
    until([&]{return c.pvpDroneExposedUntil>c.pvpm.t&&a.pvpDroneExposedUntil>a.pvpm.t;});
    check("FFA exposes every other living player regardless of lobby team tags",h.pvpDroneScanning()&&c.pvpDroneExposedBy=="DRONE_HOST"&&a.pvpDroneExposedBy=="DRONE_HOST"&&c.pvpDroneExposedUntil>c.pvpm.t&&a.pvpDroneExposedUntil>a.pvpm.t);
    advance(4.2f);

    h.net.setTestImpairment(.10f,.15f,9181);c.net.setTestImpairment(.10f,.15f,9182);a.net.setTestImpairment(.10f,.15f,9183);
    c.grenadeType=GT_DRONE;c.throwTimer=c.meleeTimer=0;c.throwGrenade();
    bool impaired=until([&]{return c.pvpDroneCharges==2&&c.pvpDroneScanning()&&h.pvpDroneExposedUntil>h.pvpm.t;},2500);
    check("one drone request converges under real UDP loss and duplication",impaired&&h.pvpDroneExposedBy=="RECON_SCOUT");
    for(auto* game:{&h,&c,&a})game->net.setTestImpairment(0,0);
    c.net.leave();c.pvpStop();
    until([&]{return h.pvpm.find(cid)==nullptr;});
    check("leaving the match cannot retain local reveal authority",!c.pvpDroneScanning()&&!c.pvpOn()&&h.pvpm.find(cid)==nullptr);
    cleanup();logLine("[dronenet] end: %d pass, %d fail",passed,failed);return failed;
}
