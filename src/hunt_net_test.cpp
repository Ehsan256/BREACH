#include "game.h"
#include "models.h"
#include "hunt_props.h"
#include <memory>
#include <sstream>

int runHuntNetTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* name,bool value){(value?pass:fail)++;logLine("[huntnet] %s %s",value?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),medic=std::make_unique<Game>(),late=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& m=*medic;Game& j=*late;bool fourthJoined=false;
    auto cleanup=[&](){for(auto* g:{&h,&c,&m,&j}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;g_set=settings;};
    for(auto* g:{&h,&c,&m,&j}){g->mapIndex=11;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    h.playerName="HUNTER_TEST";c.playerName="SURVIVOR_TEST";m.playerName="MEDIC_TEST";j.playerName="LATE_ESCAPER";
    constexpr int port=25984;check("real UDP host binds",h.net.host(port,false,11,h.playerName));
    if(!h.net.active()){cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1",c.playerName);
    auto handshake=[&](int ms){DWORD until=GetTickCount()+ms;do{h.net.update(h.gameTime);c.net.update(c.gameTime);Sleep(2);}while((int)(until-GetTickCount())>0);};
    handshake(800);check("initial two peers complete protocol handshake",c.net.status()==NET_READY&&h.net.peerCount()==2);
    if(c.net.status()!=NET_READY){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId();h.huntRotation.served={cid};
    auto traceVitals=[&](const char* phase){
        const auto* a=h.pvpm.find(cid);const auto* b=c.pvpm.find(cid);const auto* actor=h.hunt.find(cid);const auto* peer=c.net.findById(cid);
        if(a&&b)logLine("[huntnet] %s host hp=%.6f armor=%.6f life=%d vital=%d alive=%d status=%d pos=(%.3f,%.3f,%.3f), client hp=%.6f rowHp=%.6f life=%d applied=%d wire=%d vital=%d state=%d",
            phase,a->health,a->armor,a->life,a->vitalSeq,a->alive,actor?actor->status:-1,a->pos.x,a->pos.y,a->pos.z,c.player.health,b->health,b->life,c.pvpAppliedLife,peer?peer->pvpLife:-1,b->vitalSeq,c.state);
    };
    check("ordinary PvP lifecycle starts Hunt",h.pvpStart(PVP_HUNT));
    auto step=[&](float dt){for(auto* g:{&h,&c,&m}){g->frameTime=dt;g->update(dt);}if(fourthJoined){j.frameTime=dt;j.update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD until=GetTickCount()+ms;do{step(0);}while((int)(until-GetTickCount())>0);};
    auto advance=[&](float sec){for(int n=0;n<(int)std::ceil(sec/.05f);++n)step(.05f);drain(100);};
    drain(900);advance(.2f);
    const int joinEpoch=h.hunt.epoch,joinHunter=h.hunt.hunterId;const float beforeThird=h.hunt.clock;
    m.net.beginJoin(port,"127.0.0.1",m.playerName);drain(900);advance(.3f);
    const int mid=m.net.myId();
    check("third player joins the running preparation as an escaper rather than spectator",
          m.net.status()==NET_READY&&h.net.peerCount()==3&&h.hunt.live(mid)&&m.hunt.live(mid)&&!h.hunt.hunter(mid)&&m.state==ST_PLAY&&m.player.health==100&&m.pvpAppliedLife>0&&h.pvpm.find(mid)&&h.pvpm.find(mid)->team==0);
    check("preparation join retains the Hunter epoch and elapsed phase time",
          h.hunt.epoch==joinEpoch&&h.hunt.hunterId==joinHunter&&m.hunt.hunterId==joinHunter&&h.hunt.clock>=beforeThird&&h.hunt.clock<beforeThird+.5f&&h.hunt.phase==HUNT_PREPARATION);
    logLine("[huntnet] startup host epoch=%d hunter=%d, client on=%d epoch=%d hunter=%d, medic on=%d epoch=%d hunter=%d",h.hunt.epoch,h.hunt.hunterId,c.huntOn(),c.hunt.epoch,c.hunt.hunterId,m.huntOn(),m.hunt.epoch,m.hunt.hunterId);
    check("all clients adopt Hunt epoch and roles",c.huntOn()&&m.huntOn()&&c.hunt.epoch==h.hunt.epoch&&m.hunt.hunterId==hid&&h.hunt.hunterId==hid);
    check("Hunter has 2000 health and 300 armor without global cap on host or clients",h.player.health==2000&&h.player.armor==300&&h.pvpm.find(hid)->health==2000&&c.huntMaxHealth(hid)==2000&&m.huntMaxHealth(hid)==2000);
    check("Survivor has stock class kit and no global support",c.curWeapon==huntKit(false,c.hunt.find(cid)?c.hunt.find(cid)->klass:0).primary&&!c.airAvailable()&&!c.gunshipAvailable()&&!c.pvpDroneActivate(cid,c.pvpAppliedLife,1));
    if(!c.huntOn()||!m.huntOn()||!h.hunt.started){cleanup();return fail;}
    const Vec3 prison=h.player.pos;h.player.pos.x+=8;advance(.1f);
    check("Hunter cannot leave preparation area",length(h.player.pos-prison)<.2f);
    float before=h.pvpm.find(cid)->health;h.huntShotIntent();drain(150);check("preparation attacks cannot hurt Survivor",h.pvpm.find(cid)->health==before);
    advance(60);
    check("60-second preparation releases same-life Hunter",h.hunt.phase==HUNT_ACTIVE&&c.hunt.phase==HUNT_ACTIVE&&h.pvpAppliedLife==1);
    auto place=[&](int id,const Vec3& p,float yaw){h.huntTeleport(id,{p,yaw},false);drain(220);};
    fourthJoined=true;j.net.beginJoin(port,"127.0.0.1",j.playerName);drain(950);advance(.3f);
    const int jid=j.net.myId();
    bool fourPlayable=j.net.status()==NET_READY&&h.net.peerCount()==4&&h.hunt.hunterId==joinHunter&&h.hunt.epoch==joinEpoch;
    for(auto* peer:{&h,&c,&m,&j})for(int who:{hid,cid,mid,jid}) {
        const auto* p=peer->hunt.find(who);const auto* q=peer->pvpm.find(who);
        fourPlayable=fourPlayable&&p&&q&&p->admitted&&p->status==HUNT_ALIVE&&q->life>0&&q->alive&&q->team==(who==hid?1:0)&&peer->hunt.hunterId==hid;
    }
    if(!fourPlayable)for(auto* peer:{&h,&c,&m,&j})for(int who:{hid,cid,mid,jid}) {
        const auto* p=peer->hunt.find(who);const auto* q=peer->pvpm.find(who);
        logLine("[huntnet] late-join diagnostic viewer=%d actor=%d hunter=%d admitted=%d status=%d life=%d alive=%d team=%d localState=%d appliedLife=%d",
            peer->net.myId(),who,peer->hunt.hunterId,p&&p->admitted?1:0,p?p->status:-1,q?q->life:-1,q&&q->alive?1:0,q?q->team:-1,peer->state,peer->pvpAppliedLife);
    }
    check("four real Game peers agree on one Hunter and three living escapers after active late join",fourPlayable&&j.state==ST_PLAY&&j.player.health==100&&j.pvpAppliedLife>0);
    if(!fourPlayable){cleanup();return fail;}
    bool appliedOwnership=true;
    for(auto* peer:{&h,&c,&m,&j}){const int id=peer->net.myId();const auto* own=peer->net.findById(id);appliedOwnership=appliedOwnership&&own&&own->pvpLife==peer->pvpAppliedLife&&peer->pvpAppliedLife==h.pvpm.find(id)->life;}
    check("Hunt teleport grants acknowledge the same transport life used by movement packets",appliedOwnership);
    {
        // Deliver an actual newer PV and HC before the reliable life grant.
        // HC must not make that still-required HT look like an old event.
        const int priorLife=c.pvpAppliedLife,priorEvent=c.hunt.teleportSeen;
        auto future=h.pvpm.snapshot();future.seq=++h.pvpSnapshotSeq;future.map=h.mapIndex;
        for(auto& row:future.pl)if(row.id==cid)row.life=priorLife+1;
        h.net.sendPvp(pvpEncodeState(future),false);
        std::ostringstream correction;correction<<"HC "<<h.hunt.epoch<<' '<<cid<<' '<<priorLife+1<<' '<<h.hunt.event+2<<' '<<c.player.pos.x+1<<' '<<c.player.pos.y<<' '<<c.player.pos.z;
        h.net.sendHunt(correction.str(),false,cid);
        for(int i=0;i<5;++i){c.net.update(0);c.pvpUpdate(0);Sleep(2);}
        check("future-life correction cannot acknowledge or suppress the pending Hunt spawn grant",c.pvpm.find(cid)->life==priorLife+1&&c.pvpAppliedLife==priorLife&&c.net.findById(cid)->pvpLife==priorLife&&c.hunt.teleportSeen==priorEvent);
        h.huntTeleport(cid,{c.player.pos,c.player.yaw},true);drain(300);
        check("reordered reliable Hunt grant still advances transport life and resumes owner poses",c.pvpAppliedLife==priorLife+1&&c.net.findById(cid)->pvpLife==priorLife+1&&h.net.findById(cid)->ownerLife==priorLife+1);
    }
    // Four parallel paths in actual map collision, driven at the same real and
    // simulation cadence as UDP. Accelerated mission timers are unsuitable for
    // measuring movement because the wire still sends at 20 Hz in real time.
    Vec3 lane;bool laneFound=false;
    for(float z=28;z>=-28&&!laneFound;z-=2)for(float x=-28;x<=20&&!laneFound;x+=2){
        bool clear=true;
        for(float lateral=0;lateral<=6&&clear;lateral+=.4f)for(float travel=0;travel<=4;travel+=.25f){
            Vec3 p(x+lateral,0,z-travel);
            clear=clear&&!h.circleBlocked(p.x,p.z,.02f,.4f,1.8f,0)&&std::fabs(h.groundHeightAt(p.x,p.z,.4f,0,0))<.02f;
        }
        if(clear){lane={x,0,z};laneFound=true;}
    }
    check("movement regression locates four clear paths in the actual Hunt map",laneFound);
    if(laneFound){
        int slot=0;std::vector<Vec3> starts;
        for(auto* peer:{&h,&c,&m,&j}){place(peer->net.myId(),lane+Vec3(slot++*2.f,0,0),0);starts.push_back(peer->player.pos);}
        for(auto* peer:{&h,&c,&m,&j})peer->keys[g_set.key[ACT_FORWARD]]=true;
        for(int frame=0;frame<45;++frame){step(.02f);Sleep(18);}
        for(auto* peer:{&h,&c,&m,&j})peer->clearGameplayInput();
        for(int frame=0;frame<12;++frame){step(.02f);Sleep(18);}drain(350);
        bool moving=true,aligned=true;slot=0;
        for(auto* peer:{&h,&c,&m,&j}){
            const int id=peer->net.myId();const auto* owner=h.net.findById(id);const auto* accepted=h.pvpm.find(id);
            moving=moving&&length(peer->player.pos-starts[slot++])>1&&accepted&&length(peer->player.pos-accepted->pos)<.12f&&owner&&owner->pvpLife==peer->pvpAppliedLife;
            for(auto* viewer:{&h,&c,&m,&j})if(viewer!=peer){const auto* body=viewer->net.findById(id);aligned=aligned&&body&&body->huntVisible&&length(Vec3(body->rx,body->ry,body->rz)-peer->player.pos)<.18f;}
        }
        check("all four players move their host-owned bodies rather than leaving spawn ghosts",moving);
        check("all four render replicas converge on the moved authoritative bodies",aligned);
    }
    const auto lateKit=huntKit(false,j.hunt.find(jid)->klass);const int lateWeapon=j.curWeapon;
    check("active late escaper receives a finite stock kit and usable class charges",
          lateWeapon==lateKit.primary&&j.weapons[lateWeapon].mag==lateKit.primaryMag&&j.weapons[lateWeapon].reserve==lateKit.primaryReserve&&h.huntNet.shooters[jid].ammo[lateWeapon].mag==lateKit.primaryMag&&j.hunt.find(jid)->abilityCharges==h.hunt.rules.scoutCharges&&j.huntCanAct(jid)&&j.huntMoveScale(jid)>0);
    place(hid,{4,0,10.5f},std::atan2(4.f,-2.f));place(jid,{0,0,12.5f},0);
    const Vec3 lateStart=j.player.pos;j.keys[g_set.key[ACT_FORWARD]]=true;
    for(int frame=0;frame<15;frame++){step(.02f);Sleep(18);}j.clearGameplayInput();
    for(int frame=0;frame<12;frame++){step(.02f);Sleep(18);}drain(160);
    logLine("[huntnet] late movement start=(%.3f,%.3f,%.3f) client=(%.3f,%.3f,%.3f) host=(%.3f,%.3f,%.3f) accepted=(%.3f,%.3f,%.3f) budget=%.3f seq=%u life=%d/%d",
        lateStart.x,lateStart.y,lateStart.z,j.player.pos.x,j.player.pos.y,j.player.pos.z,h.pvpm.find(jid)->pos.x,h.pvpm.find(jid)->pos.y,h.pvpm.find(jid)->pos.z,h.huntNet.shooters[jid].accepted.x,h.huntNet.shooters[jid].accepted.y,h.huntNet.shooters[jid].accepted.z,h.huntNet.shooters[jid].moveBudget,h.net.findById(jid)->moveSeq,h.net.findById(jid)->ownerLife,h.pvpm.find(jid)->life);
    check("late escaper can move through authoritative LAN validation",
          length(j.player.pos-lateStart)>.25f&&length(h.pvpm.find(jid)->pos-lateStart)>.25f&&length(j.player.pos-h.pvpm.find(jid)->pos)<.4f);
    const Vec3 movedLate=h.pvpm.find(jid)->pos;const float bodyHealth=h.pvpm.find(jid)->health;
    auto fireAt=[&](const Vec3& target){const Vec3 delta=target-(h.player.pos+Vec3(0,1.62f,0));h.player.yaw=std::atan2(-delta.x,-delta.z);h.player.pitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));h.huntShotIntent();advance(.2f);};
    fireAt(lateStart+Vec3(0,1,0));
    check("a real host shot misses the escaper's abandoned position",h.pvpm.find(jid)->health==bodyHealth);
    fireAt(movedLate+Vec3(0,1,0));
    check("a real host shot damages the escaper at the new accepted position",h.pvpm.find(jid)->health<bodyHealth&&j.player.health==h.pvpm.find(jid)->health);
    place(jid,{0,0,12.5f},std::atan2(-4.f,2.f));j.player.pitch=0;j.netPushLocal();drain(140);
    const float lateTargetVitals=h.pvpm.find(hid)->health+h.pvpm.find(hid)->armor;
    j.huntShotIntent();advance(.2f);
    check("late escaper fires an actual host-resolved shot and spends one finite round",
          h.huntNet.shooters[jid].ammo[lateWeapon].mag==lateKit.primaryMag-1&&h.pvpm.find(hid)->health+h.pvpm.find(hid)->armor<lateTargetVitals);
    j.huntSendInput(HUNT_CLASS_ABILITY);advance(.2f);
    check("late escaper uses the normal finite Scout ability on both peers",
          h.hunt.find(jid)->abilityCharges==h.hunt.rules.scoutCharges-1&&j.hunt.find(jid)->abilityCharges==h.hunt.rules.scoutCharges-1&&h.hunt.find(jid)->scoutUntil>h.hunt.clock);
    const int lateLife=h.pvpm.find(jid)->life;advance(.5f);
    check("repeated live snapshots never regrant the late escaper life ammo or equipment",
          h.pvpm.find(jid)->life==lateLife&&j.pvpAppliedLife==lateLife&&h.huntNet.shooters[jid].ammo[lateWeapon].mag==lateKit.primaryMag-1&&j.weapons[lateWeapon].mag==lateKit.primaryMag-1&&j.hunt.find(jid)->abilityCharges==h.hunt.rules.scoutCharges-1);
    const Vec3 reconnectAt=j.player.pos;const float reconnectHealth=j.player.health;const int reconnectAmmo=j.weapons[lateWeapon].mag;
    const bool restarted=j.net.reconnectTransport();drain(3200);
    check("Hunt reconnect reclaims the moving identity and life without restoring spent supplies",restarted&&j.net.status()==NET_READY&&j.net.myId()==jid&&j.pvpAppliedLife==lateLife&&j.net.findById(jid)->pvpLife==lateLife&&length(j.player.pos-reconnectAt)<.12f&&j.player.health==reconnectHealth&&j.weapons[lateWeapon].mag==reconnectAmmo&&h.net.peerCount()==4);
    j.pvpStop();j.net.leave();fourthJoined=false;advance(.4f);
    check("late escaper departure leaves the original Hunt running with its Hunter unchanged",h.net.peerCount()==3&&!h.pvpm.over&&h.hunt.hunterId==hid);
    place(hid,{4,0,10.5f},std::atan2(4.f,-2.f));place(cid,{0,0,12.5f},std::atan2(-4.f,2.f));place(mid,{1.3f,0,12.5f},0);
    // Normal client shots carry aim only. The host chooses hit, damage, cadence and ammunition.
    c.player.yaw=std::atan2(-4.f,2.f);c.player.pitch=0;c.netPushLocal();drain(120);
    const int cw=c.curWeapon;int ammo=h.huntNet.shooters[cid].ammo[cw].mag;
    const float armored=h.pvpm.find(hid)->armor+h.pvpm.find(hid)->health;
    c.huntShotIntent();drain(250);advance(.15f);
    check("client shot spends exactly one host-owned round",h.huntNet.shooters[cid].ammo[cw].mag==ammo-1);
    check("host ray resolves real client shot against armored Hunter",h.pvpm.find(hid)->armor+h.pvpm.find(hid)->health<armored);
    std::ostringstream duplicate;duplicate<<"MI HF "<<h.hunt.epoch<<' '<<h.pvpm.find(cid)->life<<' '<<c.huntNet.shotRequest<<' '<<cw<<" 0 0 0";
    c.net.sendModeInput(duplicate.str());drain(170);check("replayed accepted shot cannot consume or damage twice",h.huntNet.shooters[cid].ammo[cw].mag==ammo-1);
    const float oldHp=h.pvpm.find(hid)->health;c.net.hitPlayer(hid,10000,true,false,cw);drain(170);
    check("legacy client-reported HP damage is rejected in Hunt",h.pvpm.find(hid)->health==oldHp);
    Vec3 old=c.player.pos;c.player.pos+=Vec3(25,0,0);c.netPushLocal();drain(300);
    logLine("[huntnet] teleport correction old=(%.3f,%.3f,%.3f) client=(%.3f,%.3f,%.3f) host=(%.3f,%.3f,%.3f) accepted=(%.3f,%.3f,%.3f) event=%d seen=%d",
        old.x,old.y,old.z,c.player.pos.x,c.player.pos.y,c.player.pos.z,h.pvpm.find(cid)->pos.x,h.pvpm.find(cid)->pos.y,h.pvpm.find(cid)->pos.z,h.huntNet.shooters[cid].accepted.x,h.huntNet.shooters[cid].accepted.y,h.huntNet.shooters[cid].accepted.z,h.hunt.event,c.hunt.teleportSeen);
    check("teleport request is corrected to accepted position",length(c.player.pos-old)<.3f&&length(h.pvpm.find(cid)->pos-old)<.3f);
    {
        const auto before=h.huntNet.shooters[cid].accepted;const auto packet=*h.net.findById(cid);const auto& pose=packet.presentation;
        std::ostringstream stale;stale.precision(9);
        stale<<"P "<<cid<<' '<<packet.team<<' '<<before.x+.1f<<' '<<before.y<<' '<<before.z<<' '<<packet.yaw<<' '<<packet.pitch<<' '<<packet.health<<" 1 "<<packet.weapon<<" 0 0 "<<packet.name<<' '<<packet.attach<<' '<<packet.moveSeq<<' '<<packet.moveTime<<' '<<h.pvpm.epoch<<' '<<packet.pvpLife<<' '<<pose.flags<<' '<<pose.camo<<' '<<pose.phase<<' '<<pose.phaseU<<' '<<pose.shellCount<<' '<<pose.actionU<<' '<<pose.shot<<' '<<netArmoryEncode(packet.armoryConfig);
        c.net.sendModeInput(stale.str());for(int i=0;i<5;++i){h.net.update(0);Sleep(2);}
        check("replayed owner pose cannot mutate accepted movement or the host damage body",length(h.huntNet.shooters[cid].accepted-before)<.001f&&length(h.pvpm.find(cid)->pos-before)<.001f);
        std::ostringstream correction;correction<<"HC "<<h.hunt.epoch<<' '<<cid<<' '<<packet.pvpLife<<' '<<c.hunt.teleportSeen-1<<' '<<before.x+2<<' '<<before.y<<' '<<before.z;
        h.net.sendHunt(correction.str(),false,cid);drain(100);
        check("delayed correction cannot rewind a later Hunt teleport or correction",length(c.player.pos-before)<.001f);
    }
    // Real reload request runs the same phase machine on the host.
    c.huntWeaponIntent(1,cw);advance(3.3f);
    check("reload transfers finite reserve into magazine once",h.huntNet.shooters[cid].ammo[cw].mag==WEAPONS[cw].magSize&&h.huntNet.shooters[cid].ammo[cw].reserve==huntKit(false,h.hunt.find(cid)->klass).primaryReserve-1);
    const int beforeFormAmmo=h.huntNet.shooters[cid].ammo[cw].mag;
    c.huntShotIntent(); // A real shot immediately before X must remain spent.
    // Force an appended catalog ID through the real random choice and wire path.
    const auto availableProps=huntPropKinds(h.mapIndex);
    for(unsigned seed=1;seed<4096;++seed){unsigned next=seed;next^=next<<13;next^=next>>17;next^=next<<5;if(availableProps[next%availableProps.size()]==HD_FILING_CABINET){h.huntRotation.random=seed;break;}}
    c.huntSendInput(HUNT_DISGUISE);c.huntShotIntent();
    const int pendingFormShots=(int)c.huntNet.pendingShots.size();
    drain(200);advance(.4f);
    check("X plus immediate fire reconciles the rejected prediction while preserving an earlier real shot",pendingFormShots>=2&&h.huntNet.shooters[cid].ammo[cw].mag==beforeFormAmmo-1&&c.weapons[cw].mag==beforeFormAmmo-1&&c.huntNet.pendingShots.empty());
    const int prop=h.hunt.find(cid)->prop;const int propAmmo=h.huntNet.shooters[cid].ammo[cw].mag;
    check("appended filing-cabinet disguise replicates on host and both clients",prop==HD_FILING_CABINET&&huntPropValid(h.mapIndex,prop)&&c.hunt.find(cid)->prop==prop&&m.hunt.find(cid)->prop==prop&&std::fabs(c.hunt.find(cid)->propYaw-h.hunt.find(cid)->propYaw)<.001f&&std::fabs(m.hunt.find(cid)->propYaw-h.hunt.find(cid)->propYaw)<.001f);
    if(prop>=0){
        const auto sameAngle=[](float a,float b){return std::fabs(std::remainder(a-b,2*PI))<.002f;};
        auto traceRotation=[&](const char* stage,float target){const auto& turn=c.huntNet.propTurn;
            logLine("[huntnet] rotation %s target=%.6f host=%.6f owner=%.6f observer=%.6f predicted=%.6f sent=%.6f pending=%d held=%d RMB=%d request=%d accepted=%d peers=%d departedActive=%d",
                stage,target,h.hunt.find(cid)->propYaw,c.hunt.find(cid)->propYaw,m.hunt.find(cid)->propYaw,turn.yaw,turn.sentYaw,(int)turn.pending,(int)turn.held,(int)c.mouseDown[1],c.hunt.localRequest,h.huntNet.shooters[cid].rotateSeq,h.net.peerCount(),(int)j.net.active());
        };
        const float originalYaw=h.hunt.find(cid)->propYaw,originalChanged=h.hunt.find(cid)->propChangedAt,originalReady=h.hunt.find(cid)->propReady;
        c.mouseDown[1]=false;c.huntRotateLocal(.83f,.11f);advance(.25f);
        check("remote free look does not rotate the authoritative disguise",sameAngle(h.hunt.find(cid)->propYaw,originalYaw)&&sameAngle(c.hunt.find(cid)->propYaw,originalYaw)&&sameAngle(m.hunt.find(cid)->propYaw,originalYaw));
        float targetYaw=originalYaw;c.mouseDown[1]=true;
        for(int frame=0;frame<14;++frame){c.huntRotateLocal(.53f,.11f);targetYaw=std::remainder(targetYaw+.53f,2*PI);step(.11f);}
        c.mouseDown[1]=false;c.huntRotateLocal(0,.016f);advance(.3f);drain(180);
        traceRotation("full-turn",targetYaw);
        check("held rotation crosses a full turn and agrees on host and both connected clients",h.net.peerCount()==3&&sameAngle(h.hunt.find(cid)->propYaw,targetYaw)&&sameAngle(c.hunt.find(cid)->propYaw,targetYaw)&&sameAngle(m.hunt.find(cid)->propYaw,targetYaw));
        c.mouseDown[1]=true;
        for(int frame=0;frame<9;++frame){c.huntRotateLocal(-.37f,.11f);targetYaw=std::remainder(targetYaw-.37f,2*PI);step(.11f);}
        c.mouseDown[1]=false;c.huntRotateLocal(0,.016f);advance(.3f);drain(180);
        traceRotation("reverse-turn",targetYaw);
        check("reverse rotation retains an arbitrary released angle across UDP snapshots",sameAngle(h.hunt.find(cid)->propYaw,targetYaw)&&sameAngle(c.hunt.find(cid)->propYaw,targetYaw)&&sameAngle(m.hunt.find(cid)->propYaw,targetYaw));
        const float releasedYaw=h.hunt.find(cid)->propYaw;c.huntRotateLocal(1.8f,.11f);advance(.25f);
        check("released remote prop stays fixed without resetting form timing or ammunition",sameAngle(h.hunt.find(cid)->propYaw,releasedYaw)&&h.hunt.find(cid)->prop==prop&&h.hunt.find(cid)->propChangedAt==originalChanged&&h.hunt.find(cid)->propReady==originalReady&&h.huntNet.shooters[cid].ammo[cw].mag==propAmmo);
        const auto authoritativeBox=huntPropBounds(prop,h.pvpm.find(cid)->pos,releasedYaw),initialBox=huntPropBounds(prop,h.pvpm.find(cid)->pos,originalYaw);
        check("the turned non-circular prop updates its authoritative hit bounds",length2(authoritativeBox.mx-initialBox.mx)+length2(authoritativeBox.mn-initialBox.mn)>.001f);
        traceVitals("before prop combat");
        const float hunterVitals=h.pvpm.find(hid)->health+h.pvpm.find(hid)->armor;
        c.huntShotIntent();c.huntWeaponIntent(4,cw);
        c.net.sendModeInput("MI HF "+std::to_string(h.hunt.epoch)+" "+std::to_string(h.pvpm.find(cid)->life)+" "+std::to_string(++c.huntNet.shotRequest)+" "+std::to_string(cw)+" 0 0 0");
        c.net.sendModeInput("MI HW "+std::to_string(h.hunt.epoch)+" "+std::to_string(h.pvpm.find(cid)->life)+" "+std::to_string(++c.huntNet.weaponRequest)+" 4 "+std::to_string(cw));drain(200);
        check("disguised firearm and melee requests cannot spend ammunition or hurt the Hunter",h.huntNet.shooters[cid].ammo[cw].mag==propAmmo&&c.weapons[cw].mag==propAmmo&&h.pvpm.find(hid)->health+h.pvpm.find(hid)->armor==hunterVitals);
        const float propHealth=h.pvpm.find(cid)->health;fireAt(h.pvpm.find(cid)->pos+Vec3(0,1.7f,0));
        check("shots above a prop miss the removed human head and torso",h.pvpm.find(cid)->health==propHealth);
        const auto box=huntPropBounds(prop,h.pvpm.find(cid)->pos,h.hunt.find(cid)->propYaw);fireAt((box.mn+box.mx)*.5f);
        traceVitals("after prop hitscan");
        check("rotated fixture geometry receives host-owned damage without a human headshot",h.pvpm.find(cid)->health<propHealth&&c.player.health==h.pvpm.find(cid)->health);
        const Vec3 target=h.pvpm.find(cid)->pos;const float beforeBlast=h.pvpm.find(cid)->health;
        auto blast=[&](){Grenade grenade;grenade.pos=target+Vec3(0,.1f,1.5f);grenade.type=GT_FRAG;grenade.radius=4;grenade.dmg=20;grenade.selfDmg=8;grenade.owner=0;h.throwDetonate(grenade);drain(180);};
        const size_t collisionCount=h.colliders.size();h.colliders.push_back({target+Vec3(-1,0,.65f),target+Vec3(1,3,.85f)});h.buildCollisionGrid();blast();traceVitals("after covered prop blast");
        check("solid cover blocks host grenade damage to the disguised body",h.pvpm.find(cid)->health==beforeBlast&&c.player.health==beforeBlast);
        h.colliders.resize(collisionCount);h.buildCollisionGrid();blast();traceVitals("after exposed prop blast");
        // PH sends health to three decimal places; compare at that precision.
        check("an exposed prop receives authoritative grenade damage on host and client",h.pvpm.find(cid)->health<beforeBlast&&std::fabs(c.player.health-h.pvpm.find(cid)->health)<=.001f);
        const Vec3 propStart=c.player.pos;const float propYaw=h.hunt.find(cid)->propYaw;c.player.yaw=0;c.keys[g_set.key[ACT_FORWARD]]=true;
        for(int frame=0;frame<20;++frame){step(.02f);Sleep(18);}c.clearGameplayInput();
        for(int frame=0;frame<12;++frame){step(.02f);Sleep(18);}drain(150);
        check("moving disguise keeps its real body synchronized through the normal pose transport",length(c.player.pos-propStart)>.25f&&length(h.pvpm.find(cid)->pos-c.player.pos)<.12f&&h.hunt.find(cid)->prop==prop&&c.hunt.find(cid)->prop==prop&&std::fabs(h.hunt.find(cid)->propYaw-propYaw)<.001f&&std::fabs(c.hunt.find(cid)->propYaw-propYaw)<.001f);
        advance(.9f);c.huntSendInput(HUNT_DISGUISE);drain(200);advance(.4f);
        check("returning to human form preserves the current position and finite equipment",h.hunt.find(cid)->prop<0&&c.hunt.find(cid)->prop<0&&length(c.player.pos-h.pvpm.find(cid)->pos)<.12f&&h.huntNet.shooters[cid].ammo[cw].mag==propAmmo);
    }
    place(hid,{-30,0,0},-PI*.5f);place(cid,{-30,0,-15},0);drain(150);
    check("wall-separated hostile pose is withheld from receiving client",!h.huntCanObserve(cid,hid)&&c.net.findById(hid)&&!c.net.findById(hid)->huntVisible);
    HuntAudioState quiet;huntAudioAdvance(c.hunt,cid,c.player.health/c.huntMaxHealth(cid),false,quiet);
    const Vec3 cachedHidden=c.hunt.find(hid)->pos;
    c.hunt.find(hid)->pos=c.player.pos;c.huntAudioUpdate(.016f);const float nearHiddenIntensity=c.huntWorld.audio.intensity;
    c.hunt.find(hid)->pos=c.player.pos+Vec3(100,0,0);c.huntAudioUpdate(.016f);const float farHiddenIntensity=c.huntWorld.audio.intensity;c.hunt.find(hid)->pos=cachedHidden;
    check("actual UDP hidden Hunter cannot reveal proximity through music or a stale cached position",std::fabs(nearHiddenIntensity-quiet.intensity)<.0001f&&std::fabs(farHiddenIntensity-quiet.intensity)<.0001f&&!c.net.findById(hid)->huntVisible);
    const int full=h.huntNet.shooters[cid].ammo[cw].mag;const float safeHp=h.pvpm.find(hid)->health;
    c.player.yaw=PI;c.player.pitch=0;c.huntShotIntent();advance(.2f);
    check("shot blocked by real map walls cannot hit Hunter",h.pvpm.find(hid)->health==safeHp&&h.huntNet.shooters[cid].ammo[cw].mag==full-1);
    place(hid,{4,0,10.5f},std::atan2(4.f,-2.f));place(cid,{0,0,12.5f},std::atan2(-4.f,2.f));place(mid,{1.3f,0,12.5f},0);
    check("visibility returning after cover restores the current body without an old-position ghost",c.net.findById(hid)->huntVisible&&length(Vec3(c.net.findById(hid)->rx,c.net.findById(hid)->ry,c.net.findById(hid)->rz)-h.player.pos)<.15f);
    {
        const auto body=*c.net.findById(hid);std::ostringstream hidden;hidden<<"HZ "<<h.hunt.epoch<<' '<<hid<<' '<<body.pvpLife<<" 1 "<<body.moveSeq-1<<' '<<body.name;
        h.net.sendHunt(hidden.str(),false,cid);
        for(int i=0;i<5;++i){c.net.update(0);Sleep(2);}
        check("a delayed hidden-state packet cannot erase a newer visible actor",c.net.findById(hid)->huntVisible);
    }
    h.pvpm.find(cid)->armor=0;h.pvpm.find(cid)->health=20;h.pvpSyncVitals(cid);drain(150);
    const int downAmmo=h.huntNet.shooters[hid].ammo[h.curWeapon].mag;
    h.aiming=true;h.player.recoilYaw=h.player.recoilPitch=0;
    fireAt(h.pvpm.find(cid)->pos+Vec3(0,1,0));h.aiming=false;
    traceVitals("after downing shot");
    check("host bullet downs Survivor and replicates crawl health",h.huntNet.shooters[hid].ammo[h.curWeapon].mag==downAmmo-1&&h.hunt.find(cid)->status==HUNT_DOWNED&&c.hunt.find(cid)->status==HUNT_DOWNED&&c.player.health==h.hunt.rules.downedHealth);
    const int survivorLife=h.pvpm.find(cid)->life;const int reserve=h.huntNet.shooters[cid].ammo[cw].reserve;
    h.hunt.find(mid)->klass=HUNT_MEDIC;
    m.keys['F']=true;for(int i=0;i<70;++i)step(.05f);m.clearGameplayInput();drain(250);
    traceVitals("after held revive");
    check("authenticated held rescue revives once with same weapon economy",h.hunt.find(cid)->status==HUNT_ALIVE&&h.hunt.find(cid)->revivesUsed==1&&c.state==ST_PLAY&&h.pvpm.find(cid)->life>survivorLife&&h.huntNet.shooters[cid].ammo[cw].reserve==reserve);
    check("revive advances the owner transport life along with the host hit body",c.net.findById(cid)->pvpLife==c.pvpAppliedLife&&h.net.findById(cid)->ownerLife==c.pvpAppliedLife&&c.pvpAppliedLife==h.pvpm.find(cid)->life);
    h.pvpm.find(cid)->health=15;h.pvpm.find(cid)->protectUntil=0;h.hunt.find(cid)->protectionUntil=0;
    const int finalAmmo=h.huntNet.shooters[hid].ammo[h.curWeapon].mag;
    h.aiming=true;h.player.recoilYaw=h.player.recoilPitch=0;
    fireAt(h.pvpm.find(cid)->pos+Vec3(0,1,0));h.aiming=false;
    check("second fatal bullet permanently eliminates the revived Survivor",h.huntNet.shooters[hid].ammo[h.curWeapon].mag==finalAmmo-1&&h.hunt.find(cid)->status==HUNT_ELIMINATED&&c.state==ST_DEAD&&!h.pvpm.find(cid)->alive);
    int life=h.pvpm.find(cid)->life;c.respawnPlayer();advance(13.3f);
    check("manual and timed respawn cannot resurrect eliminated Survivor",c.state==ST_DEAD&&h.pvpm.find(cid)->life==life&&!h.pvpm.find(cid)->alive);
    check("eliminated peer stays connected throughout spectating",c.net.status()==NET_READY&&h.net.findById(cid)!=nullptr);
    check("dead-to-living voice blocked including host receiver",!h.huntVoiceAllowed(cid,mid)&&!h.huntVoiceAllowed(cid,hid));
    c.huntSpectate(.01f);check("dead Survivor follows eligible teammate without free camera",!c.prt.spec.free&&c.prt.spec.target==mid&&!c.prt.kc.active);
    // Extraction is driven by authoritative physical residence, not a client victory claim.
    h.hunt.clock=h.hunt.rules.preparation+h.hunt.rules.active+h.hunt.rules.escalation+.1f;h.hunt.phase=HUNT_EXTRACTION;
    const Vec3 extraction=h.hunt.extractionPoint;place(mid,extraction,0);advance(h.hunt.rules.extractionHold+.5f);
    check("one living Survivor completes shared extraction victory over UDP",h.pvpm.over&&c.pvpm.over&&m.pvpm.over&&h.hunt.outcome==HUNT_EXTRACTED&&h.pvpm.winnerTeam==0&&c.pvpm.winnerTeam==0);
    check("completed extraction identifies the successful Survivor to every result screen",c.hunt.find(mid)&&c.hunt.find(mid)->extractions==1&&m.hunt.find(mid)&&m.hunt.find(mid)->extractions==1&&h.hunt.find(mid)->extractions==1);
    const int resultEpoch=h.pvpm.epoch;
    h.pvpPostAction(1,0);c.pvpPostAction(1,0);m.pvpPostAction(1,0);
    h.pvpPostAction(0,1);c.pvpPostAction(0,1);drain(400);
    check("remote Hunt results votes and readiness reach the shared lobby",h.pvpPost.lobby.winner()==0&&h.pvpPost.lobby.countdown<0&&std::any_of(h.pvpPost.lobby.p.begin(),h.pvpPost.lobby.p.end(),[&](const auto& p){return p.id==cid&&p.ready&&p.vote==0;}));
    m.pvpPostAction(0,1);drain(400);advance(5.5f);drain(700);
    check("all-ready Hunt results start the next round with a remote 2000HP Hunter over UDP",h.pvpm.epoch>resultEpoch&&c.pvpm.epoch==h.pvpm.epoch&&m.hunt.epoch==h.hunt.epoch&&!h.pvpm.over&&h.hunt.phase==HUNT_PREPARATION&&h.hunt.hunterId!=hid&&(h.hunt.hunterId==cid?c.player.health:m.player.health)==2000);
    advance(60);
    Game& scanner=h.hunt.hunterId==cid?c:m;Game& observer=h.hunt.hunterId==cid?m:c;const int scannerId=scanner.net.myId();
    place(scannerId,{4,0,10.5f},0);place(hid,{0,0,12.5f},0);place(observer.net.myId(),{1.3f,0,12.5f},0);
    // Keep one moving target and one stationary target: the new coarse scan
    // must report both, while movement continues through normal authority.
    const Vec3 beforeScanMove=h.player.pos;h.keys[g_set.key[ACT_FORWARD]]=true;
    for(int frame=0;frame<3;frame++)step(.05f);
    logLine("[huntnet] scan request hunter=%d phase=%d clock=%.3f target-moving=%d speed=%.3f range=%.3f jam-until=%.3f",scannerId,h.hunt.phase,h.hunt.clock,h.hunt.find(hid)->moving,length(h.player.vel),length(h.hunt.find(hid)->pos-h.hunt.find(scannerId)->pos),h.hunt.find(hid)->jamUntil);
    scanner.pressed['E']=true;step(.05f);scanner.pressed['E']=false;for(int frame=0;frame<7;frame++)step(.05f);
    const float scanTravel=length(h.player.pos-beforeScanMove);h.clearGameplayInput();drain(300);
    logLine("[huntnet] scan stats host=%d/%d client=%d/%d travel=%.3f phase=%d life=%d/%d",h.hunt.find(scannerId)->scanAttempts,h.hunt.find(scannerId)->scanSuccesses,scanner.hunt.find(scannerId)->scanAttempts,scanner.hunt.find(scannerId)->scanSuccesses,scanTravel,h.hunt.phase,h.pvpm.find(scannerId)->life,scanner.pvpm.find(scannerId)->life);
    check("scanner fixture moves its target through real positive-time gameplay",scanTravel>.1f);
    check("remote Hunter receives host-owned scanner attempt and success statistics",h.hunt.find(scannerId)->scanAttempts==1&&h.hunt.find(scannerId)->scanSuccesses==1&&scanner.hunt.find(scannerId)->scanAttempts==1&&scanner.hunt.find(scannerId)->scanSuccesses==1);
    check("another client does not receive the Hunter's private detection statistics",observer.hunt.find(scannerId)&&observer.hunt.find(scannerId)->scanAttempts==0&&observer.hunt.find(scannerId)->scanSuccesses==0);
    bool coarseScan=scanner.hunt.contacts.size()==2;
    for(const auto& contact:scanner.hunt.contacts)coarseScan=coarseScan&&contact.kind==HUNT_NOISE_SCAN+1&&contact.radius==HUNT_SCAN_CELL*.5f&&std::fabs((contact.pos.x-HUNT_SCAN_CELL*.5f)/HUNT_SCAN_CELL-std::round((contact.pos.x-HUNT_SCAN_CELL*.5f)/HUNT_SCAN_CELL))<.001f&&std::fabs((contact.pos.z-HUNT_SCAN_CELL*.5f)/HUNT_SCAN_CELL-std::round((contact.pos.z-HUNT_SCAN_CELL*.5f)/HUNT_SCAN_CELL))<.001f;
    check("E scan spends one of six charges and replicates coarse areas for moving and stationary escapers",coarseScan&&h.hunt.scanCharges==5&&scanner.hunt.scanCharges==5&&scanner.hunt.scanUntil>scanner.hunt.clock);
    scanner.huntSendInput(HUNT_SCAN);drain(150);
    check("repeated scan input during the six-second effect spends no extra charge",h.hunt.scanCharges==5&&h.hunt.find(scannerId)->scanAttempts==1);
    const int scannerLife=scanner.pvpAppliedLife;const bool scanReconnected=scanner.net.reconnectTransport();drain(3200);
    check("Hunter reconnect preserves five remaining scans and the accepted attempt",scanReconnected&&scanner.net.status()==NET_READY&&scanner.net.myId()==scannerId&&scanner.pvpAppliedLife==scannerLife&&h.hunt.scanCharges==5&&scanner.hunt.scanCharges==5&&h.hunt.find(scannerId)->scanAttempts==1&&scanner.hunt.find(scannerId)->scanAttempts==1);
    for(int use=1;use<6;++use){advance(HUNT_SCAN_SECONDS+.2f);scanner.pressed['E']=true;step(.05f);scanner.pressed['E']=false;drain(200);}
    check("all six real UDP scans exhaust the round-owned budget consistently",h.hunt.scanCharges==0&&scanner.hunt.scanCharges==0&&h.hunt.find(scannerId)->scanAttempts==6&&scanner.hunt.find(scannerId)->scanAttempts==6);
    advance(HUNT_SCAN_SECONDS+.2f);scanner.huntSendInput(HUNT_SCAN);drain(150);
    check("exhausted scans stay unavailable and contacts expire without refilling",h.hunt.scanCharges==0&&scanner.hunt.scanCharges==0&&scanner.hunt.contacts.empty()&&h.hunt.find(scannerId)->scanAttempts==6);
    int oldEpoch=h.pvpm.epoch,oldHunter=h.hunt.hunterId;h.pvpStart(PVP_HUNT);h.huntUpdate(0);
    c.net.update(c.gameTime);m.net.update(m.gameTime);c.pvpUpdate(0);m.pvpUpdate(0);
    check("future-epoch reliable Hunt transitions wait for their matching PvP state",c.pvpm.epoch==oldEpoch&&std::any_of(c.net.evHunt.begin(),c.net.evHunt.end(),[](const std::string& line){return line.rfind("HT ",0)==0;}));
    drain(800);advance(.2f);
    check("rematch changes epoch and rotates Hunter fairly",h.pvpm.epoch>oldEpoch&&h.hunt.hunterId!=oldHunter&&c.hunt.epoch==h.hunt.epoch);
    bool resetScans=true;for(const auto& p:h.hunt.players)resetScans=resetScans&&p.scanAttempts==0&&p.scanSuccesses==0;check("Hunt rematch resets every participant's detection statistics",resetScans&&c.hunt.find(cid)->scanAttempts==0&&m.hunt.find(mid)->scanAttempts==0);
    check("a new Hunt round restores exactly six scan charges",h.hunt.scanCharges==HUNT_SCAN_CHARGES&&(h.hunt.hunterId==cid?c.hunt.scanCharges:h.hunt.hunterId==mid?m.hunt.scanCharges:h.hunt.scanCharges)==HUNT_SCAN_CHARGES);
    std::vector<std::unique_ptr<Net>> guests;
    for(int i=0;i<5;++i){auto peer=std::make_unique<Net>();peer->beginJoin(port,"127.0.0.1","GUEST_"+std::to_string(i));guests.push_back(std::move(peer));}
    DWORD until=GetTickCount()+1300;
    do{step(.01f);for(auto& peer:guests)peer->update(h.gameTime);}while((int)(until-GetTickCount())>0);
    bool joined=true,admitted=true;for(const auto& peer:guests){joined=joined&&peer->status()==NET_READY;const auto* p=h.hunt.find(peer->myId());const auto* q=h.pvpm.find(peer->myId());admitted=admitted&&p&&p->status==HUNT_ALIVE&&p->admitted&&!h.hunt.hunter(p->id)&&q&&q->life>0&&q->health==100&&q->alive&&q->team==0;}
    check("eight actual UDP peers fit the lobby with all five late guests admitted as escapers",joined&&admitted&&h.net.peerCount()==8);
    h.huntRotation.served.clear();for(const auto& peer:h.net.players())if(peer.id!=cid)h.huntRotation.served.push_back(peer.id);
    h.pvpStart(PVP_HUNT);until=GetTickCount()+1100;
    do{step(.01f);for(auto& peer:guests)peer->update(h.gameTime);}while((int)(until-GetTickCount())>0);
    int participants=0;for(const auto& p:h.hunt.players)if(p.admitted&&p.connected)++participants;
    bool packets=true;for(const auto& peer:guests){bool received=false;for(const auto& line:peer->evHunt)if(line.rfind("HU ",0)==0){received=true;packets=packets&&line.size()<=1000;}packets=packets&&received;}
    check("full one-versus-seven round starts and sends bounded private states",participants==8&&h.hunt.started&&packets);
    h.hunt.clock=h.hunt.rules.preparation+.01f;h.huntUpdate(0);drain(200);
    c.pressed['E']=true;step(.05f);c.pressed['E']=false;until=GetTickCount()+350;
    do{step(0);for(auto& peer:guests)peer->update(h.gameTime);}while((int)(until-GetTickCount())>0);
    bool seven=h.hunt.hunterId==cid&&h.hunt.scanContacts.size()==7&&c.hunt.contacts.size()==7&&c.hunt.scanCharges==5;
    for(const auto& contact:c.hunt.contacts)seven=seven&&contact.kind==HUNT_NOISE_SCAN+1&&contact.radius==HUNT_SCAN_CELL*.5f&&contact.id!=cid;
    check("full eight-player UDP state carries all seven private coarse scan contacts",seven&&h.huntSnapshot(cid).size()<=1000);
    for(auto& peer:guests)peer->leave();
    cleanup();logLine("[huntnet] ---- %d pass, %d fail ----",pass,fail);return fail;
}

// Deterministic native-renderer fixture, available only to explicit demo capture runs.
void huntNativeProbe(Game& g,float dt){
    const char* mode=getenv("MW4_HUNT_PROBE");if(!mode||!*mode||!g.demo)return;
    static Game* owner=nullptr;static int frames=0;if(owner!=&g){owner=&g;frames=0;}++frames;
    const std::string scenario=mode;
    const bool propCapture=scenario.rfind("prop_",0)==0||scenario=="scan_area"||scenario=="scan_expired";
    if(propCapture){
        const bool localProp=scenario=="prop_local",human=scenario=="prop_human";
        const bool scanner=scenario=="scan_area"||scenario=="scan_expired";
        const bool rotating=scenario=="prop_rotate_left"||scenario=="prop_rotate_right"||scenario=="prop_rotate_wrap";
        const int subject=localProp?1:2;
        if(frames==1){
            // These are deterministic visual fixtures, not a substitute for the
            // real UDP tests above. An ephemeral locked host runs the ordinary
            // NetPlayer actor renderer instead of unrelated NPC stand-ins.
            if(!g.net.host(0,false,g.mapIndex,"HUNTER_CAPTURE")){logLine("[huntnative] FAIL visual host bind");return;}
            g.net.setPassword("CAPTURE_"+std::to_string(GetTickCount64()));
            for(int id:{2,3}){NetPlayer peer;peer.id=id;peer.name=id==2?"ESCAPER":"MEDIC";peer.team=0;peer.huntVisible=true;g.net.players().push_back(peer);}
            g.huntRotation.served=localProp?std::vector<int>{1,3}:std::vector<int>{2,3};
            if(!g.pvpStart(PVP_HUNT)){logLine("[huntnative] FAIL map does not support Hunt");return;}
            g.huntUpdate(.01f);g.hunt.clock=61;g.hunt.phase=HUNT_ACTIVE;g.hunt.released=true;
            g.hunt.hunterId=localProp?2:1;
            for(auto& q:g.pvpm.pl){q.team=g.hunt.hunter(q.id)?1:0;q.health=g.huntMaxHealth(q.id);q.armor=g.hunt.hunter(q.id)?g.hunt.rules.hunterArmor:0;g.huntApplyLoadout(q.id);}
            const Vec3 self(4,0,10.5f),target(0,0,12.5f);
            g.huntTeleport(1,{self,std::atan2(self.x-target.x,self.z-target.z)},false);
            g.huntTeleport(2,{target,-.45f},false);g.huntTeleport(3,{{-28,0,-15},0},false);
            g.player.pitch=-.24f;g.freecam=false;g.demoStatic=true;g.hostilesEnabled=false;g.toSpawn=0;g.enemies.clear();
            for(auto& peer:g.net.players()){peer.ownerLife=peer.pvpLife;peer.rYaw=peer.yaw;}
            logLine("[huntnative] %s initialized NetPlayer renderer fixture, %u actors, local role %s",mode,(unsigned)g.net.players().size(),localProp?"SURVIVOR":"HUNTER");
        }
        if(!g.huntOn()||!g.hunt.started)return;
        auto input=[&](int who,int action,int target=-1){auto* p=g.hunt.find(who);const auto* q=g.pvpm.find(who);if(!p||!q)return;std::ostringstream request;request.precision(9);request<<"MI U "<<g.hunt.epoch<<' '<<q->life<<' '<<std::max(p->request+1,frames*4+1)<<' '<<action<<' '<<target;if(action==HUNT_ROTATE)request<<' '<<p->propChangedAt;g.huntInput(who,request.str());};
        if(frames==20&&!human){
            const std::pair<const char*,int> catalog[]={
                {"prop_case",HD_SUPPLY},{"prop_medical",HD_MEDICAL},{"prop_generator",HD_GENERATOR},{"prop_cylinder",HD_POWDER},
                {"prop_crate",HD_CRATE},{"prop_drum",HD_DRUM},{"prop_bin",HD_BIN},{"prop_jerrycan",HD_JERRYCAN},
                {"prop_extinguisher",HD_EXTINGUISHER},{"prop_toolchest",HD_TOOLCHEST},{"prop_toolbox",HD_TOOLBOX},{"prop_cartons",HD_CARTONS},
                {"prop_pallets",HD_PALLETS},{"prop_cable_reel",HD_CABLE_REEL},{"prop_tires",HD_TIRES},{"prop_sandbags",HD_SANDBAGS},
                {"prop_chair",HD_CHAIR},{"prop_stool",HD_STOOL},{"prop_cabinet",HD_CABINET},{"prop_filing_cabinet",HD_FILING_CABINET},
                {"prop_radiator",HD_RADIATOR},{"prop_vent",HD_VENT},{"prop_cement_bags",HD_CEMENT_BAGS},{"prop_paint_cans",HD_PAINT_CANS}};
            int desired=rotating?HD_CHAIR:HD_SUPPLY;for(const auto& entry:catalog)if(scenario==entry.first)desired=entry.second;
            const auto kinds=huntPropKinds(g.mapIndex);
            for(unsigned seed=1;seed<4096&&!kinds.empty();seed++){unsigned next=seed;next^=next<<13;next^=next>>17;next^=next<<5;if(kinds[next%kinds.size()]==desired){g.huntRotation.random=seed;break;}}
            input(subject,HUNT_DISGUISE);
            const auto* p=g.hunt.find(subject);
            logLine("[huntnative] %s %s actual disguise kind=%d expected=%d yaw=%.3f",mode,p&&p->prop==desired?"PASS":"FAIL",p?p->prop:-1,desired,p?p->propYaw:0);
        }
        if(rotating&&frames>=30&&frames<=80){
            const float turn=scenario=="prop_rotate_left"?-1.73f:scenario=="prop_rotate_right"?1.55f:2*PI+3.17f;
            const float yaw=std::remainder(-.45f+turn*(frames-30)/50.f,2*PI);
            input(subject,HUNT_ROTATE,(int)std::lround(yaw*1000));
        }
        if(frames==35&&scanner){input(1,HUNT_SCAN);logLine("[huntnative] %s %s actual scan charges=%d areas=%u",mode,g.hunt.scanCharges==5&&g.hunt.scanContacts.size()==2?"PASS":"FAIL",g.hunt.scanCharges,(unsigned)g.hunt.scanContacts.size());}
        if(frames==70&&scanner){
            // Move after capture: the highlighted region must remain the
            // historical snapshot rather than following this actor.
            g.huntTeleport(2,{{28,0,-15},-.45f},false);
        }
        if(frames==90&&scenario=="scan_expired"){g.hunt.clock=g.hunt.scanUntil+.02f;g.huntUpdate(0);}
        if(frames==100){
            const auto* p=g.hunt.find(subject);
            if(rotating){const float desired=scenario=="prop_rotate_left"?-2.18f:scenario=="prop_rotate_right"?1.10f:2.72f;
                logLine("[huntnative] %s %s rotated chair yaw=%.3f expected=%.3f",mode,p&&p->prop==HD_CHAIR&&std::fabs(std::remainder(p->propYaw-desired,2*PI))<.002f?"PASS":"FAIL",p?p->propYaw:0,desired);}
            logLine("[huntnative] %s final prop=%d localHandsHidden=%d charges=%d areas=%u scanLeft=%.2f thermal=%d",mode,p?p->prop:-1,(int)huntPlayerDisguised(g.hunt,1),g.hunt.scanCharges,(unsigned)g.huntContacts(1).size(),std::max(0.f,g.hunt.scanUntil-g.hunt.clock),(int)g.thermalActive());
        }
        g.mouseDown[0]=g.mouseDown[1]=false;return;
    }
    const bool survivor=scenario=="survivor"||scenario=="extraction"||scenario=="recon"||scenario=="result_survivor"||scenario=="result_defeat"||scenario=="intro_survivor";
    if(frames==1){
        if(!g.pvpStart(PVP_HUNT)){logLine("[huntnative] FAIL map does not support Hunt");return;}
        g.pvpm.addPlayer(2,0,"SURVIVOR");g.pvpm.addPlayer(3,0,"MEDIC");g.huntRotation.served={2,3};g.huntStart();g.huntUpdate(.01f);
        g.hunt.clock=61;g.hunt.phase=HUNT_ACTIVE;g.hunt.released=true;g.hunt.hunterId=survivor?2:1;
        for(auto& p:g.pvpm.pl){p.team=g.hunt.hunter(p.id)?1:0;p.health=g.huntMaxHealth(p.id);p.armor=g.hunt.hunter(p.id)?g.hunt.rules.hunterArmor:0;g.huntApplyLoadout(p.id);}
        g.hunt.find(3)->klass=HUNT_MEDIC;g.huntApplyLoadout(3);
        const Vec3 self(4,0,10.5f),target(0,0,12.5f),helper(1.3f,0,12.5f);
        const float yaw=std::atan2(self.x-target.x,self.z-target.z);
        g.huntTeleport(1,{self,yaw},false);g.huntTeleport(2,{target,-.7f},false);g.huntTeleport(3,{helper,.8f},false);
        g.player.pitch=-.105f;
        if(scenario=="intro_hunter"||scenario=="intro_survivor"){g.hunt.clock=.1f;g.hunt.phase=HUNT_PREPARATION;g.hunt.released=false;}
        if(scenario=="recon"){
            auto* operatorState=g.hunt.find(3);operatorState->klass=HUNT_RECON;operatorState->abilityCharges=g.hunt.rules.reconCharges;g.huntApplyLoadout(3);
            std::ostringstream request;request<<"MI U "<<g.hunt.epoch<<' '<<g.pvpm.find(3)->life<<" 1 "<<HUNT_CLASS_ABILITY<<" -1";g.huntInput(3,request.str());
            logLine("[huntnative] actual Recon ability duration %.2f, remaining charges %d",operatorState->reconUntil-g.hunt.clock,operatorState->abilityCharges);
        }
        if(scenario=="thermal"){g.thermalEnabled=true;g.hunt.rules.thermalRadius=35;}
        if(scenario=="damage"||scenario=="revive"){g.pvpm.find(2)->health=20;g.pvpm.find(2)->armor=0;g.pvpm.find(2)->protectUntil=0;g.hunt.find(2)->protectionUntil=0;}
        if(scenario=="device"){
            g.huntTeleport(1,{{-16,0,9.2f},.838f},false);g.player.pitch=-.15f;
            g.hunt.traps.push_back({1,3,{-17.5f,0,8},true,0});
        }
        if(scenario=="extraction"){
            g.hunt.clock=540.1f;g.hunt.phase=HUNT_EXTRACTION;g.hunt.extractionPoint={0,0,12.5f};g.huntTeleport(1,{{1.8f,0,12.5f},1.3f},false);
            g.huntTeleport(2,{{-7,0,8},-.7f},false);g.player.pitch=-.08f;
        }
        g.freecam=scenario=="hunter"||scenario=="revive";
        if(g.freecam){g.freecamPos={8,1.8f,15};const Vec3 targetEye(3,1.10f,10.8f),delta=targetEye-g.freecamPos;g.freecamYaw=std::atan2(-delta.x,-delta.z);g.freecamPitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));}
        g.enemies.clear();
        for(const auto& p:g.pvpm.pl)if(p.id!=1||g.freecam){
            Enemy e;e.netId=9000+p.id;e.operatorId=g.hunt.hunter(p.id)?0:p.id%SKIN_COUNT;e.operatorWeapon=huntKit(g.hunt.hunter(p.id),g.hunt.find(p.id)->klass).primary;
            e.pos=p.pos;e.yaw=p.id==1?.4f:p.id==2?-.7f:.8f;e.health=p.health;e.maxHealth=g.huntMaxHealth(p.id);e.passive=true;e.targetId=-2;e.huntHunter=g.hunt.hunter(p.id);e.type=ET_RIFLEMAN;e.scale=1;e.seed=(float)p.id*.27f;
            g.enemies.push_back(e);
        }
        g.mouseDown[0]=false;g.demoStatic=true;g.hostilesEnabled=false;g.toSpawn=0;
        logLine("[huntnative] %s initialized gameplay fixture, %u articulated visual proxies",mode,(unsigned)g.enemies.size());
    }
    if(!g.huntOn()||!g.hunt.started)return;
    if(frames==190&&scenario=="emp"){g.huntSendInput(HUNT_EMP);logLine("[huntnative] EMP actual activation ready=%.2f clock=%.2f",g.hunt.empReady,g.hunt.clock);}
    if(frames==40&&(scenario=="result_hunter"||scenario=="result_survivor"||scenario=="result_defeat")){
        if(scenario!="result_survivor"){
            for(auto& p:g.hunt.players)if(!g.hunt.hunter(p.id)){p.status=HUNT_ELIMINATED;if(auto* vital=g.pvpm.find(p.id)){vital->alive=false;vital->health=0;}}
            g.hunt.find(g.hunt.hunterId)->eliminations=2;g.hunt.finish(1,HUNT_ALL_ELIMINATED);
        }else{g.hunt.find(1)->extractions=1;g.hunt.finish(0,HUNT_EXTRACTED);}
        logLine("[huntnative] %s staged public outcome %d winner %d",mode,g.hunt.outcome,g.hunt.winner);
    }
    if(frames==40&&(scenario=="damage"||scenario=="revive")){
        const float before=g.pvpm.find(2)->health;g.aiming=true;g.huntShotIntent();
        logLine("[huntnative] actual host bullet target hp %.1f -> %.1f, status %d",before,g.pvpm.find(2)->health,g.hunt.find(2)->status);
    }
    if(scenario=="revive"&&frames>50&&frames<300&&g.hunt.find(2)->status==HUNT_DOWNED){
        std::ostringstream in;in<<"MI U "<<g.hunt.epoch<<' '<<g.pvpm.find(3)->life<<' '<<frames<<' '<<HUNT_HOLD_REVIVE<<" 2";g.huntInput(3,in.str());
    }
    for(auto& e:g.enemies){const int id=e.netId-9000;const auto* vital=g.pvpm.find(id);const auto* p=g.hunt.find(id);if(!vital||!p)continue;
        e.pos=vital->pos;e.health=vital->health;e.alive=p->status!=HUNT_ELIMINATED;e.huntHunter=g.hunt.hunter(id);
        e.rescuePose=p->status==HUNT_DOWNED?1.f:0;e.rescueHelp=p->holdTarget>0?1.f:0;
        enemyAnimUpdate(e,std::max(.001f,dt),g.gameTime);
    }
    if(frames==170)logLine("[huntnative] %s final hp %.1f, life=%d, status=%d, rescue=%.3f, extract=%.3f",mode,g.pvpm.find(2)->health,g.pvpm.find(2)->life,g.hunt.find(2)->status,g.hunt.find(2)->reviveProgress,g.hunt.find(1)->extractProgress);
    if(frames==230&&(scenario=="result_hunter"||scenario=="result_survivor"||scenario=="result_defeat"))logLine("[huntnative] %s result scene active=%d age=%.2f winner=%d",mode,(int)g.huntResultActive(),g.pvpPost.age,g.hunt.winner);
}
