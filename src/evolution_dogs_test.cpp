#include "game.h"
#include "mapdef.h"
#include "menu_layout.h"
#include <memory>
#include <cmath>

int runEvolutionDogTests(Game&){
    int passed=0,failed=0;auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[evodogs] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;auto fixture=std::make_unique<Game>();auto& g=*fixture;
    const auto* map=mapDefByKey("foundry");if(!map)return 1;
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.enemies.clear();g.colliders.clear();g.buildCollisionGrid();
    auto ready=[&](bool dogs=true){
        g.pvpStop();g.matchApplied.evolutionDogs=dogs;g.pvpStart(PVP_EVOLUTION);g.player.pos={};g.player.yaw=0;g.player.pitch=0;g.player.health=100;g.spawnShield=0;
        auto* p=g.pvpm.find(g.pvpLocalId());p->pos={};p->protectUntil=0;p->armor=0;
        for(int id:{90,91}){auto& q=g.pvpm.addPlayer(id,0,id==90?"NEAR":"FAR");q.alive=true;q.health=100;q.life=1;q.protectUntil=0;q.pos=id==90?Vec3(0,0,-12):Vec3(20,0,-30);}
        g.evoDogsUpdate(0);g.evoDecoyUpdate(0);g.throwTimer=g.meleeTimer=0;g.clearGameplayInput();g.colliders.clear();g.buildCollisionGrid();
    };
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++){g.pvpm.t+=.02f;g.evoDogsUpdate(.02f);g.pvpDroneUpdate(.02f);}};
    ready();const int local=g.pvpLocalId();
    check("host choice defaults to drones and participates in settings equality",!matchset::Config().evolutionDogs&&g.matchApplied!=matchset::Config());
    check("dogs grant three per life and preserve the separate decoy slot",g.evoDogsCharges()==3&&g.grenadeCount(GT_DRONE)==3&&g.evoDecoyCharges()==1&&g.gadgetSlots()==2);
    g.grenadeType=GT_DRONE;const int key=g_set.key[ACT_GRENADE];g.keys[key]=g.pressed[key]=true;g.updateGrenadeInput(.02f);g.keys[key]=g.pressed[key]=false;g.updateGrenadeInput(.02f);
    check("G release creates a real tracker and spends exactly one dog",g.evoDogs.owners[local].dogs.size()==1&&g.evoDogsCharges()==2&&g.grenadesList.empty());
    auto& dog=g.evoDogs.owners[local].dogs[0];
    check("nearest living opponent is selected without immediate reveal",dog.target==90&&!g.pvpDroneScanning()&&!g.evoDogsReveal(local,90));
    check("duplicate launch cannot spend another charge",!g.evoDogsActivate(local,g.pvpAppliedLife,1)&&g.evoDogsCharges()==2);
    const Vec3 original=dog.pos;advance(.4f);
    check("tracker physically runs toward its target without teleport or reveal",length(dog.pos-original)>2&&length(dog.pos-original)<4.5f&&dog.phase==DOG_CHASING&&!g.evoDogsReveal(local,90));
    advance(1.4f);const float reached=dog.reached;
    check("contact starts a three-second reveal for only that target",dog.phase==DOG_REVEALING&&reached>0&&g.evoDogsReveal(local,90)&&!g.evoDogsReveal(local,91)&&g.pvpDroneCanReveal(90));
    g.pvpm.t=reached+2.99f;g.evoDogsUpdate(0);check("reveal lasts until its own contact deadline",g.evoDogsReveal(local,90));
    g.pvpm.t=reached+3.01f;g.evoDogsUpdate(0);check("reveal ends after three seconds without refund",!g.evoDogsReveal(local,90)&&dog.phase==DOG_EXPIRED&&g.evoDogsCharges()==2);
    check("remaining two dogs deploy but a fourth is rejected",g.evoDogsActivate(local,g.pvpAppliedLife,2)&&g.evoDogsActivate(local,g.pvpAppliedLife,3)&&!g.evoDogsActivate(local,g.pvpAppliedLife,4)&&g.evoDogsCharges()==0);
    auto before=g.evoDogs.owners[local];int epoch;EvoDogOwner decoded;const auto packet=evoDogsEncode(g.pvpm.epoch,before);
    check("three dogs fit one validated bounded snapshot",packet.size()<990&&evoDogsDecode(packet.c_str(),epoch,decoded)&&decoded.dogs.size()==3&&decoded.charges==0);
    check("malformed snapshot is rejected atomically",!evoDogsDecode((packet+" extra").c_str(),epoch,decoded)&&decoded.dogs.size()==3);
    auto bad=before;bad.revision++;bad.charges=1;bad.dogs.pop_back();check("same-life snapshots cannot refund dogs",!g.evoDogsRead(evoDogsEncode(g.pvpm.epoch,bad).c_str()));
    bad=before;bad.revision++;bad.dogs[0].target=91;check("snapshots cannot silently retarget a deployed dog",!g.evoDogsRead(evoDogsEncode(g.pvpm.epoch,bad).c_str()));
    g.pvpm.find(local)->evolutionStage++;g.pvpEvolutionSyncLoadout();g.evoDogsUpdate(0);check("weapon promotions do not refill dog stock",g.evoDogsCharges()==0);
    g.pvpm.find(local)->alive=false;g.evoDogsUpdate(0);bool ended=true;for(const auto& d:g.evoDogs.owners[local].dogs)ended&=d.phase>=DOG_DOWN;check("owner death cancels active dogs and reveals",ended&&!g.evoDogsReveal(local,90));
    g.pvpm.find(local)->alive=true;g.pvpm.find(local)->life++;g.pvpAppliedLife=g.pvpm.find(local)->life;g.evoDogsUpdate(0);check("a fresh life receives exactly three fresh dogs",g.evoDogsCharges()==3&&g.evoDogs.owners[local].dogs.empty());
    ready();g.evoDogsActivate(local,g.pvpAppliedLife,1);g.pvpm.find(90)->life++;g.evoDogsUpdate(0);check("target respawn invalidates its old tracker",g.evoDogs.owners[local].dogs[0].phase==DOG_EXPIRED&&!g.evoDogsReveal(local,90));
    ready();g.evoDogsActivate(local,g.pvpAppliedLife,1);g.pvpm.removePlayer(90);g.evoDogsUpdate(0);check("target disconnect cancels pursuit safely",g.evoDogs.owners[local].dogs[0].phase==DOG_EXPIRED);
    ready();g.evoDogsActivate(local,g.pvpAppliedLife,1);g.colliders.push_back({{-50,0,-5.1f},{50,4,-4.9f}});g.buildCollisionGrid();advance(2);
    check("solid cover blocks dog movement and contact reveals",g.evoDogs.owners[local].dogs[0].pos.z>-4.65f&&!g.evoDogsReveal(local,90));
    g.pvpm.t=31;g.evoDogsUpdate(0);check("unreachable targets expire without an infinite tracker",g.evoDogs.owners[local].dogs[0].phase==DOG_EXPIRED);
    ready();g.pvpm.removePlayer(90);g.pvpm.removePlayer(91);check("no opponent means no spent charge",!g.evoDogsActivate(local,g.pvpAppliedLife,1)&&g.evoDogsCharges()==3);
    // Normal damage is derived from each registered gun, never supplied by the shooter.
    ready();g.pvpm.find(90)->pos={12,0,-12};g.evoDogsActivate(90,1,1);auto& target=g.evoDogs.owners[90].dogs[0];
    target.pos=target.visual={0,0,-6};target.yaw=0;const Vec3 ro(0,1.5f,0),rd=normalize(Vec3(0,.5f,-6)-ro);
    // Shaped rotations never open with a hard gun, so fixtures find the stage
    // that actually assigns the requested weapon instead of assuming stage 0.
    auto assign=[&](int weapon){unsigned seed=1;int stage=0;
        if(!pvpEvolutionHardStage(weapon)){while(pvpEvolutionWeapon(0,seed,g.pvpm.evolutionGunsPerRotation)!=weapon)++seed;}
        else for(;;++seed){for(stage=0;stage<pvpEvolutionStageCount(g.pvpm.evolutionGunsPerRotation)-1;stage++)
            if(pvpEvolutionWeapon(stage,seed,g.pvpm.evolutionGunsPerRotation)==weapon)break;
            if(stage<pvpEvolutionStageCount(g.pvpm.evolutionGunsPerRotation)-1)break;}
        g.pvpm.evolutionSeed=seed;g.pvpm.find(local)->evolutionStage=stage;g.pvpEvolutionSyncLoadout();g.pvpm.t+=1;};
    assign(W_DEAGLE);float distance;const bool intersects=evoDogRay(target,ro,rd,20,distance);const float pistol=WEAPONS[W_DEAGLE].damage*weaponFalloff(WEAPONS[W_DEAGLE],distance);
    check("pistol subtracts its actual weapon damage from 100 HP",intersects&&g.evoDogsHit(local,g.pvpAppliedLife,W_DEAGLE,10,0,ro,rd,20)&&std::fabs(target.health-(100-pistol))<.01f);
    const float health=target.health;check("duplicate pellet and invented weapon cannot damage again",!g.evoDogsHit(local,g.pvpAppliedLife,W_DEAGLE,10,0,ro,rd,20)&&!g.evoDogsHit(local,g.pvpAppliedLife,W_M24,11,0,ro,rd,20)&&target.health==health);
    g.colliders.push_back({{-2,0,-3.1f},{2,3,-2.9f}});g.buildCollisionGrid();g.pvpm.t+=1;check("authoritative gun rays cannot shoot dogs through walls",!g.evoDogsHit(local,g.pvpAppliedLife,W_DEAGLE,12,0,ro,rd,20)&&target.health==health);
    g.colliders.clear();g.buildCollisionGrid();assign(W_M24);const int kills=g.pvpm.find(local)->kills;const int sniperStage=g.pvpm.find(local)->evolutionStage;check("a sniper kills the dog without player kill or promotion",g.evoDogsHit(local,g.pvpAppliedLife,W_M24,13,0,ro,rd,20)&&target.phase==DOG_DOWN&&target.health==0&&g.pvpm.find(local)->kills==kills&&g.pvpm.find(local)->evolutionStage==sniperStage);
    check("dead dogs no longer absorb bullets",!evoDogRay(target,ro,rd,20,distance));
    bool arsenalDamage=true;int checked=0;
    for(int weapon=0;weapon<WEAPON_COUNT;weapon++)if(WEAPONS[weapon].kind==0){
        assign(weapon);target.health=100;target.phase=DOG_CHASING;target.ended=0;
        float hit=0;const bool ray=evoDogRay(target,ro,rd,20,hit);
        const float expected=std::max(0.f,100-WEAPONS[weapon].damage*weaponFalloff(WEAPONS[weapon],hit)*pvpEvolutionDamageMultiplier(weapon,hit));
        arsenalDamage&=ray&&g.evoDogsHit(local,g.pvpAppliedLife,weapon,100+weapon,0,ro,rd,20)&&std::fabs(target.health-expected)<.01f;checked++;
    }
    check("every registered hitscan gun uses its own damage, falloff and Evolution multipliers",arsenalDamage&&checked>80);
    assign(W_DEAGLE);target.health=100;target.phase=DOG_CHASING;target.ended=0;
    auto* promoted=g.pvpm.find(local);promoted->evolutionStage=1;promoted->evolution.event=1;promoted->evolution.eventAt=g.pvpm.t;
    check("an in-flight hit still damages a dog after the same shot promotes its owner",g.evoDogsHit(local,g.pvpAppliedLife,W_DEAGLE,400,0,ro,rd,20)&&target.health<100);
    const float promotedHp=target.health;g.pvpm.t+=.46f;
    check("promotion grace cannot keep an old gun usable after the shot window",!g.evoDogsHit(local,g.pvpAppliedLife,W_DEAGLE,401,0,ro,rd,20)&&target.health==promotedHp);


    ready();g.pvpm.find(90)->pos={12,0,-12};g.evoDogsActivate(90,1,1);auto& blastDog=g.evoDogs.owners[90].dogs[0];blastDog.pos={0,0,-6};
    g.colliders.push_back({{-2,0,-4.1f},{2,3,-3.9f}});g.buildCollisionGrid();g.evoDogsBlast({0,0,-3},6,325,W_ARSENAL_SP_01,local);check("blast cover protects dogs",blastDog.health==100);
    g.colliders.clear();g.buildCollisionGrid();g.evoDogsBlast({0,0,-5},6,325,W_ARSENAL_SP_01,local);check("Javelin blast uses its human damage budget and kills a nearby dog",blastDog.phase==DOG_DOWN);
    ready();g.evoDogsActivate(local,g.pvpAppliedLife,1);g.evoDogsActivate(local,g.pvpAppliedLife,2);
    auto& overlapping=g.evoDogs.owners[local];g.pvpm.t=2;
    for(int i=0;i<2;i++){overlapping.dogs[i].phase=DOG_REVEALING;overlapping.dogs[i].reached=1+i*.5f;}
    auto shifted=overlapping;shifted.revision++;shifted.dogs[0].reached+=.5f;
    check("later snapshots cannot extend a contact reveal",!g.evoDogsRead(evoDogsEncode(g.pvpm.epoch,shifted).c_str()));
    overlapping.dogs[1].health=0;overlapping.dogs[1].phase=DOG_DOWN;overlapping.dogs[1].ended=2;g.pvpDroneUpdate(0);
    check("killing a later overlapping tracker removes its extra countdown",std::fabs(g.pvpDroneScanUntil-4)<.001f&&g.pvpDroneCanReveal(90));
    g.gameMode=MODE_DEATHMATCH;g.pvpSel=PVP_EVOLUTION;g.state=ST_PLAY;g.menuAdjust(RID_EVO_RECON,1);
    check("the recon choice cannot be changed during an active round",g.matchApplied.evolutionDogs);
    ready(false);check("drones option retains three stock and instant all-target reveal",g.pvpDroneActivate(local,g.pvpAppliedLife,1)&&g.pvpDroneCharges==2&&g.pvpDroneCanReveal(90)&&g.pvpDroneCanReveal(91)&&!g.evoDogsActivate(local,g.pvpAppliedLife,1));
    g.pvpStop();g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;
    logLine("[evodogs] %d passed, %d failed",passed,failed);return failed;
}

