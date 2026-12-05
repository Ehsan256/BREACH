// Input and presentation regressions use production Game methods. The
// headless runner does not stand in for rendered or human playtesting.
#include "game.h"
#include "level_christmas.h"
#include <algorithm>
#include <cmath>
#include <sstream>

int runChristmasAuditGameTests(Game& g){
    const auto savedSettings=g_set;const auto savedProfile=prog::g_prof;
    const bool savedReadOnly=prog::g_profReadOnly,savedDirty=prog::g_profDirty;
    struct Restore {decltype(g_set) settings;decltype(prog::g_prof) profile;bool readOnly,dirty;~Restore(){g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;}} restore{savedSettings,savedProfile,savedReadOnly,savedDirty};
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[christmasaudit] %s %s",ok?"PASS":"FAIL",label);};
    g.pvpStop();g.net.leave();g.mute=true;g.mapIndex=christmasMapId();g.gameMode=MODE_PRACTICE;
    g.buildLevel();g.resetGame();g.state=ST_PLAY;g.demo=false;g.hostilesEnabled=false;g.pvpBotCount=1;g.botRoster.clear();g.botRosterCustom=false;g.clearGameplayInput();
    check("production campaign creates the cookie and Santa fixture",g.pvpStart(PVP_CHRISTMAS)&&g.christmas.players.size()==2);
    const int local=g.pvpLocalId();int santa=-1;for(const auto& p:g.christmas.players)if(p.id!=local)santa=p.id;
    if(santa<0){g.pvpStop();return fail+1;}
    auto tick=[&](float seconds){while(seconds>0){const float dt=std::min(.025f,seconds);g.christmas.tick(dt,[&](const Vec3& a,const Vec3& b){return g.lineOfSight(a,b);});g.christmasCombatUpdate(dt);g.christmasReconcile();seconds-=dt;}};
    auto pose=[&](int id,Vec3 position){g.christmas.pose(id,position);if(auto* p=g.pvpm.find(id))p->pos=position;if(id==local){g.player.pos=position;g.player.vel={};g.player.onGround=true;}};
    auto setup=[&](){
        for(unsigned seed=1;seed<1000;++seed){ChristmasState state;state.reset(g.pvpm.epoch,seed);state.start({local,santa});if(state.santaId==santa){g.christmas=state;break;}}
        g.christmasRt=ChristmasRuntime();g.christmasRt.botShot=10000;g.pvpAppliedLife=g.pvpGrantLife=0;g.state=ST_PLAY;g.clearGameplayInput();
        for(auto& p:g.pvpm.pl){p.life=0;p.vitalSeq=0;p.health=100;p.armor=0;p.alive=p.present=p.connected=true;p.protectUntil=0;}
        g.christmasReconcile();g.christmas.phase=CHRISTMAS_ACTIVE;g.christmas.phaseLeft=.025f;tick(.025f);tick(8.1f);
        for(auto& p:g.pvpm.pl)p.protectUntil=0;g.spawnShield=0;
        pose(local,{0,0,546});pose(santa,{0,0,550});
        auto* cp=g.christmas.find(local);cp->cookieGun=1;cp->cookieOwned=1;cp->cookieMag[0]=10;cp->cookieReserve[0]=30;
        g.player.recoilYaw=g.player.recoilPitch=0;g.player.camBob=g.player.camRoll=g.player.bobAmt=0;g.player.yaw=PI;g.player.pitch=0;
        g.aiming=g.adsLatch=false;g.adsT=0;g.vm.fovBase=g.fovNow=g_set.fov;g.vm.zoomFov=g_set.fov-12;g.vm.scoped=false;g.scopeFade=0;
    };
    auto modeRequest=[&](int request,int kind,int stage){std::ostringstream line;line<<"MI CS "<<g.christmas.epoch<<' '<<g.christmas.find(local)->life<<' '<<stage<<' '<<request<<' '<<kind<<" 0 1 0";return line.str();};

    setup();g_set.adsToggle=false;g_set.fov=90;g.player.recoilPitch=.8f;g.player.recoilYaw=-.6f;g.vmKick=1;g.flashBlind=1;
    g.vm.scoped=true;g.scopeFade=1;g.vm.zoomFov=12;g.vm.fovBase=35;g.adsT=1;g.vmFlash=1;g.muzzleLightT=1;
    g.updateWeapons(.1f);
    check("cookie weapon update decays recoil kick and flash impairment",std::fabs(g.player.recoilPitch)<.8f&&std::fabs(g.player.recoilYaw)<.6f&&g.vmKick<1&&g.flashBlind>.89f&&g.flashBlind<.91f);
    check("cookie weapons clear inherited sniper scope and use their own zoom",!g.vm.scoped&&g.scopeFade==0&&std::fabs(g.vm.zoomFov-78)<.001f&&g.vm.fovBase>35&&g.vmFlash==0&&g.muzzleLightT==0);
    for(int i=0;i<20;++i)g.updateWeapons(.1f);
    check("cookie camera settles back to the configured hip field of view",std::fabs(g.vm.fovBase-g_set.fov)<.01f&&g.adsT<.001f&&std::fabs(g.player.recoilPitch)<.001f&&g.flashBlind==0);
    g.mouseDown[1]=true;g.updateWeapons(.1f);check("hold aiming engages on an armed cookie",g.aiming&&g.adsT>0);
    g.mouseDown[1]=false;g.updateWeapons(.1f);check("hold aiming releases when the button is released",!g.aiming);
    g_set.adsToggle=true;g.adsLatch=false;g.mousePressed[1]=true;g.updateWeapons(.1f);g.mousePressed[1]=false;g.updateWeapons(.1f);
    check("toggle aiming stays engaged after the first released click",g.aiming&&g.adsLatch);
    g.mousePressed[1]=true;g.updateWeapons(.1f);g.mousePressed[1]=false;
    check("a second toggle click exits cookie aiming",!g.aiming&&!g.adsLatch);
    auto* cp=g.christmas.find(local);cp->cookieGun=0;g.adsLatch=true;g.mouseDown[1]=true;g.updateWeapons(.1f);
    check("an unarmed snowball cookie cannot inherit a latched gun aim",!g.aiming&&!g.adsLatch&&!g.vm.scoped);
    cp->cookieGun=1;cp->gunReload=1;g.adsLatch=true;g.updateWeapons(.1f);
    check("reloading blocks cookie aiming and clears its toggle latch",!g.aiming&&!g.adsLatch);

    setup();cp=g.christmas.find(local);cp->cookieMag[0]=3;cp->cookieReserve[0]=10;g_set.key[ACT_RELOAD]='K';g.pressed['K']=true;g.christmasCombatControls(.025f);g.pressed['K']=false;
    check("cookie reload honors the player's rebound reload action",cp->gunReload>1.49f&&cp->cookieMag[0]==3&&cp->cookieReserve[0]==10);
    tick(1.6f);check("the rebound reload finishes with the real magazine and reserve transfer",cp->gunReload==0&&cp->cookieMag[0]==10&&cp->cookieReserve[0]==3);
    cp->cookieMag[0]=4;g.pressed['R']=true;g.christmasCombatControls(.025f);g.pressed['R']=false;
    check("the old reload key does not bypass the rebound action",cp->gunReload==0&&cp->cookieMag[0]==4);

    setup();cp=g.christmas.find(local);const int stage=g.christmas.stageSerial,requestBefore=cp->lastRequest;
    g.christmasRequest(local,modeRequest(100,2,stage-1));g.christmasRequest(local,modeRequest(101,3,stage+1));
    check("old and future stage ability inputs cannot cross a campaign boundary",cp->rushLeft==0&&cp->guardHealth==0&&cp->lastRequest==requestBefore);
    cp->rushCooldown=1;const auto refusedRush=modeRequest(102,2,stage);g.christmasRequest(local,refusedRush);
    check("a cooldown-refused click still consumes its authenticated request",cp->rushLeft==0&&cp->lastRequest==102);
    tick(1.1f);g.christmasRequest(local,refusedRush);
    check("replaying the refused click after cooldown cannot activate a new rush",cp->rushLeft==0&&cp->lastRequest==102);
    g.christmasRequest(local,modeRequest(103,2,stage));check("removed rush stays unavailable even after a fresh click",cp->rushLeft==0&&cp->lastRequest==103);
    g.christmas.phaseLeft=.025f;tick(.025f);cp=g.christmas.find(local);cp->snowballs=0;
    const auto refusedSnow=modeRequest(104,0,g.christmas.stageSerial);g.christmasRequest(local,refusedSnow);cp->snowballs=3;g.christmasRequest(local,refusedSnow);
    check("an empty-stock throw cannot become a delayed free throw after replenishment",g.christmas.balls.empty()&&cp->snowballs==3&&cp->lastRequest==104);
    g.christmasRequest(local,modeRequest(105,0,g.christmas.stageSerial));check("fresh kingdom snow input consumes exactly one replenished snowball",g.christmas.balls.size()==1&&cp->snowballs==2);

    setup();cp=g.christmas.find(local);g_set.adsToggle=false;g_set.sens=g_set.scopeSens=1;g_set.invertY=false;g_set.fov=80;
    g.vm.fovBase=g.fovNow=80;g.adsT=0;g.aiming=false;g.player.yaw=PI;g.player.pitch=std::atan2(-.3f,4.f);g.player.recoilYaw=g.player.recoilPitch=0;
    pose(local,{0,0,546});pose(santa,{4,0,546});g.player.vel={};g.player.eye=g.player.eyeTarget=1.4f;g.player.eyeV=0;
    const auto savedBots=g.botRoster;g.botRoster.clear(); // Keep this single input frame free of bot steering.
    g.mouseDX=-(PI*.5f)/(.0022f*g.sensScale()*g_set.sens);g.mouseDY=0;g.mousePressed[0]=g.mouseDown[0]=true;g.frameTime=.025f;
    const float beforeHealth=g.pvpm.find(santa)->health;g.update(.025f);g.botRoster=savedBots;g.mousePressed[0]=g.mouseDown[0]=false;
    cp=g.christmas.find(local);const Vec3 shotDirection=normalize(cp->gunTo-cp->gunFrom);
    logLine("[christmasaudit] same-frame yaw=%.5f dir=(%.3f,%.3f,%.3f) health=%.1f->%.1f mag=%d hit=%d",g.player.yaw,shotDirection.x,shotDirection.y,shotDirection.z,beforeHealth,g.pvpm.find(santa)->health,cp->cookieMag[0],cp->gunHit);
    check("same-frame mouse movement and click aim the bullet at the newly faced target",g.mouseDX==0&&cp->cookieMag[0]==9&&shotDirection.x>.98f&&cp->gunHit==1&&g.pvpm.find(santa)->health==beforeHealth-CHRISTMAS_COOKIE_DAMAGE);

    g.christmasRt.shotsSeen[999999]=50;g.christmasRt.remoteShotReady[999999]=99;g.christmasStructures.defenseRequests[999999]=99;g.christmasRt.shotsSeen[local]=cp->gunShot;
    g.christmasReconcile();check("retired identities leave no input or presentation cache behind",!g.christmasRt.shotsSeen.count(999999)&&!g.christmasRt.remoteShotReady.count(999999)&&!g.christmasStructures.defenseRequests.count(999999)&&g.christmasRt.shotsSeen.count(local));
    g.christmasRt.shotsSeen[local]=77;g.christmasRt.remoteShotReady[local]=99;g.christmasStructures.requests[local]=99;g.christmasStructures.defenseRequests[local]=99;
    g.christmasReconcile();check("same admission preserves replay and cooldown cursors",g.christmasRt.shotsSeen[local]==77&&g.christmasRt.remoteShotReady[local]==99&&g.christmasStructures.requests[local]==99&&g.christmasStructures.defenseRequests[local]==99);
    cp=g.christmas.find(local);cp->admission=++g.christmas.event;g.christmasReconcile();
    check("reused identity clears old admission input and shot cursors without needing an absent snapshot",!g.christmasRt.shotsSeen.count(local)&&!g.christmasRt.remoteShotReady.count(local)&&!g.christmasStructures.requests.count(local)&&!g.christmasStructures.defenseRequests.count(local)&&g.christmasRt.admissions[local]==cp->admission);

    setup();g.startWeapon=g_set.primary=W_M4;prog::g_prof.inventory.active=0;
    auto& savedBuild=prog::g_prof.inventory.loadouts[0].build[0];savedBuild.weapon=W_M4;
    savedBuild.attachments[armory::MAGAZINE]=armory::EXTENDED_MAG;
    g.progSpawnApply();
    check("saved attachments cannot change the campaign's advertised stock firearm stats",
        !g.weapons[W_M4].armoryConfigured&&weaponMagSize(g.weapons[W_M4],W_M4)==WEAPONS[W_M4].magSize&&savedBuild.attachments[armory::MAGAZINE]==armory::EXTENDED_MAG);
    prog::g_prof.inventory.active=-1;

    setup();const size_t coverCount=g.colliders.size();const bool gridReady=g.colGrid.valid;
    g.colliders.push_back({{-2,0,547.8f},{2,1.65f,548.2f}});g.colGrid.valid=false;
    g.player.crouched=false;const float headOnlyHealth=g.player.health;
    check("a visible standing head remains hittable above torso-height cover",
        !g.lineOfSight({0,1.7f,550},{0,1.5f,546})&&g.lineOfSight({0,1.7f,550},{0,1.78f,546})&&
        g.christmasRemoteHit(santa,local,1,true,0)&&g.player.health==headOnlyHealth-CHRISTMAS_SIEGE_RIFLE_DAMAGE);
    g.christmasRt.remoteShotReady.clear();g.player.crouched=true;
    check("cover validation does not sample a standing head above a crouched cookie",
        !g.christmasRemoteHit(santa,local,1,true,0)&&g.player.health==headOnlyHealth-CHRISTMAS_SIEGE_RIFLE_DAMAGE);
    g.colliders.resize(coverCount);g.colGrid.valid=gridReady;g.player.crouched=false;

    // Reverse the roles, then let the real lake rule mark the cookie escaped.
    // Its retained scoreboard/peer body must stop obstructing Santa's rays.
    for(unsigned seed=1;seed<1000;++seed){ChristmasState state;state.reset(g.pvpm.epoch,seed);state.start({local,santa});if(state.santaId==local){g.christmas=state;break;}}
    g.christmasRt=ChristmasRuntime();g.pvpAppliedLife=g.pvpGrantLife=0;g.state=ST_PLAY;g.clearGameplayInput();
    for(auto& p:g.pvpm.pl){p.life=0;p.vitalSeq=0;p.health=100;p.alive=p.present=p.connected=true;}
    g.christmasReconcile();g.christmas.phase=CHRISTMAS_ACTIVE;g.christmas.phaseLeft=.025f;tick(.025f);tick(8.1f);g.christmas.phaseLeft=.025f;tick(.025f);
    pose(local,{0,0,950});pose(santa,{0,0,960});g.christmasReconcile();float rayDistance=30,multiplier=0;int rayIndex=-1;
    const bool liveRay=g.rayEnemy({0,1,950},{0,0,1},30,rayDistance,rayIndex,multiplier);
    check("a live cookie bot has a hittable body before reaching the lake",liveRay&&rayIndex>=0&&g.enemies[rayIndex].pvpBotId==santa);
    tick(.025f);rayDistance=30;rayIndex=-1;
    check("a genuinely escaped cookie bot no longer blocks weapon ray queries",g.christmas.escaped(santa)&&!g.rayEnemy({0,1,950},{0,0,1},30,rayDistance,rayIndex,multiplier));

    // Real sockets establish host/client ownership; received packet queues
    // deliberately control ordering so sleeps cannot mask a transient spawn.
    setup();Net witness;
    const bool hosted=g.net.host(26021,false,g.mapIndex,"AUDIT_SPAWN_HOST");
    if(hosted)witness.beginJoin(26021,"127.0.0.1","AUDIT_LATE_COOKIE");
    auto pumpWitness=[&](int ms){const DWORD end=GetTickCount()+ms;do{g.net.update(0);witness.update(0);Sleep(2);}while(int(end-GetTickCount())>0);};
    if(hosted)pumpWitness(450);
    const bool joined=hosted&&witness.status()==NET_READY;
    check("late-spawn audit establishes real host and remote transport roles",joined);
    if(joined){
        const int lateId=witness.myId();
        auto hasSpawn=[&](int id){for(const auto& line:witness.evPvp){int assigned=0;PvpSpawn spawn;float protect=0;if(pvpDecodeSpawn(line.c_str(),assigned,spawn,protect)&&assigned==id)return true;}return false;};
        witness.evPvp.clear();g.pvpm.addPlayer(lateId,0,"LATE_COOKIE");g.christmas.admit(lateId);g.christmasReconcile();pumpWitness(70);
        check("a late Siege spectator receives no live spawn grant or resend",g.christmas.find(lateId)->status==CHRISTMAS_ELIMINATED&&!g.pvpm.find(lateId)->alive&&!hasSpawn(lateId)&&!g.pvpSpawnResend.count(lateId));
        g.christmas.phaseLeft=.025f;tick(.025f);const int kingdomLate=700001;
        witness.evPvp.clear();g.pvpm.addPlayer(kingdomLate,0,"LATE_KINGDOM_COOKIE");g.christmas.admit(kingdomLate);g.christmasReconcile();pumpWitness(70);
        check("a late Kingdom spectator also receives no live spawn grant",g.christmas.stage==CHRISTMAS_KINGDOM&&g.christmas.find(kingdomLate)->status==CHRISTMAS_ELIMINATED&&!hasSpawn(kingdomLate)&&!g.pvpSpawnResend.count(kingdomLate));
        witness.evPvp.clear();g.christmas.phase=CHRISTMAS_INTERMISSION;g.christmas.phaseLeft=.025f;tick(.025f);pumpWitness(70);
        check("the next turn grants the late player a real playable life",g.christmas.find(lateId)->status==CHRISTMAS_ALIVE&&g.pvpm.find(lateId)->alive&&hasSpawn(lateId));
    }
    witness.leave();g.pvpStop();g.net.leave();

    Net authority;const bool authorityReady=authority.host(26022,false,g.mapIndex,"AUDIT_ORDER_HOST");
    if(authorityReady)g.net.beginJoin(26022,"127.0.0.1","AUDIT_ORDER_COOKIE");
    auto pumpAuthority=[&](int ms){const DWORD end=GetTickCount()+ms;do{authority.update(0);g.net.update(0);Sleep(2);}while(int(end-GetTickCount())>0);};
    if(authorityReady)pumpAuthority(450);
    const bool clientReady=authorityReady&&g.net.status()==NET_READY;
    check("spawn ordering audit establishes an authenticated client role",clientReady);
    if(clientReady){
        const int owner=g.net.myId(),hostId=authority.myId(),epoch=319;
        auto resetReceiver=[&](){
            g.pvpStart(PVP_CHRISTMAS);g.pvpm.epoch=epoch;g.net.pvpEpoch=epoch;g.net.evPvp.clear();g.botRoster.clear();g.clearGameplayInput();
            g.pvpAppliedLife=g.pvpGrantLife=0;g.pvpGrant=false;g.state=ST_DEAD;g.player.health=0;g.grenades=0;
            for(auto& p:g.pvpm.pl){p.life=0;p.alive=true;p.health=100;p.vitalSeq=0;}
        };
        auto campaign=[&](bool late,ChristmasStage desired){
            ChristmasState result;
            for(unsigned seed=1;seed<1000;++seed){result.reset(epoch,seed);result.start({hostId,late?700002:owner});if(result.santaId==hostId)break;}
            result.phase=CHRISTMAS_ACTIVE;result.phaseLeft=300;
            if(desired!=CHRISTMAS_HUNT){result.phaseLeft=.025f;result.tick(.025f);for(int i=0;i<321;++i)result.tick(.025f);}
            if(desired==CHRISTMAS_KINGDOM){result.phaseLeft=.025f;result.tick(.025f);}
            if(late)result.admit(owner);
            result.seq=1;return result;
        };
        auto appendState=[&](const ChristmasState& state){for(const auto& line:christmasPackets(state))g.net.evPvp.push_back(line);};
        for(auto stage:{CHRISTMAS_SIEGE,CHRISTMAS_KINGDOM}){
            resetReceiver();const auto state=campaign(true,stage);const auto* role=state.find(owner);
            const auto grant=pvpEncodeSpawn(owner,{role->pos,PI},3,epoch,role->life);
            g.net.evPvp={grant};g.pvpUpdate(0);
            check(stage==CHRISTMAS_SIEGE?"PS ahead of Siege role metadata cannot spawn a spectator":"PS ahead of Kingdom role metadata cannot spawn a spectator",g.state==ST_DEAD&&g.pvpAppliedLife==0&&!g.pvpGrant&&g.grenades==0&&g.net.evPvp.size()==1);
            appendState(state);g.pvpUpdate(0);g.pvpUpdate(0);
            check(stage==CHRISTMAS_SIEGE?"eliminated Siege CX discards the held grant without a live body":"eliminated Kingdom CX discards the held grant without a live body",g.christmas.find(owner)&&g.christmas.find(owner)->status==CHRISTMAS_ELIMINATED&&g.state==ST_DEAD&&g.pvpAppliedLife==0&&!g.pvpGrant&&!g.pvpm.find(owner)->alive&&g.net.evPvp.empty());
        }
        resetReceiver();auto living=campaign(false,CHRISTMAS_HUNT);const auto* aliveRole=living.find(owner);
        const auto initialGrant=pvpEncodeSpawn(owner,{aliveRole->pos,PI},3,epoch,aliveRole->life);
        g.net.evPvp={initialGrant};g.pvpUpdate(0);
        check("a legitimate initial grant waits intact for its matching alive CX",g.state==ST_DEAD&&g.pvpAppliedLife==0&&g.net.evPvp.size()==1);
        appendState(living);g.pvpUpdate(0);g.pvpUpdate(0);
        check("the deferred initial grant and alive CX deploy exactly one life",g.state==ST_PLAY&&g.pvpAppliedLife==1&&g.pvpm.find(owner)->alive&&g.player.health==100&&!g.pvpGrant&&g.net.evPvp.empty());
        living.fatal(owner,hostId);for(int i=0;i<81;++i)living.tick(.025f);living.seq=2;
        const auto* respawnRole=living.find(owner);const auto nextGrant=pvpEncodeSpawn(owner,{respawnRole->pos,PI},3,epoch,respawnRole->life);
        g.state=ST_DEAD;g.player.health=0;g.pvpm.find(owner)->alive=false;g.net.evPvp={nextGrant};g.pvpUpdate(0);
        check("a future respawn grant waits for new-life role metadata",respawnRole->life==2&&g.state==ST_DEAD&&g.pvpAppliedLife==1&&g.net.evPvp.size()==1);
        appendState(living);g.pvpUpdate(0);g.pvpUpdate(0);
        check("matching new-life CX consumes the buffered respawn without loss",g.state==ST_PLAY&&g.pvpAppliedLife==2&&g.pvpm.find(owner)->alive&&g.player.health==100&&!g.pvpGrant&&g.net.evPvp.empty());
    }
    g.clearGameplayInput();g.pvpStop();g.net.leave();authority.leave();logLine("[christmasaudit] ---- %d pass, %d fail ----",pass,fail);return fail;
}
