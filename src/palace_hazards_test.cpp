#include "game.h"
#include <algorithm>
#include <cmath>

int runPalaceHazardTests(Game& g) {
    int pass=0,fail=0;auto ck=[&](const char* n,bool ok){(ok?pass:fail)++;logLine("[palacehazards] %s %s",ok?"PASS":"FAIL",n);};
    const auto profile=prog::g_prof;const bool ro=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    g.pvpStop();g.net.leave();g.mapIndex=woodenPalaceMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();
    const auto geometry=g.colliders;
    auto ready=[&](){
        g.pvpStop();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.clearGameplayInput();g.pvpStart(PVP_CASTEL);
        g.player.pos={-90,0,0};g.player.onGround=true;g.player.vel={};g.player.armor=0;g.spawnShield=0;
        auto* p=g.pvpm.find(g.pvpLocalId());p->pos=g.player.pos;p->armor=0;p->protectUntil=0;g.curWeapon=W_M4;
        g.colliders=geometry;g.buildCollisionGrid();g.palaceReset();
    };
    auto place=[&](Vec3 pos){g.player.pos=pos;g.player.vel={};g.pvpm.find(g.pvpLocalId())->pos=pos;};
    auto target=[&](int id,Vec3 pos){auto& p=g.pvpm.addPlayer(id,1,"HAZARD TARGET");p.life=1;p.health=100;p.armor=0;p.alive=p.present=true;p.protectUntil=0;p.pos=pos;};
    auto age=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++){g.gameTime+=.02f;g.palaceUpdate(.02f);}};
    ready();ck("Castel exposes air support, C130 and anti-air with existing inventories",g.castelOn()&&g.grenadeCount(GT_AIR)==1&&g.grenadeCount(GT_GUNSHIP)==2&&g.antiAirCount()==3);
    ck("28 finite authored hazards include powder kegs and pressure charges",g.palaceHazards.items.size()==28&&std::count_if(g.palaceHazards.items.begin(),g.palaceHazards.items.end(),[](const PalaceHazard& h){return h.kind==1;})==10);
    int keg=0,trap=0;for(size_t i=0;i<g.palaceHazards.items.size();i++)if(g.palaceHazards.items[i].kind){trap=(int)i;break;}
    const Vec3 barrel=g.palaceHazards.items[keg].pos,plate=g.palaceHazards.items[trap].pos;
    place(barrel+Vec3(3,0,0));Vec3 origin=g.cameraPos(),dir=normalize(barrel+Vec3(0,.65f,0)-origin);
    g.player.yaw=std::atan2(-dir.x,-dir.z);g.player.pitch=std::asin(dir.y);
    float distance=0;ck("hitscan finds the actual barrel before surrounding geometry",g.palaceRay(origin,dir,10,distance)==keg&&distance<4);
    ck("first rifle bullet damages the powder keg without instant explosion",g.palaceShot(g.pvpLocalId(),g.airLife(g.pvpLocalId()),1,keg,0,origin,dir)&&g.palaceHazards.items[keg].health>0&&g.palaceHazards.items[keg].fuse<0);
    float hp=g.palaceHazards.items[keg].health;
    ck("duplicate request cannot apply prop damage twice",!g.palaceShot(g.pvpLocalId(),g.airLife(g.pvpLocalId()),1,keg,0,origin,dir)&&g.palaceHazards.items[keg].health==hp);
    ck("weapon rate gate rejects multiple hits within one trigger interval",!g.palaceShot(g.pvpLocalId(),g.airLife(g.pvpLocalId()),2,keg,0,origin,dir));
    g.gameTime+=.12f;
    ck("second valid rifle hit lights a readable fuse",g.palaceShot(g.pvpLocalId(),g.airLife(g.pvpLocalId()),3,keg,0,origin,dir)&&g.palaceHazards.items[keg].fuse>.6f);
    place({-90,0,0});target(20,barrel+Vec3(1.05f,0,0));target(21,barrel+Vec3(4.5f,0,0));target(22,barrel+Vec3(1.05f,5,0));
    age(1);
    ck("powder explosion kills a close unarmored target through real PvP damage",!g.pvpm.find(20)->alive&&g.pvpm.find(20)->health==0);
    ck("blast falloff injures a more distant player",g.pvpm.find(21)->health>0&&g.pvpm.find(21)->health<100);
    ck("solid upper floor protects players above the blast",g.pvpm.find(22)->health==100);
    hp=g.pvpm.find(21)->health;g.palaceDetonate(keg);
    ck("spent explosive cannot detonate or damage twice",g.pvpm.find(21)->health==hp&&g.palaceHazards.items[keg].spent);
    ready();place(plate);g.palaceUpdate(.01f);
    ck("stepping on a pressure trap starts its escape warning",g.palaceHazards.items[trap].fuse>1.2f);
    age(.6f);ck("warning interval does not damage the player",g.player.health==100);
    place(plate+Vec3(0,0,5));age(.7f);
    ck("a player can escape the trap before detonation",g.player.health==100&&g.palaceHazards.items[trap].spent);
    ready();place(plate);g.palaceUpdate(.01f);age(1.4f);
    ck("remaining on a triggered trap causes authoritative health loss",g.player.health<30&&g.palaceHazards.items[trap].spent);
    ready();place({-90,0,0});target(20,barrel+Vec3(3.5f,0,0));
    g.colliders.push_back({barrel+Vec3(1.5f,0,-2),barrel+Vec3(1.8f,3,2)});g.buildCollisionGrid();g.palaceDetonate(keg);
    ck("physical wall blocks an environmental blast",g.pvpm.find(20)->health==100);
    ready();g.palaceBlast(barrel+Vec3(1,1,0),4);
    ck("nearby authoritative explosions start a delayed powder chain reaction",g.palaceHazards.items[keg].fuse>0&&g.palaceHazards.items[keg].fuse<.6f);
    ready();place({-90,0,0});
    AirStrike strike;strike.pos={0,.08f,35};strike.owner=g.pvpLocalId();strike.life=g.airLife(strike.owner);
    ck("uncovered courtyard player remains exposed to air support",g.airExposed(strike,{0,0,35}));
    ck("courtyard cover top does not become artificial air immunity",g.palaceAirTarget({0,2.5f,35}));
    bool sheltered=true;for(int team=0;team<2;team++)for(int floor=0;floor<4;floor++){
        Vec3 inside={WoodenPalace::side(team)*44.f,floor*5.f,0};strike.pos=inside;sheltered&=!g.airExposed(strike,inside)&&g.palaceAirTarget(inside);
    }
    ck("all four floors retain physical aerial shelter while castle targets are allowed",sheltered);
    Grenade marker;marker.type=GT_AIR;marker.throwId=900;marker.throwOwner=g.pvpLocalId();marker.airLife=g.airLife(marker.throwOwner);marker.pos=WoodenPalace::flag(0);
    g.airBegin(marker);ck("purple smoke in a castle summons a barrage against its roof",g.air.strikes.size()==1);
    marker.throwId++;marker.pos={0,.1f,35};g.airBegin(marker);ck("purple smoke in the courtyard summons a real strike",g.air.strikes.size()==2);
    ck("C130 can link from a protected castle",g.gunshipBegin(g.pvpLocalId(),g.airLife(g.pvpLocalId()),1));
    auto* flight=&g.gunship.flights[g.pvpLocalId()];flight->age=GUNSHIP_LINK_TIME+.1f;const int shots=flight->shots;
    ck("C130 accepts a physical castle roof target and spends one shot",g.gunshipStrike(flight->owner,flight->life,flight->id,2,{-69,20.62f,0})&&flight->shots==shots-1);
    flight->cooldown=0;
    ck("C130 accepts a visible physical courtyard target",g.gunshipStrike(flight->owner,flight->life,flight->id,3,{0,.12f,35})&&flight->shots==shots-2);
    g.pvpStart(PVP_CASTEL);ck("match restart rearms hazards and clears persistent destruction",!g.palaceHazards.items[keg].spent&&g.palaceHazards.items[keg].fuse<0);
    g.pvpStop();g.mapIndex=0;g.buildLevel();g.palaceReset();
    ck("other maps retain normal air target rules and no castle hazards",g.palaceHazards.items.empty()&&g.palaceAirTarget({0,15,0}));
    prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;
    logLine("[palacehazards] %d passed, %d failed",pass,fail);return fail;
}
