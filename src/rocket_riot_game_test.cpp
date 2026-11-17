#include "game.h"
#include "mapdef.h"
#include "armory_net.h"
#include <algorithm>
#include <cmath>
#include <memory>

int runRocketRiotGameTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[riotgame] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;const auto rpgConfig=rpg::config();
    const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    auto cleanup=[&](){g.pvpStop();g.net.leave();rpg::mutableConfig()=rpgConfig;prog::g_prof=profile;g_set=settings;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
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
        g.player.health=100;g.player.armor=0;g.pvpm.t+=3;g.throwTimer=g.meleeTimer=0;g.weapons[RIOT_WEAPON].switchTimer=0;
    };
    auto round=[&](Vec3 at,int owner){Grenade grenade;grenade.pos=grenade.origin=at;grenade.impact=grenade.rocket=true;grenade.armDist=0;grenade.radius=RIOT_BLAST_RADIUS;grenade.dmg=RIOT_ENEMY_DAMAGE;grenade.selfDmg=RIOT_SELF_DAMAGE;grenade.throwOwner=owner;g.throwSubmit(grenade);return grenade;};
    ready();const int local=g.pvpLocalId();
    check("starts with one RPG-7 round and full replenishing reserve",g.rocketRiotOn()&&g.curWeapon==RIOT_WEAPON&&g.weapons[RIOT_WEAPON].mag==1&&g.weapons[RIOT_WEAPON].reserve==32);
    bool blocked=true;for(int w=0;w<WEAPON_COUNT;++w){g.switchWeapon(w);blocked&=g.curWeapon==RIOT_WEAPON&&g.pvpEvolutionAllowedWeapon(w)==(w==RIOT_WEAPON);}
    check("every alternate firearm and katana selection is blocked",blocked);
    bool noGadgets=true;for(int type=0;type<GT_COUNT;++type){noGadgets&=g.grenadeCount(type)==0;g.grenadeType=type;g.throwGrenade();}
    g.melee();check("gadgets and melee cannot be deployed",noGadgets&&g.grenadesList.empty()&&g.meleeTimer==0&&g.knives==0&&!g.gunshipActive());
    bool configs=true;for(int w=0;w<WEAPON_COUNT;++w){auto config=armory::fromLegacy(w,-1,false,false);configs&=netArmoryAllowed(config,ARMORY_NET_ROCKET_RIOT,0,0)==(w==RIOT_WEAPON);}
    check("network appearance policy allows only stock RPG-7",configs);
    check("authority rejects ordinary gun M320 grenade and gadget damage",!g.pvpDamage(local,70,50,false,{},0)&&!g.pvpDamage(local,70,50,false,{},6)&&!g.pvpDamage(local,70,50,false,{},PVP_FRAG_WEAPON)&&!g.pvpDamage(local,70,50,false,{},GUNSHIP_WEAPON)&&g.pvpm.find(70)->health==100);

    g.weapons[RIOT_WEAPON].mag=0;g.weapons[RIOT_WEAPON].reserve=0;g.rocketRiotUpdate(.01f);
    check("infinite reserve never refills the empty chamber",g.weapons[RIOT_WEAPON].reserve==32&&g.weapons[RIOT_WEAPON].mag==0);
    g.startReload();const bool reload=g.weapons[RIOT_WEAPON].reloading;float reloadElapsed=0;
    while(g.weapons[RIOT_WEAPON].reloading&&reloadElapsed<5){g.updateWeapons(.005f);reloadElapsed+=.005f;}
    check("native RPG reload completes in one third of stock time and loads one rocket",reload&&!g.weapons[RIOT_WEAPON].reloading&&std::fabs(reloadElapsed-3.4f/3.f)<.012f&&g.weapons[RIOT_WEAPON].mag==1&&g.weapons[RIOT_WEAPON].reserve>0);
    ready();rpg::mutableConfig().reloadTime=10;rpg::mutableConfig().maxAmmo=1;g.weapons[RIOT_WEAPON].mag=0;g.startReload();reloadElapsed=0;
    while(g.weapons[RIOT_WEAPON].reloading&&reloadElapsed<5){g.updateWeapons(.005f);reloadElapsed+=.005f;}
    check("custom RPG reload and reserve settings cannot slow or exhaust Riot",std::fabs(reloadElapsed-3.4f/3.f)<.012f&&g.weapons[RIOT_WEAPON].mag==1&&g.weapons[RIOT_WEAPON].reserve>=30);
    rpg::mutableConfig()=rpgConfig;
    ready();g.weapons[RIOT_WEAPON].mag=0;g.startReload();
    for(int frame=0;frame<220&&g.grenadesList.empty();++frame){g.mousePressed[0]=true;g.updateWeapons(.02f);}
    g.mousePressed[0]=false;
    const bool oneRound=g.grenadesList.size()==1&&g.weapons[RIOT_WEAPON].mag==0;
    g.tryFire();
    check("trigger on reload completion cannot fire an extra chambered round",oneRound&&g.grenadesList.size()==1&&g.weapons[RIOT_WEAPON].mag==0);

    ready();g.tryFire();g.startReload();float cancelElapsed=0;
    auto& cancelWeapon=g.weapons[RIOT_WEAPON];
    while(cancelWeapon.mag==0&&cancelElapsed<RIOT_RELOAD_TIME){g.updateWeapons(.005f);cancelElapsed+=.005f;}
    const bool committedBeforeEnd=cancelWeapon.mag==1&&cancelWeapon.reloading&&cancelElapsed<1.f;
    g.player.sprinting=true;g.updateWeapons(.001f);cancelElapsed+=.001f;g.player.sprinting=false;
    const bool cancelledAfterCommit=!cancelWeapon.reloading&&cancelWeapon.mag==1;
    g.tryFire();
    const bool directBlocked=cancelWeapon.cooldown>0&&cancelWeapon.mag==1&&g.grenadesList.size()==1;
    g.mousePressed[0]=true;g.updateWeapons(.005f);cancelElapsed+=.005f;g.mousePressed[0]=false;
    bool nativeBlocked=g.grenadesList.size()==1;
    while(cancelElapsed<RIOT_RELOAD_TIME){
        g.updateWeapons(.005f);cancelElapsed+=.005f;
        if(cancelElapsed<RIOT_RELOAD_TIME-.001f)nativeBlocked&=g.grenadesList.size()==1;
    }
    g.tryFire();
    check("sprint cancel after round commit cannot bypass the full Riot shot interval",committedBeforeEnd&&cancelledAfterCommit&&directBlocked&&nativeBlocked&&cancelElapsed>=RIOT_RELOAD_TIME-.005f&&g.grenadesList.size()==2&&cancelWeapon.mag==0);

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

    ready();auto* target=g.pvpm.find(70);target->pos={18,0,0};
    Enemy body;body.pvpBotId=70;body.pos=target->pos;body.alive=true;body.health=100;body.passive=true;g.enemies.push_back(body);
    auto nearby=round({0,.15f,0},local);g.throwDetonate(nearby);
    check("outer fringe beyond the stock radius damages and pushes a surviving opponent",target->health>0&&target->health<100&&g.enemies[0].vel.x>2&&g.enemies[0].vel.y>0);
    check("damage and displacement award no kill points",g.pvpm.find(local)->score==0);
    ready();g.pvpm.find(70)->pos={8,0,0};auto lethal=round({0,.2f,0},local);g.throwDetonate(lethal);
    check("nearby splash kills a full-health opponent without a direct hit",!g.pvpm.find(70)->alive&&g.pvpm.find(70)->health==0&&g.pvpm.find(local)->kills==1&&g.pvpm.find(local)->score==0);
    ready();g.pvpm.find(70)->pos={3,0,0};g.pvpm.find(70)->armor=100;auto armored=round({0,.2f,0},local);g.throwDetonate(armored);
    check("close splash remains lethal through full normal armor",!g.pvpm.find(70)->alive&&g.pvpm.find(70)->health==0);
    ready();g.pvpm.find(70)->pos={22,0,0};auto edge=round({0,.2f,0},local);g.throwDetonate(edge);
    check("tripled stock RPG radius reaches an exposed opponent at twenty-two metres",g.pvpm.find(70)->health>0&&g.pvpm.find(70)->health<100);
    ready();g.pvpm.find(70)->pos={22.6f,0,0};auto beyond=round({0,.2f,0},local);g.throwDetonate(beyond);
    check("opponent beyond twenty-two point five metres remains unharmed",g.pvpm.find(70)->health==100);

    ready();target=g.pvpm.find(70);target->pos={3,0,0};g.colliders.push_back({{1,0,-5},{1.5f,4,5}});g.buildCollisionGrid();auto behind=round({0,.1f,0},local);g.throwDetonate(behind);
    check("solid wall blocks blast damage to an opponent",g.pvpm.find(70)->health==100);
    ready();g.pvpm.find(70)->pos={2,0,0};g.pvpm.find(70)->protectUntil=g.pvpm.t+2;auto protectedRound=round({1.8f,.1f,0},local);g.throwDetonate(protectedRound);
    check("spawn protection blocks damage and knockback",g.pvpm.find(70)->health==100);

    ready();g.player.pitch=-1.5f;g.weapons[RIOT_WEAPON].cooldown=0;g.tryFire();
    check("actual trigger emits an armed one-shot RPG-7 rocket with tripled radius",RIOT_WEAPON==W_RPG&&g.grenadesList.size()==1&&g.grenadesList[0].rocket&&g.grenadesList[0].armDist==0&&std::fabs(g.grenadesList[0].radius-22.5f)<.001f&&g.grenadesList[0].dmg==RIOT_ENEMY_DAMAGE&&g.weapons[RIOT_WEAPON].mag==0);
    const Vec3 firedOrigin=g.grenadesList.empty()?Vec3():g.grenadesList.front().pos;
    for(int i=0;i<80&&!g.grenadesList.empty();i++)g.updateGrenadesStep(1.f/120);
    check("actual floor projectile detonates and launches shooter",g.riot.blasts==1&&g.riot.launches==1&&g.player.vel.y>10);
    if(g.riot.blasts!=1||g.riot.launches!=1||g.player.vel.y<=10){
        const auto* shooter=g.pvpm.find(local);const Vec3 blast=shooter?shooter->impactSource:Vec3();
        logLine("[riotgame] floor rocket diagnostics origin=(%.4f,%.4f,%.4f) blast=(%.4f,%.4f,%.4f) blasts=%d launches=%d hp=%.3f velocity=(%.3f,%.3f,%.3f) remaining=%u",firedOrigin.x,firedOrigin.y,firedOrigin.z,blast.x,blast.y,blast.z,g.riot.blasts,g.riot.launches,g.player.health,g.player.vel.x,g.player.vel.y,g.player.vel.z,(unsigned)g.grenadesList.size());
    }
    float actualApex=0;const float actualJumpHealth=g.player.health;
    for(int frame=0;frame<240;frame++){g.updatePlayer(1.f/120);actualApex=std::max(actualApex,g.player.pos.y);}
    check("actual RPG floor jump clears the balcony and lands without additional damage",actualApex>3.4f&&actualApex<6&&g.player.onGround&&std::fabs(g.player.pos.y)<.05f&&g.player.health==actualJumpHealth);

    ready();g.spawnPvpBot({70,0,1});
    check("bot receives same one-round launcher",!g.enemies.empty()&&g.enemies.back().operatorWeapon==RIOT_WEAPON&&g.pvpBotWeapons[70].mag==1);
    if(!g.enemies.empty()){
        auto& bot=g.enemies.back();bot.pos={0,0,-15};bot.reaction=0;g.pvpm.find(70)->pos=bot.pos;g.pvpm.find(70)->protectUntil=0;
        g.updatePvpBots(.01f);
    }
    check("bot trigger launches a real RPG rocket under the bot owner",g.grenadesList.size()==1&&g.grenadesList[0].rocket&&g.grenadesList[0].throwOwner==70&&std::fabs(g.grenadesList[0].radius-22.5f)<.001f&&g.pvpBotWeapons[70].mag==0);
    // Exercise the real arena, navigation, projectiles, damage, respawns and
    // moving objective together. This is simulated gameplay, not a render/FPS
    // benchmark or a claim about human players on separate computers.
    g.pvpStop();g.mapIndex=map->id;g.gameMode=MODE_DEATHMATCH;g.pvpSel=PVP_ROCKET_RIOT;g.pvpBotCount=4;g.botRosterCustom=false;
    // Use the engine's default gameplay stream so earlier isolated fixtures or
    // other suites cannot change this match's spawn and combat variation.
    rnd01Seed(0);g.gameTime=0;
    g.demo=false;g.netChoice=0;g.netMode=1;g.state=ST_PLAY;g.clearGameplayInput();g.deploy();
    check("normal deployment builds the real arena and starts four live opponents",g.rocketRiotOn()&&g.enemies.size()==4&&g.riotCover.items.size()==16&&g.ramps.size()==4);
    g.player.pos={0,0,-25};g.player.vel={};
    std::map<int,Vec3> lastPosition;std::map<int,float> stalled;
    bool bodiesValid=true,launcherOnly=true,roofVisited=false;float longestStall=0,simulatedSeconds=0;int highScore=0,totalKills=0;
    // Lethal splash can keep the first minute continuously contested. Exercise
    // the complete five-minute match and allow one bounded overtime minute.
    for(int frame=0;frame<360*60&&!g.pvpm.over;frame++) {
        g.clearGameplayInput();g.update(1.f/60);
        simulatedSeconds=(frame+1)/60.f;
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
        if((frame+1)%3600==0)logLine("[riotgame] match progress seconds=%.0f blasts=%d kills=%d highScore=%d rotations=%d overtime=%d",simulatedSeconds,g.riot.blasts,totalKills,highScore,g.pvpm.riotEvent,(int)g.pvpm.riotOvertime);
    }
    logLine("[riotgame] full match: seconds=%.2f blasts=%d kills=%d highScore=%d roof=%d longestStall=%.2f over=%d winner=%d",simulatedSeconds,g.riot.blasts,totalKills,highScore,(int)roofVisited,longestStall,(int)g.pvpm.over,g.pvpm.winnerPlayer);
    check("full arena match produces real launcher combat and eliminations",g.riot.blasts>5&&totalKills>0);
    check("bots reach elevated objectives as the zone rotates",roofVisited&&g.pvpm.riotEvent>=2);
    const auto* winner=g.pvpm.find(g.pvpm.winnerPlayer);
    check("full match finishes with a winner who earned the highest objective score",g.pvpm.over&&winner&&winner->score>0&&winner->score==highScore);
    check("arena bots retain bounded finite bodies and launcher-only loadouts",bodiesValid&&launcherOnly);
    check("bots do not stall away from objectives for twelve seconds",longestStall<12);
    cleanup();logLine("[riotgame] ---- %d pass, %d fail ----",passed,failed);return failed;
}
