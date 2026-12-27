// --infection-extras-test: Swapper, Music Box, camping and last-survivor rules on a hosted match.
// The host functions are driven directly on a flat synthetic arena, so every distance and time is exact.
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

int runInfectionExtrasTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-extras] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    auto cleanup=[&](){g.pvpStop();g.net.leave();g.audio.shutdown();g_set=settings;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.pvpBotCount=0;
    check("host binds",g.net.host(0,false,map->id,"EXTRAS_TEST"));
    for(int id=2;id<=6;++id){NetPlayer p;p.id=id;p.name="PEER";p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
    const int me=g.pvpLocalId();
    check("local host is player one",me==1);if(me!=1){cleanup();return failed;}

    auto who=[&](int id){return g.pvpm.find(id);};
    auto life=[&](int id){return who(id)->life;};
    auto at=[&](int id){return g.infectionHostBody(id);};
    // Every copy of a position the host might read has to agree.
    auto place=[&](int id,Vec3 pos){
        auto* p=who(id);p->pos=pos;
        if(auto* n=g.net.findById(id)){n->x=n->rx=pos.x;n->y=n->ry=pos.y;n->z=n->rz=pos.z;n->yaw=n->rYaw=n->pitch=0;n->alive=true;n->pvpLife=n->ownerLife=p->life;n->weapon=W_M4;}
        if(id==me){g.player.pos=pos;g.player.vel={};g.player.yaw=g.player.pitch=0;g.player.onGround=true;g.pvpAppliedLife=p->life;}
    };
    auto step=[&](float seconds,float dt=.05f){
        for(float left=seconds;left>.0001f;left-=dt){const float d=std::min(dt,left);g.pvpm.t+=d;g.gameTime+=d;g.infectionExtrasUpdate(d);g.infectionWarpPending.clear();}
    };
    auto until=[&](float time){if(time>g.pvpm.t)step(time-g.pvpm.t);};
    auto arena=[&](){
        g.colliders.clear();g.ballisticWorld.clear();g.ramps.clear();g.trav.clear();g.enemies.clear();
        g.bounds={-600,600,-600,600};g.colliders.push_back({{-600,-2,-600},{600,0,600}});g.buildCollisionGrid();
    };
    auto wall=[&](Vec3 lo,Vec3 hi){g.colliders.push_back({lo,hi});g.buildCollisionGrid();};
    auto role=[&](int id,bool infected,int kind){
        auto* p=who(id);p->team=infected?INFECTION_INFECTED:INFECTION_SURVIVOR;
        p->infection.kind=p->infection.selected=kind;p->health=g.pvpm.infectionHealth(id);
        p->alive=p->connected=p->present=true;p->protectUntil=0;p->armor=0;
    };
    // A fresh active round: player 2 is the infected of the wanted form, everyone else a human far out of the way.
    auto round=[&](int kind){
        g.matchApplied=matchset::Config();
        g.pvpStart(PVP_INFECTION);g.pvpm.infectionStarters={1,3,4,5,6};g.pvpUpdate(10.f);arena();
        g.pvpm.infection.first=g.pvpm.infection.last=-1;
        for(int id=1;id<=6;++id){role(id,id==2,id==2?kind:INFECTION_RUNNER);place(id,{100.f+id*20,0,100});}
        place(2,{0,0,0});g.infectionWarpPending.clear();step(.05f);
    };
    // The last-survivor state: only `survivor` is still human.
    auto lastOne=[&](int survivor){
        for(int id=1;id<=6;++id)if(id!=survivor&&who(id)->team!=INFECTION_INFECTED)role(id,true,INFECTION_RUNNER);
        g.pvpm.infection.last=survivor;who(survivor)->health=g.pvpm.infectionHealth(survivor);
    };

    round(INFECTION_SWAPPER);
    check("fixture reaches an active hosted round",g.infectionOn()&&g.pvpm.infection.phase==INFECTION_ACTIVE&&!g.pvpm.over);
    check("match starts with the default host options",g.pvpm.infection.extras==INFECTION_EXTRAS_DEFAULT&&INFECTION_EXTRAS_DEFAULT==247);

    // ---- Swapper ----
    const auto& swapper=infectionClassDef(INFECTION_SWAPPER);
    check("there are eleven infected forms",INFECTION_CLASS_COUNT==11);
    check("Swapper has 150 HP and kills an ordinary human with the second claw",swapper.health==150&&swapper.damage*2>=100&&swapper.damage<100&&swapper.damage*2<infectionConfig().lastHealth);
    check("Swapper is faster than ordinary forms and slower than the Runner",swapper.speed>infectionClassDef(INFECTION_SPITTER).speed&&swapper.speed>1.2f&&swapper.speed<infectionClassDef(INFECTION_RUNNER).speed);
    int request=0;
    auto swap=[&](){return g.infectionSwapAction(2,g.pvpm.epoch,life(2),++request);};
    // Human 3 has company (4). The companion is protected, so 3 is the only one who can be taken.
    auto swapSetup=[&](float distance){
        round(INFECTION_SWAPPER);place(3,{0,0,-distance});place(4,{3,0,-distance});who(4)->protectUntil=g.pvpm.t+1000;request=0;
    };
    round(INFECTION_SWAPPER);request=0;place(3,{0,0,-30});
    check("humans exactly 20 m apart or alone are never taken",!swap()&&who(2)->infection.swap.result==ISW_NO_TARGET&&who(2)->infection.swap.used==0&&who(2)->infection.swap.until==0);
    place(4,{20.5f,0,-30});
    check("two humans more than 20 m apart are each alone",!swap()&&who(2)->infection.swap.result==ISW_NO_TARGET);
    place(4,{19.5f,0,-30});
    check("two humans less than 20 m apart can be taken",swap()&&(who(2)->infection.swap.target==3||who(2)->infection.swap.target==4));
    bool three=false,four=false,other=false;
    for(int i=0;i<60;++i){
        round(INFECTION_SWAPPER);place(3,{0,0,-30});place(4,{3,0,-30});request=0;swap();
        const int target=who(2)->infection.swap.target;three|=target==3;four|=target==4;other|=target!=3&&target!=4;
    }
    check("the human is picked at random among those with company",three&&four&&!other);
    swapSetup(300);wall({-3,0,-11},{3,5,-10});
    check("distance, walls and aim do not matter",swap()&&who(2)->infection.swap.target==3);
    step(1.2f);check("the far swap completes",length(at(2)-Vec3(0,0,-300))<.3f&&length(at(3))<.3f);
    swapSetup(20);swap();step(.4f);who(4)->alive=false;who(4)->health=0;step(1.f);
    check("a human left alone during the wind-up is not taken",who(2)->infection.swap.until==0&&who(2)->infection.swap.used==0&&length(at(2))<.05f&&length(at(3)-Vec3(0,0,-20))<.05f);
    swapSetup(1.4f);place(3,{0,0,-1.4f});
    g.pvpDamage(2,3,1,false,{},-2);
    check("the first claw leaves a healthy human standing",who(3)->alive&&who(3)->team==INFECTION_SURVIVOR&&who(3)->health<=50);
    step(1.f);g.pvpDamage(2,3,1,false,{},-2);
    check("the second claw kills",!who(3)->alive||who(3)->team==INFECTION_INFECTED);
    swapSetup(20);swap();step(.9f);
    check("nobody moves before the one second wind-up ends",length(at(2))<.05f&&length(at(3)-Vec3(0,0,-20))<.05f);
    step(.2f);
    check("after one second the two bodies have traded places",length(at(2)-Vec3(0,0,-20))<.3f&&length(at(3))<.3f);
    check("a completed swap spends one charge",who(2)->infection.swap.used==1&&who(2)->infection.swap.until==0);
    check("the swapped human is protected for a second",g.pvpm.isProtected(3));
    step(1.1f);check("swap protection ends",!g.pvpm.isProtected(3));
    step(INFECTION_SWAP_REUSE);place(2,{0,0,0});place(3,{0,0,-20});swap();step(1.2f);
    check("a second swap is allowed in the same life",who(2)->infection.swap.used==2&&length(at(3))<.3f);
    step(INFECTION_SWAP_REUSE+1);place(2,{0,0,0});place(3,{0,0,-20});swap();step(1.2f);
    check("a third swap in one life is refused",who(2)->infection.swap.used==2&&who(2)->infection.swap.result==ISW_SPENT&&length(at(3)-Vec3(0,0,-20))<.05f);
    ++who(2)->life;place(2,{0,0,0});swap();step(1.2f);
    check("a new life refills the two swaps",who(2)->infection.swap.used==1&&length(at(3))<.3f);
    swapSetup(20);who(3)->protectUntil=g.pvpm.t+5;swap();step(1.2f);
    check("a protected human cannot be swapped",who(2)->infection.swap.used==0&&length(at(3)-Vec3(0,0,-20))<.05f);
    swapSetup(12);swap();step(.3f);
    wall({-.9f,1.25f,-.9f},{.9f,1.35f,.9f}); // nobody can stand where the Swapper is
    step(1.f);
    check("a landing without standing room is blocked and spends no charge",who(2)->infection.swap.result==ISW_BLOCKED&&who(2)->infection.swap.used==0&&length(at(2))<.05f&&length(at(3)-Vec3(0,0,-12))<.05f);

    // ---- Music Box ----
    auto boxSetup=[&](){round(INFECTION_RUNNER);};
    auto toss=[&](){return g.infectionBoxThrow(2,life(2),0,0);};
    auto box=[&]()->InfectionMusicBox&{return who(2)->infection.box;};
    boxSetup();
    check("a human cannot throw a Music Box",!g.infectionBoxThrow(3,life(3),0,0));
    check("an infected throws the Music Box",toss()&&box().live&&box().used&&box().flashes==0&&box().carrier==0);
    check("only one box per infected while it plays",!toss());
    const float landed=box().landed();
    until(landed+7.6f);check("no flash before eight seconds",box().flashes==0&&box().live);
    until(landed+8.4f);check("first flash at eight seconds",box().flashes==1&&box().live);
    until(landed+15.6f);check("no early second flash",box().flashes==1);
    until(landed+16.4f);check("second flash at sixteen seconds",box().flashes==2&&box().live);
    until(landed+24.4f);check("it is still playing after the third flash",box().flashes==3&&box().live);
    g.pvpm.spawnNow(2,{});place(2,{0,0,0});who(2)->protectUntil=0;
    check("the box is once per match, even after respawn",!toss()&&!box().live);

    auto landedBox=[&](){boxSetup();toss();until(box().landed()+.2f);return g.infectionBoxPos(*who(2));};
    Vec3 rest=landedBox();
    place(3,{rest.x+5,0,rest.z});
    check("a box out of reach cannot be lifted",!g.infectionBoxCarry(3,life(3),2)&&box().carrier==0);
    place(3,{rest.x,0,rest.z+.8f});const float normal=g.pvpm.infectionSpeed(3);
    check("a human in reach lifts the box",g.infectionBoxCarry(3,life(3),2)&&box().carrier==3&&g.infectionCarrying(3));
    check("the carrier is slowed",g.pvpm.infectionSpeed(3)<normal*.75f);
    place(2,{rest.x+1,0,rest.z+.8f});const float infectedHealth=who(2)->health;
    check("the carrier cannot damage anyone",!g.pvpDamage(3,2,30,false,at(3),W_M4)&&who(2)->health==infectedHealth);
    check("the carrier cannot use gear",!g.infectionUseGear(3,life(3),'F',1)&&who(3)->infection.flaresUsed==0);
    place(3,{40,0,40});step(.1f);
    check("the box travels with its carrier",length(g.infectionBoxPos(*who(2))-Vec3(40,0,40))<2.f);
    check("the carrier puts the box down",g.infectionBoxCarry(3,life(3),0)&&box().carrier==0&&box().live&&!g.infectionCarrying(3));
    step(.1f);
    check("a put-down box rests on the ground at their feet",length(g.infectionBoxPos(*who(2))-Vec3(40,0,40))<1.5f&&std::fabs(g.infectionBoxPos(*who(2)).y)<.5f);
    check("the box timer keeps running from the landing",[&](){until(box().landed()+8.4f);return box().flashes==1;}());
    check("gear works again with free hands",g.infectionUseGear(3,life(3),'F',2));
    rest=landedBox();place(3,{rest.x,0,rest.z+.8f});g.infectionBoxCarry(3,life(3),2);
    who(3)->alive=false;who(3)->health=0;step(.1f);
    check("death drops the box",box().carrier==0&&box().live&&!g.infectionCarrying(3));
    boxSetup();lastOne(3);
    check("no throw when a single survivor is left",!toss()&&!box().live&&!box().used);
    landedBox();lastOne(3);step(.1f);
    check("a live box breaks when a single survivor is left",!box().live);
    boxSetup();g.pvpm.infection.extras&=~IXR_MUSIC_BOX;
    check("host option off refuses the Music Box",!toss()&&!box().used);

    // ---- camping ----
    auto campSetup=[&](int extras){
        round(INFECTION_RUNNER);g.pvpm.infection.extras=extras;
        for(auto& p:g.pvpm.pl)p.infection.campSince=-1;
        g.infectionCampAnchor.clear();place(3,{0,0,-30});step(.05f,.05f);
        return g.pvpm.t-g.pvpm.infectionCampTime(3);
    };
    float since=campSetup(INFECTION_EXTRAS_DEFAULT);
    until(since+29);check("lights are fine before thirty seconds",!g.infectionCampLights(3)&&g.pvpm.infectionCampTime(3)>28.5f);
    place(3,{6,0,-30});until(since+31);
    check("moving inside the 10 m circle still counts and weakens the lights",g.infectionCampLights(3));
    g.infectionUseGear(3,life(3),'F',1);
    check("a camper's new flare burns half as long",who(3)->infection.flaresUsed==1&&std::fabs(who(3)->infection.flares[0].burn-infectionConfig().flareDuration*.5f)<.01f);
    place(3,{11,0,-30});step(.2f);
    check("leaving the 10 m circle restores the lights",!g.infectionCampLights(3)&&g.pvpm.infectionCampTime(3)<1);
    step(1.f);g.infectionUseGear(3,life(3),'F',2);
    check("a flare thrown after leaving burns fully",who(3)->infection.flaresUsed==2&&std::fabs(who(3)->infection.flares[1].burn-infectionConfig().flareDuration)<.01f);
    since=campSetup(INFECTION_EXTRAS_DEFAULT);
    until(since+31);place(3,{0,6,-30});step(.2f);
    check("climbing more than 4 m leaves the camp",g.pvpm.infectionCampTime(3)<1);
    since=campSetup(INFECTION_EXTRAS_DEFAULT);
    until(since+59);check("no paranoia before one full minute",!g.pvpm.infectionParanoid(3));
    until(since+61);check("paranoia begins at one minute",g.pvpm.infectionParanoid(3));
    until(since+69);check("paranoia lasts ten seconds",g.pvpm.infectionParanoid(3));
    until(since+71);check("paranoia ends after ten seconds",!g.pvpm.infectionParanoid(3));
    until(since+119);check("still calm before the second minute",!g.pvpm.infectionParanoid(3));
    until(since+121);check("paranoia returns every further minute",g.pvpm.infectionParanoid(3));
    place(3,{20,0,-30});step(.2f);check("leaving ends paranoia at once",!g.pvpm.infectionParanoid(3));
    since=campSetup(INFECTION_EXTRAS_DEFAULT&~IXR_CAMP_LIGHTS);
    until(since+61);check("camping lights off leaves paranoia on",!g.infectionCampLights(3)&&g.pvpm.infectionParanoid(3));
    since=campSetup(INFECTION_EXTRAS_DEFAULT&~(3*IXR_PARANOIA));
    until(since+61);check("paranoia off leaves camping lights on",g.infectionCampLights(3)&&!g.pvpm.infectionParanoid(3));

    // ---- last survivor ----
    auto boostSetup=[&](){round(INFECTION_RUNNER);place(me,{0,0,-30});lastOne(me);step(.05f);};
    boostSetup();
    check("the last survivor is boosted",g.pvpm.infectionBoosted(me));
    check("the last survivor has 150 HP",g.pvpm.infectionHealth(me)==150);
    check("the last survivor has endless stamina",g.infectionEndlessStamina());
    g.flashOn=true;g.infectionFlashlight.outage=2;g.pvpm.infection.powers.blackoutUntil=g.pvpm.t+10;
    check("nothing puts out the last survivor's flashlight",g.infectionFlashlightTarget(.05f)==1.f);
    g.pvpm.infection.powers.blackoutUntil=0;
    auto flares=[&](){
        auto& p=who(me)->infection;p.flaresUsed=3;
        for(int i=0;i<3;++i){auto& f=p.flares[i];f={};f.born=g.pvpm.t-(i==1?2.f:100.f);f.flight=1;f.burn=15;}
    };
    flares();const float burning=who(me)->infection.flares[1].born;step(.1f);
    check("burnt-out flares return and the burning one stays counted",who(me)->infection.flaresUsed==1&&std::fabs(who(me)->infection.flares[0].born-burning)<.01f);
    g.pvpm.infection.extras&=~IXR_LAST_BOOST;g.infectionFlashlight.outage=2;flares();step(.1f);
    check("with the boost off there is no protected light, stamina or flare refill",!g.pvpm.infectionBoosted(me)&&!g.infectionEndlessStamina()&&g.infectionFlashlightTarget(.05f)==0.f&&who(me)->infection.flaresUsed==3);

    boostSetup();
    check("Mind Controller is locked against the last survivor with two or more infected",g.pvpm.infectionFormLocked(INFECTION_MIND_CONTROLLER)&&!g.infectionChooseClass(2,g.pvpm.epoch,life(2),INFECTION_MIND_CONTROLLER)&&who(2)->infection.selected!=INFECTION_MIND_CONTROLLER);
    check("the lock does not touch other forms",!g.pvpm.infectionFormLocked(INFECTION_RUNNER)&&!g.pvpm.infectionFormLocked(INFECTION_SWAPPER));
    for(int id=3;id<=6;++id)who(id)->connected=false;
    check("one infected against the last survivor may be a Mind Controller",!g.pvpm.infectionFormLocked(INFECTION_MIND_CONTROLLER));
    round(INFECTION_RUNNER);role(4,true,INFECTION_RUNNER);
    check("two infected against several humans may use Mind Control",!g.pvpm.infectionFormLocked(INFECTION_MIND_CONTROLLER));

    // ---- snapshots ----
    round(INFECTION_SWAPPER);
    auto base=g.pvpm.snapshot();base.map=g.mapIndex;base.seq=900;base.pl.clear();
    base.infection.playersAtStart=8;base.infection.first=base.infection.last=-1;
    base.infection.extras=IXR_MUSIC_BOX|IXR_LAST_BOOST|3*IXR_PARANOIA;
    base.t=200;
    const float now=base.t;
    for(int id=1;id<=8;++id){
        PvpSnapshot::Pl p;p.id=id;p.life=2;p.alive=p.connected=true;p.team=id<=4?INFECTION_INFECTED:INFECTION_SURVIVOR;
        auto& f=p.infection;f.kind=f.selected=id<=4?INFECTION_SWAPPER:INFECTION_RUNNER;
        f.warp={3,2,now-1,{-123.45f,12.34f,432.1f}};
        if(id<=4){
            f.box.used=f.box.live=true;f.box.flashes=1;f.box.carrier=id==1?8:id==2?5:0;
            f.box.path.born=now-10;f.box.path.flight=.8f;f.box.path.start={-120,1.25f,430};f.box.path.end={-125,.09f,425};
            f.box.rest={-125,.09f,425};f.box.yaw=1.2f;
        }
        if(id<=4){
            auto& s=f.swap;s.request=7;s.serial=2;s.life=2;s.used=1;s.result=ISW_WINDUP;s.target=id+4;s.targetLife=2;
            s.at=now-.5f;s.until=now+.5f;s.from={-123,0,430};s.to={120,0,-430};
        }else{
            f.campSince=now-42;f.flaresUsed=INFECTION_FLARES;
            for(auto& flare:f.flares){flare.born=now-1;flare.flight=.7f;flare.arc=1;flare.burn=7.5f;flare.start={-123.45f,12.34f,432.1f};flare.end={-120,12,430};}
        }
        base.pl.push_back(p);
    }
    const auto wire=pvpEncodeState(base);PvpSnapshot got;
    const bool decoded=pvpDecodeState(wire.c_str(),got)&&got.pl.size()==8;
    check("crowded snapshot with every new state decodes",decoded);
    logLine("[infection-extras] crowded snapshot is %d characters",int(wire.size()));
    check("crowded snapshot stays within 7200 characters",wire.size()<=7200);
    const auto packets=netPvpPackets(wire);NetPvpAssembly assembly;std::string assembled;
    for(auto it=packets.rbegin();it!=packets.rend();++it)assembly.push(it->c_str(),1,assembled);
    if(packets.size()==1)assembled=packets.front();
    check("reordered fragments rebuild the same snapshot",!packets.empty()&&assembled==wire);
    if(decoded){
        const auto close=[](float a,float b){return std::fabs(a-b)<.11f;};
        const auto& a=got.pl[0].infection;const auto& c=got.pl[2].infection;const auto& h=got.pl[4].infection;
        check("host options round trip",got.infection.extras==base.infection.extras);
        check("relocation order round trips",a.warp.serial==3&&a.warp.life==2&&close(a.warp.at,now-1)&&length(a.warp.pos-base.pl[0].infection.warp.pos)<.05f);
        check("swap round trips",c.swap.used==1&&c.swap.serial==2&&c.swap.target==7&&c.swap.life==2&&close(c.swap.until,now+.5f));
        check("music box round trips",a.box.used&&a.box.live&&a.box.carrier==8&&a.box.flashes==1&&close(a.box.landed(),now-9.2f));
        check("a resting box keeps its place",c.box.live&&c.box.carrier==0&&length(c.box.rest-Vec3(-125,.09f,425))<.1f);
        check("camping time and flare burn round trip",close(h.campSince,now-42)&&close(h.flares[0].burn,7.5f));
    }
    auto rejected=[&](auto corrupt){auto bad=base;corrupt(bad);PvpSnapshot out;return !pvpDecodeState(pvpEncodeState(bad).c_str(),out);};
    // The encoder masks the options, so the bad value has to be forged on the wire itself.
    auto forged=wire;const auto section=forged.find(" XT ");
    if(section!=std::string::npos)forged.replace(section,4+std::to_string(base.infection.extras).size()," XT 999");
    PvpSnapshot junk;
    check("unknown host option bits are rejected",section!=std::string::npos&&!pvpDecodeState(forged.c_str(),junk));
    check("impossible swap charges are rejected",rejected([](PvpSnapshot& s){s.pl[2].infection.swap.used=99;}));
    check("unknown swap result is rejected",rejected([](PvpSnapshot& s){s.pl[2].infection.swap.result=99;}));
    check("impossible flash count is rejected",rejected([](PvpSnapshot& s){s.pl[0].infection.box.flashes=INFECTION_BOX_FLASHES+1;}));
    check("negative box carrier is rejected",rejected([](PvpSnapshot& s){s.pl[0].infection.box.carrier=-5;}));
    check("relocation outside the world is rejected",rejected([](PvpSnapshot& s){s.pl[0].infection.warp.pos.x=1000000;}));
    check("camping that starts in the future is rejected",rejected([](PvpSnapshot& s){s.pl[4].infection.campSince=s.t+100;}));

    cleanup();logLine("[infection-extras] summary %d passed %d failed",passed,failed);return failed;
}
