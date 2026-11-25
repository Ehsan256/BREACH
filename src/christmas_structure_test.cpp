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
    auto countBroken=[&](int shelter=-1){size_t n=0;for(size_t i=0;i<defs.size();++i)if((shelter<0||defs[i].shelter==shelter)&&g.christmasStructures.items[i].health<=0)++n;return n;};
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
    bool homeStatic=true;for(const auto& d:defs)if(d.bounds.mx.z>CHRISTMAS_FINISH_Z&&d.bounds.mn.z<christmasZ(440)&&d.bounds.mx.x>-12&&d.bounds.mn.x<12)homeStatic=false;
    check("the destination house is excluded from destructible cells",homeStatic);
    const Vec3 hub=CHRISTMAS_SHELTERS[0];Vec3 origin=hub+Vec3(2.17f,32,1.73f),dir(0,-1,0);float distance=40;Vec3 normal;
    int first=g.structureRay(origin,dir,31,distance);
    check("a Santa shot traces the physical shelter roof before reaching a cookie",first>=0&&g.rayBallistic(origin,dir,31,distance,normal)&&distance<30);
    if(first<0){g.pvpStop();return fail+1;}
    const int shelter=defs[first].shelter;
    size_t total=0;for(const auto& d:defs)total+=d.shelter==shelter;
    fresh();aim(0,origin,origin+dir*30);const int mag=g.weapons[0].mag;g.tryFire();
    const size_t bulletHole=countBroken();
    check("an actual rifle trigger consumes ammunition and removes a localized outer cell",g.weapons[0].mag==mag-1&&bulletHole>=1&&bulletHole<=3);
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
    check("preparation blocks destructive firearm requests",!g.structureShot(owner,life,4,next,0,origin,dir));g.christmas.phase=CHRISTMAS_ACTIVE;
    g.christmas.santaId=cookie;
    check("cookies cannot forge Santa's structural attacks",!g.structureShot(owner,life,5,next,0,origin,dir));g.christmas.santaId=owner;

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
    bool zeroSeq=true;for(auto& p:g.christmasStructures.items)zeroSeq&=p.seq==0&&p.health>0;
    check("round restoration clears per-cell sequence and damage history",zeroSeq);
    const auto started=GetTickCount64();for(int n=0;n<1000;n++){float d=32;g.structureRay(origin+Vec3((n%17)*.07f,0,(n%13)*.09f),dir,31,d);}
    logLine("[christmasstructure] 1000 localized roof queries: %llu ms, cells=%zu buildings=%zu",(unsigned long long)(GetTickCount64()-started),defs.size(),shelters.size());
    check("Christmas destruction does not create a million-cell generic navigation grid",!g.nav.ready());
    g.pvpStop();g.mapIndex=0;g.buildLevel();g.structureReset();
    check("leaving the valley clears its dynamic runtime from other game modes",g.christmasStructures.items.empty());
    logLine("[christmasstructure] %d passed, %d failed",pass,fail);return fail;
}
