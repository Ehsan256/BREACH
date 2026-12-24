// --infection-survival-test: the decoy heart, the Bell and Hunter's Hour.
// First on a flat synthetic arena with exact distances and times, then the places
// on every real infection map, then a real host and client over UDP.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"
#include "net_pvp_snapshot.h"

int runInfectionSurvivalTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-survival] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;settingsDefaultKeys();
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    auto cleanup=[&](){g.pvpStop();g.net.leave();g.audio.shutdown();g_set=settings;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.pvpBotCount=0;
    check("host binds",g.net.host(0,false,map->id,"SURVIVAL_TEST"));
    for(int id=2;id<=6;++id){NetPlayer p;p.id=id;p.name="PEER"+std::to_string(id);p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
    const int me=g.pvpLocalId();check("local host is player one",me==1);if(me!=1){cleanup();return failed;}

    auto who=[&](int id){return g.pvpm.find(id);};
    auto place=[&](int id,Vec3 pos){
        auto* p=who(id);p->pos=pos;
        if(auto* n=g.net.findById(id)){n->x=n->rx=pos.x;n->y=n->ry=pos.y;n->z=n->rz=pos.z;n->yaw=n->rYaw=n->pitch=0;n->alive=true;n->pvpLife=n->ownerLife=p->life;n->weapon=W_M4;}
        if(id==me){g.player.pos=pos;g.player.vel={};g.player.yaw=g.player.pitch=0;g.player.onGround=true;g.pvpAppliedLife=p->life;}
    };
    auto step=[&](float seconds,float dt=.05f){
        for(float left=seconds;left>.0001f;left-=dt){const float d=std::min(dt,left);g.pvpm.t+=d;g.pvpm.infection.elapsed+=d;g.gameTime+=d;
            g.infectionPowersUpdate(d);g.infectionExtrasUpdate(d);g.infectionShapeUpdate();g.infectionMindUpdate();g.infectionWarpPending.clear();}
    };
    auto arena=[&](){
        g.colliders.clear();g.ballisticWorld.clear();g.ramps.clear();g.trav.clear();g.enemies.clear();
        g.bounds={-600,600,-600,600};g.colliders.push_back({{-600,-2,-600},{600,0,600}});g.buildCollisionGrid();
    };
    auto role=[&](int id,bool infected,int kind){
        auto* p=who(id);p->team=infected?INFECTION_INFECTED:INFECTION_SURVIVOR;p->infection.kind=p->infection.selected=kind;
        p->health=g.pvpm.infectionHealth(id);p->alive=p->connected=p->present=true;p->protectUntil=0;p->armor=0;
    };
    const Vec3 bellAt(50,0,50);
    // Player 2 (and 3) are infected, the others human and far apart; the Bell stands at a known spot.
    auto round=[&](int kind,int second=INFECTION_RUNNER){
        g.clearGameplayInput();g.matchApplied=matchset::Config();
        g.pvpStart(PVP_INFECTION);g.pvpm.infectionStarters={1,3,4,5,6};g.pvpUpdate(10.f);arena();
        g.pvpm.infection.first=g.pvpm.infection.last=-1;
        for(int id=1;id<=6;++id){role(id,id==2||id==3,id==2?kind:second);place(id,{100.f+id*20,0,100});}
        place(2,{0,0,0});place(3,{0,0,200});
        auto& r=g.pvpm.infection;r.bell=InfectionBell();r.bell.placed=true;r.bell.pos=bellAt;r.hour={};r.elapsed=20;r.hour.calm=20;g.pvpm.timeLeft=280;
        g.infectionWarpPending.clear();step(.05f);
    };
    auto heartOf=[&](int id)->InfectionHeart&{return who(id)->infection.heart;};
    int request=0;
    auto throwHeart=[&](int id){return g.infectionFieldAction(id,g.pvpm.epoch,who(id)->life,'h',++request);};
    auto untilHuman=[&](int id){step(std::max(0.f,heartOf(id).rises()-g.pvpm.t)+.1f);};
    auto beside=[&](int zombie,int owner){float h;place(zombie,g.infectionHeartFeet(heartOf(owner),h)+Vec3(0,0,1.5f));};

    // ---- options
    check("all three are on by default and have their own switch",INFECTION_EXTRAS_DEFAULT==247&&(INFECTION_EXTRAS_DEFAULT&IXR_HEART)&&(INFECTION_EXTRAS_DEFAULT&IXR_BELL)&&(INFECTION_EXTRAS_DEFAULT&IXR_HOUR));

    // ---- decoy heart
    round(INFECTION_RUNNER);request=0;
    check("a human throws a heart",throwHeart(4)&&heartOf(4).used==1&&heartOf(4).live(g.pvpm.t));
    check("in the air it is not a human yet",!heartOf(4).human(g.pvpm.t)&&!g.infectionHeartActor(INFECTION_HEART_ID+4));
    untilHuman(4);
    check("after landing a fake human stands there",heartOf(4).human(g.pvpm.t)&&g.infectionHeartActor(INFECTION_HEART_ID+4));
    check("the route has several legs on open ground",heartOf(4).legs==5);
    {
        const auto& h=heartOf(4);float travelled=0,fastest=0;Vec3 was=h.spot(h.rises(),travelled);travelled=0;
        for(float t=h.rises()+.05f;t<h.ends;t+=.05f){float yaw;const Vec3 at=h.spot(t,yaw);const float d=length(at-was);travelled+=d;fastest=std::max(fastest,d/.05f);was=at;}
        check("it runs at a human pace without teleporting",travelled>25&&fastest<INFECTION_HEART_SPEED*1.1f);
        check("it shoots again and again",h.shots(h.rises())==0&&h.shots(h.ends)>=12);
    }
    std::vector<NetPlayer> actors;g.infectionHeartActors(actors);
    check("it is drawn as one human body with a gun",actors.size()==1&&actors[0].id==INFECTION_HEART_ID+4&&actors[0].alive&&actors[0].team==INFECTION_SURVIVOR&&WEAPONS[actors[0].weapon].kind==0);
    check("a second heart waits until the first is gone",!throwHeart(4)&&heartOf(4).used==1);
    place(2,{0,0,0});
    check("a claw from far away does not count",!g.infectionFieldAction(2,g.pvpm.epoch,who(2)->life,'x',4)&&!g.pvpm.infectionStunned(2));
    beside(5,4);
    check("a human cannot set it off",!g.infectionFieldAction(5,g.pvpm.epoch,who(5)->life,'x',4)&&heartOf(4).human(g.pvpm.t));
    const int score=who(4)->score;beside(2,4);
    check("an infected claws it",g.infectionFieldAction(2,g.pvpm.epoch,who(2)->life,'x',4));
    check("and is stunned for three seconds",g.pvpm.infectionStunned(2)&&std::fabs(who(2)->infection.stunUntil-g.pvpm.t-3)<.01f&&g.pvpm.infectionSpeed(2)==0);
    check("and lit up for everyone",g.pvpm.infectionLit(2)&&!g.pvpm.infectionLit(3));
    check("the decoy is gone and the thrower is paid",!heartOf(4).live(g.pvpm.t)&&heartOf(4).hitBy==2&&who(4)->score>score);
    check("it cannot be struck twice",!g.infectionFieldAction(3,g.pvpm.epoch,who(3)->life,'x',4));
    step(3.1f);check("the stun ends before the light",!g.pvpm.infectionStunned(2)&&g.pvpm.infectionLit(2));
    step(3.1f);check("the light ends after six seconds",!g.pvpm.infectionLit(2));
    check("the second heart can be thrown",throwHeart(4)&&heartOf(4).used==2);
    untilHuman(4);step(9.7f);check("it lasts ten seconds",heartOf(4).human(g.pvpm.t));
    step(.4f);check("then it fades without harm",!heartOf(4).live(g.pvpm.t)&&heartOf(4).hitAt==0&&!g.pvpm.infectionStunned(2));
    check("two per match, no third",!throwHeart(4)&&heartOf(4).used==2);
    check("an infected cannot throw one",!throwHeart(2)&&heartOf(2).used==0);
    round(INFECTION_RUNNER);request=0;g.pvpm.infection.extras&=~IXR_HEART;
    check("the host switch removes the heart",!throwHeart(4)&&heartOf(4).used==0&&!g.infectionGearAvailable(IGEAR_HEART));
    round(INFECTION_RUNNER);request=0;
    for(const auto& w:{std::pair<Vec3,Vec3>{{178,0,98},{182,5,98.3f}},{{178,0,101.7f},{182,5,102}},{{178,0,98},{178.3f,5,102}},{{181.7f,0,98},{182,5,102}}})g.colliders.push_back({w.first,w.second});
    g.buildCollisionGrid();
    if(throwHeart(4)){
        bool inside=true;const auto& h=heartOf(4);
        for(float t=h.rises();t<h.ends;t+=.05f){float yaw;const Vec3 at=h.spot(t,yaw);inside&=at.x>178.3f&&at.x<181.7f&&at.z>98.3f&&at.z<101.7f&&std::fabs(at.y)<.1f;}
        check("in a small closed room the fake human never leaves through a wall",inside);
    }else check("in a small closed room the fake human never leaves through a wall",false);
    // The keys: Y reaches the heart, the grenade key throws it, a claw key press finds it.
    round(INFECTION_RUNNER);g.player.pitch=0;g.gameTime+=5;g.infectionFieldInput();
    for(int i=0;i<4&&g.infectionGear!=IGEAR_HEART;++i){g.pressed['Y']=true;g.infectionFieldInput();g.clearGameplayInput();}
    check("Y selects the decoy heart",g.infectionGear==IGEAR_HEART);
    g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.clearGameplayInput();
    check("the grenade key throws it",heartOf(me).used==1&&who(me)->infection.flaresUsed==0);
    untilHuman(me);role(me,true,INFECTION_RUNNER);
    {
        float yaw;const Vec3 at=g.infectionHeartFeet(heartOf(me),yaw);place(me,at+Vec3(0,0,1.6f));g.player.eye=1.6f;
        g.meleeStruck=true;g.meleeStrike();
        check("a real claw swing sets it off",g.pvpm.infectionStunned(me)&&heartOf(me).hitBy==me);
    }

    // Powers cannot tell it apart: they mark it like a human, and using one on it springs the trap.
    auto trap=[&](int kind){
        round(kind);place(2,{0,0,0});place(4,{0,0,-20});place(3,{0,0,200});
        auto& h=heartOf(4);h={};h.used=1;h.legs=1;h.route[0]={0,0,-6};h.path.start=h.path.end={0,.09f,-6};h.path.born=g.pvpm.t-2;h.path.flight=.5f;h.ends=g.pvpm.t+8;
    };
    auto use=[&](char action,int a=0,int b=0,int c=0){g.infectionFieldAction(2,g.pvpm.epoch,who(2)->life,action,a,b,c);};
    auto sprung=[&]{return g.pvpm.infectionStunned(2)&&g.pvpm.infectionLit(2)&&heartOf(4).hitBy==2;};
    trap(INFECTION_MIND_CONTROLLER);use('Q',0,-100,1);check("mind control locks onto the decoy instead of the human behind it",sprung()&&!g.infectionMindControlled(4));
    trap(INFECTION_SWAPPER);use('Y',0,-100,1);check("a swap with the decoy springs it",sprung()&&who(2)->infection.swap.until==0);
    trap(INFECTION_LEASH);use('c',0,-100,1);step(1.5f);check("a chain thrown at the decoy springs it",sprung()&&!g.pvpm.infectionChainOn(4));
    trap(INFECTION_KNIGHTMARE);use('K',0,-60);check("a hook in the decoy springs it",sprung()&&!g.infectionGrappleActive(2));
    trap(INFECTION_TELEPORTER);use('T',1);check("a blink goes to the decoy",who(2)->infection.teleportTarget==INFECTION_HEART_ID+4&&length(g.infectionHostBody(2)-Vec3(0,0,-6))<3.5f);
    {auto snap=g.pvpm.snapshot();snap.map=g.mapIndex;snap.seq=801;PvpSnapshot got;check("clients accept a blink to a decoy",pvpDecodeState(pvpEncodeState(snap).c_str(),got));}
    trap(INFECTION_SPITTER);{const Vec3 aim(0,.8f,-6);g.infectionLaunchSpit(2,g.pvpm.epoch,who(2)->life,1,&aim);bool splashed=false;
        for(int i=0;i<100&&!splashed;++i){g.pvpm.t+=.02f;g.gameTime+=.02f;g.infectionSpitUpdate(.02f);for(const auto& s:g.pvpm.infection.spit)splashed|=s.impact>=0&&s.pos.z>-6.2f;}
        check("poison splashes on the decoy",splashed);}
    trap(INFECTION_RUNNER);who(2)->infection.litUntil=g.pvpm.t+5;const int lifeNow=who(2)->life;g.infectionChooseClass(2,g.pvpm.epoch,lifeNow,INFECTION_HARPY);
    check("changing form does not shake off the light",who(2)->alive&&who(2)->life==lifeNow);

    // ---- the Bell
    auto ringFor=[&](int id,float seconds){for(float t=0;t<seconds-.001f;t+=.1f){g.infectionFieldAction(id,g.pvpm.epoch,who(id)->life,'b');step(.1f);}};
    auto& bell=g.pvpm.infection.bell;
    round(INFECTION_KNIGHTMARE);place(4,bellAt+Vec3(1.5f,0,0));
    ringFor(4,3.6f);check("the Bell needs four full seconds",!g.pvpm.infectionBellOn()&&bell.progress>.8f&&bell.ringer==4);
    step(1.f);check("letting go loses progress and frees the rope",bell.ringer==0&&bell.progress<.8f&&bell.progress>0);
    step(3.f);check("and it runs down to nothing",bell.progress==0);
    ringFor(4,4.2f);
    check("four seconds make it toll",g.pvpm.infectionBellOn()&&bell.uses==1&&bell.serial==1);
    check("every infected is silenced, no human is",g.pvpm.infectionSilenced(2)&&g.pvpm.infectionSilenced(3)&&!g.pvpm.infectionSilenced(4));
    place(2,{0,0,0});place(5,{0,0,-1.4f});who(2)->infection.nextStrike=0;
    {const float had=who(5)->health;const bool clawed=g.pvpDamage(2,5,1,false,{0,0,0},-2);
    check("a silenced infected still moves and claws",g.pvpm.infectionSpeed(2)>0&&!g.pvpm.infectionStunned(2)&&clawed&&(!who(5)->alive||who(5)->team==INFECTION_INFECTED||who(5)->health<had));}
    ringFor(4,4.2f);check("it cannot be rung again while it lasts",bell.uses==1&&bell.serial==1);
    step(8.f);check("powers return after twelve seconds",!g.pvpm.infectionBellOn());
    ringFor(4,4.2f);check("the second ring works",bell.uses==0&&bell.serial==2&&g.pvpm.infectionBellOn());
    step(12.2f);ringFor(4,5);check("there is no third ring",bell.serial==2&&!g.pvpm.infectionBellOn());
    round(INFECTION_RUNNER);place(4,bellAt+Vec3(4.f,0,0));ringFor(4,5);check("it is out of reach at four metres",bell.progress==0&&bell.serial==0);
    place(2,bellAt+Vec3(1,0,0));ringFor(2,5);check("an infected cannot ring it",bell.serial==0);
    place(4,bellAt+Vec3(1.5f,0,0));place(5,bellAt+Vec3(-1.5f,0,0));
    for(float t=0;t<2;t+=.1f){for(int id:{4,5})g.infectionFieldAction(id,g.pvpm.epoch,who(id)->life,'b');step(.1f);}
    check("two people do not ring it faster",bell.progress>.4f&&bell.progress<.56f);
    round(INFECTION_RUNNER);place(me,bellAt+Vec3(1.5f,0,0));g.gameTime+=5;
    for(int i=0;i<84;++i){g.keys['E']=true;g.infectionFieldInput();step(.05f);}g.clearGameplayInput();
    check("holding E beside it rings it",bell.serial==1);

    // Each power, asked for the way a key press asks.
    auto toll=[&](){bell.ringer=4;g.infectionBellToll();};
    auto ask=[&](char action,int a=0,int b=0,int c=0){return g.infectionFieldAction(2,g.pvpm.epoch,who(2)->life,action,a,b,c);};
    round(INFECTION_SWAPPER);place(4,{0,0,-20});toll();ask('Y',0,-4,1);check("no swap",who(2)->infection.swap.until==0);
    round(INFECTION_SWAPPER);place(4,{0,0,-20});ask('Y',0,-4,1);const bool winding=who(2)->infection.swap.until>0;toll();step(1.3f);
    check("a swap being cast is cancelled",winding&&who(2)->infection.swap.used==0);
    round(INFECTION_LEASH);place(4,{0,0,-6});toll();ask('c',0,-4,1);check("no chain",who(2)->infection.leash.phase==ILP_NONE);
    round(INFECTION_LEASH);place(4,{0,0,-6});ask('c',0,-4,1);step(1.2f);const bool held=who(2)->infection.leash.phase==ILP_HELD;toll();step(.1f);
    check("a chain that holds lets go",held&&who(2)->infection.leash.phase==ILP_NONE&&!g.pvpm.infectionChainOn(4));
    round(INFECTION_MIND_CONTROLLER);place(4,{0,0,-10});toll();ask('Q',0,-4,1);check("no mind control",!g.infectionMindControlled(4));
    round(INFECTION_MIND_CONTROLLER);place(4,{0,0,-10});ask('Q',0,-4,1);const bool taken=g.infectionMindControlled(4);toll();step(.1f);
    check("a controlled mind is freed",taken&&!g.infectionMindControlled(4)&&who(2)->infection.mind.until<=0);
    round(INFECTION_SCREAMER);toll();check("no scream",!ask('S'));
    round(INFECTION_SCREAMER);const bool screamed=ask('S')&&g.infectionScreamRemaining()>0;toll();check("a scream stops showing humans",screamed&&g.infectionScreamRemaining()==0);
    round(INFECTION_TELEPORTER);place(4,{0,0,-6});toll();ask('T',1);check("no teleport, and the client gets an answer",who(2)->infection.teleportSerial==0&&who(2)->infection.teleportResult==IT_UNAVAILABLE);
    round(INFECTION_SPITTER);toll();const Vec3 floor(0,0,-8);g.infectionLaunchSpit(2,g.pvpm.epoch,who(2)->life,1,&floor);
    check("no poison, and the client gets an answer",g.pvpm.infection.spit.empty()&&who(2)->infection.spitResult==IP_UNAVAILABLE);
    round(INFECTION_KNIGHTMARE);g.colliders.push_back({{-5,0,-20},{5,12,-19}});g.buildCollisionGrid();
    ask('K',0,200);const bool roped=g.infectionGrappleActive(2);toll();check("a flying hook lets go",roped&&!g.infectionGrappleActive(2));
    step(4.f);ask('K',0,200,who(2)->infection.grapple.serial);check("no hook",!g.infectionGrappleActive(2));
    step(9.f);ask('K',0,200,who(2)->infection.grapple.serial);check("the hook works again afterwards",g.infectionGrappleActive(2));
    round(INFECTION_SHAPE_SHIFTER);ask('D',1);const bool masked=g.infectionShapeHuman(2);toll();check("a disguise falls off",masked&&!g.infectionShapeHuman(2));
    {auto snap=g.pvpm.snapshot();snap.map=g.mapIndex;snap.seq=800;PvpSnapshot got;check("clients still accept the match after the disguise fell",pvpDecodeState(pvpEncodeState(snap).c_str(),got));}
    step(2.f);ask('D',2);check("and cannot be put on",!g.infectionShapeHuman(2));
    round(INFECTION_RUNNER);{InfectionSpit s;s.owner=2;g.pvpm.infection.spit.push_back(s);who(2)->infection.ambushUntil=g.pvpm.t+3;who(2)->infection.box.live=true;toll();
    check("poison, ambush and a placed Music Box end with the toll",g.pvpm.infection.spit.empty()&&who(2)->infection.ambushUntil==0&&!who(2)->infection.box.live);}
    round(INFECTION_RUNNER);toll();check("no Music Box",!ask('m',0,0)&&!who(2)->infection.box.used);
    check("no blackout, nest or howl",!ask('O')&&!ask('I')&&!ask('H'));
    round(INFECTION_RUNNER);who(2)->infection.wasFirst=true;g.pvpm.infection.powers.lastConversion=-70;
    ask('E');const bool alpha=g.pvpm.infection.powers.alpha==2;toll();step(.1f);check("an Alpha shrinks back",alpha&&g.pvpm.infection.powers.alpha!=2);
    round(INFECTION_RUNNER);role(me,true,INFECTION_KNIGHTMARE);toll();g.gameTime+=1;g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.clearGameplayInput();
    check("a silenced key press answers on screen instead of doing nothing",g.infectionMutedAt==g.gameTime);

    // ---- Hunter's Hour
    auto& hour=g.pvpm.infection.hour;
    round(INFECTION_RUNNER);const float usual=g.pvpm.infectionSpeed(2);
    step(60);check("the countdown is known to everybody",std::fabs(g.pvpm.infectionHourIn()-30)<.3f&&!g.pvpm.infectionHourOn());
    step(29.5f);check("not a moment early",!g.pvpm.infectionHourOn());
    step(1.f);check("ninety seconds without a loss start it",g.pvpm.infectionHourOn()&&hour.serial==1);
    check("the infected glow and slow down",g.pvpm.infectionLit(2)&&g.pvpm.infectionLit(3)&&!g.pvpm.infectionLit(4)&&std::fabs(g.pvpm.infectionSpeed(2)-usual*INFECTION_HOUR_SPEED)<.01f);
    {const int used=who(2)->infection.respawnsUsed,spent=g.pvpm.infection.ticketsUsed;g.pvpm.infectionKill(4,*who(2),W_M4);
    check("a death costs two lives",who(2)->infection.respawnsUsed==used+2&&g.pvpm.infection.ticketsUsed==spent+2&&who(2)->respawnAt>g.pvpm.t);}
    {auto* z=who(3);z->infection.respawnsUsed=g.pvpm.infection.respawnLimit-1;g.pvpm.infectionKill(4,*z,W_M4);
    check("the last life still brings them back once",z->infection.respawnsUsed==g.pvpm.infection.respawnLimit&&z->respawnAt>g.pvpm.t);}
    step(15.f);check("it ends after fifteen seconds",!g.pvpm.infectionHourOn()&&g.pvpm.infectionHourIn()>85);
    round(INFECTION_RUNNER);{const int used=who(2)->infection.respawnsUsed;g.pvpm.infectionKill(4,*who(2),W_M4);check("an ordinary death costs one life",who(2)->infection.respawnsUsed==used+1);}
    round(INFECTION_RUNNER);step(80);g.pvpm.infectionKill(2,*who(5),-2);
    check("losing a human starts the count again",g.pvpm.infectionHourIn()>89);step(20);check("and no hunt comes",!g.pvpm.infectionHourOn());
    round(INFECTION_RUNNER);g.pvpm.infection.extras&=~IXR_HOUR;step(100);check("the host switch removes it",!g.pvpm.infectionHourOn()&&g.pvpm.infectionHourIn()<0);

    // ---- the wire
    round(INFECTION_RUNNER);throwHeart(4);untilHuman(4);
    {
        auto& r=g.pvpm.infection;r.bell.ringer=5;r.bell.progress=.625f;r.bell.uses=1;r.bell.serial=1;r.bell.until=g.pvpm.t+7;r.hour.serial=3;r.hour.until=g.pvpm.t+4;r.hour.calm=r.elapsed+4;who(2)->infection.litUntil=g.pvpm.t+5;
        auto base=g.pvpm.snapshot();base.map=g.mapIndex;base.seq=900;const auto wire=pvpEncodeState(base);PvpSnapshot got;
        check("a snapshot with everything decodes",pvpDecodeState(wire.c_str(),got));
        const auto& b=got.infection.bell;const auto& h=got.infection.hour;
        check("the Bell round trips",b.placed&&b.uses==1&&b.ringer==5&&b.serial==1&&std::fabs(b.progress-.625f)<.002f&&std::fabs(b.until-r.bell.until)<.05f&&length(b.pos-bellAt)<.02f);
        check("Hunter's Hour round trips",h.serial==3&&std::fabs(h.until-r.hour.until)<.05f&&std::fabs(h.calm-r.hour.calm)<.05f);
        const PvpSnapshot::Pl *a=nullptr,*z=nullptr;for(const auto& p:got.pl){if(p.id==4)a=&p;if(p.id==2)z=&p;}
        bool same=a&&a->infection.heart.used==1&&a->infection.heart.legs==heartOf(4).legs;float y1=0,y2=0;
        if(a)for(float t=g.pvpm.t;t<heartOf(4).ends;t+=.1f)same&=length(a->infection.heart.spot(t,y1)-heartOf(4).spot(t,y2))<.12f;
        check("the fake human runs the same way on every screen",same);
        check("the light round trips",z&&std::fabs(z->infection.litUntil-who(2)->infection.litUntil)<.05f);
        auto rejected=[&](auto corrupt){auto bad=base;corrupt(bad);PvpSnapshot out;return !pvpDecodeState(pvpEncodeState(bad).c_str(),out);};
        auto pl=[&](PvpSnapshot& s,int id)->InfectionPlayer&{for(auto& p:s.pl)if(p.id==id)return p.infection;return s.pl[0].infection;};
        check("impossible heart counts are rejected",rejected([&](PvpSnapshot& s){pl(s,4).heart.used=9;}));
        check("a heart without end is rejected",rejected([&](PvpSnapshot& s){pl(s,4).heart.ends=s.t+500;}));
        check("a route outside the world is rejected",rejected([&](PvpSnapshot& s){pl(s,4).heart.route[1].x=1e6f;}));
        check("endless light is rejected",rejected([&](PvpSnapshot& s){pl(s,2).litUntil=s.t+100;}));
        check("endless silence is rejected",rejected([&](PvpSnapshot& s){s.infection.bell.until=s.t+100;}));
        check("extra rings are rejected",rejected([&](PvpSnapshot& s){s.infection.bell.uses=9;}));
        check("an endless hunt is rejected",rejected([&](PvpSnapshot& s){s.infection.hour.until=s.t+100;}));
        auto crowd=base;while(crowd.pl.size()<8){auto p=crowd.pl[1];p.id=int(crowd.pl.size())+1;crowd.pl.push_back(p);}
        for(auto& p:crowd.pl){p.infection.heart=heartOf(4);p.infection.litUntil=g.pvpm.t+5;p.infection.flaresUsed=INFECTION_FLARES;for(auto& f:p.infection.flares){f.born=g.pvpm.t-1;f.flight=.7f;f.arc=1;f.start=f.end={-123.4f,12.3f,432.1f};}}
        const auto full=pvpEncodeState(crowd);logLine("[infection-survival] crowded snapshot is %d characters",int(full.size()));
        check("eight hearts and all flares stay within 7200 characters",full.size()<=7200&&pvpDecodeState(full.c_str(),got));
    }

    // ---- a place for the Bell on every map
    int maps=0,fine=0,runs=0,stuck=0,still=0;
    for(int id=0;id<mapDefCount();++id){
        if(!infectionMapSupported(id))continue;
        ++maps;g.pvpStop();g.mapIndex=id;g.buildLevel();
        Vec3 at;const DWORD began=GetTickCount();const bool found=g.infectionBellPlace(at);const DWORD took=GetTickCount()-began;
        bool ok=found&&!g.circleBlocked(at.x,at.z,at.y,.6f,2.3f,.1f);
        int count=0;const auto* routes=infectionRoutes(id,count);
        for(int i=0;ok&&i<count;++i)ok=length(routes[i].approach[1]-at)>INFECTION_SIREN_REACH;
        logLine("[infection-survival] %s bell at %.1f %.1f %.1f in %d ms%s",mapDef(id).key,at.x,at.y,at.z,int(took),ok?"":" PROBLEM");
        fine+=ok&&took<400;
        // Fake humans on real floors: never inside a wall, never in the air.
        for(const Vec3& from:mapDef(id).ffaSpawns)for(int n=0;n<3;++n){
            InfectionHeart h;h.used=1;h.path.born=0;h.path.flight=.5f;h.route[0]=from;h.ends=h.rises()+INFECTION_HEART_SECONDS;
            h.route[0].y=g.groundHeightAt(from.x,from.z,.3f,from.y+.3f,.4f);
            if(g.circleBlocked(from.x,from.z,h.route[0].y,.36f,1.8f,.4f))continue;
            g.infectionHeartRoute(h);++runs;still+=h.legs<2;
            const float keep=g.pvpm.t;bool bad=false;
            for(float t=h.rises();t<h.ends&&!bad;t+=.1f){g.pvpm.t=t;float yaw;const Vec3 at=g.infectionHeartFeet(h,yaw);
                bad=g.circleBlocked(at.x,at.z,at.y,.25f,1.75f,.45f)||std::fabs(g.groundHeightAt(at.x,at.z,.3f,at.y+.3f,.3f)-at.y)>.32f;
                if(bad&&stuck<8)logLine("[infection-survival] %s decoy off at %.2f %.2f %.3f (ground %.3f, blocked %d; from %.2f %.2f %.3f legs %d t %.1f)",mapDef(id).key,at.x,at.z,at.y,g.groundHeightAt(at.x,at.z,.3f,at.y+.3f,.3f),int(g.circleBlocked(at.x,at.z,at.y,.25f,1.75f,.45f)),h.route[0].x,h.route[0].z,h.route[0].y,h.legs,t-h.rises());}
            g.pvpm.t=keep;stuck+=bad;
        }
    }
    char label[96];std::snprintf(label,sizeof label,"every infection map has room for the Bell (%d of %d)",fine,maps);check(label,maps>=20&&fine==maps);

    logLine("[infection-survival] %d decoy runs, %d bad, %d without room to run",runs,stuck,still);
    check("on real maps the fake human stays on the floor and out of walls",runs>200&&stuck==0&&still*10<runs);

    // ---- real bots
    {
        auto owned=std::make_unique<Game>();Game& h=*owned;
        h.mapIndex=map->id;h.gameMode=MODE_PRACTICE;h.buildLevel();h.resetGame();h.state=ST_PLAY;h.hostilesEnabled=false;h.demo=false;h.clearGameplayInput();
        h.pvpBotCount=4;h.botRosterCustom=false;h.difficulty=(Difficulty)2;
        const bool up=h.net.host(0,false,map->id,"BOTS")&&h.pvpStart(PVP_INFECTION);check("a round with bots starts",up);
        if(up){
            h.startPvpBots();h.pvpm.infectionStarters={h.pvpLocalId()};const int human=h.pvpLocalId();
            for(int i=0;i<400&&h.pvpm.infection.phase!=INFECTION_ACTIVE;i++){h.gameTime+=.05f;h.pvpUpdate(.05f);}
            h.colliders.clear();h.ballisticWorld.clear();h.ramps.clear();h.trav.clear();h.bounds={-70,70,-70,70};
            h.colliders.push_back({{-70,-2,-70},{70,0,70}});h.buildCollisionGrid();h.buildNavGrid();
            auto body=[&](int id)->Enemy&{for(auto& e:h.enemies)if(e.pvpBotId==id)return e;return h.enemies[0];};
            auto put=[&](int id,bool infected,Vec3 at){auto* p=h.pvpm.find(id);p->team=infected?INFECTION_INFECTED:INFECTION_SURVIVOR;p->infection.kind=p->infection.selected=INFECTION_RUNNER;
                p->alive=true;p->health=infected?h.pvpm.infectionHealth(id):100;p->protectUntil=0;p->pos=at;
                if(id==human){h.player.pos=at;h.player.vel={};}else{auto& e=body(id);e.alive=true;e.health=p->health;e.pos=at;e.vel={};e.yaw=0;e.path.clear();e.mind=BotMind();}};
            const int z=matchset::BOT_ID_BASE;
            auto run=[&](float seconds,auto each,auto done){for(float t=0;t<seconds&&!done();t+=1/30.f){each();h.gameTime+=1/30.f;h.frameTime=1/30.f;h.pvpUpdate(1/30.f);}};
            auto& r=h.pvpm.infection;auto quiet=[&]{r.elapsed=std::min(r.elapsed,30.f);r.hour.calm=r.elapsed;h.pvpm.timeLeft=200;};
            // The person stands nearer than the decoy; the bot still goes for the decoy.
            put(human,false,{11,0,0});put(z,true,{0,0,0});put(z+1,false,{60,0,60});put(z+2,false,{-60,0,60});put(z+3,false,{60,0,-60});
            r.extras&=~IXR_BELL;auto* me=h.pvpm.find(human);me->infection.heart={};
            check("the person throws a heart",h.infectionHeartThrow(*me,{11,0,0},normalize(Vec3(-1,0,-1))));
            auto& heart=me->infection.heart;std::vector<std::string> trace;float tracedAt=0;const Vec3 home{11,0,0};float closest=99;
            run(11,[&]{h.player.pos=me->pos=home;me->health=100;me->alive=true;quiet();if(!heart.human(h.pvpm.t)&&heart.hitAt==0){auto& e=body(z);e.pos={0,0,0};e.vel={};e.stuckT=e.jitterT=0;}if(heart.human(h.pvpm.t)){float yaw;const auto& e=body(z);const Vec3 at=h.infectionHeartFeet(heart,yaw);char line[240];std::snprintf(line,sizeof line,"%.1f: bot %.1f %.1f target %d speed %.1f decoy %.1f %.1f path %d/%d goal %.1f %.1f next %.1f %.1f miss %d",h.pvpm.t-heart.rises(),e.pos.x,e.pos.z,e.mind.target,length(e.vel),at.x,at.z,e.pathIdx,int(e.path.size()),e.pathGoal.x,e.pathGoal.z,e.pathIdx<int(e.path.size())?e.path[e.pathIdx].x:0.f,e.pathIdx<int(e.path.size())?e.path[e.pathIdx].z:0.f,int(e.goalLevelMiss));if(trace.empty()||h.pvpm.t-tracedAt>.2f){tracedAt=h.pvpm.t;trace.push_back(line);}closest=std::min(closest,length(h.infectionHeartFeet(heart,yaw)-body(z).pos));}},[&]{return heart.hitAt>0||(heart.landed()<h.pvpm.t&&!heart.live(h.pvpm.t));});
            logLine("[infection-survival] bots: decoy hit by %d, closest %.1f m, thrower team %d",heart.hitBy,closest,me->team);
            if(heart.hitBy!=z)for(const auto& line:trace)logLine("[infection-survival] %s",line.c_str());
            check("an infected bot goes for the decoy and claws it",heart.hitBy==z&&h.pvpm.infectionStunned(z)&&h.pvpm.infectionLit(z)&&me->team==INFECTION_SURVIVOR);
            // Survivor bots throw theirs at somebody who hunts them.
            put(human,false,{60,0,0});put(z,true,{0,0,0});put(z+1,false,{0,0,-9});
            auto* q=h.pvpm.find(z+1);q->infection.heart={};
            run(20,[&]{h.player.pos=me->pos={60,0,0};body(z+1).pos=q->pos={0,0,-9};q->health=100;q->alive=true;auto* a=h.pvpm.find(z);a->health=5000;a->infection.stunUntil=h.pvpm.t+1;quiet();},[&]{return q->infection.heart.used>0;});
            check("a survivor bot throws a decoy when hunted",q->infection.heart.used>0);
            // With no person among the humans, a bot walks to the Bell and rings it.
            r.extras|=IXR_BELL;r.bell=InfectionBell();r.bell.placed=true;r.bell.pos={-40,0,-40};
            put(human,true,{60,0,60});put(z,true,{60,0,-60});put(z+1,false,{-25,0,-30});put(z+2,false,{-20,0,-45});put(z+3,false,{0,0,-30});
            run(6,[&]{h.player.pos=me->pos={60,0,60};auto* a=h.pvpm.find(z);a->infection.stunUntil=h.pvpm.t+1;quiet();},[&]{return r.bell.serial>0;});
            check("bots do not ring it early in a round they are safe in",r.bell.serial==0||r.elapsed>=25);
            run(25,[&]{h.player.pos=me->pos={60,0,60};auto* a=h.pvpm.find(z);a->infection.stunUntil=h.pvpm.t+1;r.elapsed=40;r.hour.calm=40;h.pvpm.timeLeft=200;},[&]{return r.bell.serial>0;});
            for(const auto& e:h.enemies)if(e.pvpBotId)logLine("[infection-survival] bot %d at %.1f %.1f team %d target %d",e.pvpBotId,e.pos.x,e.pos.z,h.pvpm.find(e.pvpBotId)->team,e.mind.target);
            logLine("[infection-survival] bots: bell serial %d progress %.2f",r.bell.serial,r.bell.progress);
            check("a bot walks to the Bell and rings it",r.bell.serial==1);
            h.pvpStop();
        }
        h.net.leave();h.audio.shutdown();
    }

    // ---- host and client over a real socket
    {
        auto host=std::make_unique<Game>(),client=std::make_unique<Game>();Game& h=*host;Game& c=*client;
        for(auto* x:{&h,&c}){x->mapIndex=map->id;x->gameMode=MODE_PRACTICE;x->buildLevel();x->resetGame();x->state=ST_PLAY;x->hostilesEnabled=false;x->clearGameplayInput();}
        h.pvpBotCount=0;
        check("a second host binds",h.net.host(0,false,map->id,"BELL_HOST"));
        auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* x:{&h,&c}){x->frameTime=0;x->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
        auto advance=[&](float seconds,bool hold=false){for(int i=0;i<int(std::ceil(seconds/.02f));++i){for(auto* x:{&h,&c}){if(x==&c)x->keys['E']=hold;x->frameTime=.02f;x->update(.02f);}Sleep(2);}c.keys['E']=false;drain(120);};
        c.net.beginJoin(h.net.hostPort(),"127.0.0.1","BELL_CLIENT");drain(500);
        const bool joined=c.net.status()==NET_READY;check("the client joins",joined);
        if(joined){
            const int cid=c.net.myId();h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={cid};advance(10.5f);
            const bool human=c.pvpm.find(cid)&&c.pvpm.find(cid)->team==INFECTION_SURVIVOR&&c.pvpm.infection.phase==INFECTION_ACTIVE;
            check("the client is a human in a running round",human);
            const auto& cb=c.pvpm.infection.bell;const auto& hb=h.pvpm.infection.bell;
            check("both screens have the Bell in the same place",cb.placed&&hb.placed&&length(cb.pos-hb.pos)<.02f);
            c.player.pos=hb.pos+Vec3(0,0,1.4f);c.player.vel={};c.player.pitch=0;drain(250);
            advance(4.6f,true);
            check("the client rings it over the network",hb.serial==1&&cb.serial==1&&c.pvpm.infectionSilenced(h.net.myId()));
            c.infectionGear=IGEAR_HEART;c.pressed[g_set.key[ACT_GRENADE]]=true;c.infectionFieldInput();c.clearGameplayInput();advance(1.6f);
            const auto &hh=h.pvpm.find(cid)->infection.heart,&ch=c.pvpm.find(cid)->infection.heart;
            check("the client's heart lives on both sides",hh.used==1&&ch.used==1&&hh.human(h.pvpm.t)&&ch.human(c.pvpm.t)&&hh.legs==ch.legs);
            float yaw;h.player.pos=h.infectionHeartFeet(hh,yaw)+Vec3(0,0,1.2f);h.player.vel={};h.pvpm.find(h.net.myId())->pos=h.player.pos;
            h.infectionWorldSend('x',cid);drain(250);
            check("the client sees who fell for it",ch.hitBy==h.net.myId()&&c.pvpm.infectionStunned(h.net.myId())&&c.pvpm.infectionLit(h.net.myId()));
        }
        for(auto* x:{&h,&c}){x->pvpStop();x->net.leave();x->audio.shutdown();}
    }
    cleanup();logLine("[infection-survival] summary %d passed %d failed",passed,failed);return failed;
}
