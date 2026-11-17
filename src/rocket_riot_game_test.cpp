#include "game.h"
#include "mapdef.h"
#include "armory_net.h"
#include <algorithm>
#include <cmath>
#include <memory>

int runRocketRiotGameTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[riotgame] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;
    const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    auto cleanup=[&](){g.pvpStop();g.net.leave();prog::g_prof=profile;g_set=settings;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("rocket_riot");
    if(!map){check("Rocket Riot arena registered",false);cleanup();return failed;}
    auto ready=[&](){
        g.pvpStop();g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;
        g.hostilesEnabled=false;g.enemies.clear();g.pvpBotCount=0;g.botRosterCustom=false;
        g.clearGameplayInput();g.pvpStart(PVP_ROCKET_RIOT);g.rocketRiotLoadout();
        // Controlled physics fixture; authored-map routes have their own suite.
        g.ballisticWorld.clear();g.colliders.clear();g.ramps.clear();g.colliders.push_back({{-100,-2,-100},{100,0,100}});g.buildCollisionGrid();
        g.riotCover.items.clear();
        g.player.pos={0,0,0};g.player.vel={};g.player.onGround=true;g.player.pitch=g.player.yaw=0;g.spawnShield=0;
        for(int id:{g.pvpLocalId(),70}){auto& p=g.pvpm.addPlayer(id,0,id==70?"CHALLENGER":"LOCAL");p.life=std::max(1,p.life);p.alive=p.present=p.connected=true;p.health=100;p.armor=0;p.protectUntil=0;p.pos={float(id==70?12:0),0,0};}
        g.player.health=100;g.player.armor=0;g.pvpm.t+=3;g.throwTimer=g.meleeTimer=0;g.weapons[6].switchTimer=0;
    };
    auto round=[&](Vec3 at,int owner){Grenade grenade;grenade.pos=grenade.origin=at;grenade.impact=true;grenade.armDist=0;grenade.radius=RIOT_BLAST_RADIUS;grenade.dmg=RIOT_ENEMY_DAMAGE;grenade.selfDmg=RIOT_SELF_DAMAGE;grenade.throwOwner=owner;g.throwSubmit(grenade);return grenade;};
    ready();const int local=g.pvpLocalId();
    check("starts with one M320 round and full replenishing reserve",g.rocketRiotOn()&&g.curWeapon==6&&g.weapons[6].mag==1&&g.weapons[6].reserve==32);
    bool blocked=true;for(int w=0;w<WEAPON_COUNT;++w){g.switchWeapon(w);blocked&=g.curWeapon==6&&g.pvpEvolutionAllowedWeapon(w)==(w==6);}
    check("every alternate firearm and katana selection is blocked",blocked);
    bool noGadgets=true;for(int type=0;type<GT_COUNT;++type){noGadgets&=g.grenadeCount(type)==0;g.grenadeType=type;g.throwGrenade();}
    g.melee();check("gadgets and melee cannot be deployed",noGadgets&&g.grenadesList.empty()&&g.meleeTimer==0&&g.knives==0&&!g.gunshipActive());
    bool configs=true;for(int w=0;w<WEAPON_COUNT;++w){auto config=armory::fromLegacy(w,-1,false,false);configs&=netArmoryAllowed(config,ARMORY_NET_ROCKET_RIOT,0,0)==(w==6);}
    check("network appearance policy allows only stock M320",configs);
    check("authority rejects ordinary gun grenade and gadget damage",!g.pvpDamage(local,70,50,false,{},0)&&!g.pvpDamage(local,70,50,false,{},PVP_FRAG_WEAPON)&&!g.pvpDamage(local,70,50,false,{},GUNSHIP_WEAPON)&&g.pvpm.find(70)->health==100);

    g.weapons[6].mag=0;g.weapons[6].reserve=0;g.rocketRiotUpdate(.01f);
    check("infinite reserve never refills the empty chamber",g.weapons[6].reserve==32&&g.weapons[6].mag==0);
    g.startReload();const bool reload=g.weapons[6].reloading;
    for(int i=0;i<200;++i)g.updateWeapons(.02f);
    check("full native reload completes and loads only one round",reload&&!g.weapons[6].reloading&&g.weapons[6].mag==1&&g.weapons[6].reserve>0);
    ready();g.weapons[6].mag=0;g.startReload();
    for(int frame=0;frame<220&&g.grenadesList.empty();++frame){g.mousePressed[0]=true;g.updateWeapons(.02f);}
    g.mousePressed[0]=false;
    const bool oneRound=g.grenadesList.size()==1&&g.weapons[6].mag==0;
    g.tryFire();
    check("trigger on reload completion cannot fire an extra chambered round",oneRound&&g.grenadesList.size()==1&&g.weapons[6].mag==0);

    ready();auto self=round({0,.08f,0},local);g.throwDetonate(self);
    check("pointblank floor blast is armed and costs at most twelve health",g.player.health>=88&&g.player.health<100&&g.riot.blasts==1);
    check("floor shot creates controlled upward rocket jump",!g.player.onGround&&g.player.vel.y>12&&g.player.vel.y<=RIOT_MAX_VERTICAL&&g.riot.launches==1);
    const float onceHp=g.player.health;const Vec3 onceVelocity=g.player.vel;g.throwDetonate(self);
    check("same projectile cannot detonate or apply damage and impulse twice",g.riot.blasts==1&&g.player.health==onceHp&&length2(g.player.vel-onceVelocity)<.00001f);
    float apex=0;bool finite=true;
    for(int frame=0;frame<240;frame++){g.updatePlayer(1.f/120);apex=std::max(apex,g.player.pos.y);finite&=std::isfinite(g.player.pos.x+g.player.pos.y+g.player.pos.z);}
    check("normal collision physics clears a balcony then lands without fall damage",finite&&apex>3.4f&&apex<6&&g.player.onGround&&std::fabs(g.player.pos.y)<.05f&&g.player.health==onceHp);

    ready();g.colliders.push_back({{-4,2.8f,-4},{4,3.3f,4}});g.buildCollisionGrid();g.rocketRiotLaunchLocal({0,14.5f,0});float headroom=0;
    for(int frame=0;frame<180;frame++){g.updatePlayer(1.f/120);headroom=std::max(headroom,g.player.pos.y);}
    check("rocket jump respects ceiling and lands instead of getting stuck",headroom<1.25f&&g.player.onGround&&g.player.pos.y>=-.01f);
    ready();g.colliders.push_back({{1.4f,0,-4},{1.8f,8,4}});g.buildCollisionGrid();g.rocketRiotLaunchLocal({11.5f,7,0});float furthest=0;
    for(int frame=0;frame<180;frame++){g.updatePlayer(1.f/120);furthest=std::max(furthest,g.player.pos.x);}
    check("lateral impulse uses capsule collision rather than crossing walls",furthest<1.15f&&g.player.onGround);

    ready();auto* target=g.pvpm.find(70);target->pos={2.4f,0,0};
    Enemy body;body.pvpBotId=70;body.pos=target->pos;body.alive=true;body.health=100;body.passive=true;g.enemies.push_back(body);
    auto nearby=round({0,.15f,0},local);g.throwDetonate(nearby);
    check("nearby opponent takes authoritative damage and knockback",target->health>0&&target->health<100&&g.enemies[0].vel.x>5&&g.enemies[0].vel.y>0);
    check("damage and displacement award no kill points",g.pvpm.find(local)->score==0);
    g.pvpm.find(70)->protectUntil=0;auto lethal=round(target->pos+Vec3(0,.5f,0),local);g.throwDetonate(lethal);
    check("close direct blast kills through real PvP health path",!g.pvpm.find(70)->alive&&g.pvpm.find(70)->health==0&&g.pvpm.find(local)->kills==1&&g.pvpm.find(local)->score==0);

    ready();target=g.pvpm.find(70);target->pos={3,0,0};g.colliders.push_back({{1,0,-5},{1.5f,4,5}});g.buildCollisionGrid();auto behind=round({0,.1f,0},local);g.throwDetonate(behind);
    check("solid wall blocks blast damage to an opponent",g.pvpm.find(70)->health==100);
    ready();g.pvpm.find(70)->pos={2,0,0};g.pvpm.find(70)->protectUntil=g.pvpm.t+2;auto protectedRound=round({1.8f,.1f,0},local);g.throwDetonate(protectedRound);
    check("spawn protection blocks damage and knockback",g.pvpm.find(70)->health==100);

    ready();g.player.pitch=-1.5f;g.weapons[6].cooldown=0;g.tryFire();
    check("actual trigger emits an armed one-shot M320 projectile",g.grenadesList.size()==1&&g.grenadesList[0].armDist==0&&g.grenadesList[0].dmg==RIOT_ENEMY_DAMAGE&&g.weapons[6].mag==0);
    for(int i=0;i<80&&!g.grenadesList.empty();i++)g.updateGrenadesStep(1.f/120);
    check("actual floor projectile detonates and launches shooter",g.riot.blasts==1&&g.riot.launches==1&&g.player.vel.y>10);

    ready();g.spawnPvpBot({70,0,1});
    check("bot receives same one-round launcher",!g.enemies.empty()&&g.enemies.back().operatorWeapon==RIOT_WEAPON&&g.pvpBotWeapons[70].mag==1);
    // Exercise the real arena, navigation, projectiles, damage, respawns and
    // moving objective together. This is simulated gameplay, not a render/FPS
    // benchmark or a claim about human players on separate computers.
    g.pvpStop();g.mapIndex=map->id;g.gameMode=MODE_DEATHMATCH;g.pvpSel=PVP_ROCKET_RIOT;g.pvpBotCount=4;g.botRosterCustom=false;
    g.demo=false;g.netChoice=0;g.netMode=1;g.state=ST_PLAY;g.clearGameplayInput();g.deploy();
    check("normal deployment builds the real arena and starts four live opponents",g.rocketRiotOn()&&g.enemies.size()==4&&g.riotCover.items.size()==16&&g.ramps.size()==4);
    g.player.pos={0,0,-25};g.player.vel={};
    std::map<int,Vec3> lastPosition;std::map<int,float> stalled;
    bool bodiesValid=true,launcherOnly=true,roofVisited=false;float longestStall=0;int highScore=0,totalKills=0;
    for(int frame=0;frame<3600&&!g.pvpm.over;frame++) {
        g.clearGameplayInput();g.update(1.f/60);
        const Vec3 zone=g.pvpm.rules->points[clampInt(g.pvpm.riotZone,0,(int)g.pvpm.rules->points.size()-1)].pos;
        for(const auto& enemy:g.enemies)if(enemy.pvpBotId&&enemy.alive) {
            bodiesValid&=std::isfinite(enemy.pos.x+enemy.pos.y+enemy.pos.z)&&std::fabs(enemy.pos.x)<29&&std::fabs(enemy.pos.z)<29&&enemy.pos.y>=-.1f&&enemy.pos.y<12;
            launcherOnly&=enemy.operatorWeapon==RIOT_WEAPON&&g.pvpBotWeapons[enemy.pvpBotId].mag<=1;
            roofVisited|=enemy.pos.y>=3.4f&&std::fabs(enemy.pos.x)>14;
            if(lastPosition.count(enemy.pvpBotId)&&length2(enemy.pos-lastPosition[enemy.pvpBotId])<.000001f&&length(enemy.pos-zone)>6)
                stalled[enemy.pvpBotId]+=1.f/60;
            else stalled[enemy.pvpBotId]=0;
            longestStall=std::max(longestStall,stalled[enemy.pvpBotId]);lastPosition[enemy.pvpBotId]=enemy.pos;
        }
        totalKills=0;for(const auto& p:g.pvpm.pl){highScore=std::max(highScore,p.score);totalKills+=p.kills;}
    }
    logLine("[riotgame] gameplay smoke: blasts=%d kills=%d highScore=%d roof=%d longestStall=%.2f",g.riot.blasts,totalKills,highScore,(int)roofVisited,longestStall);
    check("60-second arena simulation produces real launcher combat and eliminations",g.riot.blasts>5&&totalKills>0);
    check("bots reach elevated objectives and earn zone points",roofVisited&&highScore>0&&g.pvpm.riotEvent>=2);
    check("arena bots retain bounded finite bodies and launcher-only loadouts",bodiesValid&&launcherOnly);
    check("bots do not stall away from objectives for twelve seconds",longestStall<12);
    cleanup();logLine("[riotgame] ---- %d pass, %d fail ----",passed,failed);return failed;
}