int runEvolutionDogNetTests(Game&){
    int passed=0,failed=0;auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[evodogsnet] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto a=std::make_unique<Game>(),b=std::make_unique<Game>(),c0=std::make_unique<Game>();Game& h=*a;Game& c=*b;Game& o=*c0;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->colliders.clear();g->buildCollisionGrid();g->enemies.clear();g->clearGameplayInput();g->player.onGround=true;}
    constexpr int port=26101;if(!h.net.host(port,false,map->id,"DOG_HOST")){cleanup();return 1;}
    c.net.beginJoin(port,"127.0.0.1","DOG_CLIENT");
    auto handshake=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o})g->net.update(0);Sleep(2);}while((int)(end-GetTickCount())>0);};
    handshake(500);o.net.beginJoin(port,"127.0.0.1","DOG_OBSERVER");handshake(500);
    check("three peers join the actual UDP transport",c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3);
    if(c.net.status()!=NET_READY||o.net.status()!=NET_READY){cleanup();return failed;}
    h.matchApplied.evolutionDogs=true;h.matchApplied.evolutionGunsPerRotation=30;h.matchApplied.evolutionChaos=false;h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_EVOLUTION,1,0,true,h.matchApplied);h.pvpStart(PVP_EVOLUTION);
    auto step=[&](float dt){for(auto* g:{&h,&c,&o}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float time){for(int i=0;i<(int)std::ceil(time/.02f);i++)step(.02f);drain(150);};
    advance(.3f);drain(900);
    check("host recon rule and rotation size replicate without flag overlap",c.evoDogsOn()&&o.evoDogsOn()&&c.matchApplied.evolutionGunsPerRotation==30&&o.matchApplied.evolutionGunsPerRotation==30);
    check("all peers receive three dogs and a separate decoy",h.evoDogsCharges()==3&&c.evoDogsCharges()==3&&o.evoDogsCharges()==3&&c.evoDecoyCharges()==1);
    if(!c.evoDogsOn()||c.evoDogsCharges()!=3){cleanup();return failed;}
    const int hid=h.pvpLocalId(),cid=c.pvpLocalId(),oid=o.pvpLocalId();
    auto place=[&](Game& g,Vec3 pos){g.player.pos=pos;g.player.vel={};g.player.yaw=0;g.player.pitch=0;g.player.onGround=true;g.spawnShield=0;auto* p=g.pvpm.find(g.pvpLocalId());p->pos=pos;p->protectUntil=0;g.netPushLocal();};
    place(c,{0,0,0});place(h,{0,0,-15});place(o,{25,0,-30});drain(250);
    c.grenadeType=GT_DRONE;c.throwTimer=c.meleeTimer=0;const int key=g_set.key[ACT_GRENADE];c.keys[key]=c.pressed[key]=true;c.updateGrenadeInput(.02f);c.keys[key]=c.pressed[key]=false;c.updateGrenadeInput(.02f);drain(500);
    check("client G deploy replicates stock and nearest target to both observers",h.evoDogs.owners[cid].dogs.size()==1&&o.evoDogs.owners[cid].dogs.size()==1&&c.evoDogsCharges()==2&&h.evoDogs.owners[cid].dogs[0].target==hid);
    if(h.evoDogs.owners[cid].dogs.empty()){cleanup();return failed;}
    const auto original=h.evoDogs.owners[cid];const auto stale=evoDogsEncode(h.pvpm.epoch,original);
    for(int i=0;i<3;i++)c.net.sendModeInput("MI KD L "+std::to_string(h.pvpm.epoch)+" "+std::to_string(original.life)+" "+std::to_string(original.request));
    drain(200);check("duplicate UDP deployment cannot duplicate or refund stock",h.evoDogs.owners[cid].dogs.size()==1&&h.evoDogs.owners[cid].charges==2);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.10f,.10f,9300+g->pvpLocalId());advance(.6f);
    check("pursuit moves and interpolates under packet loss without early reveal",h.evoDogs.owners[cid].dogs[0].pos.z<-3&&!c.pvpDroneCanReveal(hid)&&length(o.evoDogs.owners[cid].dogs[0].pos-h.evoDogs.owners[cid].dogs[0].pos)<3);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0,0);advance(1.5f);
    check("contact reveals only the reached player and warns the victim by owner name",c.pvpDroneCanReveal(hid)&&!c.pvpDroneCanReveal(oid)&&h.pvpDroneExposedBy=="DOG_CLIENT"&&h.pvpDroneExposedUntil>h.pvpm.t&&o.evoDogsReveal(cid,hid));
    advance(3.1f);check("reveal expires on all three peers",!c.pvpDroneCanReveal(hid)&&!h.evoDogsReveal(cid,hid)&&!o.evoDogsReveal(cid,hid));
    check("old pursuit snapshots cannot resurrect or extend a reveal",!c.evoDogsRead(stale.c_str())&&!c.pvpDroneCanReveal(hid));
    // Fresh round fixes the shooter's assigned gun, then real input exercises the damage path.
    unsigned seed=1;while(pvpEvolutionWeapon(0,seed,30)!=0)++seed;
    h.pvpStart(PVP_EVOLUTION);h.pvpm.evolutionSeed=seed;h.pvpSyncT=0;drain(800);advance(2.1f);
    // Rematch rebuilds the actual map on clients. Find a real clear lane instead
    // of shooting through geometry restored by that lifecycle transition.
    Vec3 lane;bool clearLane=false;
    for(float z=map->bounds.minZ+18;z<map->bounds.maxZ-2&&!clearLane;z+=2)for(float x=map->bounds.minX+2;x<map->bounds.maxX-2&&!clearLane;x+=2){
        const float y=c.groundHeightAt(x,z,.4f,0,0);bool clear=true;
        for(float offset=0;offset<=16&&clear;offset+=.5f)for(auto* g:{&h,&c,&o}){
            const Vec3 at(x,y,z-offset);clear&=!g->circleBlocked(at.x,at.z,at.y,.4f,1.9f,0)&&std::fabs(g->groundHeightAt(at.x,at.z,.4f,y,0)-y)<.05f;
        }
        if(clear){lane={x,y,z};clearLane=true;}
    }
    check("remote shooting uses a clear lane on all peers after the real rematch",clearLane);
    if(!clearLane){cleanup();return failed;}
    place(c,lane);place(h,lane+Vec3(0,0,-10));place(o,lane+Vec3(0,0,-16));drain(300);h.evoDogsActivate(hid,h.pvpAppliedLife,1);
    auto& target=h.evoDogs.owners[hid].dogs[0];target.pos=target.visual=lane+Vec3(0,0,-6);target.yaw=0;
    h.evoDogs.nextSync=0;h.evoDogsUpdate(0);drain(500);
    const int oldKills=h.pvpm.find(cid)->kills;float shotHp=100;
    for(int shot=0;shot<8&&target.health>0;shot++){
        c.player.yaw=0;c.player.pitch=std::atan2(target.pos.y+.50f-c.cameraPos().y,6.f);c.player.recoilPitch=c.player.recoilYaw=0;
        c.aiming=true;c.adsT=1;c.bloom=0;c.throwTimer=c.meleeTimer=0;c.weapons[c.curWeapon].switchTimer=c.weapons[c.curWeapon].cooldown=0;c.netPushLocal();drain(80);c.tryFire();drain(180);
        if(shot==0)shotHp=target.health;
        logLine("[evodogsnet] shot %d weapon=%d mag=%d hostHp=%.1f clientHp=%.1f gate=%d",shot,c.curWeapon,c.weapons[c.curWeapon].mag,target.health,c.evoDogs.owners[hid].dogs.empty()?-1:c.evoDogs.owners[hid].dogs[0].health,h.evoDogs.owners[cid].shotRequest);
        // Advance authoritative shot cadence while keeping the target fixed for this aim fixture.
        for(auto* g:{&h,&c,&o})g->pvpm.t+=.2f;
    }
    check("actual remote M4 shot removes weapon-specific dog HP",shotHp<100&&shotHp>0);
    check("repeated live shots kill and synchronize the dog without a player kill",target.phase==DOG_DOWN&&c.evoDogs.owners[hid].dogs[0].phase==DOG_DOWN&&o.evoDogs.owners[hid].dogs[0].phase==DOG_DOWN&&h.pvpm.find(cid)->kills==oldKills&&h.pvpm.find(cid)->evolutionStage==0);
    // Authentic respawn drives the per-life inventory boundary.
    auto* victim=h.pvpm.find(cid);victim->protectUntil=0;victim->health=1;victim->armor=0;
    const int beforeLife=victim->life;const bool fatal=h.pvpDamage(hid,cid,100,false,h.player.pos,h.pvpm.evolutionWeapon(h.pvpm.find(hid)->evolutionStage));
    drain(200);advance(2.6f);c.pressed[VK_SPACE]=true;step(.02f);c.pressed[VK_SPACE]=false;advance(.4f);
    logLine("[evodogsnet] respawn fatal=%d state=%d oldLife=%d hostLife=%d applied=%d stock=%d",int(fatal),c.state,beforeLife,h.pvpm.find(cid)->life,c.pvpAppliedLife,c.evoDogsCharges());
    check("real death and respawn restore exactly three dogs",c.state==ST_PLAY&&c.evoDogsCharges()==3&&h.evoDogs.owners[cid].life==c.pvpAppliedLife);
    o.pvpStop();o.net.leave();advance(.5f);check("observer disconnect leaves the active match valid",c.evoDogsOn()&&h.pvpm.find(cid)&&!h.pvpm.find(oid));
    h.evoDogsActivate(hid,h.pvpAppliedLife,2);drain(120);
    o.net.beginJoin(port,"127.0.0.1","DOG_LATE");handshake(600);drain(800);advance(.2f);
    const auto late=h.evoDogs.owners.find(hid),received=o.evoDogs.owners.find(hid);
    check("late join recovers existing pursuit health and stock without granting another dog",o.net.status()==NET_READY&&o.evoDogsOn()&&o.evoDogsCharges()==3&&late!=h.evoDogs.owners.end()&&received!=o.evoDogs.owners.end()&&late->second.charges==received->second.charges&&late->second.dogs.size()==2&&received->second.dogs.size()==2&&received->second.dogs[0].phase==DOG_DOWN&&length(late->second.dogs[1].pos-received->second.dogs[1].pos)<2);
    h.matchApplied.evolutionDogs=false;h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_EVOLUTION,1,0,true,h.matchApplied);h.pvpStart(PVP_EVOLUTION);drain(800);advance(.3f);
    check("host can return to classic drones on the next match",!h.evoDogsOn()&&!c.evoDogsOn()&&h.pvpDroneCharges==3&&c.pvpDroneCharges==3&&c.evoDogs.owners.empty());
    cleanup();logLine("[evodogsnet] %d passed, %d failed",passed,failed);return failed;
}
