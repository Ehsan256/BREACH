// Actual localhost UDP transport and Game instances. Scripted placements are
// test setup; shots, health, snowballs, snapshots and respawns use production.
#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <sstream>

int runChristmasNetTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[christmasnet] %s %s",ok?"PASS":"FAIL",label);};
    ChristmasState large;large.reset(81,543);std::vector<int> ids;for(int id=1;id<=16;id++)ids.push_back(id);large.start(ids);large.seq=7;large.phase=CHRISTMAS_ACTIVE;large.phaseLeft=300;
    int ballOwner=large.santaId==1?2:1;for(int i=0;i<32;i++){ChristmasSnowball b;b.id=i+1;b.owner=ballOwner;b.life=1;b.pos={float(i%8),2,float(i/8)};b.vel={0,30,20};large.balls.push_back(b);}
    const auto fragments=christmasPackets(large);bool bounded=fragments.size()>1;for(const auto& p:fragments)bounded&=p.size()<=900;
    check("largest supported roster and projectile set fit bounded UDP fragments",bounded);
    ChristmasAssembly assembly;std::string completed;bool premature=false;
    for(size_t i=0;i+1<fragments.size();i++)premature|=assembly.accept(fragments[i],81,completed);
    check("missing fragments cannot partially replace gameplay state",!premature&&completed.empty());
    ChristmasAssembly shuffled;for(auto it=fragments.rbegin();it!=fragments.rend();++it)shuffled.accept(*it,81,completed);ChristmasState decoded;
    check("out-of-order fragments reconstruct the complete state atomically",christmasDecode(completed,81,decoded)&&decoded.players.size()==16&&decoded.balls.size()==32);
    check("old epochs cannot enter a new fragment assembly",!assembly.accept(fragments.front(),82,completed));
    auto newer=large;newer.seq=8;auto next=christmasPackets(newer);assembly.accept(next.front(),81,completed);
    check("an older sequence cannot overwrite a newer incomplete assembly",!assembly.accept(fragments.back(),81,completed)&&assembly.seq==8);
    ChristmasAssembly conflict;conflict.accept(fragments.front(),81,completed);
    std::string altered=fragments.front();altered.back()=altered.back()=='1'?'2':'1';
    check("conflicting duplicate fragment contents are rejected",!conflict.accept(altered,81,completed));

    const auto profile=prog::g_prof;const auto settings=g_set;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),late=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& o=*late;
    auto cleanup=[&](){for(Game* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}prog::g_prof=profile;g_set=settings;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("christmas_valley");if(!map){check("snowy map is registered",false);cleanup();return fail;}
    for(Game* g:{&h,&c,&o}){
        g->mute=true;g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;
        g->hostilesEnabled=false;g->demo=false;g->pvpBotCount=0;g->botRoster.clear();g->botRosterCustom=false;g->clearGameplayInput();g->curWeapon=W_M4;
        // Lazy model/viewmodel setup must happen before socket leases begin.
        g->frameTime=0;g->update(0);
    }
    constexpr int port=25996;
    if(!h.net.host(port,false,map->id,"CHRISTMAS_HOST")){check("bind real UDP Christmas host",false);cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1","CHRISTMAS_RED");
    DWORD until=GetTickCount()+1100;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("matching builds connect over actual localhost UDP",netHelloVersionOk(("HELLO CHRISTMAS_RED "+std::to_string(NET_PROTO)).c_str())&&c.net.status()==NET_READY&&h.net.peerCount()==2);
    if(c.net.status()!=NET_READY){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId();int oid=-1;bool lateJoined=false,clientLeft=false;
    auto lobbyRules=h.matchApplied;lobbyRules.christmasStageSelection=CHRISTMAS_KINGDOM;
    h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_CHRISTMAS,1,0,false,lobbyRules);
    until=GetTickCount()+250;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("LAN lobby carries the Christmas mode, snowy map and host stage selection",c.net.sessionFresh&&c.net.sessionPvp==PVP_CHRISTMAS&&c.net.sessionMode==MODE_DEATHMATCH&&c.net.netMap()==map->id&&c.net.sessionRules.christmasStageSelection==CHRISTMAS_KINGDOM);
    h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_CHRISTMAS,1,0,false,h.matchApplied);
    h.playerName="CHRISTMAS_HOST";c.playerName="CHRISTMAS_RED";o.playerName="CHRISTMAS_LATE";
    auto step=[&](float dt){h.frameTime=dt;h.update(dt);if(!clientLeft){c.frameTime=dt;c.update(dt);}if(lateJoined){o.frameTime=dt;o.update(dt);}Sleep(2);};
    auto drain=[&](int ms){const DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){while(seconds>0){const float dt=std::min(.025f,seconds);step(dt);seconds-=dt;}drain(160);};
    check("host starts the complete Christmas role rotation",h.pvpStart(PVP_CHRISTMAS));drain(1000);
    check("client receives matching role rotation life and preparation",h.christmas.find(cid)&&c.christmasOn()&&c.christmas.epoch==h.pvpm.epoch&&c.christmas.santaId==h.christmas.santaId&&c.christmas.order==h.christmas.order&&c.pvpAppliedLife==h.christmas.find(cid)->life);
    if(!h.christmas.find(cid)||!c.christmas.find(cid)){check("both mode rosters contain the joining cookie or Santa",false);cleanup();return fail;}
    advance(8.1f);check("both peers leave preparation and enter the same active turn",h.christmas.fighting()&&c.christmas.fighting());
    auto prepareBodies=[&](int cookieId){
        h.christmas.sleighPos=christmasStretchZ({0,28,-370});h.christmas.sleighVel={};h.christmas.flightTarget=h.christmas.sleighPos;h.christmas.nextFlight=100;
        h.christmasReconcile();Game& cookieGame=cookieId==hid?h:(cookieId==cid?c:o);
        cookieGame.player.pos=christmasStretchZ({0,0,-350});cookieGame.player.vel={};cookieGame.player.onGround=true;cookieGame.netPushLocal();
        advance(.6f);for(auto& p:h.pvpm.pl)p.protectUntil=0;for(Game* g:{&h,&c,&o})g->spawnShield=0;
        h.christmasRt.send=0;advance(.1f);
    };
    auto shoot=[&](Game& shooter,int target){
        auto* q=h.pvpm.find(target);if(!q||!q->alive)return false;
        shooter.curWeapon=W_M4;auto& w=shooter.weapons[W_M4];reloadCancel(w);w.mag=30;w.reloading=false;w.switchTimer=w.cooldown=0;
        shooter.meleeTimer=shooter.throwTimer=0;shooter.bloom=0;shooter.aiming=false;shooter.clearGameplayInput();
        shooter.netPushLocal();drain(150);
        q=h.pvpm.find(target);if(!q)return false;const Vec3 d=normalize(q->pos+Vec3(0,1.1f,0)-shooter.cameraPos());
        shooter.player.yaw=std::atan2(-d.x,-d.z);shooter.player.pitch=std::asin(clampf(d.y,-1,1));shooter.player.recoilYaw=shooter.player.recoilPitch=0;
        shooter.aiming=true;shooter.adsT=1;shooter.player.bobAmt=0;
        const float before=q->health;const int checked=h.net.lagCompChecked,rejected=h.net.lagCompRejected;
        const auto* beforePeer=h.net.findById(shooter.pvpLocalId());const float oldYaw=beforePeer?beforePeer->yaw:0,aimYaw=shooter.player.yaw;
        shooter.netPushLocal();shooter.tryFire();const bool fired=w.mag==29;advance(.15f);
        logLine("[christmasnet] shot from=%d target=%d fired=%d health=%.1f -> %.1f lagChecked=%d lagRejected=%d yawHost=%.3f aim=%.3f",shooter.pvpLocalId(),target,int(fired),before,h.pvpm.find(target)->health,h.net.lagCompChecked-checked,h.net.lagCompRejected-rejected,oldYaw,aimYaw);return fired;
    };
    const int santa=h.christmas.santaId,victim=santa==hid?cid:hid;Game& santaGame=santa==hid?h:c;Game& victimGame=victim==hid?h:c;
    prepareBodies(victim);const int killedLife=h.christmas.find(victim)->life;const float startHp=h.pvpm.find(victim)->health;
    const bool firstShot=shoot(santaGame,victim);
    check("actual Santa weapon fire damages the authoritative cookie body",firstShot&&h.pvpm.find(victim)->health<startHp);
    check("cookie owner sees the same reduced health and damage feedback",victimGame.player.health==h.pvpm.find(victim)->health&&victimGame.player.health<100&&victimGame.player.damageFlash>0);
    for(int i=0;i<11&&h.pvpm.find(victim)->alive;i++)shoot(santaGame,victim);
    check("repeated valid weapon hits kill the cookie and score exactly ten",!h.pvpm.find(victim)->alive&&victimGame.state==ST_DEAD&&h.christmas.find(victim)->status==CHRISTMAS_RESPAWNING&&h.christmas.find(santa)->score==10&&c.christmas.find(santa)->score==10);
    const int points=h.christmas.find(santa)->score;h.pvpDamage(santa,victim,100,false,h.christmas.sleighPos,0);drain(160);
    check("duplicate damage cannot award another kill to Santa",h.christmas.find(santa)->score==points);
    advance(1.4f);check("network cookie remains dead before its respawn deadline",victimGame.state==ST_DEAD&&victimGame.pvpAppliedLife==killedLife);
    advance(.8f);check("network respawn restores matching health and life at the entrance",victimGame.state==ST_PLAY&&victimGame.player.health==100&&victimGame.player.pos.z<=CHRISTMAS_START_Z&&victimGame.pvpAppliedLife==killedLife+1&&h.christmas.find(victim)->life==killedLife+1&&h.pvpm.find(victim)->health==100);
    check("cookie damage requests cannot hurt the flying Santa body",!h.pvpDamage(victim,santa,500,false,victimGame.player.pos,0)&&h.pvpm.find(santa)->health==CHRISTMAS_SANTA_HEALTH);
    // Ensure the remote client is a cookie for the real authenticated input test.
    if(h.christmas.santaId!=hid){h.christmas.endTurn();h.christmasRt.send=0;advance(6.1f);advance(8.1f);}
    check("role rotation can give the host Santa without changing player identity",h.christmas.santaId==hid&&c.christmas.santaId==hid&&h.pvpm.find(cid)->team==0&&c.pvpm.find(hid)->team==1);
    lateJoined=true;o.net.beginJoin(port,"127.0.0.1","CHRISTMAS_LATE");drain(500);
    for(int i=0;i<100&&(!o.christmasOn()||o.christmas.order!=h.christmas.order||!c.christmasStructures.ready||!o.christmasStructures.ready);++i)advance(.05f);oid=o.net.myId();
    logLine("[christmasnet] late join id=%d ready=%d buildings=%d/%d mode=%d epoch=%d/%d roster=%d/%d",oid,int(o.net.status()==NET_READY),int(c.christmasStructures.ready),int(o.christmasStructures.ready),int(o.christmasOn()),o.christmas.epoch,h.christmas.epoch,int(o.christmas.players.size()),int(h.christmas.players.size()));
    check("late join receives the active turn and one future Santa opportunity",o.net.status()==NET_READY&&o.christmasOn()&&o.christmas.santaId==hid&&h.christmas.find(oid)&&o.christmas.order==h.christmas.order&&std::count(h.christmas.order.begin(),h.christmas.order.end(),oid)==1);
    check("all clients finish their authoritative building baseline before movement fixtures",c.christmasStructures.ready&&o.christmasStructures.ready);
    if(!h.christmas.find(oid)){cleanup();return fail;}
    prepareBodies(cid);c.player.pos=christmasStretchZ({0,0,-370});c.player.vel={};c.netPushLocal();advance(.2f);
    const auto snowRequest=[&](int request,int life,int kind=0){return "MI CS "+std::to_string(h.pvpm.epoch)+" "+std::to_string(life)+" "+std::to_string(h.christmas.stageSerial)+" "+std::to_string(request)+" "+std::to_string(kind)+" 0 1 0";};
    const int snowLife=h.christmas.find(cid)->life,stock=h.christmas.find(cid)->snowballs;
    c.net.sendModeInput(snowRequest(1,snowLife));drain(250);
    check("authenticated remote snow throw consumes one host-owned snowball",h.christmas.balls.size()==1&&h.christmas.find(cid)->snowballs==stock-1);
    c.net.sendModeInput(snowRequest(1,snowLife));drain(180);
    check("retransmitted throw input cannot duplicate stock or projectiles",h.christmas.balls.size()==1&&h.christmas.find(cid)->snowballs==stock-1);
    const int distractionBefore=h.christmas.find(cid)->score;
    advance(.65f);check("remote snowball hits Santa and synchronizes stronger impairment",h.christmas.blur>3&&c.christmas.blur>2.8f&&o.christmas.blur>2.8f&&h.christmas.lastSnowHit==cid&&h.christmas.balls.empty());
    check("remote snow hit briefly freezes Santa and rewards its authenticated owner",h.christmas.santaFreeze>0&&c.christmas.santaFreeze>0&&!h.christmasCanFire()&&h.christmas.find(cid)->score==distractionBefore+2&&c.christmas.find(cid)->score==distractionBefore+2);
    advance(3.8f);check("temporary snow blindness and freeze expire on every connected peer",h.christmas.blur==0&&c.christmas.blur<.01f&&o.christmas.blur<.01f&&h.christmas.santaFreeze==0&&h.christmasCanFire());
    c.net.sendModeInput(snowRequest(2,snowLife-1));drain(180);
    check("an old life cannot throw into the new life",h.christmas.balls.empty()&&h.christmas.find(cid)->snowballs==stock-1);
    c.net.sendModeInput(snowRequest(3,snowLife,2));c.net.sendModeInput(snowRequest(4,snowLife,3));advance(.15f);
    check("remote Q is disabled and E protection replicates to all peers",h.christmas.find(cid)->rushLeft==0&&c.christmas.find(cid)->rushLeft==0&&o.christmas.find(cid)->rushLeft==0&&h.christmas.find(cid)->guardHealth==45&&c.christmas.find(cid)->guardHealth==45&&o.christmas.find(cid)->guardHealth==45);
    const float cookieHealth=h.pvpm.find(cid)->health;
    const bool guarded=h.pvpDamage(hid,cid,30,false,h.christmas.sleighPos,0);advance(.15f);
    check("host shield absorption preserves the same health on all peers",guarded&&h.pvpm.find(cid)->health==cookieHealth&&c.player.health==cookieHealth&&h.christmas.find(cid)->guardHealth==15&&c.christmas.find(cid)->guardHealth==15&&o.christmas.find(cid)->guardHealth==15);
    const bool breached=h.pvpDamage(hid,cid,40,false,h.christmas.sleighPos,0);advance(.15f);
    logLine("[christmasnet] icing break admitted=%d expected=%.3f health host/ownerRecord/owner/observer=%.3f/%.3f/%.3f/%.3f life=%d/%d/%d vitalSeq=%d/%d/%d guardHP=%.3f/%.3f/%.3f guardTime=%.3f/%.3f/%.3f relPending=%d",
        int(breached),cookieHealth-25,h.pvpm.find(cid)->health,c.pvpm.find(cid)->health,c.player.health,o.pvpm.find(cid)->health,
        h.pvpm.find(cid)->life,c.pvpm.find(cid)->life,o.pvpm.find(cid)->life,h.pvpm.find(cid)->vitalSeq,c.pvpm.find(cid)->vitalSeq,o.pvpm.find(cid)->vitalSeq,
        h.christmas.find(cid)->guardHealth,c.christmas.find(cid)->guardHealth,o.christmas.find(cid)->guardHealth,h.christmas.find(cid)->guardLeft,c.christmas.find(cid)->guardLeft,o.christmas.find(cid)->guardLeft,h.net.reliablePendingMax());
    check("shield break passes excess damage to host and client health consistently",breached&&h.pvpm.find(cid)->health==cookieHealth-25&&c.player.health==cookieHealth-25&&o.pvpm.find(cid)->health==cookieHealth-25&&c.christmas.find(cid)->guardHealth==0);
    c.net.sendModeInput(snowRequest(4,snowLife,3));c.net.sendModeInput(snowRequest(5,snowLife-1,3));c.net.sendModeInput(snowRequest(6,snowLife,3));drain(200);
    check("duplicate old-life and cooldown inputs cannot refill broken icing",h.christmas.find(cid)->guardHealth==0&&c.christmas.find(cid)->guardHealth==0&&h.christmas.find(cid)->lastRequest==6);
    advance(4.1f);check("ability durations end while their cooldowns remain shared",h.christmas.find(cid)->rushLeft==0&&c.christmas.find(cid)->rushLeft==0&&o.christmas.find(cid)->guardLeft==0&&c.christmas.moveScale(cid)==CHRISTMAS_RUSH_SPEED&&o.christmas.find(cid)->guardCooldown>0);
    auto forged=h.christmas;forged.seq+=500;forged.players[0].score+=500;
    for(const auto& p:christmasPackets(forged))c.net.sendModeInput(p);drain(220);
    check("clients cannot publish Christmas state or forge score",h.christmas.find(forged.players[0].id)->score!=forged.players[0].score);
    const int beforeEscapeScore=h.christmas.find(cid)->score;
    // G uses the same authenticated mode input and replicated campaign state.
    const auto dogRequest=[&](int id,int request){const auto* role=h.christmas.find(id);return "MI CS "+std::to_string(h.pvpm.epoch)+" "+std::to_string(role->life)+" "+std::to_string(h.christmas.stageSerial)+" "+std::to_string(request)+" 7 0 0 1";};
    c.net.sendModeInput(dogRequest(cid,h.christmas.find(cid)->lastRequest+1));advance(.1f);
    check("a cookie cannot spend Santa's tracker dogs",h.christmas.dogCharges==2&&h.christmas.dogs.empty());
    h.pressed['G']=true;h.christmasControls(.025f);h.pressed['G']=false;advance(.15f);
    check("G launches one dog and replicates its target to both clients",h.christmas.dogCharges==1&&c.christmas.dogCharges==1&&o.christmas.dogCharges==1&&h.christmas.dogs.size()==1&&c.christmas.dogs.size()==1&&o.christmas.dogs.size()==1&&h.christmas.dogs[0].target==c.christmas.dogs[0].target);
    h.christmasRequest(hid,dogRequest(hid,h.christmas.find(hid)->lastRequest));
    check("replayed dog input cannot create a second tracker",h.christmas.dogCharges==1&&h.christmas.dogs.size()==1);
    h.pressed['G']=true;h.christmasControls(.025f);h.pressed['G']=false;advance(.15f);
    check("second G uses the final dog on all peers",h.christmas.dogCharges==0&&c.christmas.dogCharges==0&&o.christmas.dogCharges==0&&h.christmas.dogs.size()==2);
    advance(5.1f);
    check("both tracking reveals expire on host owner and observer",h.christmas.dogs.empty()&&c.christmas.dogs.empty()&&o.christmas.dogs.empty()&&!h.christmas.dogReveals(cid)&&h.christmas.dogCharges==0);
    c.player.pos=christmasStretchZ({0,0,420});c.player.vel={};c.netPushLocal();
    // Owner movement is sent at 20 Hz. Keep advancing gameplay after the
    // pose arrives: a transport-only dt=0 drain cannot award an escape.
    for(int i=0;i<40&&(!h.christmas.find(cid)->arrived||!c.christmas.find(cid)->arrived||!o.christmas.find(cid)->arrived);++i)advance(.05f);
    logLine("[christmasnet] arrival buildings=%d/%d positions=%.2f/%.2f arrived=%d/%d/%d score=%d/%d expected=%d",int(c.christmasStructures.ready),int(o.christmasStructures.ready),c.player.pos.z,h.christmas.find(cid)->pos.z,int(h.christmas.find(cid)->arrived),int(c.christmas.find(cid)->arrived),int(o.christmas.find(cid)->arrived),h.christmas.find(cid)->score,c.christmas.find(cid)->score,beforeEscapeScore+100);
    check("remote house arrival rewards once and stays playable on all peers",h.christmas.find(cid)->arrived&&c.christmas.find(cid)->arrived&&o.christmas.find(cid)->arrived&&h.christmas.alive(cid)&&c.state==ST_PLAY&&h.christmas.find(cid)->escapes==0&&h.christmas.find(cid)->score==beforeEscapeScore+100&&c.christmas.find(cid)->score==beforeEscapeScore+100);
    check("arrived cookies remain safe inside the house during Hunt",!h.pvpDamage(hid,cid,500,false,h.christmas.sleighPos,0));
    const int savedScore=h.christmas.find(cid)->score;const auto oldPackets=christmasPackets(h.christmas);
    for(const auto& p:oldPackets)h.net.sendPvp(p,true);drain(180);
    check("repeated final-house snapshots cannot duplicate arrival points",c.christmas.find(cid)->score==savedScore&&c.christmas.find(cid)->arrivalSerial==1);
    const int preservedLife=h.christmas.find(cid)->life;const float preservedHealth=h.pvpm.find(cid)->health;
    // Shorten only the fixture's clock; the production tick owns transition,
    // teleport, inventory, life, health and all resulting network messages.
    h.christmas.phaseLeft=.025f;advance(.05f);
    for(int i=0;i<20&&(c.christmas.stage!=CHRISTMAS_SIEGE||o.christmas.stage!=CHRISTMAS_SIEGE);i++)advance(.05f);
    check("Hunt timeout synchronizes protected siege and grounds Santa on all peers",h.christmas.stage==CHRISTMAS_SIEGE&&c.christmas.stage==CHRISTMAS_SIEGE&&o.christmas.stage==CHRISTMAS_SIEGE&&h.christmas.prepLeft>7&&h.christmas.phaseLeft==180&&h.player.pos.y<2&&c.pvpm.find(hid)->health==1000&&o.pvpm.find(hid)->health==1000);
    check("house teleport preserves damaged living health and life on host owner observer",h.christmas.find(cid)->life==preservedLife&&c.pvpAppliedLife==preservedLife&&h.pvpm.find(cid)->health==preservedHealth&&c.player.health==preservedHealth&&o.pvpm.find(cid)->health==preservedHealth&&christmasHouseContains(c.player.pos)&&c.christmas.find(cid)->teleportSerial==1&&o.christmas.find(cid)->teleportSerial==1);
    // A stage CX arrives before its collision baseline and the owner's first
    // movement acknowledgement. Let the real clients publish their assigned
    // house poses before scripted placements move them farther than a stride.
    // Otherwise the fixture impersonates a stale pre-teleport movement packet.
    for(int i=0;i<40&&(!c.christmasStructures.ready||!o.christmasStructures.ready||h.christmasRt.teleportPending[cid]||h.christmasRt.teleportPending[oid]);++i)advance(.05f);
    const auto* acknowledgedCookie=h.net.findById(cid);
    logLine("[christmasnet] siege baseline ready=%d/%d pending=%d/%d cookieOwner=(%.2f,%.2f,%.2f) host=(%.2f,%.2f,%.2f) moveSeq=%u captured=%u",
        int(c.christmasStructures.ready),int(o.christmasStructures.ready),int(h.christmasRt.teleportPending[cid]),int(h.christmasRt.teleportPending[oid]),
        c.player.pos.x,c.player.pos.y,c.player.pos.z,h.christmas.find(cid)->pos.x,h.christmas.find(cid)->pos.y,h.christmas.find(cid)->pos.z,
        acknowledgedCookie?acknowledgedCookie->moveSeq:0,h.christmasRt.teleportMoveSeq[cid]);
    check("stage collision and new owner poses are acknowledged before pickup fixtures",c.christmasStructures.ready&&o.christmasStructures.ready&&!h.christmasRt.teleportPending[cid]&&!h.christmasRt.teleportPending[oid]&&acknowledgedCookie&&acknowledgedCookie->ownerLife==preservedLife);
    int gunRequestId=100;
    const auto gunRequest=[&](int kind,int index,const Vec3& aim=Vec3(0,0,-1),int stageOverride=-1){std::ostringstream out;out<<"MI CG "<<h.pvpm.epoch<<' '<<preservedLife<<' '<<(stageOverride<0?h.christmas.stageSerial:stageOverride)<<' '<<gunRequestId++<<' '<<kind<<' '<<index<<' '<<aim.x<<' '<<aim.y<<' '<<aim.z;return out.str();};
    c.player.pos=christmasGunPickups()[0].pos;c.player.vel={};c.netPushLocal();advance(.25f);
    for(int i=0;i<20&&length(h.christmas.find(cid)->pos-christmasGunPickups()[0].pos)>2.8f;++i)advance(.05f);
    logLine("[christmasnet] pickup location owner=(%.2f,%.2f,%.2f) host=(%.2f,%.2f,%.2f) distance=%.3f los=%d ready=%d pending=%d serial=%d",
        c.player.pos.x,c.player.pos.y,c.player.pos.z,h.christmas.find(cid)->pos.x,h.christmas.find(cid)->pos.y,h.christmas.find(cid)->pos.z,
        length(h.christmas.find(cid)->pos-christmasGunPickups()[0].pos),int(h.lineOfSight(h.christmas.find(cid)->pos+Vec3(0,1.3f,0),christmasGunPickups()[0].pos+Vec3(0,.8f,0))),int(c.christmasStructures.ready),int(h.christmasRt.teleportPending[cid]),h.christmas.find(cid)->lastRequest);
    const auto pickupRequest=gunRequest(2,0);c.net.sendModeInput(pickupRequest);advance(.15f);
    logLine("[christmasnet] pickup inventory gun=%d/%d/%d owned=%d/%d/%d mag=%d/%d/%d reserve=%d loot=%d serial=%d",
        h.christmas.find(cid)->cookieGun,c.christmas.find(cid)->cookieGun,o.christmas.find(cid)->cookieGun,h.christmas.find(cid)->cookieOwned,c.christmas.find(cid)->cookieOwned,o.christmas.find(cid)->cookieOwned,
        h.christmas.find(cid)->cookieMag[0],c.christmas.find(cid)->cookieMag[0],o.christmas.find(cid)->cookieMag[0],h.christmas.find(cid)->cookieReserve[0],h.christmas.find(cid)->lootMask,h.christmas.find(cid)->lastRequest);
    check("authenticated house pickup stocks the issued blaster on all three peers",h.christmas.find(cid)->cookieGun==1&&h.christmas.find(cid)->cookieOwned==1&&h.christmas.find(cid)->cookieMag[0]==10&&h.christmas.find(cid)->cookieReserve[0]==60&&c.christmas.find(cid)->cookieMag[0]==10&&o.christmas.find(cid)->cookieOwned==1);
    c.net.sendModeInput(pickupRequest);c.net.sendModeInput(gunRequest(2,0));c.net.sendModeInput(gunRequest(0,0));advance(.15f);
    check("duplicate pickups cannot grant ammunition and preparation cannot discharge guns",h.christmas.find(cid)->cookieReserve[0]==60&&h.christmas.find(cid)->cookieMag[0]==10&&h.christmas.santaHealth==1000);
    advance(h.christmas.prepLeft+.1f);
    check("the full siege combat clock begins after network preparation",h.christmas.fighting()&&c.christmas.fighting()&&o.christmas.fighting()&&h.christmas.phaseLeft>179.7f);
    c.player.pos={0,0,522};c.player.vel={};c.netPushLocal();h.player.pos=christmasSantaGroundSpawn();h.player.vel={};h.netPushLocal();advance(.25f);
    for(auto& p:h.pvpm.pl)p.protectUntil=0;h.spawnShield=c.spawnShield=o.spawnShield=0;
    const Vec3 cookieOrigin=h.christmas.find(cid)->pos+Vec3(0,1.4f,0),santaTarget=h.christmas.find(hid)->pos+Vec3(0,1.1f,0);
    const auto firstCookieShot=gunRequest(0,0,normalize(santaTarget-cookieOrigin));c.net.sendModeInput(firstCookieShot);advance(.15f);
    logLine("[christmasnet] siege shot health=%.1f/%.1f/%.1f state=%.1f mag=%d hit=%d cookie=(%.2f,%.2f,%.2f) Santa=(%.2f,%.2f,%.2f)",h.player.health,c.pvpm.find(hid)->health,o.pvpm.find(hid)->health,h.christmas.santaHealth,h.christmas.find(cid)->cookieMag[0],h.christmas.find(cid)->gunHit,cookieOrigin.x,cookieOrigin.y,cookieOrigin.z,santaTarget.x,santaTarget.y,santaTarget.z);
    check("a real remote cookie blaster hit deals exactly sixty Santa health everywhere",h.player.health==940&&c.pvpm.find(hid)->health==940&&o.pvpm.find(hid)->health==940&&h.christmas.santaHealth==940&&c.christmas.santaHealth==940&&h.christmas.find(cid)->cookieMag[0]==9&&c.christmas.find(cid)->cookieMag[0]==9);
    c.net.sendModeInput(firstCookieShot);advance(.4f);
    check("reliable replay cannot duplicate a cookie bullet after its cooldown",h.player.health==940&&h.christmas.find(cid)->cookieMag[0]==9);
    const int siegeSerial=h.christmas.stageSerial;const Vec3 kingdomStart=c.player.pos;
    h.christmas.phaseLeft=.025f;advance(.05f);
    for(int i=0;i<20&&(c.christmas.stage!=CHRISTMAS_KINGDOM||o.christmas.stage!=CHRISTMAS_KINGDOM);i++)advance(.05f);
    check("kingdom opens on every peer without healing or respawning living players",h.christmas.stage==CHRISTMAS_KINGDOM&&c.christmas.stage==CHRISTMAS_KINGDOM&&o.christmas.stage==CHRISTMAS_KINGDOM&&h.player.health==940&&c.player.health==preservedHealth&&h.christmas.find(cid)->life==preservedLife&&length(c.player.pos-kingdomStart)<1&&h.christmas.find(cid)->teleportSerial==1);
    check("kingdom removes cookie guns and restricts grounded Santa to his basic pistol",h.christmas.find(cid)->cookieOwned==0&&c.christmas.find(cid)->cookieOwned==0&&o.christmas.find(cid)->cookieOwned==0&&h.christmas.find(cid)->snowballs==8&&h.christmasWeaponAllowed(hid,W_DEAGLE)&&!h.christmasWeaponAllowed(hid,W_AK)&&!h.christmasWeaponAllowed(hid,W_RPG));
    c.net.sendModeInput(gunRequest(0,0,{0,0,1},siegeSerial));c.net.sendModeInput(gunRequest(2,0));advance(.15f);
    check("old-stage firing and kingdom pickup requests cannot restore cookie firearms",h.player.health==940&&h.christmas.find(cid)->cookieOwned==0&&h.christmas.marshmallows.empty());
    for(int i=0;i<40&&(!c.christmasStructures.ready||!o.christmasStructures.ready);++i)advance(.05f);
    check("kingdom geometry baseline is applied before the lake movement fixture",c.christmasStructures.ready&&o.christmasStructures.ready);
    c.player.pos={0,0,960};c.player.vel={};c.netPushLocal();advance(.3f);
    for(int i=0;i<20&&!o.christmas.escaped(cid);i++)advance(.05f);
    check("Honey Lake marks the arriving remote cookie escaped while teammates continue",h.christmas.escaped(cid)&&c.christmas.escaped(cid)&&o.christmas.escaped(cid)&&h.christmas.fighting()&&h.christmas.find(cid)->escapes==1&&h.christmas.find(cid)->score==savedScore+100);
    check("escaped clients remain immune to Santa damage during the kingdom chase",!h.pvpDamage(hid,cid,30,false,h.player.pos,W_DEAGLE));
    h.christmas.phaseLeft=.025f;advance(.05f);
    check("kingdom timeout shares cookie victory and permanent unresolved elimination",h.christmas.phase==CHRISTMAS_INTERMISSION&&c.christmas.phase==CHRISTMAS_INTERMISSION&&o.christmas.phase==CHRISTMAS_INTERMISSION&&h.christmas.roundWinner==0&&c.christmas.roundWinner==0&&o.christmas.roundWinner==0&&h.christmas.find(oid)->status==CHRISTMAS_ELIMINATED&&o.christmas.find(oid)->status==CHRISTMAS_ELIMINATED);
    const int completedCampaign=h.christmas.turn,scoreAfterCampaign=h.christmas.find(cid)->score;
    advance(1);check("network result presentation freezes the completed stage before rotation",h.christmas.turn==completedCampaign&&h.christmas.phase==CHRISTMAS_INTERMISSION&&h.christmas.phaseLeft>4.8f);
    c.net.leave();clientLeft=true;drain(1000);
    check("a disconnected cookie is removed without resetting the active rotation",h.christmas.find(cid)&&!h.christmas.find(cid)->connected&&h.christmas.santaId==hid&&h.christmas.find(cid)->score==scoreAfterCampaign);
    const auto* departed=h.net.findById(cid);const auto departedBody=std::find_if(h.pvpm.pl.begin(),h.pvpm.pl.end(),[&](const PvpPlayer& p){return p.id==cid;});
    check("departed network players leave no live collision target",departedBody!=h.pvpm.pl.end()&&!departedBody->alive&&!departedBody->present&&!departedBody->connected&&!h.pvpm.find(cid)&&(!departed||!departed->alive));
    check("network disconnect cannot accumulate duplicate player records",std::count_if(h.pvpm.pl.begin(),h.pvpm.pl.end(),[&](const PvpPlayer& p){return p.id==cid;})==1);
    h.christmas.endTurn();h.christmasRt.send=0;advance(6.1f);
    check("rotation skips disconnected slots and assigns Santa to the late player",h.christmas.santaId==oid&&o.christmas.santaId==oid&&o.player.pos.y>=24&&o.pvpm.find(oid)->team==1);
    advance(8.1f);prepareBodies(hid);const float hp=h.player.health;const bool remoteShot=shoot(o,hid);
    check("a late remote Santa can damage the host with an actual weapon shot",remoteShot&&h.player.health<hp&&o.pvpm.find(hid)->health==h.player.health);
    const auto* remoteSanta=h.christmas.find(oid);const auto* hostCookie=h.christmas.find(hid);
    armory::WeaponConfig baseWeapon;baseWeapon.weapon=W_M4;
    const std::string hpReport="HP "+std::to_string(oid)+" "+std::to_string(hid)+" 1.0 0 "+std::to_string(h.pvpm.epoch)+" "+std::to_string(remoteSanta->life)+" "+std::to_string(hostCookie->life)+" 0 0 "+netArmoryEncode(baseWeapon);
    const float safeHealth=h.player.health;const int checkedBefore=h.net.lagCompChecked;
    for(const auto* suffix:{" 0"," nan 0"," 0 inf"," 4 0"," 0 2"," 0 0 extra"," 0 0 0"})o.net.sendModeInput(hpReport+suffix);
    drain(250);
    check("malformed partial nonfinite and out-of-range aim packets are rejected",h.player.health==safeHealth&&h.net.lagCompChecked==checkedBefore);
    const int rejectedBefore=h.net.lagCompRejected;o.net.sendModeInput(hpReport+" 0 0");drain(180);
    check("valid but wrong-facing shot aim still fails lag compensation",h.player.health==safeHealth&&h.net.lagCompRejected==rejectedBefore+1);
    SOCKET intruder=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(intruder!=INVALID_SOCKET){sockaddr_in address{};address.sin_family=AF_INET;address.sin_port=htons(port);address.sin_addr.s_addr=inet_addr("127.0.0.1");const auto forgedAim=hpReport+" 3.141593 -1.0";sendto(intruder,forgedAim.c_str(),int(forgedAim.size()),0,reinterpret_cast<const sockaddr*>(&address),sizeof(address));closesocket(intruder);drain(180);}
    check("an unauthenticated socket cannot spoof Santa shot aim",intruder!=INVALID_SOCKET&&h.player.health==safeHealth&&h.net.lagCompRejected==rejectedBefore+1);
    h.christmas.santaFreeze=.8f;h.christmasRt.send=0;drain(150);const int frozenChecked=h.net.lagCompChecked;
    o.net.sendModeInput(hpReport);drain(180);
    check("an authenticated valid remote gun hit cannot bypass the snow freeze",h.player.health==safeHealth&&h.net.lagCompChecked==frozenChecked+1&&h.net.lagCompRejected==rejectedBefore+1&&!o.christmasCanFire());
    o.curWeapon=W_RPG;o.netPushLocal();drain(150);const auto rocketsBefore=h.grenadesList.size();
    Grenade frozenRocket;frozenRocket.type=GT_FRAG;frozenRocket.rocket=frozenRocket.impact=true;frozenRocket.sourceWeapon=W_RPG;frozenRocket.pos=o.cameraPos();frozenRocket.vel={0,0,rpg::config().launchSpeed};frozenRocket.radius=rpg::config().radius;frozenRocket.dmg=rpg::config().enemyDamage;
    o.throwSubmit(frozenRocket);drain(180);
    check("an authenticated remote launcher request is rejected during the freeze",h.throwRequests[oid]==frozenRocket.requestId&&h.grenadesList.size()==rocketsBefore);
    o.curWeapon=W_M4;o.netPushLocal();h.christmas.santaFreeze=0;h.christmasRt.send=0;drain(150);
    o.net.sendModeInput(hpReport);drain(180);
    check("legacy hit reports still use the published authoritative aim",h.player.health==safeHealth-1&&o.pvpm.find(hid)->health==h.player.health);
    h.christmas.phaseLeft=.025f;advance(.05f);
    advance(h.christmas.prepLeft+.1f);
    for(int i=0;i<40&&(!o.christmasStructures.ready||h.christmasRt.teleportPending[oid]);++i)advance(.05f);
    auto groundBodies=[&](Vec3 cookie,Vec3 attacker){
        h.player.pos=cookie;h.player.vel={};o.player.pos=attacker;o.player.vel={};
        h.netPushLocal();o.netPushLocal();advance(.3f);
        for(auto& p:h.pvpm.pl)p.protectUntil=0;h.spawnShield=o.spawnShield=0;
    };
    auto groundReport=[&](int weapon){
        const auto* s=h.christmas.find(oid);const auto* t=h.christmas.find(hid);
        const Vec3 d=normalize(t->pos-s->pos);armory::WeaponConfig config;config.weapon=weapon;
        std::ostringstream out;out<<"HP "<<oid<<' '<<hid<<" 1 0 "<<h.pvpm.epoch<<' '<<s->life<<' '<<t->life<<" 0 "<<weapon<<' '<<netArmoryEncode(config)<<' '<<std::atan2(-d.x,-d.z)<<" 0";
        return out.str();
    };
    o.curWeapon=W_M4;groundBodies({0,0,546},{16,0,546});
    const float coveredHealth=h.player.health;const int coveredChecked=h.net.lagCompChecked;
    o.net.sendModeInput(groundReport(0));drain(200);
    check("authenticated ground Santa hit reports cannot cross an intact house wall",h.player.health==coveredHealth&&h.net.lagCompChecked==coveredChecked+1&&!h.lineOfSight(h.christmas.find(oid)->pos+Vec3(0,1.6f,0),h.player.pos+Vec3(0,1,0)));
    groundBodies({0,0,522},{0,0,532});
    const float beforeGround=h.player.health;const auto repeatedGround=groundReport(0);
    logLine("[christmasnet] ground fixture source=(%.3f,%.3f,%.3f) target=(%.3f,%.3f,%.3f) phase=%d prep=%.3f freeze=%.3f fighting=%d los=%d packet=%s",h.christmas.find(oid)->pos.x,h.christmas.find(oid)->pos.y,h.christmas.find(oid)->pos.z,h.christmas.find(hid)->pos.x,h.christmas.find(hid)->pos.y,h.christmas.find(hid)->pos.z,h.christmas.phase,h.christmas.prepLeft,h.christmas.santaFreeze,int(h.christmas.fighting()),int(h.lineOfSight(h.christmas.find(oid)->pos+Vec3(0,1.6f,0),h.player.pos+Vec3(0,1,0))),repeatedGround.c_str());
    const int groundChecked=h.net.lagCompChecked,groundRejected=h.net.lagCompRejected;
    o.net.sendModeInput(repeatedGround);drain(180);const float oneHit=h.player.health;
    o.net.sendModeInput(repeatedGround);o.net.sendModeInput(repeatedGround);drain(180);
    logLine("[christmasnet] ground first/spam hp=%.3f/%.3f/%.3f peer=%.3f checked=%d rejected=%d ready=%.3f clock=%.3f",beforeGround,oneHit,h.player.health,o.pvpm.find(hid)->health,h.net.lagCompChecked-groundChecked,h.net.lagCompRejected-groundRejected,h.christmasRt.remoteShotReady[oid],h.christmas.clock);
    check("ground Santa's accepted shot deals Siege damage and rapid reports cannot duplicate it",std::fabs(oneHit-(beforeGround-CHRISTMAS_SIEGE_RIFLE_DAMAGE))<.001f&&h.player.health==oneHit&&std::fabs(o.pvpm.find(hid)->health-oneHit)<.001f);
    advance(.26f);o.net.sendModeInput(groundReport(0));drain(180);
    logLine("[christmasnet] ground next hp=%.3f peer=%.3f checked=%d rejected=%d ready=%.3f clock=%.3f",h.player.health,o.pvpm.find(hid)->health,h.net.lagCompChecked-groundChecked,h.net.lagCompRejected-groundRejected,h.christmasRt.remoteShotReady[oid],h.christmas.clock);
    check("a subsequent ground Santa hit works after its real cooldown",std::fabs(h.player.health-(oneHit-CHRISTMAS_SIEGE_RIFLE_DAMAGE))<.001f&&std::fabs(o.pvpm.find(hid)->health-h.player.health)<.001f);
    h.christmas.endTurn();h.christmasRt.send=0;advance(6.1f);
    check("completed role rotation starts another fair cycle on both peers",h.christmas.phase==CHRISTMAS_PREPARATION&&o.christmas.phase==CHRISTMAS_PREPARATION&&h.christmas.cycle==2&&o.christmas.cycle==2&&h.christmas.santaId==hid&&o.christmas.santaId==hid&&!h.pvpm.over&&!o.pvpm.over);
    const int oldEpoch=h.pvpm.epoch;h.pvpStart(PVP_CHRISTMAS);drain(1000);
    for(const auto& p:oldPackets)h.net.sendPvp(p,true);drain(200);
    check("a rematch uses a fresh epoch and rejects old Christmas rewards",h.pvpm.epoch>oldEpoch&&o.christmas.epoch==h.pvpm.epoch&&o.christmas.turn==1&&o.christmas.find(oid)->score==0);

    // Real transport recovery retains the endpoint's existing campaign body.
    // Inspect the interval between authenticated HELLO and RCA: Net marks it
    // disconnected there, but that reservation is not a campaign departure.
    struct Recovery {bool started=false,reserved=false,stable=true,damaged=false,ready=false;};
    auto reconnect=[&](Game& remote,int id,bool damageDuringGrace){
        Recovery result;const auto before=*h.christmas.find(id);const int turn=h.christmas.turn,santaId=h.christmas.santaId;
        result.started=remote.net.reconnectTransport();const DWORD deadline=GetTickCount()+6500;
        while(result.started&&(int)(deadline-GetTickCount())>0){
            h.frameTime=0;h.update(0);
            const auto* peer=h.net.findById(id);const auto* role=h.christmas.find(id);
            if(peer&&peer->disconnected){
                result.reserved=true;
                result.stable&=role&&role->connected&&role->status==CHRISTMAS_ALIVE&&role->life==before.life&&role->admission==before.admission&&role->score==before.score&&h.christmas.turn==turn&&h.christmas.santaId==santaId&&h.christmas.phase==CHRISTMAS_ACTIVE;
                if(damageDuringGrace&&!result.damaged)result.damaged=h.pvpDamage(hid,id,22,false,h.player.pos,0);
            }
            if(!clientLeft){c.frameTime=0;c.update(0);}if(lateJoined){o.frameTime=0;o.update(0);}Sleep(2);
            peer=h.net.findById(id);
            if(result.reserved&&remote.net.status()==NET_READY&&peer&&!peer->disconnected){result.ready=true;break;}
        }
        drain(350);
        logLine("[christmasnet] recovery id=%d started=%d reserved=%d stable=%d damaged=%d ready=%d turn=%d/%d life=%d/%d ownerState=%d ownerHP=%.1f",id,int(result.started),int(result.reserved),int(result.stable),int(result.damaged),int(result.ready),turn,h.christmas.turn,before.life,h.christmas.find(id)?h.christmas.find(id)->life:-1,int(remote.state),remote.player.health);
        return result;
    };
    if(h.christmas.santaId!=hid){h.christmas.endTurn();h.christmasRt.send=0;advance(6.1f);}
    if(h.christmas.phase==CHRISTMAS_PREPARATION)advance(8.1f);
    h.christmas.phaseLeft=.025f;advance(.05f);advance(h.christmas.prepLeft+.1f);
    for(int i=0;i<60&&(!o.christmasStructures.ready||h.christmasRt.teleportPending[oid]);++i)advance(.05f);
    o.player.pos=christmasGunPickups()[0].pos;o.player.vel={};o.netPushLocal();advance(.3f);
    const auto* recoveringCookie=h.christmas.find(oid);
    o.net.sendModeInput("MI CG "+std::to_string(h.pvpm.epoch)+" "+std::to_string(recoveringCookie->life)+" "+std::to_string(h.christmas.stageSerial)+" "+std::to_string(recoveringCookie->lastRequest+1)+" 2 0 0 0 -1");advance(.15f);
    o.player.pos={0,0,522};o.player.vel={};o.netPushLocal();h.player.pos=christmasSantaGroundSpawn();h.player.vel={};h.netPushLocal();advance(.3f);
    for(auto& p:h.pvpm.pl)p.protectUntil=0;h.spawnShield=o.spawnShield=0;
    const bool initialDamage=h.pvpDamage(hid,oid,22,false,h.player.pos,0);drain(180);
    const auto cookieBeforeRecovery=*h.christmas.find(oid);
    check("recovery fixture has a damaged live Siege cookie with finite firearm inventory",h.christmas.santaId==hid&&h.christmas.stage==CHRISTMAS_SIEGE&&initialDamage&&std::fabs(o.player.health-(100-CHRISTMAS_SIEGE_RIFLE_DAMAGE))<.001f&&cookieBeforeRecovery.cookieOwned==1&&cookieBeforeRecovery.cookieMag[0]==10&&cookieBeforeRecovery.cookieReserve[0]==60);
    const Recovery cookieRecovery=reconnect(o,oid,true);
    const auto* cookieRecovered=h.christmas.find(oid);
    check("real socket recovery preserves a live cookie's campaign reservation",cookieRecovery.started&&cookieRecovery.reserved&&cookieRecovery.stable&&cookieRecovery.ready);
    check("a reserved recovering cookie remains vulnerable to authoritative damage",cookieRecovery.damaged&&std::fabs(h.pvpm.find(oid)->health-(100-2*CHRISTMAS_SIEGE_RIFLE_DAMAGE))<.001f&&std::fabs(o.player.health-(100-2*CHRISTMAS_SIEGE_RIFLE_DAMAGE))<.001f);
    check("Siege recovery restores the same life score and ammunition without a respawn",cookieRecovered&&cookieRecovered->life==cookieBeforeRecovery.life&&cookieRecovered->admission==cookieBeforeRecovery.admission&&cookieRecovered->score==cookieBeforeRecovery.score&&o.pvpAppliedLife==cookieBeforeRecovery.life&&o.state==ST_PLAY&&cookieRecovered->cookieOwned==cookieBeforeRecovery.cookieOwned&&cookieRecovered->cookieMag[0]==cookieBeforeRecovery.cookieMag[0]&&cookieRecovered->cookieReserve[0]==cookieBeforeRecovery.cookieReserve[0]&&o.christmas.find(oid)->cookieMag[0]==cookieBeforeRecovery.cookieMag[0]);
    h.christmas.endTurn(0);h.christmasRt.send=0;advance(6.1f);advance(8.1f);
    const int santaTurn=h.christmas.turn;const auto santaBeforeRecovery=*h.christmas.find(oid);const float santaHealth=h.pvpm.find(oid)->health;
    check("recovery fixture rotates the remote human into active Santa",h.christmas.santaId==oid&&o.christmas.santaId==oid&&h.christmas.fighting());
    const Recovery santaRecovery=reconnect(o,oid,false);
    check("remote Santa recovery does not end or restart the current turn",santaRecovery.started&&santaRecovery.reserved&&santaRecovery.stable&&santaRecovery.ready&&h.christmas.turn==santaTurn&&h.christmas.santaId==oid&&h.christmas.roundWinner==-1&&h.christmas.fighting()&&o.state==ST_PLAY);
    check("remote Santa keeps the same admission life health and score after reconnect",h.christmas.find(oid)->admission==santaBeforeRecovery.admission&&h.christmas.find(oid)->life==santaBeforeRecovery.life&&h.christmas.find(oid)->score==santaBeforeRecovery.score&&o.pvpAppliedLife==santaBeforeRecovery.life&&std::fabs(o.player.health-santaHealth)<.001f);
    o.net.leave();lateJoined=false;drain(450);
    check("an actual Santa BYE commits departure and pauses the remaining host",!h.net.findById(oid)&&!h.christmas.find(oid)->connected&&h.christmas.phase==CHRISTMAS_INTERMISSION&&h.christmas.roundWinner==0&&h.christmas.turn==santaTurn&&h.christmas.paused&&h.christmas.connectedCount()==1);
    o.pvpStop();o.net.beginJoin(port,"127.0.0.1","CHRISTMAS_SIEGE_COOKIE");lateJoined=true;drain(1100);
    h.matchApplied.christmasStageSelection=CHRISTMAS_SIEGE;
    const bool rematch=h.pvpLaunchRematch(map->id,PVP_CHRISTMAS,{});drain(800);
    const int siegeBot=h.msAddBot(matchset::PICK_RANDOM,matchset::SKILL_NORMAL);drain(300);
    check("the host's standalone Siege and added bot synchronize to the remote peer",rematch&&o.net.status()==NET_READY&&
        o.christmas.stageSelection==CHRISTMAS_SIEGE&&o.christmas.stage==CHRISTMAS_SIEGE&&o.christmas.cookieGoal()==4&&
        o.christmas.santaGoal()==10&&o.christmas.find(siegeBot)&&o.christmas.find(siegeBot)->bot&&o.christmas.alive(siegeBot));
    if(rematch&&siegeBot>0){
        advance(h.christmas.prepLeft+.1f);
        const int selectedSanta=h.christmas.santaId;
        bool scored=selectedSanta>0;
        for(int i=0;i<h.christmas.cookieGoal()&&scored;++i){
            auto* body=h.pvpm.find(selectedSanta);
            if(!body){scored=false;break;}
            body->health=CHRISTMAS_COOKIE_DAMAGE;body->protectUntil=0;
            const auto* shooter=h.christmas.find(siegeBot);
            scored=shooter&&h.pvpDamage(siegeBot,selectedSanta,CHRISTMAS_COOKIE_DAMAGE,false,shooter->pos,CHRISTMAS_COOKIE_WEAPON);
            if(!h.christmas.fighting())break;
            advance(CHRISTMAS_RESPAWN_SECONDS+.1f);
        }
        drain(450);
        check("reaching the Cookie kill target ends the standalone match for both peers",scored&&h.pvpm.over&&o.pvpm.over&&
            o.christmas.roundWinner==0&&o.christmas.siegeCookieKills==o.christmas.cookieGoal()&&o.christmas.siegeSantaKills==0);
    }
    cleanup();logLine("[christmasnet] ---- %d pass, %d fail ----",pass,fail);return fail;
}
