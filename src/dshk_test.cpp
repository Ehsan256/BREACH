// Actual mounted-fire, traversal, resource and UDP authority regressions.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#define private public
#include "game.h"
#undef private
#include "dshk.h"

int runDshkTests(Game&) {
    int failures=0,passed=0;auto check=[&](bool ok,const char* label){(ok?passed:failures)++;logLine("[dshktest] %s %s",ok?"PASS":"FAIL",label);};
    const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;const Settings settings=g_set;const UpgLevels levels=g_upgLocal;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;g_upgLocal=UpgLevels();
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    auto fresh=[&](){g.pvpStop();g.net.leave();g.gameMode=MODE_PRACTICE;g.resetGame();g.enemies.clear();g.colliders.clear();g.ramps.clear();g.ballisticWorld.clear();g.trav.clear();g.activePowerups.clear();g.pickups.clear();g.eProjs.clear();g.pendingSpawns.clear();g.bounds.minX=g.bounds.minZ=-60;g.bounds.maxX=g.bounds.maxZ=60;g.buildCollisionGrid();
        g.state=ST_PLAY;g.demo=false;g.mute=true;g.curWeapon=W_M4;g.player.pos={0,0,0};g.player.yaw=g.player.pitch=0;g.player.onGround=true;g.player.health=100;g.player.stamina=1;g.player.eye=g.player.eyeTarget=dshk::EYE;
        g.player.rootT=g.player.mantleT=g.player.recoilPitch=g.player.recoilYaw=0;g.meleeTimer=g.throwTimer=0;g.weapons[W_M4]=WeaponState();g.weapons[W_M4].mag=30;g.weapons[W_M4].reserve=90;g.upg.open=false;g.wpnMenuOpen=false;g.showScores=false;g.grenadeType=GT_DSHK;g.clearGameplayInput();};
    fresh();check(g.grenadeCount(GT_DSHK)==dshk::CHARGES,"fresh life carries deployment charges");
    g.throwGrenade();check(g.dshk.on&&g.dshk.deployed&&g.dshk.ammo==dshk::BELT&&g.dshk.charges==dshk::CHARGES-1,"deploy creates finite belt and spends exactly one charge");
    check(std::fabs(g.dshk.pos.z+dshk::STANDOFF)<.01f,"emplacement pivot is ahead of operator");
    g.player.yaw=3;g.player.pitch=1.4f;g.updatePlayer(1.f/60);
    check(std::fabs(std::remainder(g.player.yaw-g.dshk.yaw,2*PI)-PI*.5f)<.001f&&g.player.pitch<=dshk::PITCH_MAX+.001f,"right traverse stops at ninety degrees");
    check(std::fabs(length(g.player.pos-g.dshk.pos)-dshk::STANDOFF)<.01f&&g.player.pos.x>.9f,"operator moves behind rotating cradle instead of losing sight of gun");
    g.player.yaw=-3;g.player.pitch=-2;g.updatePlayer(1.f/60);
    check(std::fabs(std::remainder(g.player.yaw-g.dshk.yaw,2*PI)+PI*.5f)<.001f&&g.player.pitch>=dshk::PITCH_MIN-.001f,"left traverse stops at ninety degrees");
    g.keys[g_set.key[ACT_FORWARD]]=true;g.updatePlayer(.05f);g.clearGameplayInput();
    check(!g.dshk.on&&g.dshk.deployed,"movement deliberately dismounts while leaving the emplacement available");
    const int charges=g.dshk.charges;g.player.pos=g.dshk.anchor;g.dshk.ammo=73;g.dshk.heat=.5f;g.pressed['F']=true;g.updateWeapons(.01f);
    check(g.dshk.on&&g.dshk.charges==charges&&g.dshk.ammo==73&&g.dshk.heat>.49f,"F remount preserves belt heat and deployment charge");
    const auto checkpoint=g.dshkCheckpointEncode();g.dshk.ammo=150;g.dshk.health=dshk::HEALTH;g.dshk.on=false;
    check(g.dshkCheckpointRestore(checkpoint)&&g.dshk.ammo==73&&g.dshk.heat>.49f&&!g.dshk.on&&g.dshk.deployed,"checkpoint restores finite emplacement resources dismounted");
    const auto preserved=g.dshkCheckpointEncode();check(!g.dshkCheckpointRestore(checkpoint+" corrupt")&&g.dshkCheckpointEncode()==preserved,"invalid checkpoint leaves emplacement state atomic");

    fresh();g.gameMode=MODE_SURVIVAL;g.throwGrenade();Enemy target;target.pos={0,0,-12};target.passive=true;target.health=target.maxHealth=1.e6f;g.enemies.push_back(target); // Finite-reserve mode: Practice intentionally replenishes all carried reserves each update.
    g.curWeapon=W_RPG;g.weapons[W_RPG].mag=1;g.weapons[W_RPG].reserve=2;g.weapons[W_RPG].cooldown=.3f;g.updateWeapons(.31f);
    g.mouseDown[0]=true;const int beforeShots=g.hfx.stats.shotsFired;g.updateWeapons(.01f);
    check(g.enemies[0].health<1.e6f&&g.dshk.ammo==dshk::BELT-1,"actual mounted round damages an enemy and consumes one belt round");
    check(g.weapons[W_RPG].mag==1&&g.weapons[W_RPG].reserve==2&&g.grenadesList.empty(),"mounting with RPG selected never launches a rocket or spends carried ammunition");
    check(g.player.recoilPitch>=dshk::KICK*.9f&&std::fabs(g.weapons[W_RPG].cooldown-.1f)<.002f,"mounted fire uses heavy recoil and six-hundred RPM cadence");
    for(int i=0;i<60;i++)g.updateWeapons(1.f/60);
    check(g.hfx.stats.shotsFired-beforeShots>=10&&g.hfx.stats.shotsFired-beforeShots<=12,"actual sixty-Hz trigger maintains approximately ten rounds per second");
    for(int i=0;i<6*60;i++)g.updateWeapons(1.f/60);
    check(g.dshk.overheated||g.dshk.heat>dshk::RESUME_HEAT,"continuous fire accumulates heat and forces burst management");
    g.mouseDown[0]=false;for(int i=0;i<4*60;i++)g.updateWeapons(1.f/60);
    check(!g.dshk.overheated&&g.dshk.heat<dshk::RESUME_HEAT,"release allows a hot barrel to recover");
    g.dshk.ammo=1;g.dshk.heat=0;g.dshk.fireCd=g.weapons[W_RPG].cooldown=0;g.mouseDown[0]=true;const int last=g.hfx.stats.shotsFired;g.updateWeapons(.01f);for(int i=0;i<60;i++)g.updateWeapons(1.f/60);
    check(g.dshk.ammo==0&&g.hfx.stats.shotsFired==last+1,"empty belt cannot manufacture additional shots");
    g.mouseDown[0]=false;while(g.dshk.deployed)g.updateWeapons(.1f);
    check(!g.dshk.on&&g.dshk.t==0&&g.weapons[W_RPG].mag==1,"lifetime removes emplacement without touching personal ammunition");

    fresh();g.throwGrenade();g.dshkDismount(false);int owner=0;
    const float ray=g.dshkRay(g.dshk.pos+Vec3(0,1,3),{0,0,-1},10,owner);
    check(owner==1&&ray<10,"receiver hit region is hittable from the world");
    check(g.dshkDamage(1,100,0)&&g.dshk.health==dshk::HEALTH-100,"authoritative emplacement damage reduces shared health");
    g.player.pos=g.dshk.anchor;g.dshkDeploy();g.dshkDamage(1,1000,0);
    check(!g.dshk.on&&!g.dshk.deployed&&g.dshk.health==0,"destroying a mounted gun immediately releases its operator");
    fresh();g.colliders={{{-8,0,-1.1f},{8,4,-1.f}}};g.buildCollisionGrid();g.throwGrenade();check(!g.dshk.on&&g.dshk.charges==dshk::CHARGES,"wall refusal preserves charge");
    fresh();g.player.onGround=false;g.throwGrenade();check(!g.dshk.on,"airborne operator cannot deploy");
    fresh();g.pvpm.active=true;g.pvpm.mode=PVP_TDM;check(g.dshkAvailable()&&g.gadgetPoolSize()==9&&g.gadgetPoolSlot(8)==GT_DSHK,"ordinary PvP exposes host-authoritative DShK in its gadget kit");g.pvpm.mode=PVP_EVOLUTION;check(!g.dshkAvailable(),"Evolution retains its assigned weapon restrictions");g.pvpm.active=false;
    MeshBuilder a,b,c;buildDshkModel(a,b,c);check(a.vertices.size()>200&&b.vertices.size()>1000&&c.vertices.size()>300,"distinct mount finned barrel spade grips and linked belt have actual geometry");
    float earlierScale=0;
    for(int testedWave:{30,100}) {
        fresh();g.gameMode=MODE_ZOMBIE;g.wave=testedWave;g.gunUpgradeTier=6;g.difficultyGun=1.1f;g.curWeapon=W_RPG;
        g_upgLocal.lvl[W_RPG]=0;const float scale=g.dshkDamageMul();g_upgLocal.lvl[W_RPG]=UPG_MAX_LEVEL;
        check(scale>1&&std::fabs(g.dshkDamageMul()-scale)<scale*.0001f,"wave-calibrated DShK ignores selected gun upgrade multiplier");
        if(earlierScale>0)check(scale>earlierScale*1.5f,"DShK keeps late-wave pressure and tier calibration through wave one hundred");earlierScale=scale;
        g.throwGrenade();g.dshk.fireCd=0;g.weapons[W_RPG].mag=1;g.weapons[W_RPG].cooldown=0;
        Enemy sample;sample.pos={0,0,-12};sample.passive=true;sample.health=sample.maxHealth=1.e7f;g.enemies.push_back(sample);
        g.tryFire();const float localDamage=1.e7f-g.enemies[0].health;g.enemies[0]=sample;g.dshkRemoteFire(2,g.dshk);const float remoteDamage=1.e7f-g.enemies[0].health;
        logLine("[dshktest] calibration wave=%d scale=%.4f local=%.1f remote=%.1f",testedWave,scale,localDamage,remoteDamage);
        check(localDamage>0&&std::fabs(localDamage-remoteDamage)<=std::max(2.f,localDamage*.03f),"local and host-simulated remote DShK rounds share calibrated damage");
    }

    // Real UDP request/state path; host chooses deployment, damage, cadence and resources.
    fresh();auto remote=std::make_unique<Game>();Game& client=*remote;client.gameMode=MODE_PRACTICE;client.resetGame();client.state=ST_PLAY;client.bounds=g.bounds;client.player.onGround=true;client.player.health=100;client.player.pos={3,0,0};client.player.yaw=client.player.pitch=0;client.curWeapon=W_M4;client.weapons[W_M4].mag=30;
    const bool hosted=g.net.host(0,false,0,"DSHK_HOST");sockaddr_in address{};int addressSize=sizeof(address);if(hosted)getsockname(g.net.m_sock,reinterpret_cast<sockaddr*>(&address),&addressSize);
    if(hosted)client.net.beginJoin(ntohs(address.sin_port),"127.0.0.1","DSHK_CLIENT");
    Game* observerPeer=nullptr;
    auto pump=[&](int milliseconds,bool fire=false){DWORD end=GetTickCount()+milliseconds;do{g.frameTime=client.frameTime=1.f/60;g.gameTime+=1.f/60;client.gameTime+=1.f/60;g.netPushLocal();client.netPushLocal();g.net.update(0);client.net.update(0);g.dshkNetPump();client.dshkNetPump();if(fire)client.updateWeapons(1.f/60);if(observerPeer){observerPeer->net.update(0);observerPeer->dshkNetPump();}Sleep(3);}while(static_cast<int>(end-GetTickCount())>0);};
    pump(600);check(hosted&&client.net.status()==NET_READY&&client.dshkEpoch>0,"real UDP peer receives host equipment epoch and charges");
    if(hosted&&client.net.status()==NET_READY) {
        const int id=client.net.myId();
        // Count real socket sends around only the equipment pump. Net's
        // ordinary pose/score/keepalive traffic is outside this measurement.
        int receivedStates=0;
        auto equipmentStep=[&](float dt){
            g.net.update(0);g.frameTime=dt;
            const long long before=g.net.m_winTxP;g.dshkNetPump();
            const long long sent=g.net.m_winTxP-before;
            client.net.update(0);
            for(const auto& line:client.net.evExtraction)if(line.rfind("XD ",0)==0)++receivedStates;
            client.dshkNetPump();return sent;
        };
        long long idlePackets=0;receivedStates=0;
        for(int i=0;i<100;i++)idlePackets+=equipmentStep(.1f);
        logLine("[dshktest] idle replication: simulated_s=10 updates=100 peers=%d actual_datagrams=%lld received_XD_states=%d prior_unbatched_10Hz_estimate=%d",
            g.net.peerCount(),idlePackets,receivedStates,100*g.net.peerCount()*(g.net.peerCount()-1));
        check(idlePackets>0&&idlePackets<=12&&receivedStates>=2&&receivedStates<=24,
            "idle equipment uses bounded batched one-second heartbeats over real UDP");
        client.dshk.charges=0;client.dshkRemotes.erase(g.net.myId());
        for(int i=0;i<12;i++)equipmentStep(.1f);
        check(client.dshk.charges==dshk::CHARGES&&client.dshkRemotes.count(g.net.myId())==1,
            "idle heartbeat repairs stale owner resources and missing remote state");
        // Drop the dirty update itself; a later heartbeat must still converge.
        g.dshk.charges=1;g.dshkSync=0;g.net.setTestImpairment(1,0,77);equipmentStep(.001f);g.net.setTestImpairment(0,0,1);
        const bool remainedStale=client.dshkRemotes[g.net.myId()].charges==dshk::CHARGES;
        for(int i=0;i<12;i++)equipmentStep(.1f);
        check(remainedStale&&client.dshkRemotes[g.net.myId()].charges==1,
            "lost immediate UDP update is repaired without another gameplay mutation");
        auto* hostOwner=g.net.findById(g.net.myId());++hostOwner->pvpLife;
        const long long localLifePackets=equipmentStep(.001f);
        check(localLifePackets>0&&client.dshkRemotes[g.net.myId()].life==hostOwner->pvpLife,
            "host-local life change publishes immediately during idle heartbeat interval");
        g.dshkSync=.9f;g.dshkAdoptHost();
        check(equipmentStep(.001f)>0,"adopting host ownership immediately republishes canonical equipment");
        client.grenadeType=GT_DSHK;client.dshkDeploy();pump(300);
        auto found=g.dshkRemotes.find(id);check(client.dshk.on&&found!=g.dshkRemotes.end()&&found->second.on&&found->second.charges==1,"host validates and replicates remote deployment once");
        long long activePackets=0;receivedStates=0;
        for(int i=0;i<10;i++)activePackets+=equipmentStep(.05f);
        check(activePackets>=4&&receivedStates>=8,"deployed emplacements retain frequent aim and resource updates");
        auto observerFixture=std::make_unique<Game>();Game& observer=*observerFixture;observer.mute=true;observer.gameMode=MODE_PRACTICE;observer.bounds=g.bounds;observerPeer=&observer;
        observer.net.beginJoin(ntohs(address.sin_port),"127.0.0.1","DSHK_OBSERVER");
        for(int i=0;i<200&&(observer.net.status()!=NET_READY||observer.dshkRemotes.count(id)==0);i++){pump(3);observer.net.update(0);observer.dshkNetPump();}
        check(observer.net.status()==NET_READY&&observer.dshkRemotes.count(id)&&observer.dshkRemotes[id].deployed,
            "late join receives complete batched deployed and undeployed owner states");
        target.pos={3,0,-12};target.health=target.maxHealth=10000;g.enemies.push_back(target);client.mouseDown[0]=true;const int carried=client.weapons[W_M4].mag;pump(320,true);client.mouseDown[0]=false;pump(120);
        check(g.enemies.back().health<10000&&client.dshk.ammo<dshk::BELT&&client.weapons[W_M4].mag==carried,"remote mounted intent damages on host without spoofing held-gun damage or ammunition");
        auto& canonical=g.dshkRemotes[id];const int ammunition=canonical.ammo,sequence=canonical.request,life=canonical.life;
        const std::string prefix="MI DSK "+std::to_string(g.dshkEpoch)+" ";
        client.net.sendModeInput(prefix+std::to_string(life)+" "+std::to_string(sequence)+" F 0 0");client.net.sendModeInput(prefix+std::to_string(life+1)+" "+std::to_string(sequence+1)+" F 0 0");client.net.sendModeInput(prefix+std::to_string(life)+" "+std::to_string(sequence+2)+" F 3.14 0");pump(160);
        check(canonical.ammo==ammunition,"duplicate wrong-life and out-of-traverse fire cannot spend or create shots");
        check(!client.dshkDamage(id,1000,0)&&canonical.health==dshk::HEALTH,"client cannot directly choose emplacement damage");
        const int chargesBefore=client.dshk.charges,ammoBefore=client.dshk.ammo;const float healthBefore=client.dshk.health;client.dshkHostChanged();check(client.dshk.charges==chargesBefore&&client.dshk.ammo==ammoBefore&&client.dshk.health==healthBefore,"host endpoint change preserves all carried emplacement resources");pump(100);
        // Start the actual match clock; merely setting active left timeLeft=0,
        // so the kill ended the fixture and correctly disabled later gadgets.
        PvpRules rules;check(g.pvpm.start(rules,PVP_TDM),"equipment combat fixture starts a live timed PvP round");g.pvpm.t=1;g.pvpm.addPlayer(g.net.myId(),0,"DSHK_HOST");g.pvpm.addPlayer(id,1,"DSHK_CLIENT");g.pvpm.find(g.net.myId())->pos={3,0,-8};g.pvpm.find(id)->pos={3,0,0};g.player.pos={3,0,-8};g.player.armor=0;g.spawnShield=0;g.enemies.clear();
        canonical.heat=0;canonical.overheated=false;canonical.fireCd=0;canonical.ammo=50;g.dshkSync=0;pump(120);client.mouseDown[0]=true;pump(300,true);client.mouseDown[0]=false;
        check(g.player.health<=0&&!g.hfx.killFeed.empty()&&g.hfx.killFeed.front().weapon=="DSHK","host-simulated remote DShK resolves PvP health and exact kill method");
        g.dshkDamage(id,1000,0);pump(160);check(!client.dshk.on&&!client.dshk.deployed&&client.dshk.health==0,"destroyed remote emplacement releases its owner and converges shared health");
        auto* remoteOwner=g.net.findById(id);++remoteOwner->pvpLife;client.net.findById(id)->pvpLife=remoteOwner->pvpLife;
        const long long respawnPackets=equipmentStep(.001f);
        check(respawnPackets>0&&client.dshk.life==remoteOwner->pvpLife&&client.dshk.charges==dshk::CHARGES&&client.dshk.ammo==dshk::BELT&&!client.dshk.deployed,
            "remote respawn immediately refills one authoritative life and removes old emplacement");
        const bool redeployed=client.dshkDeploy();pump(160);observer.net.update(0);observer.dshkNetPump();
        const bool visibleBeforeLeave=observer.dshkRemotes.count(id)&&observer.dshkRemotes[id].deployed;
        check(redeployed&&client.dshk.on&&g.dshkRemotes[id].on&&visibleBeforeLeave&&!g.pvpm.over,
            "respawned owner redeploys a genuine live emplacement before departure");
        logLine("[dshktest] departure precondition request=%d ownerOn=%d hostOn=%d observerVisible=%d life=%d/%d pending=%d state=%d",
            redeployed?1:0,client.dshk.on?1:0,g.dshkRemotes[id].on?1:0,visibleBeforeLeave?1:0,client.dshk.life,g.dshkRemotes[id].life,client.dshk.pending?1:0,client.state);
        client.net.leave();pump(160);observer.net.update(0);observer.dshkNetPump();
        logLine("[dshktest] departure result hostPeer=%d hostDeployed=%d observerState=%d observerDeployed=%d observerOn=%d",
            g.net.findById(id)?1:0,g.dshkRemotes[id].deployed?1:0,observer.net.status(),observer.dshkRemotes[id].deployed?1:0,observer.dshkRemotes[id].on?1:0);
        check(visibleBeforeLeave&&observer.dshkRemotes.count(id)&&!observer.dshkRemotes[id].deployed&&!observer.dshkRemotes[id].on,
            "owner departure promptly removes its deployed gun from other peers");
        observer.net.leave();observerPeer=nullptr;
    }
    client.net.leave();g.pvpStop();g.net.leave();prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;g_upgLocal=levels;
    logLine("[dshktest] %d passed, %d failed",passed,failures);return failures;
}
