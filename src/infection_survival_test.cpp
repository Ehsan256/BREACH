// --infection-survival-test: the Bell and Hunter's Hour.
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
    // ---- options
    check("both are on by default and have their own switch",INFECTION_EXTRAS_DEFAULT==215&&(INFECTION_EXTRAS_DEFAULT&IXR_BELL)&&(INFECTION_EXTRAS_DEFAULT&IXR_HOUR));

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
    check("no blackout or howl",!ask('O')&&!ask('H'));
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
    round(INFECTION_RUNNER);
    {
        auto& r=g.pvpm.infection;r.bell.ringer=5;r.bell.progress=.625f;r.bell.uses=1;r.bell.serial=1;r.bell.until=g.pvpm.t+7;r.hour.serial=3;r.hour.until=g.pvpm.t+4;r.hour.calm=r.elapsed+4;
        auto base=g.pvpm.snapshot();base.map=g.mapIndex;base.seq=900;const auto wire=pvpEncodeState(base);PvpSnapshot got;
        check("a snapshot with everything decodes",pvpDecodeState(wire.c_str(),got));
        const auto& b=got.infection.bell;const auto& h=got.infection.hour;
        check("the Bell round trips",b.placed&&b.uses==1&&b.ringer==5&&b.serial==1&&std::fabs(b.progress-.625f)<.002f&&std::fabs(b.until-r.bell.until)<.05f&&length(b.pos-bellAt)<.02f);
        check("Hunter's Hour round trips",h.serial==3&&std::fabs(h.until-r.hour.until)<.05f&&std::fabs(h.calm-r.hour.calm)<.05f);
        auto rejected=[&](auto corrupt){auto bad=base;corrupt(bad);PvpSnapshot out;return !pvpDecodeState(pvpEncodeState(bad).c_str(),out);};
        check("endless silence is rejected",rejected([&](PvpSnapshot& s){s.infection.bell.until=s.t+100;}));
        check("extra rings are rejected",rejected([&](PvpSnapshot& s){s.infection.bell.uses=9;}));
        check("an endless hunt is rejected",rejected([&](PvpSnapshot& s){s.infection.hour.until=s.t+100;}));
        auto crowd=base;while(crowd.pl.size()<8){auto p=crowd.pl[1];p.id=int(crowd.pl.size())+1;crowd.pl.push_back(p);}
        for(auto& p:crowd.pl){p.infection.flaresUsed=INFECTION_FLARES;for(auto& f:p.infection.flares){f.born=g.pvpm.t-1;f.flight=.7f;f.arc=1;f.start=f.end={-123.4f,12.3f,432.1f};}}
        const auto full=pvpEncodeState(crowd);logLine("[infection-survival] crowded snapshot is %d characters",int(full.size()));
        check("eight players and all flares stay within 7200 characters",full.size()<=7200&&pvpDecodeState(full.c_str(),got));
    }

    // ---- a place for the Bell on every map
    int maps=0,fine=0;
    for(int id=0;id<mapDefCount();++id){
        if(!infectionMapSupported(id))continue;
        ++maps;g.pvpStop();g.mapIndex=id;g.buildLevel();
        Vec3 at;const DWORD began=GetTickCount();const bool found=g.infectionBellPlace(at);const DWORD took=GetTickCount()-began;
        bool ok=found&&!g.circleBlocked(at.x,at.z,at.y,.6f,2.3f,.1f);
        logLine("[infection-survival] %s bell at %.1f %.1f %.1f in %d ms%s",mapDef(id).key,at.x,at.y,at.z,int(took),ok?"":" PROBLEM");
        fine+=ok&&took<400;
    }
    char label[96];std::snprintf(label,sizeof label,"every infection map has room for the Bell (%d of %d)",fine,maps);check(label,maps>=7&&fine==maps);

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
            // With no person among the humans, a bot walks to the Bell and rings it.
            auto* me=h.pvpm.find(human);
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
        }
        for(auto* x:{&h,&c}){x->pvpStop();x->net.leave();x->audio.shutdown();}
    }
    cleanup();logLine("[infection-survival] summary %d passed %d failed",passed,failed);return failed;
}
