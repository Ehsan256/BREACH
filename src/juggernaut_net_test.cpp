// Three real Game peers connected through localhost UDP. This verifies the
// production transport and authority; it is not a physical-LAN latency test.
#include "game.h"
#include "mapdef.h"
#include <cstdlib>
#include <cmath>
#include <memory>
#include <string>

int runJuggernautNetTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[juggernautnet] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;
    const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(Game* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}prog::g_prof=profile;g_set=settings;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("foundry");
    if(!map){check("real arena exists",false);cleanup();return failed;}
    for(Game* g:{&h,&c,&o}){
        g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;
        g->hostilesEnabled=false;g->demo=false;g->clearGameplayInput();g->curWeapon=W_M4;
    }
    constexpr int port=25996;
    if(!h.net.host(port,false,map->id,"RELAY_HOST")){check("bind localhost host",false);cleanup();return failed;}
    c.net.beginJoin(port,"127.0.0.1","RELAY_CLIENT");
    DWORD until=GetTickCount()+700;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("first challenger joins the real UDP lobby",c.net.status()==NET_READY&&h.net.peerCount()==2);
    if(c.net.status()!=NET_READY){cleanup();return failed;}
    h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_JUGGERNAUT,1,0,false,h.matchApplied);
    until=GetTickCount()+250;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("real lobby configuration accepts and replicates the appended Relay mode",c.net.sessionFresh&&c.net.sessionPvp==PVP_JUGGERNAUT&&c.net.sessionMode==MODE_DEATHMATCH);
    h.playerName="RELAY_HOST";c.playerName="RELAY_CLIENT";o.playerName="RELAY_LATE";
    const int hid=h.net.myId(),cid=c.net.myId();int oid=-1;
    bool observerJoined=false,clientLeft=false;std::string clientVitals;
    auto step=[&](float dt){
        h.frameTime=dt;h.update(dt);
        if(!clientLeft){
            c.net.update(c.gameTime);
            for(const auto& line:c.net.evPvp){int epoch=0,id=0;if(sscanf(line.c_str(),"PH %d %d",&epoch,&id)==2&&id==cid)clientVitals=line;}
            c.frameTime=dt;c.update(dt);
        }
        if(observerJoined){o.frameTime=dt;o.update(dt);}Sleep(2);
    };
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.025f);++i)step(.025f);drain(160);};
    check("host starts Juggernaut Relay",h.pvpStart(PVP_JUGGERNAUT));drain(800);
    check("client adopts mode epoch and initial live spawn",c.juggernautOn()&&c.pvpm.epoch==h.pvpm.epoch&&c.state==ST_PLAY&&c.pvpAppliedLife>0);
    if(!h.pvpm.find(cid)||!c.pvpm.find(cid)){check("both peers have valid roster rows",false);cleanup();return failed;}
    h.pvpm.juggernautAssign(hid);h.juggernautUpdate(0);drain(250);
    h.pvpm.juggernautAssign(cid);h.pvpSyncVitals(cid);
    // Deliberately deliver the new owner's PH before publishing its PV role
    // event. This is real transport reordering, not a fabricated client row.
    until=GetTickCount()+180;
    do{h.net.update(h.gameTime);c.net.update(c.gameTime);c.pvpUpdate(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("early same-life armored PH survives before its role snapshot arrives",c.pvpm.juggernautId==hid&&c.player.health==h.pvpm.juggernautHealth&&c.player.armor==PVP_JUGGERNAUT_ARMOR);
    h.juggernautUpdate(0);drain(450);
    const float assignedHp=h.pvpm.juggernautHealth;
    check("same-life remote role assignment replicates uncapped armored vitals",h.pvpm.juggernautId==cid&&c.pvpm.juggernautId==cid&&c.player.health==assignedHp&&assignedHp>100&&c.player.armor==PVP_JUGGERNAUT_ARMOR);
    const std::string protectedVitals=clientVitals;
    advance(1.0f);const int beforeScore=h.pvpm.find(cid)->score;
    // Cover a normal 250ms snapshot interval after the second whole point.
    h.pvpm.juggernautSecond=0;advance(2.30f);
    check("two live ownership seconds award exactly two points on host and client",h.pvpm.find(cid)->score==beforeScore+2&&c.pvpm.find(cid)->score==h.pvpm.find(cid)->score);
    const int epoch=h.pvpm.epoch,scoreBeforeJoin=h.pvpm.find(cid)->score;
    const float clockBeforeJoin=h.pvpm.timeLeft;
    observerJoined=true;o.net.beginJoin(port,"127.0.0.1","RELAY_LATE");drain(1100);oid=o.net.myId();
    check("late third peer joins the active role and scoreboard without resetting time",o.net.status()==NET_READY&&h.net.peerCount()==3&&o.juggernautOn()&&o.pvpm.epoch==epoch&&o.pvpm.juggernautId==cid&&o.pvpm.find(cid)&&o.pvpm.find(cid)->score==scoreBeforeJoin&&std::fabs(h.pvpm.timeLeft-clockBeforeJoin)<.01f);
    if(oid<=0||!h.pvpm.find(oid)){check("late peer has an authoritative live row",false);cleanup();return failed;}
    check("late join starts as an ordinary armed challenger",o.state==ST_PLAY&&o.player.health==100&&h.pvpm.find(oid)->alive&&o.weapons[W_GARAND].mag>0&&o.weapons[W_KESTREL].mag>0);

    // Locate a real unobstructed lane. No map collision is removed for these
    // transport/damage/movement checks.
    Vec3 lane;bool laneFound=false;
    for(float z=std::ceil(h.bounds.minZ+2);z<h.bounds.maxZ-2&&!laneFound;z+=2)
        for(float x=std::ceil(h.bounds.minX+2);x<h.bounds.maxX-7&&!laneFound;x+=2){
            Vec3 p(x,h.groundHeightAt(x,z,.4f,0,0),z),a=p+Vec3(5,0,0),b=p+Vec3(0,0,5);
            if(b.z>=h.bounds.maxZ-2)continue;
            a.y=h.groundHeightAt(a.x,a.z,.4f,p.y,0);b.y=h.groundHeightAt(b.x,b.z,.4f,p.y,0);
            if(std::fabs(a.y-p.y)>.05f||std::fabs(b.y-p.y)>.05f||h.trav.waterAt(p)||h.trav.waterAt(a)||h.trav.waterAt(b))continue;
            if(h.circleBlocked(p.x,p.z,p.y,.4f,1.9f,0)||h.circleBlocked(a.x,a.z,a.y,.4f,1.9f,0)||h.circleBlocked(b.x,b.z,b.y,.4f,1.9f,0))continue;
            if(h.lineOfSight(p+Vec3(0,1.5f,0),a+Vec3(0,1.5f,0))&&h.lineOfSight(p+Vec3(0,1.5f,0),b+Vec3(0,1.5f,0))){lane=p;laneFound=true;}
        }
    check("fixture finds a clear lane inside the real arena",laneFound);
    if(!laneFound){cleanup();return failed;}
    auto place=[&](){
        h.player.pos=lane;c.player.pos=lane+Vec3(5,0,0);o.player.pos=lane+Vec3(0,0,5);
        for(Game* g:{&h,&c,&o}){g->player.vel={};g->player.pitch=0;g->player.yaw=g==&h?-PI*.5f:g==&c?PI*.5f:0;g->clearGameplayInput();g->netPushLocal();}
        drain(250);for(auto& p:h.pvpm.pl)p.protectUntil=0;
    };
    advance(3);place();
    h.player.yaw=PI;h.netPushLocal();drain(180);
    const float challengerHp=o.player.health;h.net.hitPlayer(oid,20,false,false,0);drain(180);
    check("challenger friendly-fire filtering survives the real hit-report transport",o.player.health==challengerHp&&h.pvpm.find(oid)->health==challengerHp);
    h.player.yaw=-PI*.5f;h.netPushLocal();drain(180);
    auto* owner=h.pvpm.find(cid);owner->armor=0;h.pvpSyncVitals(cid);drain(180);
    const float ownerHp=c.player.health;h.net.hitPlayer(cid,20,false,false,0);drain(220);
    check("host rifle hit damages remote Juggernaut and agrees across all three peers",c.player.health==ownerHp-20&&h.pvpm.find(cid)->health==c.player.health&&o.pvpm.find(cid)->health==c.player.health&&c.player.damageFlash>0);
    bool unrestrictedShots=true;
    for(int weapon:std::initializer_list<int>{W_GARAND,W_KESTREL,W_BASTION}){
        auto* target=h.pvpm.find(hid);target->health=100;target->armor=0;target->protectUntil=0;h.pvpSyncVitals(hid);
        c.curWeapon=weapon;c.weapons[weapon].switchTimer=0;c.netPushLocal();drain(180);
        c.net.hitPlayer(hid,12,false,false,weapon);drain(220);
        unrestrictedShots&=h.player.health==88&&c.pvpm.find(hid)->health==88&&o.pvpm.find(hid)->health==88;
    }
    check("remote WWII Evolution and other-operator signature hits pass weapon authority",unrestrictedShots);
    c.curWeapon=W_M4;c.netPushLocal();drain(180);
    const float beforeBlast=c.player.health;const bool frag=h.pvpDamage(hid,cid,30,false,h.player.pos,PVP_FRAG_WEAPON);drain(180);
    check("authoritative frag blast replicates owner health beyond the 100HP boundary",frag&&c.player.health==beforeBlast-30&&o.pvpm.find(cid)->health==c.player.health&&c.player.health>100);
    const int ownerLife=c.pvpAppliedLife;
    const int spawnFlash=c.flashGren,spawnSmoke=c.smokeGren;
    for(int type:{GT_FLASH,GT_SMOKE})for(int count=c.grenadeCount(type);count>0;--count){c.grenadeType=type;c.throwTimer=c.meleeTimer=0;c.throwGrenade();}
    check("live owner can spend its ordinary flash and smoke supplies",spawnFlash>0&&spawnSmoke>0&&c.flashGren==0&&c.smokeGren==0);
    c.grenadeType=GT_FRAG;drain(180);
    h.weapons[W_M4].mag=7;h.weapons[W_M4].reserve=19;h.pvpDroneCharges=1;h.pvpm.find(hid)->droneCharges=1;
    owner=h.pvpm.find(cid);owner->health=10;owner->armor=0;owner->protectUntil=0;h.pvpSyncVitals(cid);drain(180);
    const int killerLife=h.pvpAppliedLife,killerScore=h.pvpm.find(hid)->score;
    h.net.hitPlayer(cid,20,false,false,0);drain(400);
    check("one lethal hit transfers role and exactly 25 score through UDP",c.state==ST_DEAD&&h.pvpm.juggernautId==hid&&c.pvpm.juggernautId==hid&&o.pvpm.juggernautId==hid&&h.pvpm.find(hid)->score==killerScore+25&&c.pvpm.find(hid)->score==killerScore+25);
    check("living killer receives the role without a new life or equipment refill",h.pvpAppliedLife==killerLife&&h.player.health==h.pvpm.juggernautHealth&&h.player.health>100&&h.weapons[W_M4].mag==7&&h.weapons[W_M4].reserve==19&&h.pvpDroneCharges==1);
    if(!protectedVitals.empty())for(int n=0;n<3;++n)h.net.sendPvp(protectedVitals,true);
    h.net.hitPlayer(cid,20,false,false,0);drain(180);
    check("replayed armored vitals and corpse hit cannot revive or duplicate kill score",!protectedVitals.empty()&&c.state==ST_DEAD&&c.player.health==0&&h.pvpm.find(hid)->score==killerScore+25&&h.pvpm.find(cid)->life==ownerLife);
    advance(1.75f);
    check("dead client countdown advances but prevents spawn before two seconds",c.state==ST_DEAD&&c.pvpAppliedLife==ownerLife&&c.player.deathTimer>1.6f&&c.player.deathTimer<2);
    advance(.35f);
    check("automatic respawn restores a challenger after two seconds",c.state==ST_PLAY&&c.pvpAppliedLife==ownerLife+1&&c.player.health==100&&c.grenadeCount(GT_GUNSHIP)==2&&c.pvpDroneCharges==3&&c.evoDecoyCharges()==1);
    check("a new life refills the spent flash and smoke supplies",c.flashGren==spawnFlash&&c.smokeGren==spawnSmoke);
    const int scoreBeforeTransfer=h.pvpm.find(cid)->score;
    h.pvpm.juggernautAssign(cid);h.juggernautUpdate(0);drain(350);
    check("previously dead player can receive a later same-life role",c.player.health>100&&c.pvpm.juggernautId==cid&&c.pvpm.find(cid)->score==scoreBeforeTransfer);
    const int retainedLife=h.pvpm.find(cid)->life,retainedScore=h.pvpm.find(cid)->score;
    h.net.findById(cid)->disconnected=true;h.pvpUpdate(0);
    const int retainedReplacement=h.pvpm.juggernautId;
    check("retained disconnected body cannot continue holding the role",retainedReplacement>0&&retainedReplacement!=cid&&h.pvpm.find(cid)->present&&!h.pvpm.find(cid)->connected&&h.pvpm.find(cid)->life==retainedLife&&h.pvpm.find(cid)->score==retainedScore);
    h.net.findById(cid)->disconnected=false;h.pvpUpdate(0);drain(350);
    check("reconnected participant preserves life and score without stealing the current role",h.pvpm.find(cid)->connected&&h.pvpm.find(cid)->life==retainedLife&&h.pvpm.find(cid)->score==retainedScore&&h.pvpm.juggernautId==retainedReplacement&&c.pvpm.juggernautId==retainedReplacement);
    h.pvpm.juggernautAssign(cid);h.juggernautUpdate(0);drain(250);
    const int hostScoreBeforeLeave=h.pvpm.find(hid)->score,observerScoreBeforeLeave=h.pvpm.find(oid)->score;
    const int hostKillsBeforeLeave=h.pvpm.find(hid)->kills,observerKillsBeforeLeave=h.pvpm.find(oid)->kills;
    c.net.leave();clientLeft=true;drain(1000);
    const int replacement=h.pvpm.juggernautId;
    const auto* replacementState=h.pvpm.find(replacement);
    const bool reassigned=replacement>0&&replacement!=cid&&(replacement==hid||replacement==oid)&&replacementState&&replacementState->present&&replacementState->connected&&replacementState->alive&&replacementState->health>100&&
        o.pvpm.juggernautId==replacement&&!h.pvpm.find(cid)&&!h.net.findById(cid)&&h.pvpm.find(hid)->score==hostScoreBeforeLeave&&h.pvpm.find(oid)->score==observerScoreBeforeLeave&&
        h.pvpm.find(hid)->kills==hostKillsBeforeLeave&&h.pvpm.find(oid)->kills==observerKillsBeforeLeave;
    if(!reassigned){
        PvpSnapshot decoded;const auto state=h.pvpm.snapshot();const auto wire=pvpEncodeState(state);
        logLine("[juggernautnet] disconnect diagnostic host-owner=%d observer-owner=%d host-event=%d observer-event=%d participants=%d transport=%d score=%d/%d prior=%d/%d decodes=%d",
            replacement,o.pvpm.juggernautId,h.pvpm.juggernautEvent,o.pvpm.juggernautEvent,h.pvpm.juggernautParticipants(),h.net.peerCount(),h.pvpm.find(hid)->score,h.pvpm.find(oid)->score,hostScoreBeforeLeave,observerScoreBeforeLeave,(int)pvpDecodeState(wire.c_str(),decoded));
        for(const auto& row:h.pvpm.pl)logLine("[juggernautnet] disconnect host row id=%d present=%d connected=%d alive=%d life=%d hp=%.1f team=%d score=%d",row.id,(int)row.present,(int)row.connected,(int)row.alive,row.life,row.health,row.team,row.score);
        for(const auto& row:o.pvpm.pl)logLine("[juggernautnet] disconnect observer row id=%d present=%d alive=%d life=%d hp=%.1f team=%d score=%d",row.id,(int)row.present,(int)row.alive,row.life,row.health,row.team,row.score);
        logLine("[juggernautnet] disconnect wire %s",wire.c_str());
    }
    check("owner disconnect reassigns a living participant without awarding a kill",reassigned);
    h.pvpm.find(hid)->score=44;h.pvpm.find(oid)->score=70;h.pvpm.timeLeft=1.1f;advance(1.25f);drain(400);
    check("timer expiry chooses the highest-point individual and replicates the result",h.pvpm.over&&o.pvpm.over&&h.pvpm.winnerPlayer==oid&&o.pvpm.winnerPlayer==oid&&h.pvpm.winnerTeam<0);
    const int beforeRematch=h.pvpm.epoch;h.pvpStart(PVP_JUGGERNAUT);drain(650);
    bool zeroScores=true;for(const auto& p:h.pvpm.pl)zeroScores&=p.score==0&&p.kills==0;
    check("rematch resets round scores and starts a fresh synchronized epoch",h.pvpm.epoch>beforeRematch&&o.pvpm.epoch==h.pvpm.epoch&&zeroScores&&h.pvpm.timeLeft==300);
    h.pvpStart(PVP_TDM);drain(650);
    check("leaving Relay restores ordinary PvP health on host and client",h.pvpm.mode==PVP_TDM&&o.pvpm.mode==PVP_TDM&&!h.juggernautOn()&&!o.juggernautOn()&&h.player.health==100&&o.player.health==100);
    cleanup();logLine("[juggernautnet] ---- %d pass, %d fail ----",passed,failed);return failed;
}

// Explicit deterministic screenshot fixtures use real NetPlayer bodies and
// match state. They are visual evidence, never represented as live LAN tests.
void juggernautNativeProbe(Game& g,float) {
    const char* requested=std::getenv("MW4_JUGGERNAUT_PROBE");if(!requested||!*requested||!g.demo)return;
    static Game* instance=nullptr;static int frame=0;if(instance!=&g){instance=&g;frame=0;}++frame;
    const std::string scene=requested;const bool local=scene=="owner"||scene=="damaged";
    if(frame==1){
        if(!g.net.host(0,false,g.mapIndex,"BREAKER")){logLine("[juggernautnative] FAIL private host bind");return;}
        g.net.setPassword("CAPTURE_"+std::to_string(GetTickCount64()));
        for(int id:{2,3}){NetPlayer peer;peer.id=id;peer.name=id==2?"IRONCLAD":"RIVAL";peer.team=0;peer.skin=id-1;g.net.players().push_back(peer);}
        if(!g.pvpStart(PVP_JUGGERNAUT)){logLine("[juggernautnative] FAIL mode start");return;}
        for(int id:{2,3})g.pvpm.spawnNow(id,{});
        g.pvpm.juggernautAssign(local?1:2);g.juggernautUpdate(0);
        g.player.pos={4,0,10.5f};const Vec3 delta=Vec3(0,1.05f,12.5f)-(g.player.pos+Vec3(0,1.66f,0));
        g.player.yaw=std::atan2(-delta.x,-delta.z);g.player.pitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));
        g.freecam=false;g.demoStatic=true;g.hostilesEnabled=false;g.toSpawn=0;g.enemies.clear();g.curWeapon=W_M4;
        g.pvpm.find(1)->score=18;g.pvpm.find(2)->score=42;g.pvpm.find(3)->score=11;g.pvpm.timeLeft=192;
        logLine("[juggernautnative] %s initialized real NetPlayer renderer fixture",requested);
    }
    if(!g.juggernautOn())return;
    for(int id:{1,2,3}){
        const Vec3 pos=id==1?g.player.pos:id==2?Vec3(0,0,12.5f):Vec3(1.8f,0,14.5f);
        if(auto* p=g.pvpm.find(id))p->pos=pos;
        if(auto* p=g.net.findById(id)){p->x=p->rx=pos.x;p->y=p->ry=pos.y;p->z=p->rz=pos.z;p->yaw=p->rYaw=id==2?(scene=="armor_rear"?1.95f:-1.10f):-1.3f;p->weapon=id==2?W_ATLAS:W_GARAND;p->pvpLife=p->ownerLife=g.pvpm.find(id)->life;p->health=g.pvpm.find(id)->health;p->alive=g.pvpm.find(id)->alive;}
    }
    if(frame==75&&scene=="transfer"){
        auto* victim=g.pvpm.find(2);victim->protectUntil=0;victim->health=10;victim->armor=0;
        const bool killed=g.pvpDamage(1,2,20,false,g.player.pos,0);g.juggernautUpdate(0);
        logLine("[juggernautnative] %s %s real lethal hit transfers role",requested,killed&&g.pvpm.juggernautId==1?"PASS":"FAIL");
    }
    if(frame==75&&scene=="damaged"){
        auto* victim=g.pvpm.find(1);victim->protectUntil=0;
        const bool damaged=g.pvpDamage(2,1,560,false,g.pvpm.find(2)->pos,0);
        logLine("[juggernautnative] %s %s real damage updates armor and owner health",requested,damaged&&g.player.health>0&&g.player.health<g.pvpm.juggernautHealth?"PASS":"FAIL");
    }
    if(scene=="scoreboard")g.keys[VK_TAB]=true;
    if(frame==105){const auto* owner=g.pvpm.find(g.pvpm.juggernautId);logLine("[juggernautnative] %s %s final owner=%d hp=%.1f max=%d actors=%u score=%d",requested,owner&&owner->alive&&owner->health>100&&g.net.players().size()==3?"PASS":"FAIL",g.pvpm.juggernautId,owner?owner->health:0,g.pvpm.juggernautHealth,(unsigned)g.net.players().size(),owner?owner->score:0);}
    g.mouseDown[0]=g.mouseDown[1]=false;
}
