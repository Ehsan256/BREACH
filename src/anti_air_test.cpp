#include "game.h"
#include "level_rocket_riot.h"
#include "level_knockout.h"
#include "models.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

int runAntiAirTests(Game& g) {
    int pass=0,fail=0;
    auto ck=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[antiair] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const bool ro=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    prog::g_prof.arsenalGadgets={{GT_ANTIAIR,GT_FRAG,GT_SMOKE}};
    g.pvpStop();g.net.leave();g.mapIndex=worldWarMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();
    auto floor=[&](){g.ballisticWorld.clear();g.colliders.clear();g.colliders.push_back({{-500,-2,-500},{500,0,500}});g.buildCollisionGrid();};
    auto ready=[&](int mode){
        g.pvpStop();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.clearGameplayInput();g.pvpStart(mode);floor();
        g.player.pos={0,0,-25};g.player.vel={};g.player.onGround=true;g.player.eye=1.7f;g.player.crouched=false;g.spawnShield=0;
        if(auto* p=g.pvpm.find(g.pvpLocalId())){p->pos=g.player.pos;p->protectUntil=0;}
        g.throwTimer=g.meleeTimer=0;
    };
    auto addPilot=[&](int id,int team){auto& p=g.pvpm.addPlayer(id,team,"PILOT");p.life=1;p.alive=true;p.health=100;p.armor=0;p.protectUntil=0;p.pos={20,0,0};return g.gunshipBegin(id,p.life,1);};
    auto aimAt=[&](int pilot){auto f=g.gunship.flights.find(pilot);if(f==g.gunship.flights.end())return;Vec3 d=normalize(gunshipPlanePosition(f->second)-g.cameraPos());g.player.yaw=std::atan2(-d.x,-d.z);g.player.pitch=std::asin(clampf(d.y,-1,1));g.player.recoilYaw=g.player.recoilPitch=0;};
    // Exercise the actual input heartbeat, authoritative lock and swept guided
    // missile simulation. No test mutates aircraft HP or missile destinations.
    auto advance=[&](float seconds,int pilot=0,bool hold=true){
        g.mouseDown[1]=hold;
        for(int i=0;i<(int)std::ceil(seconds/.02f);i++){
            if(pilot)aimAt(pilot);g.gameTime+=.02f;
            if(g.antiAirHandsBusy())g.antiAirInput(.02f);
            g.antiAirUpdate(.02f);g.gunshipUpdate(.02f);
        }
    };
    auto fire=[&](){g.mouseDown[0]=true;g.antiAirInput(.02f);g.mouseDown[0]=false;g.antiAirInput(0);};
    auto activeMissiles=[&](){return (int)std::count_if(g.antiAir.missiles.begin(),g.antiAir.missiles.end(),[](const AntiAirMissile& m){return m.active;});};
    const auto originalRules=*pvpRulesForMap(g.mapIndex);auto rules=originalRules;rules.modeMask=(1u<<PVP_COUNT)-1;pvpRegisterRules(g.mapIndex,rules);
    for(int mode=0;mode<PVP_COUNT;mode++){
        if(mode==PVP_INFECTION){ck("Infection is LAN-only and refuses an offline start",!g.pvpStart(mode));continue;}
        if(mode==PVP_CASTEL)continue; // Actual authored castle is covered by --palace-hazard-test.
        if(mode==PVP_HVT)continue; // Rules refuse HVT on maps without its authored route (pvp.cpp); --hvt covers it.
        if(pvpFixedArenaMode(mode)){
            g.pvpStop();g.mapIndex=mode==PVP_DEATH_RACE?deathRaceMapId():mode==PVP_CHRISTMAS?christmasMapId():mode==PVP_KNOCKOUT?knockoutMapId():mode==PVP_SKYFALL?skyfallMapId():rocketRiotMapId();g.buildLevel();ready(mode);
            ck("authored fixed arena rejects anti-air and every gadget slot",(g.rocketArenaOn()||g.christmasOn()||g.deathRaceOn()||g.skyfallOn())&&g.pvpm.mode==mode&&g.gadgetSlots()==0&&g.antiAirCount()==0&&!g.antiAirAvailable()&&!g.antiAirRequest(g.pvpLocalId(),g.airLife(g.pvpLocalId()),1,0,false));
            g.pvpStop();g.mapIndex=worldWarMapId();g.buildLevel();continue;
        }
        if(mode==PVP_TRAIN){
            // Exercise actual Train geometry instead of adding an unsupported
            // Train bit to the unrelated WWII rules fixture.
            g.pvpStop();g.mapIndex=trainMapId();g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.clearGameplayInput();
            const bool started=g.pvpStart(PVP_TRAIN);bool listed=false;for(int i=0;i<g.gadgetSlots();i++)listed|=g.gadgetSlot(i)==GT_ANTIAIR;
            ck(PVP_MODE_NAMES[mode],started&&g.trainOn()&&listed&&g.antiAirCount()==ANTIAIR_AMMO);
            if(started){
                const int shooter=g.pvpLocalId(),pilot=shooter==2?3:2;
                g.player.pos={2,TrainLayout::roofY,-30};g.player.vel={};g.player.onGround=true;g.player.eye=1.7f;g.player.crouched=false;g.spawnShield=0;g.throwTimer=g.meleeTimer=0;
                const int pilotTeam=1-g.pvpm.find(shooter)->team;g.pvpm.find(shooter)->pos=g.player.pos;g.pvpm.find(shooter)->protectUntil=0;
                g.pvpm.addPlayer(pilot,pilotTeam,"TRAIN PILOT");g.pvpm.spawnNow(pilot,[&](const Vec3& a,const Vec3& b){return g.lineOfSight(a,b);});
                const bool launched=g.gunshipBegin(pilot,g.airLife(pilot),1);g.grenadeType=GT_ANTIAIR;g.throwGrenade();advance(1.5f,pilot);
                auto unit=g.antiAir.units.find(shooter);
                ck("Train rooftop operator acquires a real aircraft above the moving hull",launched&&g.antiAirActive()&&unit!=g.antiAir.units.end()&&unit->second.target==pilot&&unit->second.lock>=ANTIAIR_LOCK_TIME-.001f&&g.gunship.flights.count(pilot)&&g.gunship.flights.at(pilot).lockCount>0);
                fire();advance(3.f,pilot);
                ck("actual guided missile launched from Train roof damages the C130 once",g.gunship.flights.count(pilot)&&g.gunship.flights.at(pilot).health==40&&g.antiAirCount()==ANTIAIR_AMMO-1&&g.pvpm.find(pilot)->alive&&g.player.health>0);
                g.train.clock=70;advance(.4f,pilot);unit=g.antiAir.units.find(shooter);
                ck("moving tunnel roof blocks Train anti-air acquisition",unit!=g.antiAir.units.end()&&unit->second.target==0&&unit->second.lock==0);
            }
            g.pvpStop();g.gunshipReset();g.clearGameplayInput();g.mapIndex=worldWarMapId();g.buildLevel();continue;
        }
        if(mode==PVP_HUNT){
            g.pvpStop();g.mapIndex=huntDefaultMap();g.buildLevel();ready(mode);bool listed=false;
            for(int i=0;i<g.gadgetSlots();i++)listed|=g.gadgetSlot(i)==GT_ANTIAIR;
            ck("Hunt disables anti-air and excludes its selector",g.huntOn()&&!listed&&g.antiAirCount()==0&&!g.antiAirAvailable()&&!g.antiAirRequest(g.pvpLocalId(),1,1,0,false));
            g.pvpStop();g.mapIndex=worldWarMapId();g.buildLevel();continue;
        }
        ready(mode);bool listed=false;for(int i=0;i<g.gadgetSlots();i++)listed|=g.gadgetSlot(i)==GT_ANTIAIR;
        const bool eligible=mode!=PVP_EVOLUTION&&mode!=PVP_KNIVES;
        ck(PVP_MODE_NAMES[mode],g.pvpOn()&&g.pvpm.mode==mode&&listed==eligible&&g.antiAirCount()==(eligible?3:0)&&g.gadgetSlots()==(mode==PVP_KNIVES?0:mode==PVP_EVOLUTION?2:3));
        if(mode==PVP_KNIVES)ck("knife-only matches reject direct host anti-air authorization",!g.antiAirAvailable()&&!g.antiAirRequest(g.pvpLocalId(),g.airLife(g.pvpLocalId()),1,0,false));
    }
    pvpRegisterRules(g.mapIndex,originalRules);
    ready(PVP_TDM);const int owner=g.gunshipLocalId();int life=g.airLife(owner);
    ck("friendly aircraft can be launched as a real authoritative target",addPilot(2,g.pvpm.find(owner)->team));
    g.grenadeType=GT_ANTIAIR;g.throwGrenade();
    ck("gadget deployment equips the launcher without spawning a grenade",g.antiAirActive()&&g.antiAirCount()==3&&g.grenadesList.empty());
    if(!g.antiAirActive()||!g.gunship.flights.count(2)){
        g.pvpStop();prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;return fail+1;
    }
    const int magazine=g.weapons[g.curWeapon].mag;g.tryFire();
    ck("equipped launcher blocks ordinary handheld weapon fire",g.weapons[g.curWeapon].mag==magazine);
    aimAt(2);fire();
    ck("pressing fire without a lock cannot spend ammo or create a missile",g.antiAirCount()==3&&g.antiAir.missiles.empty());
    advance(.6f,2);fire();
    ck("an incomplete acquisition cannot be bypassed by firing",g.antiAir.units.at(owner).lock<ANTIAIR_LOCK_TIME&&g.antiAirCount()==3&&g.antiAir.missiles.empty());
    advance(.8f,2);
    ck("held aim acquires a friendly aircraft and warns its pilot",g.antiAir.units.at(owner).target==2&&g.antiAir.units.at(owner).lock>=ANTIAIR_LOCK_TIME-.001f&&g.gunship.flights.at(2).lockCount==1);
    g.player.yaw+=PI;advance(.02f);
    ck("leaving the acquisition cone immediately clears lock and warning",g.antiAir.units.at(owner).lock==0&&g.antiAir.units.at(owner).target==0&&g.gunship.flights.at(2).lockCount==0);
    advance(1.4f,2);advance(.02f,2,false);
    ck("releasing aim loses acquisition",g.antiAir.units.at(owner).lock==0&&g.antiAir.units.at(owner).target==0);
    advance(.5f,2);g.mouseDown[1]=false;
    for(int i=0;i<25;i++){g.antiAirUpdate(.02f);g.gunshipUpdate(.02f);}
    ck("missing aim heartbeats expire instead of granting a stale lock",!g.antiAir.units.at(owner).aiming&&g.antiAir.units.at(owner).lock==0);
    const Vec3 originalPosition=g.player.pos;g.player.pos={1000,0,1000};advance(1.4f,2);
    ck("aircraft beyond launcher range cannot be acquired",g.antiAir.units.at(owner).target==0&&g.antiAir.units.at(owner).lock==0);g.player.pos=originalPosition;
    g.colliders.push_back({{-500,12,-500},{500,14,500}});g.buildCollisionGrid();advance(1.5f,2);
    ck("real roof geometry prevents target acquisition",g.antiAir.units.at(owner).target==0&&g.antiAir.units.at(owner).lock==0);
    floor();advance(1.4f,2);fire();
    ck("a complete lock launches one guided missile and consumes one round",activeMissiles()==1&&g.antiAirCount()==2&&g.antiAir.units.at(owner).cooldown>0);
    const int firstRequest=g.antiAir.units.at(owner).request;
    ck("replayed fire cannot create a second missile",!g.antiAirRequest(owner,life,firstRequest,2,true)&&activeMissiles()==1&&g.antiAirCount()==2);
    g.antiAirUpdate(.02f);
    ck("airborne missile produces an incoming warning before impact",g.gunship.flights.at(2).incoming==1&&g.gunship.flights.at(2).health==100);
    fire();ck("rapid second trigger does not bypass cooldown",activeMissiles()==1&&g.antiAirCount()==2);
    // Cover is inserted after launch so this tests the missile collision path,
    // independently of the lock-on ray and muzzle obstruction checks.
    g.colliders.push_back({{-500,12,-500},{500,14,500}});g.buildCollisionGrid();advance(1.4f,2);
    ck("a fired missile strikes intervening cover without hurting the aircraft",activeMissiles()==0&&g.gunship.flights.at(2).health==100);
    floor();advance(1.5f,2);fire();advance(1.35f,2);
    ck("first real guided impact removes exactly sixty aircraft health",g.gunship.flights.at(2).health==40&&!g.gunship.flights.at(2).destroyed&&g.antiAirCount()==1);
    advance(.4f,2);fire();advance(1.35f,2);
    ck("second real guided impact destroys the aircraft",g.gunship.flights.at(2).health==0&&g.gunship.flights.at(2).destroyed&&!g.gunshipOperator(2));
    ck("only the destroyed aircraft owner loses C130 support",g.gunshipBroken(2)&&!g.gunshipBroken(owner)&&gunshipRemaining(g.gunship,2,1)==0&&g.grenadeCount(GT_GUNSHIP)==2);
    ck("destruction leaves the vulnerable operator body alive",g.pvpm.find(2)->alive&&g.pvpm.find(2)->health==100);
    const int destroyedFlight=g.gunship.flights.at(2).id;
    ck("repeated impact on a wreck cannot apply damage twice",!g.gunshipDamage(owner,2,destroyedFlight,ANTIAIR_DAMAGE)&&g.gunship.flights.at(2).health==0);
    fire();ck("three-round life budget is exhausted with no fourth missile",g.antiAirCount()==0&&activeMissiles()==0);
    ck("equipping again cannot refill an empty launcher",!g.antiAirRequest(owner,life,++g.antiAir.request,0)&&g.antiAirCount()==0);
    g.pvpm.find(2)->life++;g.gunshipUpdate(0);
    ck("aircraft owner remains broken after a new authoritative life",g.gunshipBroken(2)&&gunshipRemaining(g.gunship,2,2)==0&&!g.gunshipBegin(2,2,100));
    g.pvpSpawnLocal();g.antiAirUpdate(0);
    ck("actual shooter respawn grants three fresh AA missiles",g.airLife(owner)>life&&g.antiAirCount()==3&&!g.gunshipBroken(owner));

    ready(PVP_TDM);life=g.airLife(owner);g.gunshipLaunch();const auto* local=g.gunshipLocalFlight();
    ck("own aircraft is never a valid launcher target",local&&g.antiAirTarget(owner)==0&&!g.antiAirRequest(owner,life,1,0));
    auto& attacker=g.pvpm.addPlayer(2,1-g.pvpm.find(owner)->team,"ATTACKER");attacker.life=1;attacker.alive=true;attacker.health=100;
    if(local){
        const int id=local->id;const float nan=std::numeric_limits<float>::quiet_NaN();
        ck("wrong flight and nonfinite damage cannot damage an aircraft",!g.gunshipDamage(2,owner,id+1,60)&&!g.gunshipDamage(2,owner,id,nan)&&g.gunshipLocalFlight()->health==100);
        g.gunshipDamage(2,owner,id,60);g.gunshipDamage(2,owner,id,60);
        ck("local destruction exits aerial camera and exhausts both sorties",!g.gunshipActive()&&g.gunshipBroken(owner)&&g.grenadeCount(GT_GUNSHIP)==0&&g.gunshipLocalFlight()->remaining==0&&g.player.health==100);
        const Vec3 body=g.player.pos;g.keys[g_set.key[ACT_FORWARD]]=true;g.updatePlayer(.1f);g.clearGameplayInput();
        ck("destroyed aircraft releases ground movement",length(g.player.pos-body)>.01f);
        g.pvpSpawnLocal();g.gunshipUpdate(0);g.player.onGround=true;g.gunshipLaunch();
        ck("respawn and redeploy cannot restore destroyed support",g.gunshipBroken(owner)&&!g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==0);
    }
    ready(PVP_TDM);g.gunshipLaunch();
    ck("new match resets permanent loss and launches a healthy aircraft",!g.gunshipBroken(owner)&&g.gunshipActive()&&g.gunshipLocalFlight()->health==100);

    ready(PVP_FFA);bool colors=true;std::set<int> slots;
    // Nonconsecutive IDs intentionally collide under naive owner % 8 coloring.
    const int ids[]={1,9,17,25,33,41,49,57};
    for(int id:ids){bool launched=id==owner?g.gunshipBegin(id,g.airLife(id),1):addPilot(id,-1);colors&=launched;if(launched){int slot=g.gunship.flights.at(id).colorSlot;colors&=slot>=0&&slot<8&&slots.insert(slot).second;}}
    ck("eight simultaneous aircraft have distinct allocated colors",colors&&slots.size()==8);
    if(g.gunship.flights.count(9)){
        const int color=g.gunship.flights.at(9).colorSlot;g.gunshipEnd(9);bool next=g.gunshipBegin(9,1,2);
        ck("a second sortie retains its pilot color",next&&g.gunship.flights.at(9).colorSlot==color);
        g.pvpm.find(9)->life++;g.gunshipEnd(9);next=g.gunshipBegin(9,2,3);
        ck("normal respawn retains its pilot color",next&&g.gunship.flights.at(9).colorSlot==color);
    }
    bool palette=true;for(int i=0;i<8;i++)for(int j=i+1;j<8;j++)palette&=length(gunshipColor(i)-gunshipColor(j))>.1f;
    ck("aircraft palette is visually distinct for all eight slots",palette);
    ready(PVP_EVOLUTION);g.grenadeType=GT_ANTIAIR;g.throwGrenade();
    ck("Evolution cannot equip or fire anti-air",!g.antiAirActive()&&g.antiAirCount()==0&&g.antiAir.missiles.empty());
    g.pvpStop();
    for(int mode:{MODE_SURVIVAL,MODE_DEATHMATCH,MODE_PRACTICE,MODE_ZOMBIE,MODE_EXTRACTION}){
        g.gameMode=(GameMode)mode;g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.ex.result=0;g.player.pos={0,0,0};g.player.onGround=true;floor();if(mode==MODE_EXTRACTION)g.extractionLifeReset();
        g.grenadeType=GT_ANTIAIR;g.throwGrenade();
        ck(MODE_NAMES[mode],g.antiAirAvailable()&&g.antiAirActive()&&g.antiAirCount()==3);g.antiAirToggle();
    }
    MeshBuilder mesh;buildAntiAirLauncher(mesh);bool geometry=mesh.indices.size()>120&&mesh.vertices.size()<40000;
    for(const auto& v:mesh.vertices)geometry&=std::isfinite(v.pos.x+v.pos.y+v.pos.z+v.normal.x+v.normal.y+v.normal.z);
    for(auto index:mesh.indices)geometry&=index<mesh.vertices.size();
    ck("launcher has finite bounded indexed 3D geometry",geometry);
    g.pvpStop();g.net.leave();g.clearGameplayInput();prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;
    logLine("[antiair] ---- %d pass, %d fail ----",pass,fail);return fail;
}
