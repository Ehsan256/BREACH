#include "game.h"
#include "evolution_decoy.h"
#include "mapdef.h"
#include <cmath>
#include <memory>
#include <sstream>

int runEvolutionDecoyNetTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[evodecoynet] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    const auto* map=mapDefByKey("foundry");if(!map){check("arena exists",false);cleanup();return failed;}
    for(auto* g:{&h,&c,&o}) {
        g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->demo=false;
        g->colliders.clear();g->buildCollisionGrid();g->enemies.clear();g->clearGameplayInput();g->player.onGround=true;
    }
    constexpr int port=26087;
    if(!h.net.host(port,false,map->id,"DECOY_HOST")){check("bind real UDP host",false);cleanup();return failed;}
    c.net.beginJoin(port,"127.0.0.1","DECOY_CLIENT");
    auto handshake=[&](int ms){DWORD stop=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o})g->net.update(0);Sleep(2);}while((int)(stop-GetTickCount())>0);};
    handshake(450);o.net.beginJoin(port,"127.0.0.1","DECOY_OBSERVER");handshake(450);
    check("two real clients join the production UDP host",c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3);
    if(c.net.status()!=NET_READY||o.net.status()!=NET_READY){cleanup();return failed;}
    check("authority starts Evolution",h.pvpStart(PVP_EVOLUTION));
    auto step=[&](float dt){for(auto* g:{&h,&c,&o}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto until=[&](const auto& condition,int ms=2500){DWORD stop=GetTickCount()+ms;while(!condition()&&(int)(stop-GetTickCount())>0)step(0);return condition();};
    auto drain=[&](int ms){DWORD stop=GetTickCount()+ms;do{step(0);}while((int)(stop-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++)step(.02f);drain(100);};
    const bool joined=until([&]{return c.pvpAppliedLife>0&&o.pvpAppliedLife>0&&c.evoDecoyCharges()==1&&o.evoDecoyCharges()==1;});
    check("each peer receives one decoy and still has three drones",joined&&h.evoDecoyCharges()==1&&h.pvpDroneCharges==3&&c.pvpDroneCharges==3&&o.pvpDroneCharges==3);
    if(!joined){cleanup();return failed;}
    const int hid=h.pvpLocalId(),cid=c.pvpLocalId(),oid=o.pvpLocalId();
    auto place=[&](Game& g,Vec3 position,float yaw=0.f) {
        g.player.pos=position;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=true;g.player.health=100;g.player.armor=0;g.spawnShield=0;
        if(auto* p=g.pvpm.find(g.pvpLocalId())){p->pos=position;p->health=100;p->armor=0;p->protectUntil=0;}
        g.netPushLocal();
    };
    place(h,{8,0,-8});place(c,{0,0,0});place(o,{-8,0,-8});drain(200);
    c.grenadeType=GT_DECOY;c.throwTimer=c.meleeTimer=0;
    const int key=g_set.key[ACT_GRENADE];c.keys[key]=c.pressed[key]=true;c.updateGrenadeInput(.02f);c.pressed[key]=false;c.keys[key]=false;c.updateGrenadeInput(.02f);
    const bool deployed=until([&]{return c.evoDecoy.pending==0&&h.evoDecoy.owners.count(cid)&&h.evoDecoy.owners[cid].active&&o.evoDecoy.owners.count(cid)&&o.evoDecoy.owners[cid].active;});
    check("real client gadget release replicates projection to host and observer",deployed&&c.evoDecoyCharges()==0&&h.evoDecoy.owners[cid].charges==0&&o.evoDecoy.owners[cid].charges==0);
    const auto original=h.evoDecoy.owners[cid];const std::string oldSnapshot=evoDecoyEncode(h.pvpm.epoch,original);
    const std::string replay="MI ED L "+std::to_string(c.pvpm.epoch)+" "+std::to_string(c.pvpAppliedLife)+" "+std::to_string(original.request);
    for(int i=0;i<3;i++)c.net.sendModeInput(replay);
    c.net.sendModeInput("MI ED L "+std::to_string(c.pvpm.epoch)+" "+std::to_string(c.pvpAppliedLife)+" 999");
    c.net.sendModeInput(replay+" forged");drain(200);
    check("duplicated and forged launch requests cannot create extra gadgets",h.evoDecoy.owners[cid].serial==original.serial&&h.evoDecoy.owners[cid].charges==0&&std::fabs(h.evoDecoy.owners[cid].until-original.until)<.002f);
    auto forged=original;forged.revision+=10000;forged.active=false;forged.serial=0;forged.charges=1;forged.started=forged.until=0;
    c.net.sendModeInput(evoDecoyEncode(h.pvpm.epoch,forged));drain(150);
    check("a client cannot impersonate authoritative inventory snapshots",h.evoDecoy.owners[cid].charges==0&&h.evoDecoy.owners[cid].serial==original.serial);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.10f,.12f,7120+g->pvpLocalId());
    advance(.8f);
    check("projection motion converges under real packet loss and duplication",length(h.evoDecoy.owners[cid].pos-original.pos)>1&&length(c.evoDecoy.owners[cid].pos-h.evoDecoy.owners[cid].pos)<2&&length(o.evoDecoy.owners[cid].pos-h.evoDecoy.owners[cid].pos)<2);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0,0);

    // A separately deployed host projection is shot through the client's real
    // weapon path, with the owner moved clear of the ray first.
    place(h,{0,0,-7});drain(200);h.grenadeType=GT_DECOY;h.throwTimer=h.meleeTimer=0;h.evoDecoyRelease();
    until([&]{return c.evoDecoy.owners.count(hid)&&c.evoDecoy.owners[hid].active;});
    place(h,{7,0,-7});place(c,{0,0,0});place(o,{-8,0,-8});advance(.4f);
    auto aimAtHostCopy=[&]() {
        const Vec3 aim=c.evoDecoy.owners[hid].pos+Vec3(0,1.25f,0)-c.cameraPos();
        c.player.yaw=std::atan2(-aim.x,-aim.z);c.player.pitch=std::atan2(aim.y,std::sqrt(aim.x*aim.x+aim.z*aim.z));c.netPushLocal();
    };
    aimAtHostCopy();drain(150);
    const int hostLife=h.pvpAppliedLife,clientLife=c.pvpAppliedLife;
    auto spoofHit=[&](int life,int weapon,int request,Vec3 from) {
        const Vec3 dir=normalize(c.evoDecoy.owners[hid].pos+Vec3(0,1.25f,0)-from);std::ostringstream out;
        out<<"MI ED H "<<c.pvpm.epoch<<' '<<life<<' '<<request<<' '<<weapon<<" 0 "<<from.x<<' '<<from.y<<' '<<from.z<<' '<<dir.x<<' '<<dir.y<<' '<<dir.z<<" 100";c.net.sendModeInput(out.str());
    };
    spoofHit(clientLife+1,0,1000,c.cameraPos());spoofHit(clientLife,3,1001,c.cameraPos());spoofHit(clientLife,0,1002,{80,20,80});drain(200);
    check("stale-life wrong-weapon and remote-origin hit claims reject",h.evoDecoy.owners[hid].active);
    c.evoDecoy.launchT=c.pvpDroneLaunchT=c.throwTimer=c.meleeTimer=0;c.weapons[c.curWeapon].cooldown=0;c.weapons[c.curWeapon].switchTimer=0;
    c.aiming=false;c.adsT=0;c.bloom=0;aimAtHostCopy();drain(100);
    const int mag=c.weapons[c.curWeapon].mag;const int kills=c.pvpm.find(cid)->kills,stage=c.pvpm.find(cid)->evolutionStage;
    c.tryFire();
    const bool shattered=until([&]{return !h.evoDecoy.owners[hid].active&&!c.evoDecoy.owners[hid].active&&!o.evoDecoy.owners[hid].active;});
    check("real client shot spends ammunition and shatters the copy on every peer",shattered&&c.weapons[c.curWeapon].mag==mag-1&&h.evoDecoy.owners[hid].brokenBy==cid);
    check("a projection hit grants no kills weapon stage or damage score",c.pvpm.find(cid)->kills==kills&&c.pvpm.find(cid)->evolutionStage==stage&&h.pvpm.find(cid)->damage==0&&h.pvpm.find(hid)->health==100&&h.pvpm.find(oid)->health==100);
    place(o,{0,0,-8});drain(180);o.grenadeType=GT_DECOY;o.throwTimer=o.meleeTimer=0;o.evoDecoyRelease();
    until([&]{return c.evoDecoy.owners.count(oid)&&c.evoDecoy.owners[oid].active;});
    place(o,{0,0,-15});advance(.4f);h.pvpm.find(oid)->protectUntil=0;
    const Vec3 through=c.evoDecoy.owners[oid].pos+Vec3(0,1.3f,0)-c.cameraPos();
    c.player.yaw=std::atan2(-through.x,-through.z);c.player.pitch=std::atan2(through.y,std::sqrt(through.x*through.x+through.z*through.z));c.netPushLocal();drain(150);
    c.weapons[c.curWeapon].cooldown=0;c.weapons[c.curWeapon].switchTimer=0;c.bloom=0;c.aiming=true;c.adsT=1;c.tryFire();c.aiming=false;c.adsT=0;   // sighted: the first weapon of the ladder may be a wide-spreading one
    const bool passedThrough=until([&]{return h.pvpm.find(oid)->health<100&&!h.evoDecoy.owners[oid].active;});
    check("hologram does not shield a real player behind the same bullet ray",passedThrough&&h.pvpm.find(oid)->health>0&&h.pvpm.find(cid)->kills==kills&&h.pvpm.find(cid)->evolutionStage==stage);
    h.net.sendPvp(oldSnapshot,true);drain(150);
    check("old state replay cannot refill an already consumed client device",c.evoDecoyCharges()==0&&h.evoDecoy.owners[cid].charges==0);
    c.evoDecoy.owners.erase(cid);c.evoDecoy.nextSync=0;drain(200);
    check("inventory repair after missing client state restores the host's spent stock",c.evoDecoy.owners.count(cid)&&c.evoDecoyCharges()==0&&c.evoDecoy.owners[cid].charges==0);
    const bool reconnectStarted=c.net.reconnectTransport();
    const bool reconnected=until([&]{return c.net.status()==NET_READY&&c.net.myId()==cid;},3500);
    drain(200);
    check("actual transport reconnect preserves the spent charge and player life",reconnectStarted&&reconnected&&c.pvpAppliedLife==clientLife&&c.evoDecoyCharges()==0&&h.evoDecoy.owners[cid].charges==0);
    h.pvpm.find(cid)->evolutionStage++;h.pvpSyncT=0;drain(200);
    check("network promotion preserves spent decoy charge",c.evoDecoyCharges()==0);
    h.pvpm.find(cid)->protectUntil=0;h.pvpDamage(hid,cid,1000,false,h.player.pos,h.pvpm.evolutionWeapon(h.pvpm.find(hid)->evolutionStage));drain(100);
    c.pressed[VK_SPACE]=true;step(.02f);c.pressed[VK_SPACE]=false;advance(2.2f);
    const bool respawned=until([&]{return c.pvpAppliedLife>clientLife&&c.evoDecoyCharges()==1;});
    check("production death and respawn grant exactly one replacement",respawned&&h.evoDecoy.owners[cid].life==c.pvpAppliedLife&&h.evoDecoy.owners[cid].charges==1);
    c.net.sendModeInput(replay);h.net.sendPvp(oldSnapshot,true);drain(150);
    check("late previous-life packets cannot spend or overwrite new-life stock",c.evoDecoyCharges()==1&&h.evoDecoy.owners[cid].charges==1&&h.evoDecoy.owners[hid].life==hostLife);
    check("session can return to ordinary PvP",h.pvpStart(PVP_TDM));
    until([&]{return c.pvpm.mode==PVP_TDM&&o.pvpm.mode==PVP_TDM;});
    check("mode transition clears all replicated decoys",h.evoDecoy.owners.empty()&&c.evoDecoy.owners.empty()&&o.evoDecoy.owners.empty()&&c.evoDecoyCharges()==0);
    cleanup();logLine("[evodecoynet] %d passed, %d failed",passed,failed);return failed;
}
