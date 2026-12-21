// Real Game/PvP damage and lifecycle integration. Rendering is verified by the
// native visual probe separately; this suite does not claim a human playtest.
#include "game.h"
#include "mapdef.h"
#include "menu_layout.h"
#include "level_christmas.h"
#include "christmas_models.h"
#include <algorithm>
#include <cmath>
#include <memory>

int runChristmasGameTests(Game&){
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    struct Restore {decltype(g_set) settings;decltype(prog::g_prof) profile;bool readOnly,dirty;~Restore(){g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;}} restore{settings,profile,readOnly,dirty};
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto instance=std::make_unique<Game>();auto& g=*instance;g.mute=true;
    int pass=0,fail=0;auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[christmasgame] %s %s",ok?"PASS":"FAIL",name);};
    int vertices=0,triangles=0;const bool modelValid=christmasValidateModels(vertices,triangles);
    check("authored character geometry has finite vertices and valid triangle indices",modelValid&&vertices>0&&triangles>0);
    logLine("[christmasgame] authored model vertices=%d triangles=%d",vertices,triangles);
    const auto* map=mapDefByKey("christmas_valley");
    check("Christmas appends identifiers without renumbering existing modes",PVP_CHRISTMAS==15&&PVP_KNOCKOUT==14&&PVP_ROCKET_RIOT==13&&PVP_INFECTION==16&&PVP_DEATH_RACE==17&&PVP_COUNT==24&&PVP_HVT==18&&map&&map->id==30);
    if(!map)return ++fail;
    g.menuActivate(500+PVP_CHRISTMAS);
    check("menu selects the dedicated snowy journey",g.pvpSel==PVP_CHRISTMAS&&g.mapIndex==map->id&&g.gameMode==MODE_DEATHMATCH&&g.netMode==1);
    g.menuAdjust(RID_MAP,1);check("mode selection cannot silently choose an incompatible arena",g.mapIndex==map->id);
    const auto* rules=pvpRulesForMap(map->id);std::string error;
    check("Christmas map has a valid authored PvP ruleset",rules&&pvpValidateRules(*rules,error));
    bool isolated=rules!=nullptr;for(int mode=0;mode<PVP_COUNT;mode++)isolated&=rules&&rules->supports(mode)==(mode==PVP_CHRISTMAS);
    check("the journey does not inherit other arena objectives",isolated);
    if(!rules){logLine("[christmasgame] %s",error.c_str());return ++fail;}
    g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;g.pvpBotCount=1;g.botRoster.clear();g.botRosterCustom=false;g.hostilesEnabled=false;g.clearGameplayInput();
    check("normal game start creates a playable offline Santa rotation",g.pvpStart(PVP_CHRISTMAS)&&g.christmas.started&&g.christmas.players.size()==2);
    if(g.christmas.players.size()<2){g.pvpStop();return ++fail;}
    const int local=g.pvpLocalId();int other=-1;for(const auto& p:g.christmas.players)if(p.id!=local)other=p.id;
    auto role=[&](int santa){
        std::vector<int> roster;for(const auto& p:g.christmas.players)roster.push_back(p.id);
        for(unsigned seed=1;seed<1000;seed++){ChristmasState state;state.reset(g.pvpm.epoch,seed);state.start(roster);if(state.santaId==santa){g.christmas=state;break;}}
        g.christmasRt=ChristmasRuntime();g.christmasRt.botShot=10000;g.pvpAppliedLife=g.pvpGrantLife=0;g.state=ST_PLAY;
        for(auto& p:g.pvpm.pl){p.life=0;p.health=100;p.armor=0;p.alive=true;p.protectUntil=0;}
        g.christmasReconcile();for(const auto& b:g.botRoster)g.christmasRt.botWait[b.id]=10000;
    };
    auto advance=[&](float seconds){while(seconds>0){const float dt=std::min(.025f,seconds);g.gameTime+=dt;g.frameTime=dt;g.pvpUpdate(dt);seconds-=dt;}};
    auto pose=[&](int id,const Vec3& p){g.christmas.pose(id,p);if(auto* q=g.pvpm.find(id))q->pos=p;if(id==local)g.player.pos=p;};
    role(other);
    check("role assignment synchronizes authoritative life team and local spawn",g.pvpAppliedLife==g.christmas.find(local)->life&&g.pvpm.find(local)->team==0&&g.pvpm.find(other)->team==1&&g.player.pos.z<=CHRISTMAS_START_Z);
    check("preparation rejects real incoming damage",!g.pvpDamage(other,local,35,false,g.christmas.sleighPos,W_M4)&&g.player.health==100);
    advance(8.1f);g.spawnShield=0;for(auto& p:g.pvpm.pl)p.protectUntil=0;
    const Vec3 sheltered=CHRISTMAS_SHELTERS[0]+Vec3(0,0,8),botMuzzle=sheltered+Vec3(8,29.4f,0);
    pose(local,sheltered);g.christmas.sleighPos=botMuzzle-Vec3(0,1.4f,0);g.christmasReconcile();
    const auto brokenCells=[&](){int count=0;const auto& defs=christmasStructureLayout();for(size_t i=0;i<g.christmasStructures.items.size();++i)if(defs[i].kind==CHS_NORMAL&&g.christmasStructures.items[i].health<=0)++count;return count;};
    const int beforeBroken=brokenCells();const bool startedSheltered=!g.lineOfSight(botMuzzle,sheltered+Vec3(0,1,0));bool coverProtected=true;
    g.christmasRt.botShot=0;
    for(int volley=0;volley<40&&!g.lineOfSight(botMuzzle,sheltered+Vec3(0,1,0));++volley){g.gameTime+=.56f;g.christmasBots(.56f);coverProtected&=g.player.health==100;}
    check("bot Santa opens real shelter layers without hitting a cookie through cover",startedSheltered&&coverProtected&&brokenCells()>beforeBroken&&!g.circleBlocked(sheltered.x,sheltered.z,0,.36f,1.8f,0)&&g.lineOfSight(botMuzzle,sheltered+Vec3(0,1,0)));
    g.gameTime+=.56f;g.christmasBots(.56f);
    check("a subsequent bot attack damages the cookie through the actual breach",g.player.health==82);
    g.christmasRt.botShot=10000;g.player.health=g.pvpm.find(local)->health=100;
    const int departed=71;g.christmas.admit(departed);g.christmasReconcile();
    g.christmas.disconnect(departed);g.christmasReconcile();
    for(int i=0;i<6;++i)g.christmasReconcile();
    const auto ghost=std::find_if(g.pvpm.pl.begin(),g.pvpm.pl.end(),[&](const PvpPlayer& p){return p.id==departed;});
    const float ghostHealth=ghost!=g.pvpm.pl.end()?ghost->health:-1;
    check("disconnected cookies cannot leave a live damageable ghost",ghost!=g.pvpm.pl.end()&&!ghost->connected&&!ghost->present&&!ghost->alive&&!g.pvpm.find(departed)&&!g.pvpDamage(other,departed,35,false,g.christmas.sleighPos,W_M4)&&ghost->health==ghostHealth);
    check("repeated reconciliation retains one inactive record per departed cookie",std::count_if(g.pvpm.pl.begin(),g.pvpm.pl.end(),[&](const PvpPlayer& p){return p.id==departed;})==1);
    pose(local,christmasStretchZ({0,0,-360}));g.player.armor=g.pvpm.find(local)->armor=0;
    g.christmasRt.request=0;g.pressed['E']=true;g.christmasControls(.025f);g.pressed['E']=false;
    check("cookie E input activates host-owned icing protection",g.christmas.find(local)->guardHealth==45&&g.christmas.find(local)->guardCooldown==20);
    check("icing absorbs a real hit without reducing player health",g.pvpDamage(other,local,30,false,g.christmas.sleighPos,W_M4)&&g.player.health==100&&g.christmas.find(local)->guardHealth==15);
    check("a larger real hit breaks icing and applies only excess damage",g.pvpDamage(other,local,40,false,g.christmas.sleighPos,W_M4)&&g.player.health==75&&g.pvpm.find(local)->health==75&&g.christmas.find(local)->guardHealth==0);
    g.player.health=g.pvpm.find(local)->health=100;
    const Vec3 runStart=christmasStretchZ({0,0,-360});
    auto run=[&](){g.player.pos=runStart;g.player.vel={};g.player.yaw=PI;g.player.pitch=0;g.player.onGround=true;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.clearGameplayInput();g.keys[g_set.key[ACT_FORWARD]]=true;for(int i=0;i<20;i++)g.updatePlayer(.025f);g.clearGameplayInput();return length(g.player.pos-runStart);};
    const float permanentRun=run();g.pressed['Q']=true;g.christmasControls(.025f);g.pressed['Q']=false;const float qRun=run();
    g.christmas.stage=CHRISTMAS_SIEGE;const float ordinaryRun=run();g.christmas.stage=CHRISTMAS_HUNT;
    check("permanent Hunt speed affects real collision movement and Q cannot stack it",g.christmas.find(local)->rushLeft==0&&ordinaryRun>.5f&&permanentRun>ordinaryRun*1.45f&&permanentRun<ordinaryRun*1.85f&&std::fabs(qRun-permanentRun)<.01f);
    pose(local,runStart);g.player.vel={};g.christmas.find(local)->rushLeft=0;
    check("real Santa damage lowers the local health and adds feedback",g.pvpDamage(other,local,35,false,g.christmas.sleighPos,W_M4)&&g.player.health==65&&g.pvpm.find(local)->health==65&&g.player.damageFlash>0);
    check("cookie firearms cannot damage Santa during the Hunt",!g.pvpDamage(local,other,500,false,g.player.pos,W_M4)&&g.pvpm.find(other)->health==1000);
    const int oldLife=g.pvpAppliedLife;
    check("lethal Santa damage enters the actual death state",g.pvpDamage(other,local,65,false,g.christmas.sleighPos,W_M4)&&g.state==ST_DEAD&&g.player.health==0&&g.christmas.find(local)->status==CHRISTMAS_RESPAWNING);
    const int earned=g.christmas.find(other)->score;
    check("replayed lethal hits cannot score the same corpse",!g.pvpDamage(other,local,65,false,g.christmas.sleighPos,W_M4)&&g.christmas.find(other)->score==earned&&earned==10);
    advance(1.9f);check("dead cookie cannot respawn before two seconds",g.state==ST_DEAD&&g.pvpAppliedLife==oldLife);
    advance(.2f);check("real respawn restores health and restarts the entire journey",g.state==ST_PLAY&&g.player.health==100&&g.pvpAppliedLife==oldLife+1&&g.player.pos.z<=CHRISTMAS_START_Z&&g.christmas.find(local)->pos.z<=CHRISTMAS_START_Z);
    check("respawn faces the cookie toward the destination",std::cos(g.player.yaw)<-.99f);
    check("mode and ordinary PvP scores reconcile to the same awarded points",g.pvpm.find(other)->score==g.christmas.find(other)->score&&g.pvpm.find(local)->deaths==1);
    pose(local,CHRISTMAS_SHELTERS[0]);advance(.025f);
    check("an actual player body earns authored shelter progress",g.christmas.find(local)->score==10&&g.pvpm.find(local)->score==10);
    const auto input=[&](int id,int request,int kind,const Vec3& d=Vec3(0,1,0)){const auto* p=g.christmas.find(id);return "MI CS "+std::to_string(g.pvpm.epoch)+" "+std::to_string(p->life)+" "+std::to_string(g.christmas.stageSerial)+" "+std::to_string(request)+" "+std::to_string(kind)+" "+std::to_string(d.x)+" "+std::to_string(d.y)+" "+std::to_string(d.z);};
    auto* cp=g.christmas.find(local);cp->snowballs=2;pose(local,christmasSnowPiles().at(7));
    g.christmasRequest(local,input(local,10,1));
    check("authored snow piles between shelters actually replenish stock",g.christmas.find(local)->snowballs==5);
    g.christmas.find(local)->refillReady=0;pose(local,christmasStretchZ({90,0,-230}));g.christmasRequest(local,input(local,11,1));
    check("a collection request far from snow piles cannot create ammunition",g.christmas.find(local)->snowballs==5);
    pose(local,christmasStretchZ({0,0,-360}));g.christmas.find(local)->throwReady=0;
    g.christmasRt.request=11;g.mousePressed[0]=true;g.player.pitch=1.1f;g.christmasControls(.025f);g.mousePressed[0]=false;
    check("cookie fire input throws a real snowball instead of firing a gun",g.christmas.balls.size()==1&&g.christmas.find(local)->snowballs==4&&g.christmasRt.throwAnim>0);
    const int magazine=g.weapons[g.curWeapon].mag;g.tryFire();
    check("cookie trigger cannot bypass the firearm restriction",g.weapons[g.curWeapon].mag==magazine);
    pose(local,christmasStretchZ({0,0,420}));g.spawnShield=0;g.pvpm.find(local)->protectUntil=0;
    check("the warm house blocks incoming damage at its threshold",!g.pvpDamage(other,local,500,false,g.christmas.sleighPos,W_M4));advance(.025f);
    check("safe arrival awards once and leaves the Hunt running for house preparation",g.christmas.find(local)->arrived&&!g.christmas.escaped(local)&&g.christmas.find(local)->score==110&&g.christmas.phase==CHRISTMAS_ACTIVE);
    g.christmas.endTurn();
    const int firstSanta=g.christmas.santaId;advance(6.1f);
    check("next Santa receives the flying role and every cookie a fresh life",g.christmas.turn==2&&g.christmas.santaId!=firstSanta&&g.christmasSanta()&&g.player.pos.y>=24&&g.pvpm.find(local)->team==1&&g.pvpm.find(other)->team==0);
    check("the next Santa turn repairs shelter cells and their protection",brokenCells()==0&&!g.lineOfSight(botMuzzle,sheltered+Vec3(0,1,0)));
    advance(8.1f);g.spawnShield=0;for(auto& p:g.pvpm.pl)p.protectUntil=0;
    check("Santa can select every available weapon family",g.weaponRows()==WEAPON_COUNT&&g.pvpEvolutionAllowedWeapon(W_M4)&&g.pvpEvolutionAllowedWeapon(W_RPG)&&g.pvpEvolutionAllowedWeapon(W_GARAND)&&g.pvpEvolutionAllowedWeapon(W_SPECTRE));
    g.curWeapon=W_M4;auto& w=g.weapons[W_M4];w.mag=30;w.cooldown=w.switchTimer=0;w.reloading=false;reloadCancel(w);g.player.pitch=0;g.player.yaw=0;g.tryFire();
    check("flying Santa can actually discharge a weapon",w.mag==29&&g.vmFlash>0);
    g.christmas.santaFreeze=.8f;w.cooldown=0;g.tryFire();check("a snowball freeze stops real Santa weapon discharge",w.mag==29&&!g.christmasCanFire());
    const float frozenHealth=g.pvpm.find(other)->health;
    check("the damage authority rejects direct gun hits while Santa is frozen",!g.pvpDamage(local,other,1,false,g.christmas.sleighPos,W_M4)&&g.pvpm.find(other)->health==frozenHealth);
    check("an already launched rocket can still apply its host-owned impact",g.pvpDamage(local,other,1,false,g.christmas.sleighPos,W_RPG)&&g.pvpm.find(other)->health==frozenHealth-1);
    g.pvpm.find(other)->health=frozenHealth;g.christmas.santaFreeze=0;
    check("Santa remains on the authoritative moving sleigh without walking control",g.christmasMoveLocal(.025f)&&length(g.player.pos-g.christmas.sleighPos)<.001f&&length2(g.player.vel)==0);
    const float santaYaw=g.player.yaw,santaPitch=g.player.pitch;g.mouseDX=80;g.mouseDY=40;g.updatePlayer(.025f);
    check("Santa can aim freely while autonomous flight owns position",g.player.yaw!=santaYaw&&g.player.pitch!=santaPitch&&length(g.player.pos-g.christmas.sleighPos)<.001f&&g.mouseDX==0&&g.mouseDY==0);
    auto aimedShot=[&](const Vec3& target,const Vec3& santa){
        pose(other,target);g.christmas.sleighPos=santa;g.christmas.sleighVel={};g.christmas.flightTarget=santa;g.christmas.nextFlight=1000;
        g.christmasReconcile();g.christmasRt.botWait[other]=10000;g.pvpm.find(other)->protectUntil=0;
        g.curWeapon=W_M4;reloadCancel(w);w.mag=30;w.reloading=false;w.switchTimer=w.cooldown=0;
        g.meleeTimer=g.throwTimer=0;g.bloom=0;g.adsT=1;g.aiming=true;g.player.bobAmt=0;
        const Vec3 dir=normalize(target+Vec3(0,1.1f,0)-g.cameraPos());
        g.player.yaw=std::atan2(-dir.x,-dir.z);g.player.pitch=std::asin(clampf(dir.y,-1,1));g.player.recoilYaw=g.player.recoilPitch=0;
        g.tryFire();return w.mag==29;
    };
    const float shelteredHealth=g.pvpm.find(other)->health;
    const bool roofShot=aimedShot(CHRISTMAS_SHELTERS[0],CHRISTMAS_SHELTERS[0]+Vec3(8,28,0));
    check("an actual Santa bullet is stopped by the shelter roof",roofShot&&g.pvpm.find(other)->health==shelteredHealth);
    const bool openShot=aimedShot(christmasStretchZ({0,0,-360}),christmasStretchZ({0,28,-370}));
    check("the same aimed weapon damages the cookie outside shelter",openShot&&g.pvpm.find(other)->health<shelteredHealth);
    const int botLife=g.christmas.find(other)->life;
    g.christmasRt.botWaypoint[other]=9;g.christmasRt.botWait[other]=2;
    check("lethal Santa damage interrupts a bot midway through its route",g.pvpDamage(local,other,500,false,g.christmas.sleighPos,W_M4)&&g.christmas.find(other)->status==CHRISTMAS_RESPAWNING);
    advance(2.025f);
    check("a fresh bot life restarts its route from the entrance",g.christmas.find(other)->life==botLife+1&&g.christmas.find(other)->pos.z<=CHRISTMAS_START_Z+1&&g.christmasRt.botWaypoint[other]<=1&&g.christmasRt.botWait[other]==0);
    float journey=0;while(journey<260&&!g.christmas.find(other)->arrived){advance(.1f);journey+=.1f;}
    const auto* arrived=g.christmas.find(other);
    logLine("[christmasgame] bot route %.1fs position %.1f %.1f %.1f waypoint=%d milestones=%d",journey,arrived->pos.x,arrived->pos.y,arrived->pos.z,g.christmasRt.botWaypoint[other],arrived->progressMask);
    check("respawned bot navigates all five real shelters and reaches the house",arrived->arrived&&arrived->status==CHRISTMAS_ALIVE&&arrived->progressMask==31&&arrived->score==160+2*arrived->snowAwards&&g.christmas.phase==CHRISTMAS_ACTIVE);
    const int rounds=g.christmas.turn;g.christmas.endTurn();advance(6.1f);
    check("completed rotation starts another fair cycle automatically",g.christmas.phase==CHRISTMAS_PREPARATION&&!g.pvpm.over&&g.christmas.cycle>=2&&g.christmas.turn==rounds+1);
    check("a completed rotation can start a fresh match",g.pvpStart(PVP_CHRISTMAS)&&g.christmas.phase==CHRISTMAS_PREPARATION);
    g.msEndMatch();advance(.1f);
    check("host End Match remains finished after the next mode update",g.christmas.phase==CHRISTMAS_FINISHED&&g.pvpm.over);
    g.pvpStop();check("leaving Christmas clears its state and restores ordinary mode eligibility",!g.christmasOn()&&!g.christmas.started&&g.christmas.players.empty());
    logLine("[christmasgame] ---- %d pass, %d fail ----",pass,fail);
    extern int runChristmasCampaignTests(Game&);return fail+runChristmasCampaignTests(g);
}
