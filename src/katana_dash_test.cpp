#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#define private public
#include "game.h"
#undef private

int runKatanaDashTests(Game&) {
    int failures=0;
    auto check=[&](bool ok,const char* name){logLine("[katanatest] %s %s",ok?"PASS":"FAIL",name);if(!ok)failures++;};
    const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    const Settings settings=g_set;const UpgLevels levels=g_upgLocal;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;g_upgLocal=UpgLevels();
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    auto fresh=[&](){g.pvpStop();g.net.leave();g.resetGame();g.enemies.clear();g.colliders.clear();g.ramps.clear();g.trav.clear();
        g.activePowerups.clear();g.pickups.clear();g.eProjs.clear();g.pendingSpawns.clear();g.bounds={-20,20,-20,20};g.buildCollisionGrid();
        g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;g.demo=false;g.mute=true;g.curWeapon=W_KATANA;g.player.pos={0,0,0};g.player.yaw=g.player.pitch=0;
        g.player.onGround=true;g.player.health=100;g.player.stamina=1;g.player.rootT=g.player.mantleT=0;g.meleeTimer=g.throwTimer=0;
        g.katanaDashT=g.katanaDashCooldown=0;g.katanaDashHits.clear();g.weapons[W_KATANA]=WeaponState();g.vm.inspectT=0;g.upg.open=false;g.wpnMenuOpen=false;g.showScores=false;};
    auto enemy=[&](Vec3 at,int id=0){Enemy e;e.pos=at;e.passive=true;e.health=e.maxHealth=1000;e.scale=1;e.netId=id;g.enemies.push_back(e);};
    auto finish=[&](){for(int i=0;i<6;i++)g.updateKatanaDash(.05f);};

    fresh();
    for(int i=0;i<6;i++)enemy({-.95f+i*.38f,0,-1.7f},i+1);
    enemy({0,0,-5.5f},7);enemy({0,0,1.5f},8);enemy({3.5f,0,0},9);
    bool began=g.katanaPowerAttack();bool initial=began;
    for(int i=0;i<6;i++)initial&=std::fabs(g.enemies[i].health-780)<.01f;
    check(initial,"one power cleave damages every frontal target without a four-target cap");
    check(std::fabs(g.player.stamina-.8f)<.001f,"starting a power attack consumes only twenty percent stamina");
    check(g.meleeStage==2&&g.meleeStruck,"power attack uses the finisher animation without scheduling duplicate normal damage");
    finish();bool once=true;for(int i=0;i<7;i++)once&=std::fabs(g.enemies[i].health-780)<.01f;
    check(once,"dash sweep reaches new targets and strikes each enemy only once");
    check(g.enemies[7].health==1000&&g.enemies[8].health==1000,"targets behind and outside the frontal cone stay unharmed");
    check(std::fabs(g.player.pos.z+3.5f)<.02f&&std::fabs(g.player.pos.x)<.01f&&g.katanaDashT==0,"clear-ground dash travels three and a half metres then stops");
    g.meleeTimer=0;float stamina=g.player.stamina;
    check(!g.katanaPowerAttack()&&g.player.stamina==stamina&&g.katanaDashCooldown>4,"cooldown rejects an immediate repeat without consuming more stamina");
    g.updateKatanaDash(10); // timer updates are bounded like the game frame clock
    check(g.katanaDashCooldown>4,"a malformed long frame cannot erase the entire cooldown");

    fresh();g.colliders={{{-8,0,-1.5f},{8,4,-1.45f}}};g.buildCollisionGrid();enemy({0,0,-2});
    began=g.katanaPowerAttack();finish();
    check(began&&g.player.pos.z>-1.15f&&!g.circleBlocked(g.player.pos.x,g.player.pos.z,0,.36f,1.8f,STEP_HEIGHT),"dash stops before a thin wall without tunneling or overlap");
    check(g.enemies[0].health==1000,"the cleave cannot damage an enemy through a wall");
    fresh();{
        MeshBuilder meshes[MAT_COUNT];meshes[MAT_CONCRETE].addBox({0,1.5f,-1.5f},{8,3,.1f},{1,1,1});
        g.buildBallisticWorld(meshes,MAT_COUNT);enemy({0,0,-2});g.katanaPowerAttack();
        check(g.enemies[0].health==1000,"a visible rendered wall blocks the cleave even without a walking collider");
    }
    fresh();{
        g.colliders={{{-4,0,-1.55f},{4,3,-1.45f}}};g.buildCollisionGrid();
        MeshBuilder meshes[MAT_COUNT];
        meshes[MAT_CONCRETE].addBox({-2,1.5f,-1.5f},{2.8f,3,.1f},{1,1,1});
        meshes[MAT_CONCRETE].addBox({2,1.5f,-1.5f},{2.8f,3,.1f},{1,1,1});
        g.buildBallisticWorld(meshes,MAT_COUNT);enemy({0,0,-2});g.katanaPowerAttack();
        check(std::fabs(g.enemies[0].health-780)<.01f,"an open rendered doorway does not inherit an invisible coarse blade blocker");
    }
    fresh();AABB glass{{-8,0,-1.5f},{8,4,-1.45f}};glass.flags=CFP_GLASS_SHOOT;g.colliders.push_back(glass);g.buildCollisionGrid();enemy({0,0,-2});
    g.katanaPowerAttack();finish();
    check(g.player.pos.z>-1.15f,"a shoot-through pane still blocks physical dash movement");
    fresh();g.colliders={{{-4,0,0},{4,2,4}}};g.buildCollisionGrid();g.player.pos={0,2,1};g.katanaPowerAttack();finish();
    check(g.player.pos.z>-.4f&&std::fabs(g.player.pos.y-2)<.01f,"dash stops at an unsupported ledge instead of crossing the gap");

    fresh();g.player.stamina=.19f;check(!g.katanaPowerAttack()&&g.player.stamina==.19f,"insufficient stamina refuses the attack");
    g.player.stamina=1;g.player.onGround=false;check(!g.katanaPowerAttack(),"airborne players cannot dash across gaps");
    g.player.onGround=true;g.weapons[W_KATANA].reloading=true;check(!g.katanaPowerAttack(),"a reload blocks the power attack");
    g.weapons[W_KATANA].reloading=false;g.weapons[W_KATANA].switchTimer=.1f;check(!g.katanaPowerAttack(),"a weapon swap blocks the power attack");
    g.weapons[W_KATANA].switchTimer=0;g.throwTimer=.1f;check(!g.katanaPowerAttack(),"a grenade throw blocks the power attack");
    g.throwTimer=0;g.state=ST_MENU;check(!g.katanaPowerAttack(),"menus cannot trigger the power attack");
    g.state=ST_PLAY;g.player.health=0;check(!g.katanaPowerAttack(),"dead players cannot trigger the power attack");

    fresh();g_set.key[ACT_AIM]=VK_RBUTTON;g.pressed[VK_RBUTTON]=g.keys[VK_RBUTTON]=true;g.mousePressed[1]=g.mouseDown[1]=true;g.updateWeapons(.01f);
    check(g.katanaDashT>0&&!g.aiming&&g.adsT==0,"right click invokes katana power attack without entering ADS");

    fresh();{
        PvpRules rules;g.pvpm.start(rules,PVP_TDM);auto& self=g.pvpm.addPlayer(1,0,"POWER TEST");
        self.protectUntil=10;self.life=1;g.spawnShield=10;
        for(int i=0;i<6;i++)enemy({-.9f+i*.36f,0,-1.7f},i+1);
        g.katanaPowerAttack();finish();
        check(self.protectUntil<=g.pvpm.t&&g.spawnShield==0,"a successful power attack immediately ends local PvP spawn protection");
        check(g.hfx.stats.shotsFired==1&&self.shots==1,"a multi-victim power cleave registers one attack rather than one shot per victim");
        g.pvpStop();
    }

    auto remoteHost=[&](int mode){
        g.gameMode=(GameMode)mode;g.net.m_role=NET_HOST;g.net.m_id=1;g.net.m_team=0;g.net.m_coop=true;
        NetPlayer local;local.id=1;local.local=true;local.team=0;g.net.m_players.push_back(local);
        NetPlayer source;source.id=2;source.weapon=W_KATANA;source.alive=true;source.pvpLife=source.ownerLife=1;g.net.m_players.push_back(source);
        g.net.meleeCover=[&](int shooter,int target){return g.katanaCover(shooter,target);};
        g.ex=ExtractionState();g.exLife=ExLifeState();
        for(int id:{1,2}){g.exLife.slots[id].present=true;g.exLife.slots[id].status=XL_ACTIVE;}
    };
    auto reportBot=[&](int id,float damage,bool cleave){
        Net::EvHitBot hit;hit.bot=id;hit.shooter=2;hit.dmg=damage;hit.head=false;hit.cleave=cleave;
        hit.weapon=W_KATANA;hit.armoryConfig.weapon=W_KATANA;hit.epoch=g.net.pvpEpoch;hit.life=g.net.findById(2)->pvpLife;
        g.net.evHitBots.push_back(hit);g.netHandleEvents();
    };
    fresh();remoteHost(MODE_EXTRACTION);enemy({0,0,-2},71);g.enemies.back().creature=XC_STALKER;
    reportBot(71,220,true);
    check(std::fabs(g.enemies[0].health-780)<.01f,"Extraction host applies the client's explicit power cleave at the full 220 damage");
    reportBot(71,220,true);
    check(std::fabs(g.enemies[0].health-780)<.01f,"a duplicate co-op cleave report cannot damage the same target again");
    enemy({.8f,0,-2},72);g.enemies.back().creature=XC_STALKER;reportBot(72,220,true);
    check(std::fabs(g.enemies[1].health-780)<.01f,"one co-op power window can damage another frontal enemy");
    g.colliders={{{-4,0,-3},{4,4,-2.95f}}};g.buildCollisionGrid();enemy({0,0,-4},73);g.enemies.back().creature=XC_STALKER;
    reportBot(73,220,true);
    check(g.enemies[2].health==1000,"host cover validation rejects a co-op power report through a wall");
    g.colliders.clear();g.buildCollisionGrid();enemy({-.8f,0,-2},74);g.enemies.back().creature=XC_STALKER;
    g.net.m_cleave[2].started-=.5f;reportBot(74,220,true);
    check(g.enemies[3].health==1000,"host cooldown rejects a new co-op power swing before five seconds");
    g.net.m_cleave[2].started-=5.f;reportBot(74,220,true);
    check(std::fabs(g.enemies[3].health-780)<.01f,"host accepts a new co-op power swing after the cooldown");
    enemy({0,0,-1.8f},75);g.enemies.back().creature=XC_STALKER;reportBot(75,220,false);
    check(std::fabs(g.enemies[4].health-830)<.01f,"ordinary Extraction katana reports retain the existing 170 damage cap");
    fresh();remoteHost(MODE_SURVIVAL);g.upg.table[2].lvl[W_KATANA]=2;enemy({0,0,-2},80);g.enemies.back().armorMul=.2f;
    reportBot(80,220,true);
    check(std::fabs(g.enemies[0].health-(1000-220*upgEffect(2,1).damage))<.01f,"wave co-op power damage uses host upgrade levels and keeps melee armor bypass");

    fresh();g.net.m_role=NET_HOST;g.net.m_id=1;g.net.m_team=0;g.net.m_coop=false;
    NetPlayer local;local.id=1;local.local=true;local.team=0;local.weapon=W_KATANA;local.pvpLife=local.ownerLife=1;g.net.m_players.push_back(local);
    NetPlayer ally;ally.id=2;ally.team=0;ally.rx=0;ally.rz=-1.5f;ally.pvpLife=1;g.net.m_players.push_back(ally);
    for(int id=3;id<=4;id++){NetPlayer peer;peer.id=id;peer.team=1;peer.x=peer.rx=id==3?-.9f:.9f;peer.z=peer.rz=-1.5f;peer.pvpLife=1;g.net.m_players.push_back(peer);}
    std::map<int,int> reports;bool damageValid=true;
    g.net.hitGate=[&](int shooter,int target,float damage,bool head,int weapon){reports[target]++;damageValid&=shooter==1&&std::fabs(damage-220)<.01f&&!head&&weapon==W_KATANA;return false;};
    g.katanaPowerAttack();finish();
    check(reports[2]==0&&reports[3]==1&&reports[4]==1&&damageValid,"LAN cleave reports every hostile once while protecting a teammate");
    g.net.m_role=NET_OFF;g.net.hitGate=nullptr;g.net.m_players.clear();
    g.pvpStop();prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;g_upgLocal=levels;
    logLine("[katanatest] ---- %d failed ----",failures);return failures;
}
