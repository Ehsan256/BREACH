#include "game.h"
#include "mapdef.h"
#include "models_hunt.h"
#include "hunt_result.h"
#include "hunt_props.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <set>

int runHuntWorldTests(Game& g){
    int pass=0,fail=0;auto check=[&](const char* name,bool result){logLine("[hunt-world-test] %s %s",result?"PASS":"FAIL",name);result?pass++:fail++;};
    const int oldMap=g.mapIndex,oldMode=g.gameMode;const auto oldState=g.state;const auto oldPlayer=g.player;const auto oldPvp=g.pvpm;const auto oldHunt=g.hunt;const auto oldWorld=g.huntWorld;const auto oldNet=g.huntNet;
    for(int map:{11,24,4,22}){
        g.pvpm.active=false;g.mapIndex=map;g.gameMode=MODE_DEATHMATCH;g.buildLevel();
        const auto* m=huntMapFor(map);std::string error;logLine("[hunt-world-test] scenario %d %s",map,huntScenarioName(map));
        check("authored Hunt registry validates",m&&huntMapValid(*m,error));if(!m)continue;
        auto clear=[&](Vec3 p){bool ok=!g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,.5f)&&std::fabs(g.groundHeightAt(p.x,p.z,.34f,p.y,.5f)-p.y)<.6f;if(!ok)logLine("[hunt-world-test] blocked anchor %.2f %.2f %.2f ground %.2f",p.x,p.y,p.z,g.groundHeightAt(p.x,p.z,.34f,p.y,.5f));return ok;};
        bool spawns=clear(m->prison.pos)&&clear(m->release.pos);for(const auto& p:m->survivors)spawns=clear(p.pos)&&spawns;
        check("Hunter and all seven Survivor spawns have standing clearance and support",spawns);
        bool exits=true;for(const auto& p:m->extractions)exits=clear(p)&&exits;check("all extraction alternatives have physical standing clearance",exits);
        bool openings=true,approaches=true;const auto& fixtures=huntFixtures(map);
        const auto kinds=huntPropKinds(map);std::set<int> unique(kinds.begin(),kinds.end());
        check("each Hunt map has 24 distinct disguises with matching physical scenery",unique.size()==24&&fixtures.size()==32);
        bool dressingClear=true,matchingBounds=true,exitClear=true;
        for(const auto& f:fixtures)if(f.kind>=HD_CRATE){
            const auto model=huntPropBounds(f.kind,f.pos,f.yaw),world=huntFixtureBounds(f);
            matchingBounds=matchingBounds&&length2(model.mn-world.mn)<1e-8f&&length2(model.mx-world.mx)<1e-8f&&model.mx.y>model.mn.y;
            const float height=model.mx.y-f.pos.y;
            bool supported=std::fabs(g.groundHeightAt(f.pos.x,f.pos.z,.1f,f.pos.y,.05f)-f.pos.y)<.08f;
            bool clearShape=!g.circleBlocked(f.pos.x,f.pos.z,f.pos.y+.025f,.53f,height,0);
            if(!supported||!clearShape)logLine("[hunt-world-test] bad scenery %s at %.2f %.2f %.2f support=%d clear=%d",f.label,f.pos.x,f.pos.y,f.pos.z,(int)supported,(int)clearShape);
            dressingClear=dressingClear&&supported&&clearShape;
            for(const auto& p:m->extractions)if(std::fabs(p.y-f.pos.y)<1.8f&&length(Vec3(p.x-f.pos.x,0,p.z-f.pos.z))<1.5f)exitClear=false;
        }
        check("new prop scenery is grounded and clear of the real architecture",dressingClear);
        check("scenery and player disguises share identical rotated hit bounds",matchingBounds);
        check("new scenery leaves extraction markers and approaches clear",exitClear);
        bool separated=true;std::vector<HuntSpawn> deployments=m->survivors;deployments.push_back(m->prison);deployments.push_back(m->release);
        for(const auto& spawn:deployments)for(const auto& f:fixtures){const auto box=huntFixtureBounds(f);const Vec3 p=spawn.pos;const float dx=p.x-clampf(p.x,box.mn.x,box.mx.x),dz=p.z-clampf(p.z,box.mn.z,box.mx.z);
            if(p.y<box.mx.y&&p.y+1.8f>box.mn.y&&dx*dx+dz*dz<.38f*.38f){separated=false;logLine("[hunt-world-test] spawn %.1f %.1f %.1f overlaps physical fixture %s",p.x,p.y,p.z,f.label);}}
        check("all role spawn capsules are separated from physical fixture bounds",separated);
        for(const auto& f:fixtures){
            if(f.kind==HD_DOOR||f.kind==HD_GLASS)openings=clear(f.pos)&&openings;
            bool approach=false;for(Vec3 offset:{Vec3(1.2f,0,0),Vec3(-1.2f,0,0),Vec3(0,0,1.2f),Vec3(0,0,-1.2f)}){Vec3 p=f.pos+offset;float t=0;Vec3 n;Vec3 delta=f.pos+Vec3(0,std::min(1.2f,f.size.y*.5f),0)-(p+Vec3(0,1.5f,0));if(!g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,.5f)&&!g.rayWorld(p+Vec3(0,1.5f,0),normalize(delta),std::max(.01f,length(delta)-.25f),t,n))approach=true;}
            if(!approach)logLine("[hunt-world-test] no clear use approach for %s at %.1f %.1f %.1f",f.label,f.pos.x,f.pos.y,f.pos.z);approaches=approach&&approaches;
        }
        check("new doors and glass fill existing traversable architectural openings",openings);
        check("all supplies and devices have a nearby unoccluded use approach",approaches);
        g.pvpm.active=true;g.pvpm.mode=PVP_HUNT;g.pvpm.epoch=700+map;g.hunt.reset(g.pvpm.epoch,HuntRules());g.huntWorldReset();
        bool solids=true;for(size_t i=0;i<fixtures.size();i++)if(fixtures[i].kind==HD_DOOR||fixtures[i].kind==HD_GLASS){const Vec3 p=fixtures[i].pos;solids=solids&&g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,.5f);g.huntWorld.items[i].open=g.huntWorld.items[i].broken=true;}
        check("closed Hunt doors and glass block real player capsules",solids);g.huntWorldRefreshCollision();
        bool reopened=true;for(const auto& f:fixtures)if(f.kind==HD_DOOR||f.kind==HD_GLASS)reopened=clear(f.pos)&&reopened;check("opened or broken fixtures restore traversable openings",reopened);
        auto route=[&](Vec3 a,Vec3 b){std::vector<Vec3> path;int expanded=0;bool ok=g.nav.findPath(a,b,path,&expanded)&&!g.nav.lastPathPartial()&&!path.empty()&&length(path.back()-b)<1.2f;if(!ok)logLine("[hunt-world-test] route %.1f %.1f %.1f -> %.1f %.1f %.1f partial=%d expanded=%d end=%.1f %.1f %.1f",a.x,a.y,a.z,b.x,b.y,b.z,(int)g.nav.lastPathPartial(),expanded,path.empty()?999:path.back().x,path.empty()?999:path.back().y,path.empty()?999:path.back().z);return ok;};
        bool routes=true;for(const auto& exit:m->extractions)routes=route(m->release.pos,exit)&&routes;for(const auto& p:m->survivors)routes=route(p.pos,m->extractions.front())&&routes;
        check("Hunter release reaches every exit and each Survivor reaches extraction",routes);
    }
    // Real host-side gameplay interactions. Two survivors attempt one finite cache.
    g.mapIndex=11;g.pvpm.active=false;g.buildLevel();g.pvpm=PvpMatch();g.pvpm.active=true;g.pvpm.mode=PVP_HUNT;g.pvpm.epoch=900;g.state=ST_PLAY;
    g.hunt.reset(900,HuntRules());g.hunt.started=true;g.hunt.phase=HUNT_ACTIVE;g.hunt.clock=61;g.hunt.hunterId=1;
    for(int id:{1,2,3}){g.hunt.admit(id);auto* p=g.hunt.find(id);p->status=HUNT_ALIVE;p->admitted=true;p->klass=HUNT_SCOUT;g.pvpm.addPlayer(id,id==1?1:0,"test");auto* v=g.pvpm.find(id);v->life=1;v->health=100;v->pos={0,0,10.5f};g.huntWeaponReset(id);}
    g.huntWorldReset();const auto& fs=huntFixtures(11);
    auto place=[&](int id,Vec3 p){g.hunt.find(id)->pos=p;g.pvpm.find(id)->pos=p;};
    auto fixtureApproach=[&](const HuntFixture& f){return f.pos+(f.size.x>f.size.z?Vec3(0,0,1.2f):Vec3(1.2f,0,0));};
    int supply=-1,door=-1,glass=-1,generator=-1,lamp=-1;for(size_t i=0;i<fs.size();i++){switch(fs[i].kind){case HD_SUPPLY:if(supply<0)supply=(int)i;break;case HD_DOOR:door=(int)i;break;case HD_GLASS:glass=(int)i;break;case HD_GENERATOR:generator=(int)i;break;case HD_LAMP:lamp=(int)i;break;}}
    auto& ammo=g.huntNet.shooters[2].ammo[huntKit(false,HUNT_SCOUT).primary];ammo.reserve=0;place(2,fixtureApproach(fs[supply]));place(3,fixtureApproach(fs[supply]));
    bool collected=g.huntWorldUse(2,supply,1);const int granted=ammo.reserve;
    check("finite cache grants correct class ammunition through the host ledger",collected&&granted>0&&g.huntWorld.items[supply].used);
    check("simultaneous second collector and replay cannot duplicate ammunition",!g.huntWorldUse(3,supply,1)&&!g.huntWorldUse(2,supply,1)&&ammo.reserve==granted);
    check("invalid index and distant interaction are rejected",!g.huntWorldUse(2,999,2)&&!g.huntWorldUse(3,door,2));
    place(2,fixtureApproach(fs[door]));bool opened=g.huntWorldUse(2,door,2);
    check("authoritative door use opens collision",opened&&!g.circleBlocked(fs[door].pos.x,fs[door].pos.z,fs[door].pos.y,.34f,1.8f,.5f));
    place(3,fs[door].pos);check("door cannot close through a living player's capsule",!g.huntWorldUse(2,door,3));place(3,{0,0,10.5f});
    check("door closes when its opening is clear",g.huntWorldUse(2,door,3)&&g.circleBlocked(fs[door].pos.x,fs[door].pos.z,0,.34f,1.8f,.5f));
    place(1,fixtureApproach(fs[glass]));place(2,fs[glass].pos+Vec3(0,0,-1.2f));g.aiming=true;
    auto& shooter=g.huntNet.shooters[1];const int held=shooter.selected;const float protectedHp=g.pvpm.find(2)->health;
    auto fireGlass=[&](){std::ostringstream shot;shot<<"MI HF "<<g.hunt.epoch<<" 1 "<<shooter.shotSeq+1<<' '<<held<<" 0 0 1";g.huntCombatInput(1,shot.str());g.hunt.clock+=60.f/WEAPONS[held].rpm+.01f;};
    const int magazine=shooter.ammo[held].mag;const float glassHp=g.huntWorld.items[glass].health;fireGlass();
    check("actual host firearm ray spends ammo and strikes the closed glass collider",shooter.ammo[held].mag==magazine-1&&g.huntWorld.items[glass].health<glassHp);
    bool protectedByPane=g.pvpm.find(2)->health==protectedHp;for(int n=0;n<20&&!g.huntWorld.items[glass].broken;n++){fireGlass();protectedByPane=protectedByPane&&g.pvpm.find(2)->health==protectedHp;}
    check("actual bullets break glass without damaging the player behind the intact pane",g.huntWorld.items[glass].broken&&protectedByPane);
    fireGlass();check("next valid bullet can pass through the destroyed glass opening",g.pvpm.find(2)->health<protectedHp);
    g.huntWorld.items[glass].broken=false;g.huntWorld.items[glass].open=false;g.huntWorld.items[glass].health=25;g.huntWorldRefreshCollision();g.aiming=false;
    check("valid damage breaks glass once and removes its collider",g.huntWorldHit(1,glass,30)&&g.huntWorld.items[glass].broken&&!g.huntWorldHit(1,glass,30)&&!g.circleBlocked(fs[glass].pos.x,fs[glass].pos.z,0,.34f,1.8f,.5f));
    check("invalid and nonfinite damage is rejected",!g.huntWorldHit(1,door,-1)&&!g.huntWorldHit(1,door,std::numeric_limits<float>::quiet_NaN()));
    place(1,fs[generator].pos);g.hunt.empReady=g.hunt.clock+g.hunt.rules.empCooldown;g.huntWorldUpdate(.01f);
    const int li=g.huntWorld.items[lamp].lamp;
    check("obsolete Hunter EMP state cannot disable authored electrical lighting",g.huntWorld.items[generator].disabledUntil<=g.hunt.clock&&li>=0&&length2(g.lamps[li].color)>0);
    g.hunt.clock+=g.hunt.rules.empSeconds+1;g.huntWorldUpdate(.01f);
    check("authored lighting remains powered after obsolete EMP duration",g.huntWorld.items[generator].disabledUntil<=g.hunt.clock&&length2(g.lamps[li].color)>0);
    g.hunt.traps.push_back({1,2,{0,0,10.5f},true,0});
    check("engineer trap can be destroyed through the authoritative world hit path",g.huntWorldHit(1,(int)fs.size(),1)&&!g.hunt.traps.front().armed);

    bool nonInteractive=true,ordinaryBreakage=true;const int reserveBefore=ammo.reserve;
    for(size_t i=0;i<fs.size();i++)if(fs[i].kind>=HD_CRATE){
        place(2,fixtureApproach(fs[i]));
        nonInteractive=nonInteractive&&!g.huntWorldUse(2,(int)i,100+(int)i)&&!g.huntWorld.items[i].used&&ammo.reserve==reserveBefore;
        const float hp1=g.pvpm.find(1)->health,hp2=g.pvpm.find(2)->health,hp3=g.pvpm.find(3)->health;
        ordinaryBreakage=ordinaryBreakage&&g.huntWorldHit(1,(int)i,100)&&g.huntWorld.items[i].broken&&!g.huntWorldHit(1,(int)i,100)&&
            g.pvpm.find(1)->health==hp1&&g.pvpm.find(2)->health==hp2&&g.pvpm.find(3)->health==hp3;
    }
    check("decorative disguise props cannot be used or farmed for supplies",nonInteractive);
    check("new scenery breaks once without fuel explosions or player damage",ordinaryBreakage);

    HuntWorld source;source.map=11;source.items.resize(32);for(auto& i:source.items){i.seq=999999;i.health=140;i.disabledUntil=7199;i.open=true;}
    std::vector<HuntTrap> sent;for(int i=0;i<32;i++)sent.push_back({99968+i,99999,{-999.99f,99.99f,-999.99f},i%2==0,7199});
    auto packets=huntWorldPackets(999999,999999,source,sent);bool sizes=true;size_t biggest=0;for(const auto& p:packets){sizes=sizes&&p.size()<=900;biggest=std::max(biggest,p.size());}
    logLine("[hunt-world-test] maximum snapshot datagram %u bytes / %u packets",(unsigned)biggest,(unsigned)packets.size());check("maximum fixture/trap snapshots fit existing UDP transport",sizes);
    HuntWorld client;client.map=11;client.items.resize(32);std::vector<HuntTrap> received={{12,2,{1,0,1},true,0}};
    bool partial=huntWorldDecode(client,received,999999,packets.back())&&received.size()==1&&received.front().id==12;
    check("out-of-order partial trap snapshot does not mutate live traps",partial);
    bool decoded=huntWorldDecode(client,received,999999,packets.front());for(size_t i=1;i+1<packets.size();i++)decoded=huntWorldDecode(client,received,999999,packets[i])&&decoded;
    check("complete reversed snapshot assembles all32 fixtures and32 traps atomically",decoded&&client.items.size()==32&&client.items.back().seq==999999&&client.items.back().health==140&&received.size()==32&&received.front().id==sent.front().id&&received.back().id==sent.back().id);
    check("stale replay and wrong epoch snapshots rejected",!huntWorldDecode(client,received,999999,packets.front())&&!huntWorldDecode(client,received,999998,packets.back()));
    HuntWorld fresh;fresh.map=11;fresh.items.resize(12);std::vector<HuntTrap> empty;
    check("malformed fragments cannot partially change live state",!huntWorldDecode(fresh,empty,7,"HJ 7 1 3 0 2 1 1 0 0 0 1 0")&&!huntWorldDecode(fresh,empty,7,"HJ 7 1 33 0 0")&&!huntWorldDecode(fresh,empty,7,"HJ 7 1 2 0 2 1 1 0 0 0 1 0 1 1 0 0 0 1 0")&&empty.empty());
    HuntState display;display.reset(77,HuntRules());display.phase=HUNT_FINISHED;display.started=true;display.winner=1;display.hunterId=3;
    for(int id:{1,2,3,4}){display.admit(id);display.find(id)->status=HUNT_ALIVE;}
    display.find(1)->status=HUNT_ELIMINATED;display.find(4)->admitted=false;
    display.admit(5);display.find(5)->status=HUNT_ELIMINATED;display.find(5)->connected=false;
    auto tableau=huntResultActors(display,2);
    check("Hunter victory stage includes the winner and only publicly defeated opponents",tableau.size()==2&&tableau[0].id==3&&tableau[0].hunter&&tableau[1].id==1&&tableau[1].defeated);
    display.winner=0;display.find(1)->status=HUNT_ALIVE;display.find(1)->extractions=1;display.find(2)->status=HUNT_DOWNED;
    tableau=huntResultActors(display,2);
    check("Survivor victory stage prioritizes extractors and preserves injured teammate presentation",tableau.size()==2&&tableau[0].id==1&&!tableau[0].hunter&&tableau[1].id==2&&tableau[1].downed);
    for(auto& p:display.players)p.pos={1000.f+p.id*44.f,-100,900.f-p.id*73.f};
    const auto moved=huntResultActors(display,2);bool privateStage=tableau.size()==moved.size();
    for(size_t i=0;i<tableau.size()&&i<moved.size();i++)privateStage=privateStage&&tableau[i].id==moved[i].id&&length2(tableau[i].pos-moved[i].pos)==0;
    check("Victory rigs never consume private live battlefield positions",privateStage);
    bool stageFinite=true;for(float age:{0.f,.25f,1.4f,5.49f})for(const auto& actor:huntResultActors(display,age))stageFinite=stageFinite&&std::isfinite(actor.pos.x+actor.pos.y+actor.pos.z+actor.yaw)&&actor.pos.y==0&&actor.weapon>=0&&actor.weapon<WEAPON_COUNT;
    display.winner=-1;check("Victory stage remains grounded and interrupted matches have no fabricated winner",stageFinite&&huntResultActors(display,2).empty());
    display.winner=2;bool stageInvalid=huntResultActors(display,2).empty();display.winner=0;
    for(float age:{-1.f,5.5f,99999.f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()})stageInvalid=stageInvalid&&huntResultActors(display,age).empty();
    check("Victory stage rejects invalid winners and negative, expired, or nonfinite age",stageInvalid);
    MeshBuilder armor[SL_COUNT],helmet[SL_COUNT];buildHuntHelmet(helmet);buildHuntHarness(armor);size_t vertices=0;bool finite=true;
    for(int i=0;i<SL_COUNT;i++)for(const auto* part:{&armor[i],&helmet[i]})for(const auto& v:part->vertices){vertices++;finite=finite&&std::isfinite(v.pos.x+v.pos.y+v.pos.z+v.normal.x+v.normal.y+v.normal.z)&&length2(v.normal)>.5f;}
    check("Hunter armor and optics use real finite lit geometry",finite&&vertices>1000&&vertices<50000);
    g.mapIndex=oldMap;g.gameMode=oldMode;g.state=oldState;g.player=oldPlayer;g.pvpm=oldPvp;g.hunt=oldHunt;g.huntNet=oldNet;g.huntWorld=oldWorld;g.buildLevel();
    fail+=runHuntAudioTests();
    logLine("[hunt-world-test] %d passed, %d failed",pass,fail);return fail?1:0;
}
