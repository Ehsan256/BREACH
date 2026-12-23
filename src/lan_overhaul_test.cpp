#include "game.h"
#include <memory>
#include <algorithm>
#include <cmath>
#include <limits>

int runLanOverhaulTests(Game& host) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){logLine("[lantest] %s %s",ok?"PASS":"FAIL",name);ok?passed++:failed++;};
    for(int fps:{30,60,144}) {
        NetMotion m;int seq=0;float previous=0,worst=0;int movingFrames=0;
        for(int frame=0;frame<fps*3;frame++) {
            double now=frame/(double)fps;
            while(seq*.05<=now){NetMotion::Sample s;s.seq=seq+1;s.time=seq*.05;s.arrival=now;s.pos=Vec3((float)s.time*4,0,0);m.push(s);seq++;}
            m.render(now);if(frame>fps){float step=m.pos.x-previous;worst=std::max(worst,std::fabs(step));if(step>.001f)movingFrames++;}previous=m.pos.x;
        }
        char name[128];snprintf(name,sizeof name,"20 Hz snapshots render continuously at %d FPS (max step %.3fm)",fps,worst);
        check(name,worst<4.8f/fps && movingFrames>fps*1.8f);
        m.render(8);Vec3 frozen=m.pos;m.render(30);check("starved stream extrapolates at most 100ms, then holds",length(m.pos-frozen)<.001f && m.extrapolated<=.1001f);
        auto stale=m.samples.back();stale.pos=Vec3(-100,0,0);check("duplicate and out-of-order movement cannot rewind pose",!m.push(stale) && m.stale>0);
        stale.seq++;stale.time+=.05;stale.arrival=30;stale.pos=Vec3(90,0,0);m.push(stale);m.render(30);check("teleport resets interpolation without a streak across the map",std::fabs(m.pos.x-90)<.01f && m.resets>0);
    }
    {
        NetMotion m;NetMotion::Sample a;a.seq=1;a.time=1000000;a.arrival=5;a.yaw=PI-.05f;m.push(a);
        a.seq++;a.time+=.05;a.arrival+=.05;a.yaw=-PI+.05f;m.push(a);m.render(5.1);
        check("yaw wraps along shortest arc and source time tolerates long uptime",std::fabs(std::fabs(m.yaw)-PI)<.07f);
        a.seq++;a.pos.x=std::numeric_limits<float>::quiet_NaN();check("non-finite movement is rejected",!m.push(a));
    }
    {
        // Deterministic delivery queue models jitter, reordering, loss and duplicates independently of the socket scheduler.
        std::vector<NetMotion::Sample> packets;
        for(int i=0;i<100;i++)if(i%7!=0){NetMotion::Sample s;s.seq=i+1;s.time=i*.05;s.arrival=s.time+.03+(i%4)*.025;s.pos=Vec3((float)std::min(s.time,3.0)*3,0,0);packets.push_back(s);if(i%5==0)packets.push_back(s);}
        std::stable_sort(packets.begin(),packets.end(),[](const auto& a,const auto& b){return a.arrival<b.arrival;});
        NetMotion m;size_t p=0;bool bounded=true;float last=0,maxStep=0;
        for(int f=0;f<420;f++){double now=f/60.0;while(p<packets.size()&&packets[p].arrival<=now)m.push(packets[p++]);m.render(now);maxStep=std::max(maxStep,std::fabs(m.pos.x-last));last=m.pos.x;bounded &= m.samples.size()<=32 && m.extrapolated<=.1001f;}
        check("jitter/reorder/loss/dup stream stays bounded and converges to a stop",bounded && m.stale>0 && std::fabs(m.pos.x-9)<.01f && maxStep<.35f);
    }

    auto one=std::make_unique<Game>(),two=std::make_unique<Game>();Game& a=*one;Game& b=*two;
    Game* games[]={&host,&a,&b};
    auto flat=[&](Game& g){g.net.leave();g.gameMode=MODE_SURVIVAL;g.mute=true;g.demo=false;g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();g.player.pos=Vec3();g.player.yaw=0;g.player.armor=0;g.spawnShield=0;};
    for(auto g:games)flat(*g);
    int port=25939;
    bool bound=false;for(;port<25949&&!bound;port++)bound=host.net.host(port,true,0,"LAN_HOST");port--;
    check("bind real UDP host",bound);if(!bound)return failed;
    host.throwReset();a.net.beginJoin(port,"127.0.0.1","LAN_ONE");b.net.beginJoin(port,"127.0.0.1","LAN_TWO");
    auto pump=[&](int ms){ULONGLONG end=GetTickCount64()+ms,prev=GetTickCount64();while(GetTickCount64()<end){Sleep(2);auto now=GetTickCount64();float dt=(now-prev)*.001f;prev=now;
        for(auto g:games){g->frameTime=dt;g->gameTime+=dt;g->netPushLocal();g->net.update(0);}
        for(auto g:games){g->netHandleEvents();g->updateGrenades(dt);g->updateFX(dt);}
        // Extraction's real health owner must run even in this flat transport fixture.
        for(auto g:games)if(g->gameMode==MODE_EXTRACTION) {
            if(!g->net.isHost()){for(auto& line:g->net.evExtraction)g->extractionLifeLine(line);g->net.evExtraction.clear();}
            g->extractionLifeUpdate(dt);g->net.evModeIn.clear();
        }
    }};
    pump(700);check("two clients join and receive current throwable epoch",a.net.status()==NET_READY && b.net.status()==NET_READY && a.throwEpoch==host.throwEpoch && b.throwEpoch==host.throwEpoch);
    if(a.net.status()!=NET_READY||b.net.status()!=NET_READY){for(auto g:games)g->net.leave();return failed;}
    bool checkedJoinProtection=false;
    auto recover=[&](){for(auto g:games){g->player.health=100;g->player.armor=0;g->spawnShield=0;g->state=ST_PLAY;g->flashBlind=g->flashBlindTotal=0;g->player.pos=Vec3();g->player.yaw=0;g->grenadesList.clear();g->enemies.clear();g->colliders.clear();g->buildCollisionGrid();
        if(g->gameMode==MODE_EXTRACTION){g->ex.reset(500);g->exReceived=true;g->extractionLifeReset();for(auto& slot:g->exLife.slots)slot.armor=0;}
    }pump(250);
        // These are isolated blast tests, so recover() disables protection.
        // The bootstrap above also creates the host-owned remote life slots;
        // clear their join shields as well as the legacy local timer. Natural
        // deployment expiry is covered by the full Extraction update tests.
        if(host.gameMode==MODE_EXTRACTION) {
            if(!checkedJoinProtection) {
                check("new Extraction remote slots receive join protection before isolated blast setup clears it",
                    host.exLife.slots[host.net.myId()].shield==0&&host.exLife.slots[a.net.myId()].present&&host.exLife.slots[a.net.myId()].shield>4&&host.exLife.slots[b.net.myId()].present&&host.exLife.slots[b.net.myId()].shield>4);
                checkedJoinProtection=true;
            }
            for(auto& slot:host.exLife.slots)if(slot.present)slot.shield=0;
        }
    };
    auto toss=[&](Game& g,int type,float fuse=.25f){Grenade gr;gr.type=type;gr.pos=g.player.pos+Vec3(0,1,-2);gr.vel=Vec3();gr.fuse=fuse;if(type!=GT_FRAG)gr.dmg=gr.selfDmg=0;g.throwSubmit(gr);g.grenadesList.push_back(gr);};
    int seen=0,between=0;float prior=-100;
    for(int i=0;i<60;i++){a.player.pos.x=i*.06f;pump(12);auto p=b.net.findById(a.net.myId());if(p){if(std::fabs(p->rx-prior)>.001f)seen++;if(std::fabs(p->rx-p->x)>.005f)between++;prior=p->rx;}}
    check("actual client-to-host-to-client motion advances between incoming poses",seen>35 && between>30);
    pump(350);auto p=b.net.findById(a.net.myId());check("remote stop converges without modifying local position",p && std::fabs(p->rx-a.player.pos.x)<.025f && std::fabs(a.player.pos.x-3.54f)<.01f);
    for(int weapon:{W_ARSENAL_SP_01}) {   // SP-03 is withdrawn, the host refuses it
        recover();a.curWeapon=weapon;pump(180);host.throwRate[a.net.myId()]=0;host.launcherFireRate[{a.net.myId(),weapon}]=0;
        Grenade request;request.impact=true;request.sourceWeapon=weapon;request.pos={0,1.4f,-.6f};request.origin=request.pos;
        request.vel={0,0,-110};request.fuse=3.8f;request.radius=9.9f;request.dmg=9999;request.selfDmg=999;
        a.throwSubmit(request);a.grenadesList.push_back(request);pump(180);
        const auto profile=weaponLauncherProfile(weapon);const Grenade* accepted=nullptr;
        for(const auto& round:host.grenadesList)if(round.requestId==request.requestId&&round.throwOwner==a.net.myId())accepted=&round;
        check("specialty launcher: host authenticates the weapon and derives bounded blast and velocity rules",accepted&&accepted->sourceWeapon==weapon&&std::fabs(accepted->radius-profile.radius)<.01f&&std::fabs(accepted->selfDmg-profile.selfDamage)<.01f&&accepted->dmg>0&&accepted->dmg!=9999&&length(accepted->vel)<profile.speed+12.1f&&std::fabs(accepted->armDist-profile.armDistance)<.01f);
        bool mirrored=false;for(const auto& round:b.grenadesList)mirrored|=round.throwOwner==a.net.myId()&&round.requestId==request.requestId&&round.sourceWeapon==weapon;
        check("specialty launcher: authenticated snapshots retain the firing identity on other clients",mirrored);
    }
    recover();a.curWeapon=W_ARSENAL_SP_03;pump(180);host.throwRate[a.net.myId()]=0;
    a.weapons[W_ARSENAL_SP_01].mag=0;a.weapons[W_M320].mag=0;
    Grenade mismatch;mismatch.impact=true;mismatch.sourceWeapon=W_ARSENAL_SP_01;mismatch.pos={0,1.4f,-.6f};mismatch.vel={0,0,-50};mismatch.fuse=3.8f;
    a.throwSubmit(mismatch);a.grenadesList.push_back(mismatch);pump(220);
    bool wronglyAccepted=false;for(const auto& round:host.grenadesList)wronglyAccepted|=round.requestId==mismatch.requestId&&round.throwOwner==a.net.myId();
    check("specialty launcher: weapon mismatch is rejected and refunds the original launcher after switching",!wronglyAccepted&&a.weapons[W_ARSENAL_SP_01].mag==1&&a.weapons[W_M320].mag==0);
    recover();a.curWeapon=W_ARSENAL_SP_01;a.weapons[W_ARSENAL_SP_01].armoryConfigured=false;a.weapons[W_ARSENAL_SP_01].mag=1;
    a.weapons[W_ARSENAL_SP_01].switchTimer=0;a.weapons[W_ARSENAL_SP_01].cooldown=0;pump(180);host.throwRate[a.net.myId()]=0;host.launcherFireRate[{a.net.myId(),W_ARSENAL_SP_01}]=0;
    const int beforePose=a.presentationShots;const int beforeAccuracy=a.hfx.stats.shotsFired;
    a.updateViewmodel(1.f/60);a.tryFire();pump(200);
    const auto* observer=b.net.findById(a.net.myId());
    check("specialty launcher: real firing publishes its pose to UDP observers without entering hitscan accuracy",a.presentationShots==beforePose+1&&a.hfx.stats.shotsFired==beforeAccuracy&&observer&&observer->presentation.shot==a.presentationShots);
    host.throwRate[a.net.myId()]=0;
    Grenade early;early.impact=true;early.sourceWeapon=W_ARSENAL_SP_01;early.pos={0,1.4f,-.6f};early.vel={0,0,-60};early.fuse=3.8f;
    a.throwSubmit(early);pump(140);bool acceptedEarly=false;
    for(const auto& round:host.grenadesList)acceptedEarly|=round.requestId==early.requestId&&round.throwOwner==a.net.myId();
    check("specialty launcher: host enforces the weapon cadence independently of generic request throttling",!acceptedEarly&&host.launcherFireRate[{a.net.myId(),W_ARSENAL_SP_01}]>.5f);
    a.curWeapon=W_M4;pump(240);Grenade hand;hand.pos={0,1.4f,-.6f};hand.fuse=1.5f;
    a.throwSubmit(hand);a.grenadesList.push_back(hand);pump(180);bool acceptedHand=false;
    for(const auto& round:host.grenadesList)acceptedHand|=round.requestId==hand.requestId&&round.throwOwner==a.net.myId()&&!round.impact;
    check("specialty launcher: its cooldown does not delay a subsequent hand grenade",acceptedHand&&host.launcherFireRate[{a.net.myId(),W_ARSENAL_SP_01}]>0);
    a.curWeapon=W_M4;recover();
    for(int mode:{MODE_SURVIVAL,MODE_ZOMBIE,MODE_DEATHMATCH,MODE_EXTRACTION}) {
        for(auto g:games)g->gameMode=(GameMode)mode;recover();
        int h=host.throwDetonations,ca=a.throwDetonations,cb=b.throwDetonations;
        toss(host,GT_FRAG,.45f);pump(150);
        check("host grenade exists once on both clients before detonation",a.grenadesList.size()==1 && b.grenadesList.size()==1);
        pump(650);
        check("host frag detonates once everywhere, self damage on / co-op friendly damage off",host.throwDetonations==h+1 && a.throwDetonations==ca+1 && b.throwDetonations==cb+1 && host.player.health<100 && a.player.health==100 && b.player.health==100);
        recover();h=host.throwDetonations;ca=a.throwDetonations;
        toss(a,GT_FRAG,.45f);pump(150);check("client request creates one host entity and reconciles predicted visual",host.grenadesList.size()==1 && a.grenadesList.size()==1 && b.grenadesList.size()==1 && a.grenadesList[0].throwId>0);
        pump(650);
        if(mode==MODE_EXTRACTION)logLine("[lantest] isolated Extraction client blast health=%.3f/%.3f/%.3f host slot shields=%.3f/%.3f/%.3f",host.player.health,a.player.health,b.player.health,
            host.exLife.slots[host.net.myId()].shield,host.exLife.slots[a.net.myId()].shield,host.exLife.slots[b.net.myId()].shield);
        check("client frag damage occurs only after host detonation",host.throwDetonations==h+1 && a.throwDetonations==ca+1 && a.player.health<100 && host.player.health==100 && b.player.health==100);
    }
    recover();b.player.yaw=PI;pump(200);toss(a,GT_FLASH);pump(550);
    check("client flash affects host and teammate despite friendly-fire protection",host.flashBlind>0 && b.flashBlind>0 && host.player.health==100 && b.player.health==100);
    check("looking away reduces flash exposure",host.flashBlind>b.flashBlind);
    recover();host.colliders.push_back(AABB{Vec3(-5,0,-1.2f),Vec3(5,5,-.8f)});host.buildCollisionGrid();toss(host,GT_FLASH);pump(550);
    check("solid cover blocks flash for every peer",host.flashBlind==0 && a.flashBlind==0 && b.flashBlind==0);
    recover();host.colliders.push_back(AABB{Vec3(-5,0,-1.2f),Vec3(5,5,-.8f)});host.buildCollisionGrid();toss(host,GT_FRAG);pump(550);
    check("solid cover blocks blast damage",host.player.health==100);
    recover();a.state=ST_PAUSE;toss(host,GT_FLASH);pump(550);check("paused clients still receive flash exposure",a.flashBlind>0);
    recover();host.net.setTestImpairment(.25f,.25f,171);a.net.setTestImpairment(.25f,.25f,172);b.net.setTestImpairment(.25f,.25f,173);
    int h=host.throwDetonations,ca=a.throwDetonations,cb=b.throwDetonations;
    toss(host,GT_FLASH,.7f);toss(a,GT_FRAG,.7f);toss(b,GT_SMOKE,.7f);pump(3600);
    check("simultaneous throws survive 25% loss/dup with exactly one detonation each",host.throwDetonations==h+3 && a.throwDetonations==ca+3 && b.throwDetonations==cb+3);
    check("loss cannot create a phantom grenade or duplicate smoke volume",host.grenadesList.empty() && a.grenadesList.empty() && b.grenadesList.empty() && host.smokes.size()==1 && a.smokes.size()==1 && b.smokes.size()==1);
    for(auto g:games)g->net.setTestImpairment(0,0);
    int oldId=b.net.myId();b.net.leave();pump(250);check("departed peer is removed from host roster",!host.net.findById(oldId));
    b.throwReset();b.smokes.clear();b.net.beginJoin(port,"127.0.0.1","LAN_REJOIN");pump(800);
    check("late join/rejoin receives active smoke with elapsed lifetime",b.net.status()==NET_READY && b.net.myId()!=oldId && b.smokes.size()==1 && b.smokes[0].age>1);
    recover();Grenade soldier;soldier.owner=1;soldier.pos=Vec3(0,1,-2);soldier.fuse=.3f;soldier.dmg=52;soldier.radius=6;host.grenadesList.push_back(soldier);pump(650);
    logLine("[lantest] isolated soldier blast health=%.3f/%.3f/%.3f",host.player.health,a.player.health,b.player.health);
    check("soldier grenade uses shared lifecycle and damages all participants",host.player.health<100 && a.player.health<100 && b.player.health<100);
    recover();int launcher=0;for(int i=0;i<WEAPON_COUNT;i++)if(WEAPONS[i].kind==2){launcher=i;break;}a.curWeapon=launcher;pump(150);
    Grenade round;round.impact=true;round.pos=Vec3(0,.2f,-.5f);round.vel=Vec3(0,-20,0);round.fuse=4;round.origin=round.pos;round.armDist=3;round.radius=7.2f;round.dmg=6552;
    h=host.throwDetonations;ca=a.throwDetonations;a.throwSubmit(round);a.grenadesList.push_back(round);pump(650);
    check("launcher inside arming distance replicates a dud without damage",host.throwDetonations==h+1 && a.throwDetonations==ca+1 && a.player.health==100 && host.player.health==100);
    recover();toss(host,GT_FRAG,1);pump(120);int epoch=host.throwEpoch;host.resetGame();host.state=ST_PLAY;host.player.pos=Vec3();pump(400);
    check("new match epoch clears old projectiles and flash/smoke state",host.throwEpoch>epoch && a.throwEpoch==host.throwEpoch && b.throwEpoch==host.throwEpoch && a.grenadesList.empty() && b.grenadesList.empty() && a.smokes.empty());
    // A fresh PvP lobby verifies the actual non-co-op team policy, not only the Game mode label.
    // Begin the new lobby in its actual mode. Joining while still labelled
    // Extraction lets campaign life packets/callbacks alter this blast fixture.
    for(auto g:games){flat(*g);g->gameMode=MODE_DEATHMATCH;}
    check("start real PvP lobby",host.net.host(port,false,0,"PVP_HOST"));host.throwReset();
    a.net.beginJoin(port,"127.0.0.1","PVP_ONE");b.net.beginJoin(port,"127.0.0.1","PVP_TWO");pump(700);recover();
    check("fresh PvP blast fixture has no campaign damage owner or stale health",
        !host.net.damageAuthority&&!a.net.damageAuthority&&!b.net.damageAuthority&&
        host.player.health==100&&a.player.health==100&&b.player.health==100);
    auto ap=host.net.findById(a.net.myId());auto bp=host.net.findById(b.net.myId());
    if(ap&&bp){ap->team=1;bp->team=0;}
    logLine("[lantest] isolated TDM before blast hp=%.3f/%.3f/%.3f teams=%d/%d/%d alive=%d/%d/%d managed=%d hook=%d shields=%.3f/%.3f/%.3f",
        host.player.health,a.player.health,b.player.health,host.net.myTeam(),ap?ap->team:-1,bp?bp->team:-1,
        host.player.health>0,ap?ap->alive:0,bp?bp->alive:0,host.pvpOn(),(bool)host.net.damageAuthority,host.spawnShield,a.spawnShield,b.spawnShield);
    toss(host,GT_FRAG);pump(550);
    logLine("[lantest] isolated TDM after blast hp=%.3f/%.3f/%.3f",host.player.health,a.player.health,b.player.health);
    check("TDM blast hurts opposing player and self, protects teammate",a.player.health<100 && host.player.health<100 && b.player.health==100);
    recover();host.net.setFfa(true);toss(a,GT_FRAG);pump(550);
    check("FFA client grenade hurts host and other client regardless of team",host.player.health<100 && a.player.health<100 && b.player.health<100);
    float hp=host.player.health;pump(450);check("reliable damage is not applied twice after acknowledgement",std::fabs(hp-host.player.health)<.01f);
    recover();a.curWeapon=launcher;host.player.pos=Vec3(0,0,-6);b.player.pos=Vec3(10,0,0);pump(200); // keep the other FFA player's capsule out of the muzzle/arming zone
    round=Grenade();round.impact=true;round.pos=Vec3(0,1.2f,-.5f);round.vel=Vec3(0,0,-58);round.fuse=4;round.radius=7.2f;round.dmg=6552;round.origin=round.pos;round.armDist=3;
    a.throwSubmit(round);a.grenadesList.push_back(round);pump(550);
    check("armed client launcher hits a remote player capsule and applies blast",host.player.health<100 && host.grenadesList.empty() && a.grenadesList.empty());
    recover();Enemy victim;victim.pos=Vec3(0,0,-2);victim.health=victim.maxHealth=500;victim.netId=91;victim.passive=true;host.enemies.push_back(victim);
    toss(a,GT_FRAG);pump(550);host.netSendBots();pump(180);b.syncNetBots();
    check("one host blast resolves AI and player damage together",host.enemies[0].health<500 && host.player.health<100 && b.player.health<100);
    check("blast-damaged AI health reaches the observing client",!b.enemies.empty() && std::fabs(b.enemies[0].health-host.enemies[0].health)<.2f);
    recover();a.grenades=2;Grenade invalid;invalid.pos=Vec3(500,1,0);invalid.fuse=1;a.throwSubmit(invalid);a.grenadesList.push_back(invalid);pump(450);
    check("out-of-range request rejected, pending visual removed and ammo refunded",host.grenadesList.empty() && a.grenadesList.empty() && a.grenades==3);
    recover();
    SOCKET attacker=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    auto raw=[&](const sockaddr_in& to,const std::string& line){sendto(attacker,line.c_str(),(int)line.size(),0,(const sockaddr*)&to,sizeof to);};
    auto recipient=host.net.findById(a.net.myId());
    if(recipient){
        sockaddr_in dest{};dest.sin_family=AF_INET;dest.sin_port=htons((u_short)port);dest.sin_addr.s_addr=inet_addr("127.0.0.1");
        raw(recipient->addr,"DMG "+std::to_string(a.net.myId())+" 99 0 0");
        raw(recipient->addr,"P 1 0 900 0 900 0 0 100 1 0 0 0 FAKE 0 99999 999");
        raw(recipient->addr,"T 2147483640\nB 99 0 1 1 1 0 100 1 0");
        raw(dest,"HB "+std::to_string(a.net.myId())+" 91 999 0");
        raw(dest,"HP "+std::to_string(a.net.myId())+" 1 99 0");
        pump(250);auto remote=a.net.findById(1);
        check("foreign endpoint cannot inject damage, movement, or bot snapshot ticks",a.player.health==100 && host.player.health==100 && remote && std::fabs(remote->x)<.01f && a.net.botRepl().lastTick!=2147483640);
    }else check("find client endpoint for authentication checks",false);
    closesocket(attacker);
    recover();toss(a,GT_FRAG,.7f);pump(150);oldId=a.net.myId();a.net.leave();pump(900);
    check("in-flight grenade survives thrower disconnect and still resolves on host",!host.net.findById(oldId) && host.player.health<100 && b.player.health<100 && host.grenadesList.empty());
    for(auto g:games){g->net.leave();g->gameMode=MODE_SURVIVAL;g->resetGame();}
    logLine("[lantest] end: %d pass, %d fail",passed,failed);return failed;
}
