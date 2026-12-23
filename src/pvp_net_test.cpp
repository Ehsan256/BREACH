// End-to-end human PvP transitions over real loopback UDP. No AI actors.
#include "game.h"
#include "mapdef.h"
#include "classic_dust2.h"
#include <cstdlib>
#include <cmath>
#include <memory>
#include <string>

int runPvpNetTests(Game&) {
    using prog::g_prof;using prog::g_profDirty;using prog::g_profReadOnly;
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[pvpnettest] %s %s",ok?"PASS":"FAIL",name);};
    auto savedProfile=g_prof;bool savedDirty=g_profDirty,savedReadOnly=g_profReadOnly;
    auto savedSettings=g_set;
    g_profReadOnly=true;g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),ally=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& a=*ally;
    auto cleanup=[&](){for(Game* g:{&h,&c,&a}){g->pvpStop();g->net.leave();}g_prof=savedProfile;g_profDirty=savedDirty;g_profReadOnly=savedReadOnly;g_set=savedSettings;};
    const char* arena=std::getenv("MW4_PVP_TEST_MAP");
    const MapDef* map=mapDefByKey(arena&&*arena?arena:"foundry");
    check("real PvP arena is available",map&&pvpRulesForMap(map->id));
    if(!map){cleanup();return failed;}
    for(Game* g:{&h,&c,&a}) {
        g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();
        g->state=ST_PLAY;g->hostilesEnabled=false;g->demo=false;g->curWeapon=W_M4;
        g->clearGameplayInput();g->player.armor=0;
    }
    constexpr int port=25971;
    if(!h.net.host(port,false,map->id,"PVP_HOST")){check("bind UDP PvP host",false);cleanup();return failed;}
    c.net.beginJoin(port,"127.0.0.1","PVP_CLIENT");
    auto handshake=[&](int ms){DWORD end=GetTickCount()+ms;do{h.net.update(0);c.net.update(0);a.net.update(0);Sleep(2);}while((int)(end-GetTickCount())>0);};
    handshake(500);a.net.beginJoin(port,"127.0.0.1","PVP_ALLY");handshake(500);
    check("two human peers join the host through the real LAN handshake",c.net.status()==NET_READY&&a.net.status()==NET_READY&&h.net.peerCount()==3);
    if(c.net.status()!=NET_READY||a.net.status()!=NET_READY){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId(),aid=a.net.myId();
    // Cosmetic snapshots must survive the real owner -> host -> third player relay.
    for(int wi=0;wi<WEAPON_COUNT;wi++) {
        c.curWeapon=wi;g_set.skin=isSignatureWeapon(wi)?wi-W_SPECTRE:0;g_prof.camo[wi]=6;
        c.player.crouched=true;c.aiming=true;c.hfx.stats.shotsFired=wi+1;
        auto& weapon=c.weapons[wi];weapon.optic=OPT_REDDOT;weapon.suppressor=weaponCanSuppress(wi);weapon.grip=weaponCanGrip(wi);
        weapon.configuration=armory::fromLegacy(wi,weapon.optic,weapon.suppressor,weapon.grip,6);weapon.armoryConfigured=true;
        if(wi!=W_KATANA)reloadDebugFreeze(weapon,wi,true,.55f);
        c.netPushLocal();
        auto poseArrived=[&](){
            const auto* received=h.net.findById(cid);const auto* relayed=a.net.findById(cid);
            const auto* sent=c.net.findById(cid);
            return received&&relayed&&sent&&received->weapon==wi&&relayed->weapon==wi&&received->presentation.camo==6&&relayed->presentation.camo==6&&
                received->presentation.phase==sent->presentation.phase&&relayed->presentation.phaseU==sent->presentation.phaseU&&
                relayed->presentation.flags==sent->presentation.flags&&relayed->attach==sent->attach;
        };
        // Owner and host send on independent 50 ms ticks. A fixed 140 ms sleep
        // can expire between relay ticks under scheduler/asset-loading stalls.
        // Await the actual unchanged assertions, with a bounded failure path.
        const DWORD deadline=GetTickCount()+600;
        do{handshake(10);}while(!poseArrived()&&int(deadline-GetTickCount())>0);
        if(!poseArrived())logLine("[pvpnettest] relay timeout weapon=%d host=%d observer=%d",wi,h.net.findById(cid)?h.net.findById(cid)->weapon:-1,a.net.findById(cid)?a.net.findById(cid)->weapon:-1);
        check(("weapon "+std::to_string(wi)+" reload/material/attachment pose survives actual UDP relay").c_str(),poseArrived());
        reloadCancel(weapon);
    }
    g_set=savedSettings;c.curWeapon=W_M4;c.player.crouched=false;c.aiming=false;c.hfx.stats.shotsFired=0;
    c.weapons[W_M4].suppressor=c.weapons[W_M4].grip=false;c.weapons[W_M4].optic=-1;c.weapons[W_M4].armoryConfigured=false;c.netPushLocal();
    h.playerName="PVP_HOST";c.playerName="PVP_CLIENT";a.playerName="PVP_ALLY";
    Game& friendlyShooter=h.net.myTeam()==a.net.myTeam()?h:c;
    check("real roster supplies an enemy pair and a same-team pair",h.net.myTeam()!=c.net.myTeam()&&friendlyShooter.net.myTeam()==a.net.myTeam());
    check("host starts the actual team match",h.pvpStart(PVP_TDM));
    check("real arena uses the requested two-second respawn delay",h.pvpm.rules&&std::fabs(h.pvpm.rules->respawnDelay-2.f)<.001f);
    std::string lastSpawn,lastKill,lastVitals;
    auto step=[&](float dt){
        h.frameTime=dt;h.update(dt);
        c.net.update(c.gameTime);
        for(const auto& line:c.net.evPvp){
            int spawnId=0;PvpSpawn assignment;float protect=0;
            if(pvpDecodeSpawn(line.c_str(),spawnId,assignment,protect)&&spawnId==cid)lastSpawn=line;
            if(line.rfind("PK ",0)==0)lastKill=line;
            int epoch=0,vitalId=0;
            if(sscanf(line.c_str(),"PH %d %d",&epoch,&vitalId)==2&&vitalId==cid)lastVitals=line;
        }
        for(Game* g:{&c,&a}){g->frameTime=dt;g->update(dt);}Sleep(2);
    };
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++)step(.02f);drain(65);};
    drain(500);
    check("both clients enter the shared PvP match without local spawn authority",c.pvpOn()&&a.pvpOn()&&c.pvpm.mode==PVP_TDM&&a.pvpm.mode==PVP_TDM);
    check("initial spawn assignments are consumed while alive",!c.pvpGrant&&!a.pvpGrant&&c.state==ST_PLAY&&a.state==ST_PLAY);
    Vec3 firingPosition;bool lane=false;
    for(float z=std::ceil(map->bounds.minZ+1.2f);z<=map->bounds.maxZ-1.2f&&!lane;z+=2)
        for(float x=std::ceil(map->bounds.minX+1.2f);x<=map->bounds.maxX-1.2f&&!lane;x+=2) {
        Vec3 p(x,0,z),target=p+Vec3(0,0,-5),friendPos=p+Vec3(5,0,0);
        auto inside=[&](const Vec3& v){return v.x>=h.bounds.minX+1.2f&&v.x<=h.bounds.maxX-1.2f&&v.z>=h.bounds.minZ+1.2f&&v.z<=h.bounds.maxZ-1.2f;};
        if(!inside(p)||!inside(target)||!inside(friendPos))continue;
        std::vector<float> floors;
        if(dust2Active())dust2Floors(p.x,p.z,floors);
        else floors.push_back(h.groundHeightAt(p.x,p.z,.4f,0,0));
        for(float floor:floors) {
            p.y=floor;target.y=h.groundHeightAt(target.x,target.z,.4f,p.y,0);friendPos.y=h.groundHeightAt(friendPos.x,friendPos.z,.4f,p.y,0);
            if(std::fabs(p.y-target.y)>.05f||std::fabs(p.y-friendPos.y)>.05f)continue;
            if(h.trav.waterAt(p)||h.trav.waterAt(target)||h.trav.waterAt(friendPos))continue;
        bool aimClear=true;
        for(float height:{1.15f,1.72f}) {
            const Vec3 delta=target+Vec3(0,height,0)-(p+Vec3(0,1.66f,0));float hit=0;Vec3 normal;
            if(h.rayBallistic(p+Vec3(0,1.66f,0),normalize(delta),length(delta),hit,normal))aimClear=false;
        }
        if(aimClear&&!h.circleBlocked(p.x,p.z,p.y,.4f,1.9f,0)&&!h.circleBlocked(target.x,target.z,target.y,.4f,1.9f,0)&&
           !h.circleBlocked(friendPos.x,friendPos.z,friendPos.y,.4f,1.9f,0)&&h.lineOfSight(p+Vec3(0,1.6f,0),target+Vec3(0,1.6f,0))&&
           h.lineOfSight(p+Vec3(0,1.6f,0),friendPos+Vec3(0,1.6f,0))&&
           h.lineOfSight(target+Vec3(0,1.6f,0),friendPos+Vec3(0,1.6f,0))){firingPosition=p;lane=true;break;}
        }
    }
    check("fixture locates an unobstructed firing lane in the real map",lane);
    if(!lane){cleanup();return failed;}
    logLine("[pvpnettest] arena=%s lane=%.3f,%.3f,%.3f",map->key,firingPosition.x,firingPosition.y,firingPosition.z);
    auto lineUp=[&](){
        h.player.pos=firingPosition;c.player.pos=firingPosition+Vec3(0,0,-5);a.player.pos=firingPosition+Vec3(5,0,0);
        h.player.yaw=0;c.player.yaw=PI;a.player.yaw=PI*.5f;
        for(Game* g:{&h,&c,&a}){g->player.pitch=0;g->player.vel={};g->clearGameplayInput();g->netPushLocal();}
        drain(250);
    };
    auto rifleHits=[](Game& shooter,int target,int count,bool head=false){for(int shot=0;shot<count;++shot)shooter.net.hitPlayer(target,20,head,false,W_M4);};
    lineUp();
    check("real update preserves distinct in-bounds firing positions",length(h.player.pos-c.player.pos)>4.5f&&length(h.player.pos-a.player.pos)>4.5f);
    int initialKills=h.pvpm.find(hid)?h.pvpm.find(hid)->kills:0;
    rifleHits(h,cid,5);drain(120);
    check("spawn protection rejects damage and false kill credit on every peer",c.player.health==100&&c.state==ST_PLAY&&h.pvpm.find(hid)&&h.pvpm.find(hid)->kills==initialKills&&h.hfx.pvpKill.newest==0);
    advance(5.2f);lineUp();
    rifleHits(friendlyShooter,aid,5);drain(120);
    check("friendly lethal reports never create damage or kill credit",a.player.health==100&&a.state==ST_PLAY&&h.pvpm.find(hid)->kills==initialKills&&h.hfx.pvpKill.newest==0&&c.hfx.pvpKill.newest==0);
    bool armorGrant=h.pvpPickupVitals(cid,3,100);drain(120);
    check("trusted host armor pickup reaches the actual remote player",armorGrant&&c.player.armor==100&&h.pvpm.find(cid)->armor==100);
    rifleHits(h,cid,5);drain(120);
    check("armor mitigation cannot become a false lethal hit or kill confirmation",std::fabs(c.player.health-60)<.01f&&std::fabs(c.player.armor-40)<.01f&&c.state==ST_PLAY&&std::fabs(h.pvpm.find(cid)->health-60)<.01f&&h.pvpm.find(hid)->kills==initialKills&&h.hfx.pvpKill.newest==0);
    std::string previousLifeSpawn=lastSpawn;int firstLife=h.pvpm.find(cid)->life;
    rifleHits(h,cid,5,true);drain(120);
    check("real host hit kills the client once and credits one enemy kill",c.state==ST_DEAD&&c.player.health==0&&h.pvpm.find(cid)&&!h.pvpm.find(cid)->alive&&h.pvpm.find(hid)->kills==initialKills+1);
    check("credited enemy kill produces one authoritative elimination confirmation",h.hfx.pvpKill.newest>0&&h.hfx.pvpKill.combo==1&&h.hfx.pvpKill.head);
    std::string previousLifeVitals=lastVitals;
    // Deliberately retain transient state during the dead phase: a new life
    // must clear it, and dead players must never release a cooked grenade.
    c.adsLatch=c.aiming=true;c.adsT=c.scopeFade=1;c.cooking=true;c.cookT=.5f;
    c.player.mantleT=.3f;c.player.pitch=-.55f;c.player.stamina=.1f;
    c.meleeTimer=.4f;c.throwTimer=.3f;c.fireBufT=.2f;c.wheelQueue=2;
    c.weapons[c.curWeapon].reloading=true;c.weapons[c.curWeapon].reloadTimer=1;
    if(!previousLifeSpawn.empty())for(int i=0;i<3;i++)h.net.sendPvp(previousLifeSpawn,true);
    drain(100);
    check("a deferred grant from the previous life cannot revive a newly dead client",!previousLifeSpawn.empty()&&c.state==ST_DEAD&&!c.pvpGrant);
    // Reproduce an owner's in-flight pre-death P reports over its own socket.
    // The actual Game remains dead; transport reports may never heal the host.
    for(int i=0;i<12;i++) {
        c.net.pushLocal(c.player.pos.x,c.player.pos.y,c.player.pos.z,c.player.yaw,c.player.pitch,100,true,c.curWeapon,c.netKills,c.netDeaths);
        c.net.update(0);h.net.update(0);h.netHandleEvents();h.pvpUpdate(0);Sleep(10);
    }
    c.netPushLocal();
    check("stale live movement reports cannot heal or resurrect a dead authoritative player",c.state==ST_DEAD&&h.pvpm.find(cid)->health==0&&!h.pvpm.find(cid)->alive&&h.net.findById(cid)&&!h.net.findById(cid)->alive&&h.net.findById(cid)->health==0);
    // Freeze the authoritative corpse even when the owner never processed its
    // death and keeps publishing a live pose at a new location.
    {
        const NetPlayer* pinned=h.net.findById(cid);const PvpPlayer* matchBody=h.pvpm.find(cid);
        const Vec3 bodyPose(pinned->x,pinned->y,pinned->z),matchPose=matchBody->pos,walked=bodyPose+Vec3(6,0,6);
        for(int i=0;i<12;i++) {
            c.net.pushLocal(walked.x,walked.y,walked.z,c.player.yaw,0,100,true,c.curWeapon,c.netKills,c.netDeaths);
            c.net.update(0);h.net.update(0);h.netHandleEvents();h.pvpUpdate(0);Sleep(10);
        }
        pinned=h.net.findById(cid);matchBody=h.pvpm.find(cid);
        check("a dead owner still publishing a live pose cannot walk the authoritative corpse",
            pinned&&matchBody&&!pinned->alive&&!matchBody->alive&&
            length(Vec3(pinned->x,pinned->y,pinned->z)-bodyPose)<.001f&&
            length(Vec3(pinned->rx,pinned->ry,pinned->rz)-bodyPose)<.001f&&length(matchBody->pos-matchPose)<.001f);
        const Vec3 localPose=c.player.pos;c.player.pos=walked;
        for(int i=0;i<12;i++) {
            c.netPushLocal();c.net.update(0);h.net.update(0);h.netHandleEvents();h.pvpUpdate(0);Sleep(10);
        }
        pinned=h.net.findById(cid);
        check("a client already on the death screen cannot move its corpse with dead pose packets",
            pinned&&length(Vec3(pinned->x,pinned->y,pinned->z)-bodyPose)<.001f);
        c.player.pos=localPose;c.netPushLocal();
    }
    const int deaths=c.netDeaths;const float deathClock=c.gameTime-c.player.deathTimer;float deadElapsed=0;bool early=false;
    for(int i=0;i<98;i++){step(.02f);deadElapsed+=.02f;if(c.state!=ST_DEAD)early=true;}
    check("dead client stays dead for at least two simulation seconds",!early&&c.state==ST_DEAD&&c.netDeaths==deaths);
    for(int i=0;i<20;i++)step(.02f);
    check("client remains dead after delay until a manual respawn request",c.state==ST_DEAD&&!h.pvpm.find(cid)->alive);
    // A real keyboard press lasts one frame. Simulate the host clock trailing
    // the client's displayed cooldown: rejecting this one request used to
    // strand the client as a corpse unless Space was pressed repeatedly.
    h.pvpm.find(cid)->respawnAt=h.pvpm.t+.35f;
    c.inputKey(VK_SPACE,true,false);step(.02f);
    c.inputKey(VK_SPACE,false,false);c.pressed[VK_SPACE]=false;
    check("one Space tap cannot bypass the host respawn cooldown",c.state==ST_DEAD&&!h.pvpm.find(cid)->alive);
    // Opening a picker after submitting the request must not hold a granted
    // life on the death screen while other peers consider that player alive.
    c.gadgetPickOpen=true;
    for(int i=0;i<250&&c.state==ST_DEAD;i++){step(.02f);deadElapsed+=.02f;}
    drain(150);
    logLine("[pvpnettest] first lifecycle state=%d hp=%.3f elapsed=%.3f hostLife=%d applied=%d expected=%d deaths=%d expectedDeaths=%d grant=%d capturedPS=%d capturedPH=%d",c.state,c.player.health,c.gameTime-deathClock,h.pvpm.find(cid)->life,c.pvpAppliedLife,firstLife+1,c.netDeaths,deaths,c.pvpGrant?1:0,!lastSpawn.empty(),!lastVitals.empty());
    check("one host-authorized respawn returns the client with matching live state",c.state==ST_PLAY&&c.player.health==100&&c.netDeaths==deaths&&!c.pvpGrant&&h.pvpm.find(cid)->alive&&h.net.findById(cid)&&h.net.findById(cid)->alive&&h.pvpm.find(cid)->life==firstLife+1&&c.pvpAppliedLife==firstLife+1&&c.gameTime-deathClock>=1.999f);
    check("an accepted spawn closes the picker and restores the third peer's live actor",!c.gadgetPickOpen&&a.net.findById(cid)&&a.net.findById(cid)->alive&&a.net.findById(cid)->pvpLife==c.pvpAppliedLife);
    check("respawn clears ADS cooking buffered attacks reload killcam and death pose",!c.adsLatch&&!c.aiming&&c.adsT<.01f&&c.scopeFade<.01f&&!c.cooking&&c.meleeTimer<=0&&c.throwTimer<=0&&c.fireBufT<=0&&c.wheelQueue==0&&!c.weapons[c.curWeapon].reloading&&!c.prt.kc.active&&!c.prt.camOn&&c.player.mantleT==0&&std::fabs(c.player.pitch)<.001f&&c.player.stamina==1);
    Vec3 beforeReplay=c.player.pos;int confirmed=c.hfx.pvpKill.newest;size_t seenKills=c.pvpSeenKills.size();
    if(!lastSpawn.empty())for(int i=0;i<3;i++)h.net.sendPvp(lastSpawn,true);
    if(!lastKill.empty())for(int i=0;i<3;i++)h.net.sendPvp(lastKill,true);
    if(!previousLifeVitals.empty())for(int i=0;i<3;i++)h.net.sendPvp(previousLifeVitals,true);
    drain(150);
    check("duplicate spawn and kill payloads cannot arm a future respawn or repeat feedback",!lastSpawn.empty()&&!lastKill.empty()&&!c.pvpGrant&&c.state==ST_PLAY&&c.netDeaths==deaths&&c.hfx.pvpKill.newest==confirmed&&c.pvpSeenKills.size()==seenKills&&length(c.player.pos-beforeReplay)<.05f);
    check("late death vitals from an older life cannot kill the respawned client",!previousLifeVitals.empty()&&c.player.health==100&&c.state==ST_PLAY&&c.netDeaths==deaths);
    // A spawn grant is a persistent assignment, not one reliable packet. Drop
    // an acknowledged PS before the game consumes it (queue loss / discard) and
    // verify the host's repeated grant revives the owner without another input.
    advance(5.2f);lineUp();
    const int lostLife=h.pvpm.find(cid)?h.pvpm.find(cid)->life+1:0;
    rifleHits(h,cid,5,true);drain(150);
    const bool lostDeath=c.state==ST_DEAD;
    for(int i=0;i<118;i++)step(.02f);
    bool dropSpawn=true,spawnLost=false;
    auto stepLostSpawn=[&](float dt){
        h.frameTime=dt;h.update(dt);
        c.net.update(c.gameTime);
        for(auto it=c.net.evPvp.begin();it!=c.net.evPvp.end();) {
            int spawnId=0,spawnEpoch=0,spawnLife=0;PvpSpawn assignment;float protect=0;
            if(dropSpawn&&pvpDecodeSpawn(it->c_str(),spawnId,assignment,protect,&spawnEpoch,&spawnLife)&&
               spawnId==cid&&spawnLife>c.pvpAppliedLife) {
                spawnLost=true;it=c.net.evPvp.erase(it);continue;
            }
            ++it;
        }
        for(Game* g:{&c,&a}){g->frameTime=dt;g->update(dt);}Sleep(2);
    };
    c.inputKey(VK_SPACE,true,false);stepLostSpawn(.02f);
    c.inputKey(VK_SPACE,false,false);c.pressed[VK_SPACE]=false;
    for(int i=0;i<80;i++)stepLostSpawn(.02f);
    check("acknowledged but discarded PS leaves the owner unacknowledged despite new-life snapshots",
        spawnLost&&c.state==ST_DEAD&&c.pvpAppliedLife==lostLife-1&&
        c.net.findById(cid)->pvpLife==lostLife-1&&h.net.findById(cid)->ownerLife<lostLife&&
        h.pvpm.find(cid)->alive&&h.pvpm.find(cid)->life==lostLife);
    int grantedId=0;PvpSpawn grantedSpawn;float grantedProtection=0;
    const auto assignment=h.pvpSpawnResend.find(cid);
    const bool haveAssignment=assignment!=h.pvpSpawnResend.end()&&
        pvpDecodeSpawn(assignment->second.second.c_str(),grantedId,grantedSpawn,grantedProtection);
    check("an unacknowledged respawn stays at its granted position instead of its old corpse",
        haveAssignment&&grantedId==cid&&length(h.pvpm.find(cid)->pos-grantedSpawn.pos)<.01f&&
        length(Vec3(h.net.findById(cid)->x,h.net.findById(cid)->y,h.net.findById(cid)->z)-grantedSpawn.pos)<.01f);
    const bool reconnectStarted=c.net.reconnectTransport();
    const DWORD reconnectDeadline=GetTickCount()+4000;
    while(c.net.status()!=NET_READY&&(int)(reconnectDeadline-GetTickCount())>0)stepLostSpawn(0);
    for(int i=0;i<30;i++)stepLostSpawn(.02f);
    check("reconnecting before PS cannot falsely acknowledge or revive the unapplied spawn",
        reconnectStarted&&c.net.status()==NET_READY&&c.net.myId()==cid&&c.state==ST_DEAD&&c.player.health==0&&
        c.pvpAppliedLife==lostLife-1&&c.net.findById(cid)->pvpLife==lostLife-1&&
        h.net.findById(cid)->ownerLife<lostLife&&h.pvpSpawnResend.count(cid)==1);
    dropSpawn=false;
    for(int i=0;i<200&&c.state==ST_DEAD;i++)step(.02f);
    drain(150);
    logLine("[pvpnettest] lost spawn death=%d dropped=%d state=%d applied=%d expected=%d grant=%d",lostDeath?1:0,spawnLost?1:0,c.state,c.pvpAppliedLife,lostLife,c.pvpGrant?1:0);
    check("a spawn grant lost after reliable delivery is repeated until the owner applies it",
        lostDeath&&spawnLost&&c.state==ST_PLAY&&c.player.health==100&&h.pvpm.find(cid)&&
        h.pvpm.find(cid)->life==lostLife&&c.pvpAppliedLife==lostLife&&!c.pvpGrant);
    advance(.3f);
    check("the host stops repeating a spawn once the owner reports its applied life",
        h.net.findById(cid)->ownerLife==lostLife&&h.pvpSpawnResend.count(cid)==0);
    check("a pending spawn still arrives after replacing the owner's UDP transport",
        c.net.myId()==cid&&c.state==ST_PLAY&&haveAssignment&&length(c.player.pos-grantedSpawn.pos)<.05f);
    if(std::getenv("MW4_RESPAWN_TEST_ONLY")){cleanup();logLine("[pvpnettest] respawn probe: %d pass, %d fail",passed,failed);return failed;}
    // Sustain repeated human-v-human fights through the real transport rather
    // than setting alive/health or inserting kill events directly.
    h.net.setTestImpairment(.08f,.12f,731);c.net.setTestImpairment(.08f,.12f,732);a.net.setTestImpairment(.08f,.12f,733);
    bool repeated=true,remoteFeedback=true;
    for(int round=0;round<4;round++) {
        advance(5.2f);lineUp();
        Game& attacker=round%2?h:c;Game& victim=round%2?c:h;
        int attackerId=attacker.net.myId(),victimId=victim.net.myId();
        int priorKills=h.pvpm.find(attackerId)->kills,priorDeaths=h.pvpm.find(victimId)->deaths,priorLife=h.pvpm.find(victimId)->life;
        int previousConfirmation=attacker.hfx.pvpKill.newest;
        rifleHits(attacker,victimId,5);
        for(int i=0;i<40&&victim.state!=ST_DEAD;i++)drain(25);
        repeated&=victim.state==ST_DEAD&&h.pvpm.find(attackerId)->kills==priorKills+1&&h.pvpm.find(victimId)->deaths==priorDeaths+1;
        const float diedAt=victim.gameTime-victim.player.deathTimer;
        if(&attacker==&c) {
            const int expectedEvent=h.pvpKillSeq;DWORD until=GetTickCount()+1500;
            while(c.hfx.pvpKill.newest<expectedEvent&&(int)(until-GetTickCount())>0)drain(25);
            int newest=c.hfx.pvpKill.newest,combo=c.hfx.pvpKill.combo;
            int pkKiller=0,pkVictim=0,pkEpoch=0,pkEvent=0,pkWeapon=-1;bool pkHead=false,pkCredited=false;
            bool exact=pvpDecodeKill(lastKill.c_str(),pkKiller,pkVictim,pkHead,&pkEpoch,&pkEvent,&pkCredited,&pkWeapon)&&
                pkEpoch==h.pvpm.epoch&&pkEvent==expectedEvent&&pkKiller==attackerId&&pkVictim==victimId&&pkCredited&&pkWeapon==0;
            remoteFeedback&=newest==expectedEvent&&newest>previousConfirmation&&exact;
            if(exact)for(int i=0;i<3;i++)h.net.sendPvp(lastKill,true);
            drain(450);remoteFeedback&=c.hfx.pvpKill.newest==newest&&c.hfx.pvpKill.combo==combo;
            logLine("[pvpnettest] confirmation fight=%d previous=%d expected=%d received=%d captured=%d replayNewest=%d combo=%d->%d",round,previousConfirmation,expectedEvent,newest,exact?1:0,c.hfx.pvpKill.newest,combo,c.hfx.pvpKill.combo);
        }
        for(int i=0;i<98;i++){step(.02f);repeated&=victim.state==ST_DEAD;}
        victim.inputKey(VK_SPACE,true,false);step(.02f);
        victim.inputKey(VK_SPACE,false,false);victim.pressed[VK_SPACE]=false;
        for(int i=0;i<300&&victim.state==ST_DEAD;i++)step(.02f);
        drain(200);
        logLine("[pvpnettest] fight=%d shooter=%d victim=%d state=%d hp=%.3f elapsed=%.3f hostLife=%d applied=%d expected=%d kills=%d expected=%d deaths=%d expected=%d grant=%d",round,attackerId,victimId,victim.state,victim.player.health,victim.gameTime-diedAt,h.pvpm.find(victimId)->life,victim.pvpAppliedLife,priorLife+1,h.pvpm.find(attackerId)->kills,priorKills+1,h.pvpm.find(victimId)->deaths,priorDeaths+1,victim.pvpGrant?1:0);
        repeated&=victim.state==ST_PLAY&&victim.player.health==100&&h.pvpm.find(attackerId)->kills==priorKills+1&&h.pvpm.find(victimId)->deaths==priorDeaths+1&&!victim.pvpGrant&&h.pvpm.find(victimId)->life==priorLife+1&&victim.pvpAppliedLife==priorLife+1&&victim.gameTime-diedAt>=1.999f;
    }
    check("sustained alternating human fights preserve one kill death and delayed respawn under UDP loss",repeated);
    check("client shooter receives one confirmed kill and payload replay cannot repeat its combo",remoteFeedback);
    for(Game* g:{&h,&c,&a})g->net.setTestImpairment(0,0);
    // Receive a real lethal report inside the host's PLAY frame. Its match
    // clock advances that frame while the freshly reset death clock stays at
    // zero; a pending grant must not be mistaken for a second world death.
    advance(5.2f);lineUp();
    int hostLife=h.pvpm.find(hid)->life,hostDeaths=h.pvpm.find(hid)->deaths,clientKills=h.pvpm.find(cid)->kills;
    rifleHits(c,hid,5);Sleep(15);
    h.frameTime=1.f/60;h.update(1.f/60); // deliberately no external host net.update
    const float hostDiedAt=h.gameTime;bool inFrameDeath=h.state==ST_DEAD&&h.player.deathTimer<.001f;
    h.inputKey(VK_SPACE,true,false);step(1.f/60);
    h.inputKey(VK_SPACE,false,false);h.pressed[VK_SPACE]=false;
    for(int i=0;i<180&&h.state==ST_DEAD;i++)step(1.f/60);
    drain(120);
    logLine("[pvpnettest] in-frame host death entered=%d state=%d elapsed=%.3f deaths=%d expected=%d life=%d expected=%d applied=%d kills=%d expected=%d",inFrameDeath?1:0,h.state,h.gameTime-hostDiedAt,h.pvpm.find(hid)->deaths,hostDeaths+1,h.pvpm.find(hid)->life,hostLife+1,h.pvpAppliedLife,h.pvpm.find(cid)->kills,clientKills+1);
    check("death received inside PLAY cannot turn a pending respawn into a second world death",inFrameDeath&&h.state==ST_PLAY&&h.gameTime-hostDiedAt>=1.999f&&h.pvpm.find(hid)->deaths==hostDeaths+1&&h.pvpm.find(hid)->life==hostLife+1&&h.pvpAppliedLife==hostLife+1&&h.pvpm.find(cid)->kills==clientKills+1);
    // Live team switches are requests, never owner-side team preferences.
    const int oldTeam=h.pvpm.find(cid)->team,oldTeamLife=c.pvpAppliedLife,oldTeamDeaths=c.netDeaths;
    h.matchApplied.allowTeamSwitch=false;
    c.net.sendModeInput("MI TEAM "+std::to_string(h.pvpm.epoch)+" "+std::to_string(oldTeamLife)+" "+std::to_string(1-oldTeam));
    drain(180);
    check("host rejects a live team change when switching is locked",h.pvpm.find(cid)->team==oldTeam&&h.pvpm.find(cid)->life==oldTeamLife);
    h.matchApplied.allowTeamSwitch=c.matchApplied.allowTeamSwitch=true;
    check("client can request an enabled live team change",c.msSwitchLocalTeam());
    drain(350);
    check("team change synchronizes spawn faction and third-peer roster without counting a death",h.pvpm.find(cid)->team==1-oldTeam&&
        c.net.myTeam()==1-oldTeam&&a.net.findById(cid)&&a.net.findById(cid)->team==1-oldTeam&&
        c.pvpAppliedLife==oldTeamLife+1&&c.state==ST_PLAY&&c.player.health==100&&c.netDeaths==oldTeamDeaths);
    c.net.sendModeInput("MI TEAM "+std::to_string(h.pvpm.epoch)+" "+std::to_string(oldTeamLife)+" "+std::to_string(oldTeam));drain(150);
    check("replayed previous-life team requests cannot switch again",h.pvpm.find(cid)->team==1-oldTeam&&h.pvpm.find(cid)->life==oldTeamLife+1);
    const int oldHostTeam=h.net.myTeam(),oldHostLife=h.pvpAppliedLife;
    check("host can change its own live team without reconnecting",h.msSwitchLocalTeam()&&h.net.myTeam()==1-oldHostTeam&&h.pvpAppliedLife==oldHostLife+1&&h.state==ST_PLAY&&h.net.peerCount()==3);
    drain(180);

    h.matchApplied.maxPlayers=4;h.net.setMaxPlayers(4);
    const int replacedBot=h.msAddBot(matchset::PICK_RANDOM,matchset::SKILL_NORMAL);
    check("one bot fills the fourth combined player slot",replacedBot>=matchset::BOT_ID_BASE&&h.msBotCount()==1&&h.msHumanCount()==3);
    Net fourth,overflow;fourth.beginJoin(port,"127.0.0.1","LATE_HUMAN");
    for(int i=0;i<150&&fourth.status()!=NET_READY;i++){fourth.update(0);step(.01f);}
    for(int i=0;i<50;i++){fourth.update(0);step(.01f);}
    check("a late human replaces a bot while preserving the combined capacity",fourth.status()==NET_READY&&h.msHumanCount()==4&&h.msBotCount()==0&&!h.pvpm.find(replacedBot)&&h.pvpm.find(fourth.myId()));
    overflow.beginJoin(port,"127.0.0.1","OVER_CAPACITY");
    for(int i=0;i<100;i++){fourth.update(0);overflow.update(0);step(.01f);}
    check("a full human roster refuses another join without kicking anyone",overflow.status()==NET_FAILED&&h.net.peerCount()==4);
    fourth.leave();overflow.leave();drain(180);
    check("removing the replacement human does not silently re-add a removed bot",h.net.peerCount()==3&&h.msBotCount()==0);

    check("the same connected session switches to free-for-all",h.pvpStart(PVP_FFA));
    drain(500);advance(5.2f);lineUp();
    friendlyShooter.player.yaw=std::atan2(friendlyShooter.player.pos.x-a.player.pos.x,friendlyShooter.player.pos.z-a.player.pos.z);
    friendlyShooter.player.pitch=0;friendlyShooter.aiming=true;friendlyShooter.adsT=1;
    friendlyShooter.curWeapon=W_M4;friendlyShooter.weapons[W_M4].mag=WEAPONS[W_M4].magSize;friendlyShooter.weapons[W_M4].cooldown=0;friendlyShooter.weapons[W_M4].switchTimer=0;
    friendlyShooter.netPushLocal();drain(160);float allyHealth=a.player.health;
    friendlyShooter.tryFire();drain(180);
    check("actual firearm raycast can hit a same-team human in free-for-all",a.player.health<allyHealth&&a.player.health>0);
    // Trace actual rifle rounds rather than trusting a synthetic HP head flag.
    // A formerly overlapping torso box swallowed ordinary face-height shots.
    lineUp();
    auto aimedRound=[&](float targetHeight) {
        h.curWeapon=W_M4;h.aiming=true;h.adsT=1;h.player.recoilPitch=h.player.recoilYaw=0;h.player.shake=0;h.bloom=0;
        h.weapons[W_M4].armoryConfigured=false;h.weapons[W_M4].mag=WEAPONS[W_M4].magSize;
        h.weapons[W_M4].cooldown=h.weapons[W_M4].switchTimer=0;
        h.hfx.hmT=0;h.hfx.hmKill=h.hfx.hmHead=false;
        const Vec3 aim=normalize(c.player.pos+Vec3(0,targetHeight,0)-h.cameraPos());
        h.player.yaw=std::atan2(-aim.x,-aim.z);h.player.pitch=std::asin(clampf(aim.y,-1,1));
        h.netPushLocal();drain(100);
        // The real update clears aiming when no physical mouse button is held.
        // Freeze ADS immediately before tracing this deliberately aimed round.
        h.aiming=true;h.adsT=1;h.player.recoilPitch=h.player.recoilYaw=0;h.player.shake=0;h.bloom=0;
        const Vec3 freshAim=normalize(c.player.pos+Vec3(0,targetHeight,0)-h.cameraPos());
        h.player.yaw=std::atan2(-freshAim.x,-freshAim.z);h.player.pitch=std::asin(clampf(freshAim.y,-1,1));
        const int beforeMagazine=h.weapons[W_M4].mag;
        const Vec3 origin=h.cameraPos(),direction=h.cameraForward(false);
        float obstruction=0;Vec3 normal;const bool wall=h.rayWorld(origin,direction,5.5f,obstruction,normal);
        h.tryFire();drain(150);
        logLine("[pvpnettest] aimed round height=%.2f mag=%d->%d pitch=%.4f time=%.3f wall=%d distance=%.2f hostHealth=%.2f target=%.2f,%.2f,%.2f",targetHeight,beforeMagazine,h.weapons[W_M4].mag,std::asin(direction.y),h.gameTime,wall?1:0,obstruction,h.pvpm.find(cid)->health,c.player.pos.x,c.player.pos.y,c.player.pos.z);
    };
    float beforeBody=c.player.health;aimedRound(1.15f);float bodyLoss=beforeBody-c.player.health;
    check("actual chest-height round remains a body hit",bodyLoss>0&&!h.hfx.hmHead&&c.state==ST_PLAY);
    advance(.25f);lineUp(); // Respect normal weapon/authority clocks between independent shots.
    float beforeHead=c.player.health;aimedRound(1.72f);float headLoss=beforeHead-c.player.health;
    logLine("[pvpnettest] aimed classification bodyBefore=%.2f bodyLoss=%.2f headBefore=%.2f headLoss=%.2f headFlag=%d health=%.2f armor=%.2f state=%d",beforeBody,bodyLoss,beforeHead,headLoss,h.hfx.hmHead?1:0,c.player.health,c.player.armor,c.state);
    check("actual face-height round classifies headshot before wider torso",headLoss>bodyLoss*1.5f&&h.hfx.hmHead);

    h.inputKey(VK_ESCAPE,true,false);
    h.matchModalOpen(false);
    h.msUi.tab=2;
    const bool hostKilled=h.pvpDamage(cid,hid,1000,false,c.player.pos,W_M4);
    check("host death preserves the selected Match Settings page",
          hostKilled&&h.state==ST_DEAD&&h.matchModalVisible()&&h.msUi.tab==2);
    h.matchModalClose();
    h.inputKey(VK_ESCAPE,true,false);
    check("closing the pause menu returns the host to spectating",h.state==ST_DEAD&&!h.pauseMenuOpen());
    h.inputKey(VK_ESCAPE,true,false);
    check("Esc reopens the menu while the multiplayer host is dead",h.state==ST_DEAD&&h.pauseMenuOpen());

    const MapDef* next=mapDefByKey(std::string(map->key)=="shipment"?"foundry":"shipment");
    const int oldEpoch=h.pvpm.epoch;
    check("only the host can schedule a compatible map and mode together",
          next&&!c.scheduleMatchChange(next->id,PVP_TDM,5)&&!h.scheduleMatchChange(next->id,PVP_CHRISTMAS,5)&&
          h.scheduleMatchChange(next->id,PVP_TDM,5)&&!h.scheduleMatchChange(next->id,PVP_TDM,5));
    advance(1.f);
    check("the countdown reaches both peers while the same match is still running",
          next&&h.pvpm.epoch==oldEpoch&&c.pvpm.epoch==oldEpoch&&a.pvpm.epoch==oldEpoch&&
          c.matchChange.map==next->id&&a.matchChange.map==next->id&&
          c.matchChange.remaining>3.f&&c.matchChange.remaining<5.f&&h.pauseMenuOpen());
    advance(4.25f);
    check("everyone enters the new match with the same epoch and roster when time expires",
          next&&h.pvpm.epoch>oldEpoch&&h.pvpm.epoch==c.pvpm.epoch&&h.pvpm.epoch==a.pvpm.epoch&&
          h.mapIndex==next->id&&c.mapIndex==next->id&&a.mapIndex==next->id&&
          h.pvpm.mode==PVP_TDM&&c.pvpm.mode==PVP_TDM&&a.pvpm.mode==PVP_TDM&&
          h.net.peerCount()==3&&h.state==ST_PLAY&&!h.pauseMenuOpen()&&!c.matchChange.active());
    auto fourthGame = std::make_unique<Game>();
    Game& d = *fourthGame;
    d.mapIndex = h.mapIndex; d.gameMode = MODE_PRACTICE;
    d.buildLevel(); d.resetGame(); d.state = ST_PLAY; d.hostilesEnabled = false;
    d.net.beginJoin(port, "127.0.0.1", "INFECTION_FOURTH");
    auto infectionStep = [&](float dt, int count) {
        for (int i = 0; i < count; ++i) {
            step(dt);
            d.frameTime = dt; d.update(dt);
        }
    };
    infectionStep(.02f, 130);
    check("a fourth real peer joins before the Infection round", d.net.status() == NET_READY && h.net.peerCount() == 4);
    const auto* depot = mapDefByKey("night");
    const bool launched = depot && h.pvpLaunchRematch(depot->id, PVP_INFECTION, {});
    check("existing rematch launches four-player Infection on Night Depot", launched);
    if (launched && h.net.peerCount() == 4) {
        infectionStep(.02f, 160);
        check("all four peers synchronize the preparation phase and finite equipment",
              c.infectionOn() && a.infectionOn() && d.infectionOn() &&
              h.pvpm.infection.phase == INFECTION_PREPARING && d.pvpm.infection.phase == INFECTION_PREPARING &&
              d.pvpm.infectionCount(INFECTION_SURVIVOR) == 4 && d.grenadeCount(GT_FRAG) == 0 &&
              d.weapons[d.curWeapon].reserve == (armory::weaponMeta(d.curWeapon)->category == armory::PISTOL ? infectionConfig().secondaryReserves : infectionConfig().primaryReserves) * weaponMagSize(d.weapons[d.curWeapon], d.curWeapon));
        d.pressed['F'] = true;
        infectionStep(.02f,1);
        d.pressed['F'] = false;
        infectionStep(.02f,13);
        const auto* preparing = h.net.findById(d.pvpLocalId());
        check("a Survivor can use the flashlight during preparation",
              d.pvpm.infection.phase == INFECTION_PREPARING && d.flashOn &&
              d.infectionFlashlightIntensity() > .8f && preparing && (preparing->presentation.flags & WP_FLASHLIGHT));
        d.pressed['F'] = true;
        infectionStep(.02f,1);
        d.pressed['F'] = false;
        infectionStep(.02f,13);
        check("the flashlight can be switched back off for a stealthy opening",
              !d.flashOn && d.infectionFlashlightIntensity() < .05f);
        infectionStep(.02f, 485);
        const int zero = h.pvpm.infection.first;
        const bool shared = zero > 0 && h.pvpm.infectionCount(INFECTION_INFECTED) == 1 &&
            c.pvpm.infection.first == zero && a.pvpm.infection.first == zero && d.pvpm.infection.first == zero;
        check("four peers see one authoritative Patient Zero and the four-minute round", shared &&
              h.pvpm.timeLeft > 230 && std::fabs(h.pvpm.infectionHealth(zero) - 200.f*100/150) < .01f && h.pvpm.infection.respawnLimit == 20 && d.pvpm.infection.respawnLimit == 20);
        if (shared) {
            Game* hunter = nullptr;
            Game* victim = nullptr;
            for (auto* game : {&h,&c,&a,&d}) {
                if (game->pvpLocalId() == zero) hunter = game;
                else if (!victim && game != &h) victim = game;
            }
            const int victimId = victim->pvpLocalId();
            const Vec3 panel = victim->infectionBreakerPos(0);
            Game* teammate=nullptr;
            for (auto* game : {&h,&c,&a,&d}) if (game!=hunter && game!=victim) {
                teammate=game;
                break;
            }
            if (teammate && victim->infectionGuns[0]==teammate->infectionGuns[0]) {
                const int weapon=victim->infectionGuns[0];
                victim->curWeapon=teammate->curWeapon=weapon;
                victim->player.pos={-2,0,25};
                teammate->player.pos={-2,0,23.4f};
                victim->player.yaw=0;
                victim->player.pitch=0;
                victim->player.vel=teammate->player.vel={};
                victim->netPushLocal();
                teammate->netPushLocal();
                infectionStep(.02f,18);
                const int sent=victim->weapons[weapon].reserve, received=teammate->weapons[weapon].reserve;
                const int mag=weaponMagSize(victim->weapons[weapon],weapon);
                victim->keys[VK_SHIFT]=victim->keys['V']=true;
                infectionStep(.02f,32);
                victim->keys[VK_SHIFT]=victim->keys['V']=false;
                check("ammo transfer leaves both survivors with bounded unlimited reserves",
                    !victim->infectionTransfer.request && victim->weapons[weapon].reserve==weaponMaxReserve(victim->weapons[weapon],weapon) &&
                    teammate->weapons[weapon].reserve==weaponMaxReserve(teammate->weapons[weapon],weapon));
                victim->pressed['V']=true;
                infectionStep(.02f,1);
                victim->pressed['V']=false; // A tap is one edge, not eighteen separate knife/radio presses.
                infectionStep(.02f,17);
                check("sector radio reaches Survivors while the Horde receives no marker",
                    teammate->infectionRadioUntil>teammate->pvpm.t && hunter->infectionRadioSite<0);
                teammate->player.pos={6,0,31.5f};
                teammate->player.vel={};
                teammate->netPushLocal();
            } else check("a remote magazine transfer has a compatible teammate",false);
            hunter->player.pos=panel-Vec3(0,.86f,0);
            hunter->player.vel={};
            hunter->netPushLocal();
            infectionStep(.02f,18);
            const bool rigged=h.infectionFieldAction(zero,h.pvpm.epoch,hunter->pvpAppliedLife,'X');
            infectionStep(.02f,16);
            check("Patient Zero can rig one shared cache before conversion",
                rigged && d.infectionField.spoiled==0 &&
                !h.infectionFieldAction(zero,h.pvpm.epoch,hunter->pvpAppliedLife,'X'));
            victim->player.pos = panel - Vec3(0,.86f,0);
            victim->player.vel = {};
            victim->netPushLocal();
            infectionStep(.02f,25);
            victim->pressed['E'] = true;
            infectionStep(.02f,28);
            check("a remote Survivor powers a nearby sector for everyone", h.pvpm.infection.breakerSite==0 &&
                d.pvpm.infection.breakerSite==0 && h.pvpm.infection.breakerUntil>h.pvpm.t+13);
            check("the server rejects repeated breaker use and Infected requests",
                !h.infectionFieldAction(victimId,h.pvpm.epoch,victim->pvpAppliedLife,'B') &&
                !h.infectionFieldAction(zero,h.pvpm.epoch,hunter->pvpAppliedLife,'D'));
            const float cacheReady = h.infectionCacheReady[0];
            const auto numberOfCaches = [&]() {
                return std::count_if(h.pickups.begin(),h.pickups.end(),[](const auto& p) { return p.life>0 && p.infectionCacheSite==0; });
            };
            check("collecting a route cache schedules a timed ammunition restock",
                cacheReady>h.pvpm.t+infectionConfig().cacheRefillDelay-2 && numberOfCaches()==0);
            check("the rigged cache rattles once and remains collectible",
                h.infectionField.spoiled==-1 && h.infectionField.noiseSerial>0 && d.infectionField.noiseSerial>0);
            Vec3 central(-2,0,25);
            for (auto* game : {hunter,victim}) {
                game->player.pos = central;
                game->player.vel = {};
                game->player.yaw = game == hunter ? 0.f : PI;
                game->player.pitch = -.21f;
                game->netPushLocal();
                central.z -= 1.7f;
            }
            infectionStep(0, 110);
            h.infectionCacheReady[0] = h.pvpm.t;
            infectionStep(.02f,9);
            check("a collected cache returns as one authoritative pickup", h.infectionCacheReady[0]==0 && numberOfCaches()==1);
            h.infectionCacheCollected(0);
            check("collecting the cache again starts another cooldown", h.infectionCacheReady[0]>h.pvpm.t);
            h.infectionCacheReady[0] = 0;
            victim->net.sendModeInput("MI IF "+std::to_string(h.pvpm.epoch)+" "+std::to_string(victim->pvpAppliedLife)+" D");
            infectionStep(.02f,25);
            const auto* thrown = d.pvpm.find(victimId);
            check("removed bottle gadget is rejected by the authority",thrown && thrown->infection.bottleAt==0 &&
                !h.infectionFieldAction(victimId,h.pvpm.epoch,victim->pvpAppliedLife,'D'));
            check("flare and rally howl are host-owned and reject immediate reuse",
                h.infectionFieldAction(victimId,h.pvpm.epoch,victim->pvpAppliedLife,'F',1) &&
                !h.infectionFieldAction(victimId,h.pvpm.epoch,victim->pvpAppliedLife,'F',1) &&
                h.infectionFieldAction(zero,h.pvpm.epoch,hunter->pvpAppliedLife,'H') &&
                !h.infectionFieldAction(zero,h.pvpm.epoch,hunter->pvpAppliedLife,'H'));
            infectionStep(.02f,17);
            const auto* flare = d.pvpm.find(victimId);
            const auto* howl = d.pvpm.find(zero);
            check("the far peer receives both tactical positions and their timers", flare && howl &&
                flare->infection.flaresUsed==1 && flare->infection.flares[0].born+infectionConfig().flareDuration>d.pvpm.t &&
                howl->infection.device==INFECTION_DEVICE_HOWL && howl->infection.deviceUntil>d.pvpm.t);
            const auto* target = h.pvpm.find(victimId);
            check("host rejects firearm damage from the Infected team", target &&
                  !h.pvpDamage(zero, victimId, 30, false, hunter->player.pos, W_M4));
            const int oldLife = victim->pvpAppliedLife;
            victim->flashOn = true;
            victim->flashLevel = 1;
            infectionStep(.02f, 24);
            check("a Survivor flashlight is relayed to the Infected client", hunter->net.findById(victimId) &&
                  (hunter->net.findById(victimId)->presentation.flags & WP_FLASHLIGHT));
            logLine("[pvpnettest] before claw hunter=%d hp=%.1f victim=%d hp=%.1f conversion=%d",zero,hunter->player.health,victimId,victim->player.health,h.pvpm.infection.conversion);
            hunter->mousePressed[0] = true;
            infectionStep(.02f, 1);
            hunter->mousePressed[0] = false;
            infectionStep(.02f, 10);
            // Simulation advances faster than the real 20Hz transport here.
            // Hold the pre-contact pose while waiting for its actual relay.
            const DWORD windupDeadline=GetTickCount()+600;
            while(int(windupDeadline-GetTickCount())>0) {
                const auto* pose=victim->net.findById(zero);
                if(pose&&(pose->presentation.flags&WP_MELEE))break;
                infectionStep(0,1);
            }
            const auto* warning = victim->net.findById(zero);
            check("claw wind-up reaches the Survivor before any damage is applied", warning &&
                  (warning->presentation.flags & WP_MELEE) && h.pvpm.infection.conversion == 0 && victim->state == ST_PLAY);
            infectionStep(.02f, 11);
            infectionStep(0, 130);
            check("Runner's first animated claw deals 70 damage without an instant conversion", h.pvpm.infection.conversion==0&&h.pvpm.find(victimId)->health==30&&victim->player.health==30);
            infectionStep(.02f, 25);
            hunter->mousePressed[0]=true;infectionStep(.02f,1);hunter->mousePressed[0]=false;
            infectionStep(.02f,22);infectionStep(0,130);
            check("a second Runner attack converts a Survivor over UDP", h.pvpm.infection.conversion == 1 &&
                  h.pvpm.find(victimId)->team == INFECTION_INFECTED && victim->state == ST_DEAD);
            infectionStep(.02f, 125);
            check("the converted client automatically spawns with Infected health and no ammunition",
                  victim->state == ST_PLAY && victim->pvpAppliedLife > oldLife && victim->player.health == 100 &&
                  victim->weapons[victim->curWeapon].mag == 0 && d.pvpm.infectionCount(INFECTION_INFECTED) == 2 &&
                  !victim->flashOn && victim->infectionFlashlightIntensity() == 0);
            check("a converted Survivor's existing reserve leaves one shared recoverable drop",
                h.infectionField.droppedAmmo.size()==1 && d.infectionField.droppedAmmo.size()==1 &&
                h.infectionField.droppedAmmo.front().ammoMask==3);
            for (const auto& p : h.pvpm.pl) if (p.present && p.team == INFECTION_SURVIVOR) h.pvpDamage(-1,p.id,1000,false,p.pos);
            infectionStep(0, 125);
            check("all peers reach the same winner, score table, and MVP",
                  h.pvpm.over && h.pvpm.winnerTeam == INFECTION_INFECTED && c.pvpm.over && a.pvpm.over && d.pvpm.over &&
                  d.pvpm.summary().mvpId == h.pvpm.summary().mvpId &&
                  std::fabs(d.pvpm.infection.firstConversion-h.pvpm.infection.firstConversion)<.051f &&
                  std::fabs(d.pvpm.infection.lastSurvivorAt-h.pvpm.infection.lastSurvivorAt)<.051f);
            const int oldInfectionEpoch = h.pvpm.epoch;
            const auto* court = mapDefByKey("nuketown");
            h.matchApplied.infectionRespawns = 8;
            check("Infection rematches on Elm Court with the same four connections",
                  court && h.pvpLaunchRematch(court->id, PVP_INFECTION, {}));
            infectionStep(.02f, 565);
            check("the rematch publishes a new epoch and a different Patient Zero", h.net.peerCount() == 4 &&
                  h.pvpm.epoch > oldInfectionEpoch && d.pvpm.epoch == h.pvpm.epoch && h.pvpm.infection.first > 0 &&
                  h.pvpm.infection.first != zero && d.pvpm.infection.first == h.pvpm.infection.first &&
                  court && d.mapIndex == court->id && d.mapPickups.size() == 4);
            check("the host's next-round respawn choice reaches on every peer",
                h.pvpm.infection.respawnLimit==8 && d.pvpm.infection.respawnLimit==8);
            if (h.infectionOn() && !h.pvpm.over) {
                const int finalInfected = h.pvpm.infection.first;
                const int marksman = finalInfected == 1 ? c.pvpLocalId() : 1;
                if (auto* lastHunter = h.pvpm.find(finalInfected)) {
                    lastHunter->infection.respawnsUsed = h.pvpm.infection.respawnLimit;
                    lastHunter->protectUntil = 0;
                    h.pvpDamage(marksman,finalInfected,1000,false,lastHunter->pos,W_M4);
                }
            }
            infectionStep(.02f,40);
            check("eliminating the final Infected with no respawns left gives every peer an early Survivor victory",
                h.pvpm.over && h.pvpm.winnerTeam==INFECTION_SURVIVOR && d.pvpm.over &&
                d.pvpm.winnerTeam==INFECTION_SURVIVOR && d.pvpm.infection.outcome==INFECTION_OUTCOME_EXHAUSTED && d.pvpm.timeLeft>200);

        }
    }
    d.pvpStop(); d.net.leave();
    cleanup();logLine("[pvpnettest] end: %d pass, %d fail",passed,failed);return failed;
}
