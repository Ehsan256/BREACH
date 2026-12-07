#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <functional>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"
#include "level_pool.h"
#include "level_shipment_source.h"

int runFieldContractTests(Game& g) {
    rnd01Seed(0xC047u);
    int fail=0;
    auto check=[&](bool ok,const std::string& name){logLine("[contracts] %s %s",ok?"PASS":"FAIL",name.c_str());if(!ok)fail++;};
    g.net.leave();g.pvpStop();g.mapIndex=MAP_STREET;g.buildLevel();
    g.state=ST_PLAY;g.demo=false;g.gameMode=MODE_SURVIVAL;g.player.health=100;g.enemies.clear();
    g.colliders.clear();g.ramps.clear();g.trav.clear();g.bounds={-40,40,-40,40};g.buildCollisionGrid();g.buildNavGrid();
    g.player.pos={0,0,0};g.wave=5;g.waveClear=false;g.experience=ExperienceState();
    g.experienceUpdate(.01f);
    check(g.experience.rallyActive&&g.experience.scavenger,"wave five offers a three-cache scavenger run");
    bool separated=true;
    for(int i=0;i<3;i++)for(int j=0;j<i;j++)separated&=length(g.experience.rallyStops[i]-g.experience.rallyStops[j])>=6;
    check(separated,"three caches are distinct locations rather than repeat pickups");
    int score=g.score;g.player.armor=ARMOR_MAX-10;g.player.health=96;
    for(auto& w:g.weapons)w.reserve=0;
    for(int stop=0;stop<3;stop++) {
        g.player.pos=g.experience.rally;
        for(int frame=0;frame<8;frame++)g.experienceUpdate(.1f);
        check(g.experience.rallyStage==stop+1,"visiting cache "+std::to_string(stop+1)+" advances exactly one stage");
        if(stop<2)check(g.score==score,"partial route grants no completion reward");
    }
    check(g.experience.rallyDone&&!g.experience.rallyActive&&g.score==score+250&&
        g.player.health==100&&g.player.armor==ARMOR_MAX&&g.weapons[W_M4].reserve>0,"full route pays +250, ammo, capped health and armor");
    for(int frame=0;frame<20;frame++)g.experienceUpdate(.1f);
    check(g.score==score+250,"completed caches cannot pay again");

    auto hold=[&]() {
        g.experience=ExperienceState();g.experience.wave=g.wave;g.experience.rallyActive=true;
        g.experience.rally={0,0,0};g.player.pos={-1,0,0};g.player.health=100;g.waveClear=false;g.state=ST_PLAY;g.enemies.clear();
    };
    hold();g.colliders={{{-.2f,0,-10},{.2f,3,10}}};g.buildCollisionGrid();g.experience.rally={1,0,0};
    g.experienceUpdate(.1f);
    check(g.experience.rallyProgress==0&&!g.experience.rallyInZone,"a nearby point cannot be captured through a wall");
    g.player.pos={1,0,0};Enemy enemy;enemy.pos={-1,0,0};g.enemies.push_back(enemy);g.experienceUpdate(.1f);
    check(g.experience.rallyProgress>0&&!g.experience.rallyContested,"an enemy in a sealed adjacent room cannot contest");
    g.enemies[0].pos={2,0,0};float progress=g.experience.rallyProgress;g.experienceUpdate(.1f);
    check(g.experience.rallyContested&&g.experience.rallyProgress==progress,"an enemy inside the actual room stops capture");
    g.enemies.clear();g.player.pos.y=2;g.experienceUpdate(.1f);
    check(g.experience.rallyProgress==progress,"standing on another floor cannot capture the point below");
    g.colliders.clear();g.buildCollisionGrid();
    hold();g.experience.rallyLeft=.05f;score=g.score;g.experienceUpdate(.1f);
    check(!g.experience.rallyActive&&!g.experience.rallyDone&&g.score==score,"timeout closes the optional contract without payment");
    hold();g.waveClear=true;g.experienceUpdate(.1f);
    check(!g.experience.rallyActive&&!g.experience.rallyDone,"wave clear does not wait for an unfinished contract");
    hold();g.state=ST_PAUSE;g.experienceUpdate(.1f);
    check(g.experience.rallyLeft==60&&g.experience.rallyProgress==0,"solo pause freezes contract time and capture");
    g.state=ST_PLAY;g.player.health=0;g.experienceUpdate(.1f);
    check(!g.experience.rallyActive,"a lethal frame cannot collect a contract reward");
    hold();g.gameMode=MODE_PRACTICE;g.experience.map=g.mapIndex;g.experienceUpdate(.1f);
    check(!g.experience.rallyActive,"Practice cannot inherit a Survival contract");
    hold();g.gameMode=MODE_SURVIVAL;g.net.m_role=NET_HOST;g.experienceUpdate(.1f);g.net.m_role=NET_OFF;
    check(!g.experience.rallyActive,"solo contracts never award private LAN bonuses");
    hold();g.gameMode=MODE_ZOMBIE;g.wave=8;g.experience.wave=-1;g.experienceUpdate(.01f);
    check(!g.experience.rallyActive,"Zombie closes legacy solo contracts so its shared wave trials own the objective HUD");

    g.player.pos={0,0,0};g.pickups.clear();g.trav.addKillVolume({{-40,-1,-40},{40,4,40}});g.spawnSupplyDrop();
    check(g.pickups.empty(),"supply placement refuses lethal ground even when the nav mesh is open");
    g.trav.clear();g.trav.addWater(-40,-40,40,40,2,0,1);g.spawnSupplyDrop();
    check(g.pickups.empty(),"supply placement refuses deep water");
    g.trav.clear();
    g.colliders={{{-2,0,-2},{-1,4,2}},{{1,0,-2},{2,4,2}},{{-2,0,-2},{2,4,-1}},{{-2,0,1},{2,4,2}}};
    g.buildCollisionGrid();g.buildNavGrid();g.spawnSupplyDrop();
    check(g.pickups.empty(),"unreachable nearby cells do not receive supply drops");

    for(int m=0;m<mapDefCount();m++) {
        if(m==poolMapId()&&!poolAssetsAvailable()) {
            logLine("[contracts] SKIP Pool Day: optional original assets not installed");
            continue;
        }
        if(std::string(mapDef(m).key)=="mp_shipment"&&!shipmentSourceAssetsAvailable()) {
            logLine("[contracts] SKIP Shipment Source: optional original assets not installed");
            continue;
        }
        g.mapIndex=m;g.buildLevel();g.player.pos=g.playerSpawn;g.pickups.clear();
        rnd01Seed(0xC047u+m);
        bool safe=true;int placed=0;
        for(int sample=0;sample<4;sample++) {
            g.spawnSupplyDrop();if(g.pickups.empty())continue;placed++;
            Vec3 p=g.pickups.back().pos-Vec3(0,.28f,0),d=p-g.player.pos;d.y=0;
            std::vector<Vec3> path;
            // Undoing the pickup's .28 m bob offset can round just below the floor.
            bool blocked=g.circleBlocked(p.x,p.z,p.y+.001f,.36f,1.82f,0);
            bool found=g.nav.findPath(g.player.pos,p,path),partial=g.nav.lastPathPartial();
            bool valid=length(d)<=14.01f&&!blocked&&found&&!partial&&!g.trav.deepAt(p.x,p.z,p.y);
            if(!valid)logLine("[contracts] supply %s at %.3f %.3f %.3f: dist=%.2f blocked=%d found=%d partial=%d",
                mapDef(m).key,p.x,p.y,p.z,length(d),blocked,found,partial);
            safe&=valid;
            g.pickups.clear();
        }
        if(!placed)logLine("[contracts] no supply candidates from %s spawn %.2f %.2f %.2f",mapDef(m).key,g.player.pos.x,g.player.pos.y,g.player.pos.z);
        check(safe&&placed>0,std::string(mapDef(m).key)+": supplies are near the player on reachable, walkable floors");
    }
    g.experience=ExperienceState();g.enemies.clear();g.pickups.clear();g.mapIndex=MAP_STREET;g.buildLevel();
    g.player.pos=g.playerSpawn;g.player.health=100;g.gameMode=MODE_SURVIVAL;
    logLine("[contracts] ---- %d failed ----",fail);return fail;
}
