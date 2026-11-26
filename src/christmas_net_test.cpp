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
        g->hostilesEnabled=false;g->demo=false;g->pvpBotCount=0;g->botRoster.clear();g->botRosterCustom=false;g->clearGameplayInput();g->curWeapon=0;
        // Lazy model/viewmodel setup must happen before socket leases begin.
        g->frameTime=0;g->update(0);
    }
    constexpr int port=25996;
    if(!h.net.host(port,false,map->id,"CHRISTMAS_HOST")){check("bind real UDP Christmas host",false);cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1","CHRISTMAS_RED");
    DWORD until=GetTickCount()+1100;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("matching builds connect over actual localhost UDP",NET_PROTO==51&&c.net.status()==NET_READY&&h.net.peerCount()==2);
    if(c.net.status()!=NET_READY){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId();int oid=-1;bool lateJoined=false,clientLeft=false;
    h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_CHRISTMAS,1,0,false,h.matchApplied);
    until=GetTickCount()+250;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("LAN lobby carries the Christmas mode and snowy map",c.net.sessionFresh&&c.net.sessionPvp==PVP_CHRISTMAS&&c.net.sessionMode==MODE_DEATHMATCH&&c.net.netMap()==map->id);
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
        shooter.curWeapon=0;auto& w=shooter.weapons[0];reloadCancel(w);w.mag=30;w.reloading=false;w.switchTimer=w.cooldown=0;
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
    check("cookie damage requests cannot hurt the Santa body",!h.pvpDamage(victim,santa,500,false,victimGame.player.pos,0)&&h.pvpm.find(santa)->health==100);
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
    const auto snowRequest=[&](int request,int life,int kind=0){return "MI CS "+std::to_string(h.pvpm.epoch)+" "+std::to_string(life)+" "+std::to_string(request)+" "+std::to_string(kind)+" 0 1 0";};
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
    c.net.sendModeInput(snowRequest(3,snowLife,2));c.net.sendModeInput(snowRequest(4,snowLife,3));drain(250);
    check("remote Q and E abilities replicate to host owner and observer",h.christmas.find(cid)->rushLeft>0&&c.christmas.find(cid)->rushLeft>0&&o.christmas.find(cid)->rushLeft>0&&h.christmas.find(cid)->guardHealth==45&&c.christmas.find(cid)->guardHealth==45&&o.christmas.find(cid)->guardHealth==45);
    const float cookieHealth=h.pvpm.find(cid)->health;
    const bool guarded=h.pvpDamage(hid,cid,30,false,h.christmas.sleighPos,0);drain(200);
    check("host shield absorption preserves the same health on all peers",guarded&&h.pvpm.find(cid)->health==cookieHealth&&c.player.health==cookieHealth&&h.christmas.find(cid)->guardHealth==15&&c.christmas.find(cid)->guardHealth==15&&o.christmas.find(cid)->guardHealth==15);
    const bool breached=h.pvpDamage(hid,cid,40,false,h.christmas.sleighPos,0);drain(200);
    logLine("[christmasnet] icing break admitted=%d expected=%.3f health host/ownerRecord/owner/observer=%.3f/%.3f/%.3f/%.3f life=%d/%d/%d vitalSeq=%d/%d/%d guardHP=%.3f/%.3f/%.3f guardTime=%.3f/%.3f/%.3f relPending=%d",
        int(breached),cookieHealth-25,h.pvpm.find(cid)->health,c.pvpm.find(cid)->health,c.player.health,o.pvpm.find(cid)->health,
        h.pvpm.find(cid)->life,c.pvpm.find(cid)->life,o.pvpm.find(cid)->life,h.pvpm.find(cid)->vitalSeq,c.pvpm.find(cid)->vitalSeq,o.pvpm.find(cid)->vitalSeq,
        h.christmas.find(cid)->guardHealth,c.christmas.find(cid)->guardHealth,o.christmas.find(cid)->guardHealth,h.christmas.find(cid)->guardLeft,c.christmas.find(cid)->guardLeft,o.christmas.find(cid)->guardLeft,h.net.reliablePendingMax());
    check("shield break passes excess damage to host and client health consistently",breached&&h.pvpm.find(cid)->health==cookieHealth-25&&c.player.health==cookieHealth-25&&o.pvpm.find(cid)->health==cookieHealth-25&&c.christmas.find(cid)->guardHealth==0);
    c.net.sendModeInput(snowRequest(4,snowLife,3));c.net.sendModeInput(snowRequest(5,snowLife-1,3));c.net.sendModeInput(snowRequest(6,snowLife,3));drain(200);
    check("duplicate old-life and cooldown inputs cannot refill broken icing",h.christmas.find(cid)->guardHealth==0&&c.christmas.find(cid)->guardHealth==0&&h.christmas.find(cid)->lastRequest==4);
    advance(4.1f);check("ability durations end while their cooldowns remain shared",h.christmas.find(cid)->rushLeft==0&&c.christmas.find(cid)->rushLeft==0&&o.christmas.find(cid)->guardLeft==0&&c.christmas.find(cid)->rushCooldown>0&&o.christmas.find(cid)->guardCooldown>0);
    auto forged=h.christmas;forged.seq+=500;forged.players[0].score+=500;
    for(const auto& p:christmasPackets(forged))c.net.sendModeInput(p);drain(220);
    check("clients cannot publish Christmas state or forge score",h.christmas.find(forged.players[0].id)->score!=forged.players[0].score);
    const int beforeEscapeScore=h.christmas.find(cid)->score;
    c.player.pos=christmasStretchZ({0,0,420});c.player.vel={};c.netPushLocal();
    // Owner movement is sent at 20 Hz. Keep advancing gameplay after the
    // pose arrives: a transport-only dt=0 drain cannot award an escape.
    for(int i=0;i<40&&(!h.christmas.escaped(cid)||!c.christmas.escaped(cid)||!o.christmas.escaped(cid));++i)advance(.05f);
    logLine("[christmasnet] arrival buildings=%d/%d positions=%.2f/%.2f escaped=%d/%d/%d score=%d/%d expected=%d",int(c.christmasStructures.ready),int(o.christmasStructures.ready),c.player.pos.z,h.christmas.find(cid)->pos.z,int(h.christmas.escaped(cid)),int(c.christmas.escaped(cid)),int(o.christmas.escaped(cid)),h.christmas.find(cid)->score,c.christmas.find(cid)->score,beforeEscapeScore+100);
    check("remote arrival reaches the actual house and replicates individual victory",h.christmas.escaped(cid)&&c.christmas.escaped(cid)&&o.christmas.escaped(cid)&&h.christmas.find(cid)->escapes==1&&h.christmas.find(cid)->score==beforeEscapeScore+100&&c.christmas.find(cid)->score==beforeEscapeScore+100);
    check("escaped cookies remain safe from valid Santa damage",!h.pvpDamage(hid,cid,500,false,h.christmas.sleighPos,0));
    const int savedScore=h.christmas.find(cid)->score;const auto oldPackets=christmasPackets(h.christmas);
    for(const auto& p:oldPackets)h.net.sendPvp(p,true);drain(180);
    check("repeated final-house snapshots cannot duplicate escape points",c.christmas.find(cid)->score==savedScore&&c.christmas.find(cid)->escapes==1);
    c.net.leave();clientLeft=true;drain(1000);
    check("a disconnected cookie is removed without resetting the active rotation",h.christmas.find(cid)&&!h.christmas.find(cid)->connected&&h.christmas.santaId==hid&&h.christmas.find(cid)->score==savedScore);
    const auto* departed=h.net.findById(cid);const auto departedBody=std::find_if(h.pvpm.pl.begin(),h.pvpm.pl.end(),[&](const PvpPlayer& p){return p.id==cid;});
    check("departed network players leave no live collision target",departedBody!=h.pvpm.pl.end()&&!departedBody->alive&&!departedBody->present&&!departedBody->connected&&!h.pvpm.find(cid)&&(!departed||!departed->alive));
    check("network disconnect cannot accumulate duplicate player records",std::count_if(h.pvpm.pl.begin(),h.pvpm.pl.end(),[&](const PvpPlayer& p){return p.id==cid;})==1);
    h.christmas.endTurn();h.christmasRt.send=0;advance(6.1f);
    check("rotation skips disconnected slots and assigns Santa to the late player",h.christmas.santaId==oid&&o.christmas.santaId==oid&&o.player.pos.y>=24&&o.pvpm.find(oid)->team==1);
    advance(8.1f);prepareBodies(hid);const float hp=h.player.health;const bool remoteShot=shoot(o,hid);
    check("a late remote Santa can damage the host with an actual weapon shot",remoteShot&&h.player.health<hp&&o.pvpm.find(hid)->health==h.player.health);
    const auto* remoteSanta=h.christmas.find(oid);const auto* hostCookie=h.christmas.find(hid);
    armory::WeaponConfig baseWeapon;baseWeapon.weapon=0;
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
    o.curWeapon=0;o.netPushLocal();h.christmas.santaFreeze=0;h.christmasRt.send=0;drain(150);
    o.net.sendModeInput(hpReport);drain(180);
    check("legacy hit reports still use the published authoritative aim",h.player.health==safeHealth-1&&o.pvpm.find(hid)->health==h.player.health);
    h.christmas.endTurn();h.christmasRt.send=0;advance(6.1f);
    check("completed rotation replicates final overall standings",h.christmas.phase==CHRISTMAS_FINISHED&&o.christmas.phase==CHRISTMAS_FINISHED&&h.pvpm.over&&o.pvpm.over&&h.pvpm.winnerPlayer==o.pvpm.winnerPlayer);
    const int oldEpoch=h.pvpm.epoch;h.pvpStart(PVP_CHRISTMAS);drain(1000);
    for(const auto& p:oldPackets)h.net.sendPvp(p,true);drain(200);
    check("a rematch uses a fresh epoch and rejects old Christmas rewards",h.pvpm.epoch>oldEpoch&&o.christmas.epoch==h.pvpm.epoch&&o.christmas.turn==1&&o.christmas.find(oid)->score==0);
    cleanup();logLine("[christmasnet] ---- %d pass, %d fail ----",pass,fail);return fail;
}
