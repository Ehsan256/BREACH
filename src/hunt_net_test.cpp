#include "game.h"
#include "models.h"
#include <memory>
#include <sstream>

int runHuntNetTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* name,bool value){(value?pass:fail)++;logLine("[huntnet] %s %s",value?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;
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
    const auto lateKit=huntKit(false,j.hunt.find(jid)->klass);const int lateWeapon=j.curWeapon;
    check("active late escaper receives a finite stock kit and usable class charges",
          lateWeapon==lateKit.primary&&j.weapons[lateWeapon].mag==lateKit.primaryMag&&j.weapons[lateWeapon].reserve==lateKit.primaryReserve&&h.huntNet.shooters[jid].ammo[lateWeapon].mag==lateKit.primaryMag&&j.hunt.find(jid)->abilityCharges==h.hunt.rules.scoutCharges&&j.huntCanAct(jid)&&j.huntMoveScale(jid)>0);
    place(hid,{4,0,10.5f},std::atan2(4.f,-2.f));place(jid,{0,0,12.5f},0);
    const Vec3 lateStart=j.player.pos;j.keys[g_set.key[ACT_FORWARD]]=true;
    for(int frame=0;frame<6;frame++)step(.05f);j.clearGameplayInput();drain(160);
    check("late escaper can move through authoritative LAN validation",
          length(j.player.pos-lateStart)>.25f&&length(h.pvpm.find(jid)->pos-lateStart)>.25f&&length(j.player.pos-h.pvpm.find(jid)->pos)<.4f);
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
    check("teleport request is corrected to accepted position",length(c.player.pos-old)<.3f&&length(h.pvpm.find(cid)->pos-old)<.3f);
    // Real reload request runs the same phase machine on the host.
    c.huntWeaponIntent(1,cw);advance(3.3f);
    check("reload transfers finite reserve into magazine once",h.huntNet.shooters[cid].ammo[cw].mag==WEAPONS[cw].magSize&&h.huntNet.shooters[cid].ammo[cw].reserve==huntKit(false,h.hunt.find(cid)->klass).primaryReserve-1);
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
    h.pvpm.find(cid)->armor=0;h.pvpm.find(cid)->health=20;h.pvpSyncVitals(cid);drain(150);
    h.player.yaw=std::atan2(4.f,-2.f);h.player.pitch=0;h.huntShotIntent();advance(.15f);
    check("host bullet downs Survivor and replicates crawl health",h.hunt.find(cid)->status==HUNT_DOWNED&&c.hunt.find(cid)->status==HUNT_DOWNED&&c.player.health==h.hunt.rules.downedHealth);
    const int survivorLife=h.pvpm.find(cid)->life;const int reserve=h.huntNet.shooters[cid].ammo[cw].reserve;
    h.hunt.find(mid)->klass=HUNT_MEDIC;
    for(int i=0;i<70;++i){m.huntSendInput(HUNT_HOLD_REVIVE,cid);step(.05f);}drain(250);
    check("authenticated held rescue revives once with same weapon economy",h.hunt.find(cid)->status==HUNT_ALIVE&&h.hunt.find(cid)->revivesUsed==1&&c.state==ST_PLAY&&h.pvpm.find(cid)->life>survivorLife&&h.huntNet.shooters[cid].ammo[cw].reserve==reserve);
    h.pvpm.find(cid)->health=15;h.pvpm.find(cid)->protectUntil=0;h.hunt.find(cid)->protectionUntil=0;h.huntShotIntent();advance(.2f);
    check("second fatal bullet permanently eliminates the revived Survivor",h.hunt.find(cid)->status==HUNT_ELIMINATED&&c.state==ST_DEAD&&!h.pvpm.find(cid)->alive);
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
    // A motion scan needs advancing movement frames. The ordinary drain helper
    // intentionally uses dt=0, which represents no physical displacement and
    // therefore clears the authoritative movement sample before input dispatch.
    const Vec3 beforeScanMove=h.player.pos;h.keys[g_set.key[ACT_FORWARD]]=true;
    for(int frame=0;frame<3;frame++)step(.05f);
    logLine("[huntnet] scan request hunter=%d phase=%d clock=%.3f target-moving=%d speed=%.3f range=%.3f jam-until=%.3f",scannerId,h.hunt.phase,h.hunt.clock,h.hunt.find(hid)->moving,length(h.player.vel),length(h.hunt.find(hid)->pos-h.hunt.find(scannerId)->pos),h.hunt.find(hid)->jamUntil);
    scanner.huntSendInput(HUNT_SCAN);for(int frame=0;frame<8;frame++)step(.05f);
    const float scanTravel=length(h.player.pos-beforeScanMove);h.clearGameplayInput();drain(300);
    logLine("[huntnet] scan stats host=%d/%d client=%d/%d travel=%.3f phase=%d life=%d/%d",h.hunt.find(scannerId)->scanAttempts,h.hunt.find(scannerId)->scanSuccesses,scanner.hunt.find(scannerId)->scanAttempts,scanner.hunt.find(scannerId)->scanSuccesses,scanTravel,h.hunt.phase,h.pvpm.find(scannerId)->life,scanner.pvpm.find(scannerId)->life);
    check("scanner fixture moves its target through real positive-time gameplay",scanTravel>.1f);
    check("remote Hunter receives host-owned scanner attempt and success statistics",h.hunt.find(scannerId)->scanAttempts==1&&h.hunt.find(scannerId)->scanSuccesses==1&&scanner.hunt.find(scannerId)->scanAttempts==1&&scanner.hunt.find(scannerId)->scanSuccesses==1);
    check("another client does not receive the Hunter's private detection statistics",observer.hunt.find(scannerId)&&observer.hunt.find(scannerId)->scanAttempts==0&&observer.hunt.find(scannerId)->scanSuccesses==0);
    int oldEpoch=h.pvpm.epoch,oldHunter=h.hunt.hunterId;h.pvpStart(PVP_HUNT);h.huntUpdate(0);
    c.net.update(c.gameTime);m.net.update(m.gameTime);c.pvpUpdate(0);m.pvpUpdate(0);
    check("future-epoch reliable Hunt transitions wait for their matching PvP state",c.pvpm.epoch==oldEpoch&&std::any_of(c.net.evHunt.begin(),c.net.evHunt.end(),[](const std::string& line){return line.rfind("HT ",0)==0;}));
    drain(800);advance(.2f);
    check("rematch changes epoch and rotates Hunter fairly",h.pvpm.epoch>oldEpoch&&h.hunt.hunterId!=oldHunter&&c.hunt.epoch==h.hunt.epoch);
    bool resetScans=true;for(const auto& p:h.hunt.players)resetScans=resetScans&&p.scanAttempts==0&&p.scanSuccesses==0;check("Hunt rematch resets every participant's detection statistics",resetScans&&c.hunt.find(cid)->scanAttempts==0&&m.hunt.find(mid)->scanAttempts==0);
    std::vector<std::unique_ptr<Net>> guests;
    for(int i=0;i<5;++i){auto peer=std::make_unique<Net>();peer->beginJoin(port,"127.0.0.1","GUEST_"+std::to_string(i));guests.push_back(std::move(peer));}
    DWORD until=GetTickCount()+1300;
    do{step(.01f);for(auto& peer:guests)peer->update(h.gameTime);}while((int)(until-GetTickCount())>0);
    bool joined=true,admitted=true;for(const auto& peer:guests){joined=joined&&peer->status()==NET_READY;const auto* p=h.hunt.find(peer->myId());const auto* q=h.pvpm.find(peer->myId());admitted=admitted&&p&&p->status==HUNT_ALIVE&&p->admitted&&!h.hunt.hunter(p->id)&&q&&q->life>0&&q->health==100&&q->alive&&q->team==0;}
    check("eight actual UDP peers fit the lobby with all five late guests admitted as escapers",joined&&admitted&&h.net.peerCount()==8);
    h.pvpStart(PVP_HUNT);until=GetTickCount()+1100;
    do{step(.01f);for(auto& peer:guests)peer->update(h.gameTime);}while((int)(until-GetTickCount())>0);
    int participants=0;for(const auto& p:h.hunt.players)if(p.admitted&&p.connected)++participants;
    bool packets=true;for(const auto& peer:guests){bool received=false;for(const auto& line:peer->evHunt)if(line.rfind("HU ",0)==0){received=true;packets=packets&&line.size()<=1000;}packets=packets&&received;}
    check("full one-versus-seven round starts and sends bounded private states",participants==8&&h.hunt.started&&packets);
    for(auto& peer:guests)peer->leave();
    cleanup();logLine("[huntnet] ---- %d pass, %d fail ----",pass,fail);return fail;
}

// Deterministic native-renderer fixture, available only to explicit demo capture runs.
void huntNativeProbe(Game& g,float dt){
    const char* mode=getenv("MW4_HUNT_PROBE");if(!mode||!*mode||!g.demo)return;
    static Game* owner=nullptr;static int frames=0;if(owner!=&g){owner=&g;frames=0;}++frames;
    const std::string scenario=mode;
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
