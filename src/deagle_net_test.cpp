// Real human-v-human UDP path: camera hitscan -> host damage -> owner vitals.
// No direct hitPlayer calls, injected damage packets, or forced death/respawn.
#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>

int runDeagleNetTests(Game&) {
    using prog::g_prof;using prog::g_profDirty;using prog::g_profReadOnly;
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[deaglenet] %s %s",ok?"PASS":"FAIL",name);};
    const auto savedProfile=g_prof;const bool savedDirty=g_profDirty,savedReadOnly=g_profReadOnly;
    const auto savedSettings=g_set;const auto savedUpgrades=g_upgLocal;
    g_profReadOnly=true;g_prof.activeClass=-1;g_prof.inventory.active=-1;g_upgLocal=UpgLevels();
    g_set.autoReload=false;g_set.adsToggle=false;g_set.fxScale=0;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>();Game& h=*host;Game& c=*client;
    auto cleanup=[&](){
        for(Game* g:{&h,&c}){g->pvpStop();g->net.leave();}
        g_prof=savedProfile;g_profDirty=savedDirty;g_profReadOnly=savedReadOnly;g_set=savedSettings;g_upgLocal=savedUpgrades;
        logLine("[deaglenet] %d pass, %d fail",passed,failed);
    };
    const MapDef* map=mapDefByKey("foundry");
    check("built-in PvP arena available",map&&pvpRulesForMap(map->id));
    if(!map){cleanup();return failed;}
    for(Game* g:{&h,&c}) {
        g->mute=true;g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();
        g->state=ST_PLAY;g->hostilesEnabled=false;g->demo=false;g->clearGameplayInput();
        g->player.armor=0;g->perk=0;g->vm.dbgInit=true;g->vm.dbgReload=-1;g->vm.dbgFlags=0;
    }
    constexpr int port=25983;
    if(!h.net.host(port,false,map->id,"EAGLE_HOST")){check("bind loopback UDP host",false);cleanup();return failed;}
    c.net.beginJoin(port,"127.0.0.1","EAGLE_CLIENT");
    const DWORD joinDeadline=GetTickCount()+2500;
    do{h.net.update(0);c.net.update(0);Sleep(3);}while(c.net.status()!=NET_READY&&(int)(joinDeadline-GetTickCount())>0);
    check("client completes actual LAN handshake",c.net.status()==NET_READY&&h.net.peerCount()==2);
    if(c.net.status()!=NET_READY){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId();
    h.playerName="EAGLE_HOST";c.playerName="EAGLE_CLIENT";
    check("host and client are opposing teams",h.net.myTeam()!=c.net.myTeam());
    check("host starts actual team deathmatch",h.pvpStart(PVP_TDM));
    auto step=[&](float dt){
        for(Game* g:{&h,&c}){g->frameTime=dt;g->update(dt);}
        Sleep(3);
    };
    auto drain=[&](int ms){const DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int n=0;n<(int)std::ceil(seconds/.02f);n++)step(.02f);drain(70);};
    drain(400);advance(5.25f);
    check("both peers enter live match and initial spawn protection expires",h.pvpOn()&&c.pvpOn()&&h.state==ST_PLAY&&c.state==ST_PLAY&&!h.pvpm.isProtected(hid)&&!h.pvpm.isProtected(cid));
    if(!h.pvpOn()||!c.pvpOn()){cleanup();return failed;}
    Vec3 start;bool lane=false;
    for(float z=std::ceil(map->bounds.minZ+1.2f);z<=map->bounds.maxZ-1.2f&&!lane;z+=2)
        for(float x=std::ceil(map->bounds.minX+1.2f);x<=map->bounds.maxX-1.2f&&!lane;x+=2) {
            Vec3 a(x,0,z),b=a+Vec3(0,0,-5);
            if(b.z<map->bounds.minZ+1.2f)continue;
            a.y=h.groundHeightAt(a.x,a.z,.4f,0,0);b.y=h.groundHeightAt(b.x,b.z,.4f,a.y,0);
            if(std::fabs(a.y-b.y)>.05f||h.trav.waterAt(a)||h.trav.waterAt(b)||
               h.circleBlocked(a.x,a.z,a.y,.4f,1.9f,0)||h.circleBlocked(b.x,b.z,b.y,.4f,1.9f,0))continue;
            bool clear=true;
            for(float height:{1.15f,1.75f})for(bool reverse:{false,true}) {
                const Vec3 eye=(reverse?b:a)+Vec3(0,1.66f,0),target=(reverse?a:b)+Vec3(0,height,0),d=target-eye;
                float distance=0;Vec3 normal;
                if(h.rayBallistic(eye,normalize(d),length(d),distance,normal))clear=false;
            }
            if(clear){start=a;lane=true;}
        }
    check("real map supplies unobstructed torso/head lanes in both directions",lane);
    if(!lane){cleanup();return failed;}
    logLine("[deaglenet] lane %.3f %.3f %.3f",start.x,start.y,start.z);
    auto equip=[&](Game& g){
        g.curWeapon=W_DEAGLE;g.weapons[W_DEAGLE]=WeaponState();auto& w=g.weapons[W_DEAGLE];
        w.mag=7;w.reserve=21;w.configuration.weapon=W_DEAGLE;w.armoryConfigured=true;
        g.player.recoilPitch=g.player.recoilYaw=0;g.recoilShot=0;g.bloom=0;
        g.sprintOutT=g.fireBufT=g.throwTimer=g.meleeTimer=0;g.aiming=true;g.adsT=1;g.mouseDown[1]=true;
    };
    auto lineUp=[&](){
        h.player.pos=start;c.player.pos=start+Vec3(0,0,-5);
        for(Game* g:{&h,&c}){g->player.vel={};g->player.pitch=0;g->player.yaw=g==&h?0:PI;g->clearGameplayInput();g->netPushLocal();}
        drain(250);
    };
    auto aim=[&](Game& shooter,const Game& victim,float height){
        shooter.player.recoilPitch=shooter.player.recoilYaw=0;shooter.player.shake=0;
        shooter.player.camBob=shooter.player.camStep=shooter.player.landDip=0;
        shooter.adsT=1;shooter.aiming=true;shooter.mouseDown[1]=true;
        const Vec3 d=victim.player.pos+Vec3(0,height,0)-shooter.cameraPos();
        shooter.player.yaw=std::atan2(-d.x,-d.z);shooter.player.pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));
    };
    auto closeEnough=[](float a,float b){return std::fabs(a-b)<.02f;};
    lineUp();equip(h);equip(c);h.netPushLocal();c.netPushLocal();drain(180);
    check("stock Eagle and zero armor are present on both authoritative peers",h.net.findById(cid)&&c.net.findById(hid)&&h.net.findById(cid)->weapon==W_DEAGLE&&c.net.findById(hid)->weapon==W_DEAGLE&&h.pvpm.find(hid)->armor==0&&h.pvpm.find(cid)->armor==0);
    rnd01Seed(831);aim(h,c,1.15f);h.tryFire();drain(180);
    check("host torso hitscan consumes one round and removes exactly75HP over UDP",h.weapons[W_DEAGLE].mag==6&&closeEnough(c.player.health,25)&&closeEnough(h.pvpm.find(cid)->health,25)&&closeEnough(c.pvpm.find(cid)->health,25)&&c.state==ST_PLAY);
    // PvP confirms hits through HudFx; the legacy hitmarker timer is deliberately
    // bypassed by tryFire until the authoritative damage result is accepted.
    logLine("[deaglenet] feedback flash=%.3f damageTaken=%.3f directions=%d hmT=%.3f head=%d kill=%d hits=%d legacy=%.3f",
        c.player.damageFlash,c.hfx.stats.damageTaken,(int)c.dmgInds.size(),h.hfx.hmT,h.hfx.hmHead?1:0,h.hfx.hmKill?1:0,h.hfx.stats.shotsHit,h.hitmarker);
    check("authoritative torso damage produces remote hurt feedback",c.player.damageFlash>0&&closeEnough(c.hfx.stats.damageTaken,75)&&!c.dmgInds.empty()&&h.hfx.hmT>0&&!h.hfx.hmHead&&!h.hfx.hmKill&&h.hfx.stats.shotsHit==1);
    // Repeated real input must wait for the normal weapon gate. tryFire assumes
    // that gate has already run and must not be used to bypass its cooldown.
    const float firstShot=h.gameTime;float secondShot=-1;bool early=false;
    for(int n=0;n<100&&secondShot<0;n++) {
        aim(h,c,1.15f);h.mouseDown[0]=h.mousePressed[0]=true;step(1.f/240);
        h.mousePressed[0]=false;
        if(h.weapons[W_DEAGLE].mag<6){secondShot=h.gameTime;early=secondShot-firstShot<.332f;}
    }
    h.mouseDown[0]=h.mousePressed[0]=false;h.fireBufT=0;drain(160);
    logLine("[deaglenet] repeated-click interval %.5f",secondShot-firstShot);
    check("real input cannot fire the second Eagle round before180RPM",secondShot>0&&!early&&secondShot-firstShot<.343f&&h.weapons[W_DEAGLE].mag==5);
    check("second torso hit kills client once with matching authoritative credit",c.state==ST_DEAD&&closeEnough(c.player.health,0)&&!h.pvpm.find(cid)->alive&&h.pvpm.find(hid)->kills==1&&c.netDeaths==1);
    auto respawn=[&](Game& owner,int id){
        if(owner.state!=ST_DEAD)return false;
        const int life=h.pvpm.find(id)->life;advance(RESPAWN_WAIT+.15f);
        const bool waited=owner.state==ST_DEAD;
        owner.pressed[VK_SPACE]=true;step(.02f);owner.pressed[VK_SPACE]=false;
        for(int n=0;n<200&&owner.state==ST_DEAD;n++)step(.02f);
        drain(100);
        const bool ok=waited&&owner.state==ST_PLAY&&closeEnough(owner.player.health,100)&&h.pvpm.find(id)->alive&&h.pvpm.find(id)->life==life+1;
        advance(5.25f);return ok;
    };
    const bool clientRespawn=respawn(c,cid);
    check("client waits then respawns through one Space request and new life grant",clientRespawn);
    if(!clientRespawn){cleanup();return failed;}
    lineUp();equip(c);c.netPushLocal();drain(160);
    aim(c,h,1.15f);c.tryFire();drain(180);
    check("client torso hitscan is host-resolved to25HP on both peers",closeEnough(h.player.health,25)&&closeEnough(h.pvpm.find(hid)->health,25)&&closeEnough(c.pvpm.find(hid)->health,25)&&c.weapons[W_DEAGLE].mag==6);
    advance(.36f);aim(c,h,1.75f);c.tryFire();drain(180);
    check("client head hitscan kills host with one authoritative headshot credit",h.state==ST_DEAD&&closeEnough(h.player.health,0)&&h.pvpm.find(cid)->kills==1&&c.hfx.pvpKill.head&&c.hfx.pvpKill.newest>0&&c.weapons[W_DEAGLE].mag==5);
    const bool hostRespawn=respawn(h,hid);
    check("host also returns through normal delayed respawn",hostRespawn);
    if(!hostRespawn){cleanup();return failed;}
    lineUp();
    const int rounds=c.weapons[W_DEAGLE].mag,ammoTotal=c.weapons[W_DEAGLE].mag+c.weapons[W_DEAGLE].reserve;
    for(int n=0;n<rounds;n++) {
        c.player.recoilPitch=c.player.recoilYaw=0;c.player.yaw=0;c.player.pitch=1.3f;
        c.adsT=1;c.aiming=true;c.mouseDown[1]=true;c.tryFire();c.netPushLocal();drain(80);
        if(n+1<rounds)advance(.35f);
    }
    drain(150);
    auto actionTravel=[](const WeaponPresentation& state){const auto pose=worldWeaponPose(W_DEAGLE,state);return length(pose.action.transformPoint({})-pose.gun.transformPoint({}));};
    const auto* emptyPeer=h.net.findById(cid);
    check("last actual round relays idle empty flag and visible remote slide lock",rounds>0&&c.weapons[W_DEAGLE].mag==0&&!c.weapons[W_DEAGLE].reloading&&emptyPeer&&(emptyPeer->presentation.flags&WP_EMPTY)&&!(emptyPeer->presentation.flags&WP_RELOAD)&&std::fabs(actionTravel(emptyPeer->presentation)-.055f)<.0002f);
    const auto replay=c.evoReplayCapture();bool replayLocked=false;
    for(const auto& actor:replay.actors)if(actor.id==cid)replayLocked=actor.weapon==W_DEAGLE&&(actor.weaponPose.flags&WP_EMPTY)&&std::fabs(actionTravel(actor.weaponPose)-.055f)<.0002f;
    check("recorded local replay also retains idle empty slide",replayLocked);
    c.pressed['R']=true;step(.02f);c.pressed['R']=false;
    bool reloadRelay=false,chargeRelay=false,heldOpen=true,released=false;int previousPhase=-1;
    for(int n=0;n<250&&c.weapons[W_DEAGLE].reloading;n++) {
        const auto& w=c.weapons[W_DEAGLE];
        const float u=w.rl.phase>0?(w.rl.t-reloadPhaseStart(w.rl,w.rl.phase))/std::max(.001f,w.rl.dur[w.rl.phase]):0;
        const bool releaseSample=w.rl.phase==RP_CHARGE&&u>.80f&&!released;
        if(w.rl.phase!=previousPhase||releaseSample) {
            previousPhase=w.rl.phase;c.netPushLocal();drain(100);
            const auto* peer=h.net.findById(cid);
            if(peer&&(peer->presentation.flags&WP_RELOAD)) {
                const auto& p=peer->presentation;reloadRelay=true;
                if(p.phase==RP_MAG_OUT||p.phase==RP_MAG_SWAP||p.phase==RP_MAG_IN)heldOpen&=std::fabs(actionTravel(p)-.055f)<.0002f;
                if(p.phase==RP_CHARGE)chargeRelay=true;
                if(p.phase==RP_CHARGE&&p.phaseU>800)released=actionTravel(p)<.0002f;
            }
        }
        step(.02f);
    }
    drain(150);const auto* loadedPeer=h.net.findById(cid);
    check("real empty reload relays magazine phases and timed slide release",reloadRelay&&chargeRelay&&heldOpen&&released);
    check("reload commits one seven-round magazine without inventing ammunition",!c.weapons[W_DEAGLE].reloading&&c.weapons[W_DEAGLE].mag==7&&c.weapons[W_DEAGLE].mag+c.weapons[W_DEAGLE].reserve==ammoTotal-rounds);
    check("completed reload clears both remote reload and empty-slide flags",loadedPeer&&!(loadedPeer->presentation.flags&(WP_RELOAD|WP_EMPTY))&&actionTravel(loadedPeer->presentation)<.0002f);
    cleanup();return failed;
}
