#include "game.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <set>

// Exercises the production firearm, projectile, collision and round lifecycle.
// Rendering and real UDP replication have separate native checks.
int runChristmasStructureTests(Game&){
    int pass=0,fail=0;
    auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[christmasstructure] %s %s",ok?"PASS":"FAIL",label);};
    const auto savedSettings=g_set;const auto savedProfile=prog::g_prof;
    const bool savedReadOnly=prog::g_profReadOnly,savedDirty=prog::g_profDirty;
    struct Restore {decltype(g_set) settings;decltype(prog::g_prof) profile;bool readOnly,dirty;
        ~Restore(){g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;}
    } restore{savedSettings,savedProfile,savedReadOnly,savedDirty};
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;rnd01Seed(41);
    auto instance=std::make_unique<Game>();Game& g=*instance;
    g.mute=true;g.mapIndex=christmasMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();
    g.state=ST_PLAY;g.hostilesEnabled=false;g.pvpBotCount=1;g.clearGameplayInput();g.pvpStart(PVP_CHRISTMAS);
    const int owner=g.pvpLocalId();int cookie=-1;for(auto& p:g.christmas.players)if(p.id!=owner)cookie=p.id;
    check("real Christmas game creates both roles and dynamic building geometry",cookie>0&&!g.christmasStructures.items.empty());
    if(cookie<1||g.christmasStructures.items.empty()){g.pvpStop();return fail+1;}
    const auto& defs=christmasStructureLayout();
    g.christmas.santaId=owner;g.christmas.phase=CHRISTMAS_ACTIVE;g.christmas.phaseLeft=250;g.christmas.paused=false;
    g.christmasReconcile();g.christmasRt.botShot=10000;g.enemies.clear();g.player.health=100;g.spawnShield=0;
    auto fresh=[&](){
        g.christmasStructureReset();g.state=ST_PLAY;g.player.health=100;g.player.armor=0;g.freecam=false;
        g.christmas.phase=CHRISTMAS_ACTIVE;g.christmas.paused=false;g.christmas.santaId=owner;
        g.christmas.find(cookie)->status=CHRISTMAS_ALIVE;g.christmas.find(cookie)->pos={110,0,0};
        if(auto* p=g.pvpm.find(cookie)){p->pos={110,0,0};p->health=100;p->armor=0;p->alive=true;p->protectUntil=0;}
        g.christmasRt.botShot=10000;g.clearGameplayInput();g.enemies.clear();g.fx.ps.clear();
    };
    auto countBroken=[&](int shelter=-1){size_t n=0;for(size_t i=0;i<defs.size();++i)if(defs[i].kind!=CHS_DOOR&&defs[i].kind!=CHS_BARRICADE&&(shelter<0||defs[i].shelter==shelter)&&g.christmasStructures.items[i].health<=0)++n;return n;};
    auto aim=[&](int weapon,Vec3 eye,Vec3 target){
        g.curWeapon=weapon;g.weapons[weapon]=WeaponState();g.weapons[weapon].mag=WEAPONS[weapon].magSize;g.weapons[weapon].reserve=WEAPONS[weapon].maxReserve;
        g.player.eye=g.player.eyeTarget=1.25f;g.player.pos=eye-Vec3(0,1.25f,0);g.christmas.sleighPos=g.player.pos;g.christmas.find(owner)->pos=g.player.pos;
        if(auto* p=g.pvpm.find(owner)){p->pos=g.player.pos;p->alive=true;p->health=100;}
        const Vec3 d=normalize(target-eye);g.player.yaw=std::atan2(-d.x,-d.z);g.player.pitch=std::asin(d.y);
        g.player.recoilPitch=g.player.recoilYaw=g.player.shake=g.player.camRoll=g.player.camBob=0;g.adsT=1;g.aiming=true;g.bloom=0;g.gameTime+=1;
    };
    bool finite=true;std::set<int> shelters,layers;
    for(const auto& d:defs){finite&=std::isfinite(d.bounds.mn.x+d.bounds.mn.y+d.bounds.mn.z+d.bounds.mx.x+d.bounds.mx.y+d.bounds.mx.z)&&d.bounds.mn.x<d.bounds.mx.x&&d.bounds.mn.y<d.bounds.mx.y&&d.bounds.mn.z<d.bounds.mx.z;shelters.insert(d.shelter);layers.insert(d.layer);}
    check("all captured structural cells have finite positive collision bounds",finite);
    check("many complete shelters use multiple physical layers within the bounded registry",shelters.size()>=20&&layers.size()>=3&&defs.size()<=CHRISTMAS_STRUCTURE_LIMIT&&defs.size()==g.christmasStructures.items.size());
    check("the destination house has stage-protected captured structural cells",!g.christmasStructures.house.empty()&&g.christmasHouseIntegrity()==1&&g.christmas.stage==CHRISTMAS_HUNT);
    const Vec3 hub=CHRISTMAS_SHELTERS[0];Vec3 origin=hub+Vec3(2.17f,32,1.73f),dir(0,-1,0);float distance=40;Vec3 normal;
    int first=g.structureRay(origin,dir,31,distance);
    check("a Santa shot traces the physical shelter roof before reaching a cookie",first>=0&&g.rayBallistic(origin,dir,31,distance,normal)&&distance<30);
    if(first<0){g.pvpStop();return fail+1;}
    const int shelter=defs[first].shelter;
    size_t total=0;for(const auto& d:defs)total+=d.shelter==shelter;
    fresh();aim(0,origin,origin+dir*30);const int mag=g.weapons[W_M4].mag;g.tryFire();
    const size_t bulletHole=countBroken();
    check("an actual rifle trigger consumes ammunition and removes a localized outer cell",g.weapons[W_M4].mag==mag-1&&bulletHole>=1&&bulletHole<=3);
    check("one bullet cannot flatten the shelter or expose its entire roof",countBroken(shelter)<total&&g.structureRay(origin,dir,31,distance)>=0);
    check("remaining layers still block line of sight under the first bullet hole",!g.lineOfSight(origin,origin+dir*30));
    int shots=1;
    while(shots<24&&g.structureRay(origin,dir,31,distance)>=0){aim(0,origin,origin+dir*30);g.tryFire();++shots;}
    check("repeated actual rifle shots drill through successive roof layers",shots>=3&&shots<24&&g.structureRay(origin,dir,31,distance)<0);
    check("a visible drilled opening also removes ballistic and sight collision",!g.rayBallistic(origin,dir,30,distance,normal)&&g.lineOfSight(origin,origin+dir*30));
    check("drilling one firing lane leaves the rest of the same shelter standing",countBroken(shelter)>0&&countBroken(shelter)<total/8);
    logLine("[christmasstructure] roof penetration: %d real trigger pulls, %zu broken cells of %zu in shelter",shots,countBroken(shelter),total);

    fresh();first=g.structureRay(origin,dir,31,distance);const Vec3 impact=origin+dir*distance+Vec3(0,.035f,0);
    Grenade rocket;rocket.type=GT_FRAG;rocket.impact=rocket.rocket=true;rocket.alive=true;rocket.throwOwner=owner;rocket.sourceWeapon=W_RPG;
    rocket.pos=impact;rocket.heading=dir;rocket.radius=rpg::config().radius;rocket.dmg=rpg::config().enemyDamage;rocket.selfDmg=rpg::config().damage;
    g.throwDetonate(rocket,false);const size_t blastHole=countBroken(shelter);
    logLine("[christmasstructure] actual RPG at=(%.3f,%.3f,%.3f) radius=%.2f damage=%.1f target=%d shelter=%d broke=%zu all=%zu blasts=%d",impact.x,impact.y,impact.z,rocket.radius,rocket.dmg,first,shelter,blastHole,countBroken(),g.rpgs.blasts);
    check("an actual RPG detonation breaks a wider patch than a rifle bullet",blastHole>bulletHole);
    check("the same RPG impact leaves deeper roof layers and most of the shelter intact",blastHole<total/3&&g.structureRay(origin,dir,31,distance)>=0);
    const size_t beforeInvalid=countBroken();g.structureBlast(impact,100000,1,owner,W_RPG);g.structureBlast(impact,7,std::numeric_limits<float>::quiet_NaN(),owner,W_RPG);
    check("invalid explosion radii and non-finite damage cannot clear the map",countBroken()==beforeInvalid);
    const int farShelter=defs.back().shelter;
    check("a localized explosion cannot damage distant shelters",farShelter==shelter||countBroken(farShelter)==0);

    fresh();first=g.structureRay(origin,dir,31,distance);aim(0,origin,origin+dir*30);
    const int life=g.airLife(owner);const bool accepted=g.structureShot(owner,life,1,first,0,origin,dir);const size_t prior=countBroken();
    check("a valid authoritative firearm request removes one physical layer",accepted&&prior>0);
    const int next=g.structureRay(origin,dir,31,distance);
    check("duplicate and rapid repeated requests cannot remove extra layers",next>=0&&!g.structureShot(owner,life,1,next,0,origin,dir)&&!g.structureShot(owner,life,2,next,0,origin,dir)&&countBroken()==prior);
    g.gameTime+=1;
    check("stale life and wrong held weapon requests cannot damage shelters",!g.structureShot(owner,life+1,3,next,0,origin,dir)&&!g.structureShot(owner,life,3,next,1,origin,dir)&&countBroken()==prior);
    g.christmas.phase=CHRISTMAS_PREPARATION;
    check("preparation blocks destructive firearm requests",!g.structureShot(owner,life,4,next,0,origin,dir));
    const bool prepDamage=g.structureDamage(next,1000,origin);g.structureBlast(impact,7,1000,owner,W_RPG);
    check("preparation also blocks direct and already airborne structural damage",!prepDamage&&countBroken()==prior);
    g.christmas.phase=CHRISTMAS_INTERMISSION;g.structureBlast(impact,7,1000,owner,W_RPG);
    check("late explosive impacts cannot destroy cover after the round ends",!g.structureDamage(next,1000,origin)&&countBroken()==prior);
    g.christmas.phase=CHRISTMAS_ACTIVE;g.christmas.paused=true;g.structureBlast(impact,7,1000,owner,W_RPG);
    check("disconnection pause freezes structural combat",!g.structureDamage(next,1000,origin)&&countBroken()==prior);g.christmas.paused=false;
    g.christmas.santaId=cookie;
    check("cookies cannot forge Santa's structural attacks",!g.structureShot(owner,life,5,next,0,origin,dir));g.christmas.santaId=owner;
    g.structureBlast(impact,7,1000,cookie,W_RPG);
    check("cookie-owned explosives cannot damage Hunt shelters",countBroken()==prior);

    fresh();aim(0,origin,origin+dir*30);first=g.structureRay(origin,dir,31,distance);
    g.christmas.find(cookie)->pos=g.pvpm.find(cookie)->pos=origin+dir*5;
    check("a living cookie in the firing lane blocks a structural shot",first>=0&&!g.structureShot(owner,g.airLife(owner),1,first,0,origin,dir)&&countBroken()==0);
    g.christmas.find(cookie)->status=CHRISTMAS_ESCAPED;
    check("an escaped cookie's retained PvP body cannot block structural fire",g.pvpm.find(cookie)->alive&&g.structureShot(owner,g.airLife(owner),2,first,0,origin,dir)&&countBroken()==1);

    fresh();aim(0,origin,origin+dir*30);const Vec3 forgedOrigin=origin+Vec3(1.4f,0,0);
    const int forgedCell=g.structureRay(forgedOrigin,dir,31,distance);const size_t beforeOrigin=countBroken();
    const bool gridReady=g.colGrid.valid;g.colGrid.valid=false;g.colliders.push_back({origin+Vec3(.5f,-.5f,-.5f),origin+Vec3(.7f,.5f,.5f)});
    float obstructionDistance=1.4f;Vec3 obstructionNormal;
    check("invalidated-grid world rays use the current collider array",g.rayWorld(origin,{1,0,0},1.4f,obstructionDistance,obstructionNormal)&&std::fabs(obstructionDistance-.5f)<.001f&&!g.lineOfSight(origin,forgedOrigin));
    check("a nearby shot origin cannot be forged through solid cover",forgedCell>=0&&!g.lineOfSight(origin,forgedOrigin)&&!g.structureShot(owner,g.airLife(owner),1,forgedCell,0,forgedOrigin,dir)&&countBroken()==beforeOrigin);g.colliders.pop_back();g.colGrid.valid=gridReady;
    fresh();g.christmas.santaFreeze=.75f;g.structureBlast(impact,7,1000,owner,W_RPG);
    check("a rocket already airborne still damages cover when Santa is snow-stunned",countBroken()>0);g.christmas.santaFreeze=0;

    fresh();const size_t colliderCount=g.colliders.size();g.player.pos={140,32,christmasZ(420)};
    bool fully=true;for(size_t i=0;i<defs.size();++i)if(defs[i].shelter==shelter)fully&=g.structureDamage((int)i,defs[i].health+1,origin);
    check("every wall roof support and decoration cell of a shelter can be destroyed",fully&&countBroken(shelter)==total);
    check("fully removed shelter has no invisible overhead collider",g.lineOfSight(origin,origin+dir*30)&&!g.rayBallistic(origin,dir,30,distance,normal));
    bool collisionGone=true;for(size_t i=0;i<defs.size();++i)if(defs[i].shelter==shelter){const int c=g.christmasStructures.items[i].collider;collisionGone&=c>=0&&(g.colliders[c].flags&(CF_NO_BULLET|CF_NO_PLAYER|CF_NO_VISION))==(CF_NO_BULLET|CF_NO_PLAYER|CF_NO_VISION);}
    check("all destroyed shelter cells release bullet movement and vision collision together",collisionGone);
    const Vec3 home=christmasStretchZ({0,1,426}),above=home+Vec3(0,34,0);
    for(int n=0;n<12;++n)g.structureBlast(home+Vec3(0,9,0),20,10000,owner,W_RPG);
    check("even repeated maximum explosions leave the final house protected",!g.lineOfSight(above,home)&&g.rayBallistic(above,{0,-1,0},33,distance,normal));
    ++g.christmas.turn;g.christmasReconcile();
    check("the next Santa turn restores every shelter cell without growing collision storage",countBroken()==0&&g.colliders.size()==colliderCount&&!g.lineOfSight(origin,origin+dir*30)&&g.christmasStructures.turn==g.christmas.turn);
    bool zeroSeq=true;for(size_t i=0;i<defs.size();i++)zeroSeq&=g.christmasStructures.items[i].seq==0&&(g.christmasStructures.items[i].health>0||defs[i].kind==CHS_DOOR||defs[i].kind==CHS_BARRICADE);
    check("round restoration clears per-cell sequence and damage history",zeroSeq);
    const auto started=GetTickCount64();for(int n=0;n<1000;n++){float d=32;g.structureRay(origin+Vec3((n%17)*.07f,0,(n%13)*.09f),dir,31,d);}
    logLine("[christmasstructure] 1000 localized roof queries: %llu ms, cells=%zu buildings=%zu",(unsigned long long)(GetTickCount64()-started),defs.size(),shelters.size());
    check("Christmas destruction does not create a million-cell generic navigation grid",!g.nav.ready());
    // The same preserved house switches from sanctuary to physical siege.
    const int wall=g.christmasStructures.house.front();
    check("Hunt attacks cannot damage the captured sanctuary",!g.structureDamage(wall,1000,defs[wall].bounds.center())&&g.christmasHouseIntegrity()==1);
    g.christmas.stage=CHRISTMAS_SIEGE;++g.christmas.stageSerial;g.christmas.prepLeft=0;g.christmasSiegeWorldUpdate(0);
    check("Siege activates solid full-height entrance doors",!g.christmasStructures.doors.empty()&&!g.lineOfSight({0,1,532},{0,1,545}));
    bool sealed=true;
    // Check the center and the old bypasses at each side of the doorway,
    // including a jumping capsule. Intact geometry must block every entry.
    for(float x:{-3.15f,-2.8f,0.f,2.8f,3.15f})for(float y:{0.f,1.5f,2.9f}){
        Vec3 body{x,y,535};for(int step=0;step<50;++step)g.moveCircle(body,.34f,{0,0,.16f},1.8f,.45f);
        sealed&=body.z<539;
    }
    check("front barricade seals the jambs and jump-height entry",sealed);
    const float pristineHouse=g.christmasHouseIntegrity();g.christmas.prepLeft=3;
    check("Siege setup time protects house panels from direct damage",!g.structureDamage(wall,1000,defs[wall].bounds.center())&&g.christmasHouseIntegrity()==pristineHouse);g.christmas.prepLeft=0;
    g.structureBlast(defs[wall].bounds.center(),7,1000,owner,W_RPG);
    check("expired Hunt explosives cannot carry structural damage into Siege",g.christmasHouseIntegrity()==pristineHouse);
    Vec3 entry(0,0,532);int doorShots=0;
    for(;doorShots<40;doorShots++){float t=20;const int hit=g.structureRay({0,1.05f,532},{0,0,1},20,t);if(hit<0||(defs[hit].kind!=CHS_DOOR&&defs[hit].kind!=CHS_BARRICADE))break;g.structureDamage(hit,35,{0,1.05f,532});}
    for(int i=0;i<75;i++)g.moveCircle(entry,.34f,{0,0,.18f},1.8f,.45f);
    check("repeated chest-height attacks make an actual walkable door breach",doorShots>=3&&doorShots<30&&entry.z>541);
    check("Siege wall damage changes the cached house integrity",g.structureDamage(wall,defs[wall].health,{0,1,535})&&g.christmasHouseIntegrity()<1);
    auto* defender=g.christmas.find(cookie);defender->status=CHRISTMAS_ALIVE;defender->connected=true;defender->materials=0;defender->houseSupplyMask=0;defender->lastRequest=0;defender->pos={-7,0,549};g.gameTime+=1;
    defender->pos={-5,0,549};g.colGrid.valid=false;g.colliders.push_back({{-6.2f,0,548.4f},{-5.8f,2.5f,549.6f}});
    check("timber cannot be collected through an obstructing panel",!g.christmasHouseInteract(cookie,1)&&defender->materials==0&&defender->houseSupplyMask==0);g.colliders.pop_back();g.colGrid.valid=gridReady;defender->pos={-7,0,549};
    check("nearby timber supplies grant finite materials",g.christmasHouseInteract(cookie,1)&&defender->materials==3&&defender->houseSupplyMask==1);
    check("duplicate supply requests cannot grant resources twice",!g.christmasHouseInteract(cookie,1)&&defender->materials==3);
    defender->pos={0,0,540.3f};g.gameTime+=1;
    check("one timber builds a real front barricade",g.christmasHouseInteract(cookie,2)&&defender->materials==2&&!g.lineOfSight({0,1,538},{0,1,542}));
    int barrier=g.christmasStructures.barriers[0].front();g.structureDamage(barrier,10000,defs[barrier].bounds.center());const unsigned damagedSeq=g.christmasStructures.items[barrier].seq;g.gameTime+=1;
    const Vec3 priorSanta=g.christmas.find(owner)->pos;g.christmas.find(owner)->pos=defs[barrier].bounds.center();g.christmas.find(owner)->pos.y=2.65f;
    check("a repaired barricade cannot intersect a jumping player's feet",!g.christmasHouseInteract(cookie,3)&&defender->materials==2&&g.christmasStructures.items[barrier].health==0);g.christmas.find(owner)->pos=priorSanta;
    check("one timber repairs 55 percent of a destroyed section during combat",g.christmasHouseInteract(cookie,3)&&defender->materials==1&&std::fabs(g.christmasStructures.items[barrier].health/defs[barrier].health-.55f)<.005f&&g.christmasStructures.items[barrier].seq>damagedSeq);
    g.christmasStructureApply(barrier,0,damagedSeq,false);check("old damage cannot undo a newer authoritative repair",g.christmasStructures.items[barrier].health>0);
    defender->pos={7,0,556};g.gameTime+=1;g.christmasHouseInteract(cookie,4);defender->pos={0,0,560};g.gameTime+=1;
    check("cookies arm a finite frost trap at a real entry position",g.christmasHouseInteract(cookie,5)&&defender->materials==2&&(g.christmas.trapsMask&2));
    g.christmas.find(owner)->pos={0,0,560};g.christmasSiegeWorldUpdate(.025f);
    check("Santa triggers the trap once and receives a timed slowdown",(g.christmas.trapSpentMask&2)&&!(g.christmas.trapsMask&2)&&g.christmas.trapSlowLeft==3);
    g.gameTime+=1;check("a spent trap cannot be farmed or rearmed",!g.christmasHouseInteract(cookie,6));
    check("the back passage stays sealed through Siege",!g.lineOfSight({0,1,568},{0,1,600}));
    const float damagedHouse=g.christmasHouseIntegrity();g.christmas.stage=CHRISTMAS_KINGDOM;++g.christmas.stageSerial;g.christmasSiegeWorldUpdate(0);
    check("Kingdom opens portal and front door without repairing siege damage",g.lineOfSight({0,1,568},{0,1,600})&&g.christmasHouseIntegrity()==damagedHouse);
    Vec3 chase(0,0,532);for(int i=0;i<260;i++)g.moveCircle(chase,.34f,{0,0,.18f},1.8f,.45f);
    check("Kingdom clears the defended front lane for Santa's actual chase capsule",chase.z>576&&g.christmasStructures.items[barrier].health==0);
    g.christmas.stage=CHRISTMAS_HUNT;++g.christmas.turn;++g.christmas.stageSerial;g.christmasStructureReset();
    check("next round restores house and seals magical passage",g.christmasHouseIntegrity()==1&&!g.lineOfSight({0,1,568},{0,1,600}));
    g.pvpStop();g.mapIndex=0;g.buildLevel();g.structureReset();
    check("leaving the valley clears its dynamic runtime from other game modes",g.christmasStructures.items.empty());
    logLine("[christmasstructure] %d passed, %d failed",pass,fail);return fail;
}
