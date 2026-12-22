#include "game.h"
#include "level_rocket_riot.h"
#include "level_knockout.h"
#include "models.h"
#include "classic_dust2.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <memory>
#include <sstream>

int runGunshipTests(Game& g) {
    int pass=0,fail=0;auto ck=[&](const char* n,bool ok){(ok?pass:fail)++;logLine("[gunship] %s %s",ok?"PASS":"FAIL",n);};
    auto profile=prog::g_prof;bool ro=prog::g_profReadOnly,dirty=prog::g_profDirty;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    prog::g_prof.arsenalGadgets={{GT_GUNSHIP,GT_ANTIAIR,GT_FRAG}};
    g.pvpStop();g.net.leave();g.mapIndex=worldWarMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();
    auto floor=[&](){g.ballisticWorld.clear();g.colliders.clear();g.colliders.push_back({{-500,-2,-500},{500,0,500}});g.buildCollisionGrid();};
    auto ready=[&](int mode){g.pvpStop();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.clearGameplayInput();g.pvpStart(mode);floor();g.player.pos={0,0,0};g.player.vel={};g.player.onGround=true;g.spawnShield=0;if(auto* p=g.pvpm.find(g.pvpLocalId())){p->pos=g.player.pos;p->protectUntil=0;}g.throwTimer=g.meleeTimer=0;};
    auto age=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++){g.gameTime+=.02f;g.gunshipUpdate(.02f);}};
    const PvpRules originalRules=*pvpRulesForMap(g.mapIndex);
    PvpRules allModeRules=originalRules;allModeRules.modeMask=(1u<<PVP_COUNT)-1;pvpRegisterRules(g.mapIndex,allModeRules);
    for(int mode=0;mode<PVP_COUNT;mode++) {
        if(mode==PVP_INFECTION){ck("Infection is LAN-only and refuses an offline start",!g.pvpStart(mode));continue;}
        if(mode==PVP_CASTEL)continue; // Actual authored castle is covered by --palace-hazard-test.
        if(mode==PVP_HVT)continue; // Rules refuse HVT on maps without its authored route (pvp.cpp); --hvt covers it.
        if(pvpFixedArenaMode(mode)){
            g.pvpStop();g.mapIndex=mode==PVP_DEATH_RACE?deathRaceMapId():mode==PVP_CHRISTMAS?christmasMapId():mode==PVP_KNOCKOUT?knockoutMapId():mode==PVP_SKYFALL?skyfallMapId():rocketRiotMapId();g.buildLevel();ready(mode);
            ck("authored fixed arena rejects C130 and every gadget slot",(g.rocketArenaOn()||g.christmasOn()||g.deathRaceOn()||g.skyfallOn())&&g.pvpm.mode==mode&&g.gadgetSlots()==0&&g.grenadeCount(GT_GUNSHIP)==0&&!g.gunshipAvailable()&&!g.gunshipBegin(g.pvpLocalId(),g.airLife(g.pvpLocalId()),1));
            g.pvpStop();g.mapIndex=worldWarMapId();g.buildLevel();continue;
        }
        if(mode==PVP_TRAIN){
            // Train requires its authored hull and home spawns. The generic
            // all-modes WWII fixture correctly cannot manufacture this mode.
            g.pvpStop();g.mapIndex=trainMapId();g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.clearGameplayInput();
            const bool started=g.pvpStart(PVP_TRAIN);bool selectable=false;
            for(int i=0;i<g.gadgetSlots();i++)selectable|=g.gadgetSlot(i)==GT_GUNSHIP;
            ck(PVP_MODE_NAMES[mode],started&&g.trainOn()&&selectable&&g.grenadeCount(GT_GUNSHIP)==2);
            if(started){
                g.player.vel={};g.player.onGround=true;g.throwTimer=g.meleeTimer=0;g.gunshipLaunch();age(GUNSHIP_LINK_TIME+.1f);
                ck("authored Train home deck supports a real C130 launch and aerial camera",g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==1&&g.gunshipLocalFlight()&&std::fabs(g.gunshipLocalFlight()->body.y-TrainLayout::deckY)<.05f&&g.gunshipCameraPos().y>100);
                bool targeted=false,struck=false;
                const Vec3 rooftops[]={{2,TrainLayout::roofY,-30},{0,TrainLayout::roofY,10},{0,TrainLayout::roofY,70},{0,TrainLayout::roofY,-90},{0,TrainLayout::roofY,120}};
                for(const Vec3& roof:rooftops)if(g.gunshipActive()){
                    const Vec3 d=normalize(roof-g.gunshipCameraPos());g.gunship.yaw=std::atan2(-d.x,-d.z);g.gunship.pitch=std::asin(clampf(d.y,-1,1));Vec3 target;
                    if(!g.gunshipTarget(target)||length(target-roof)>.4f)continue;
                    targeted=true;const auto* f=g.gunshipLocalFlight();struck=g.gunshipStrike(f->owner,f->life,f->id,++g.gunship.request,target);if(struck)break;
                }
                ck("real Train aerial view designates a visible carriage surface and creates a planned strike",targeted&&struck&&g.air.strikes.size()==1&&g.air.strikes[0].planned&&g.gunshipLocalFlight()&&g.gunshipLocalFlight()->shots==1);
            }
            g.pvpStop();g.gunshipReset();g.mapIndex=worldWarMapId();g.buildLevel();continue;
        }
        if(mode==PVP_HUNT){
            g.pvpStop();g.mapIndex=huntDefaultMap();g.buildLevel();ready(mode);bool listed=false;
            for(int i=0;i<g.gadgetSlots();i++)listed|=g.gadgetSlot(i)==GT_GUNSHIP;
            ck("Hunt disables C130 and excludes its selector",g.huntOn()&&!listed&&g.grenadeCount(GT_GUNSHIP)==0&&!g.gunshipAvailable()&&!g.gunshipBegin(g.pvpLocalId(),1,1));
            g.pvpStop();g.mapIndex=worldWarMapId();g.buildLevel();continue;
        }
        ready(mode);bool selectable=false;for(int i=0;i<g.gadgetSlots();i++)selectable|=g.gadgetSlot(i)==GT_GUNSHIP;
        const bool eligible=mode!=PVP_EVOLUTION&&mode!=PVP_KNIVES;
        ck(PVP_MODE_NAMES[mode],g.pvpOn()&&g.pvpm.mode==mode&&selectable==eligible&&g.grenadeCount(GT_GUNSHIP)==(eligible?2:0)&&g.gadgetSlots()==(mode==PVP_KNIVES?0:mode==PVP_EVOLUTION?2:3));
        if(mode==PVP_KNIVES)ck("knife-only matches reject direct host gunship authorization",!g.gunshipAvailable()&&!g.gunshipBegin(g.pvpLocalId(),g.airLife(g.pvpLocalId()),1));
    }
    pvpRegisterRules(g.mapIndex,originalRules);
    ready(PVP_WW2);g.grenadeType=GT_FRAG;g.cycleGrenadeType();bool selected=g.grenadeType==GT_GUNSHIP;g.cycleGrenadeType();bool aaSelected=g.grenadeType==GT_ANTIAIR;g.cycleGrenadeType();
    ck("WWII Y selector cycles the three equipped C130 anti-air and frag gadgets",selected&&aaSelected&&g.grenadeType==GT_FRAG);
    int owner=g.gunshipLocalId(),life=g.airLife(owner);
    ck("unknown and stale-life owners cannot reserve a gunship",!g.gunshipBegin(999,life,1)&&!g.gunshipBegin(owner,life+1,1)&&g.grenadeCount(GT_GUNSHIP)==2);
    g.grenadeType=GT_GUNSHIP;g.throwGrenade();
    ck("selecting and deploying C130 consumes one life charge and enters camera",g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==1&&g.gunshipLocalFlight()&&g.gunshipLocalFlight()->shots==2&&g.grenadesList.empty());
    if(!g.gunshipLocalFlight()){g.pvpStop();prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;return fail+1;}
    int flight=g.gunshipLocalFlight()->id;
    ck("gameplay eye stays with vulnerable ground body while render camera is airborne",g.cameraPos().y<3&&g.gunshipCameraPos().y>40&&length(g.player.pos-g.gunshipLocalFlight()->body)<.01f);
    ck("link acquisition blocks immediate strike",!g.gunshipStrike(owner,life,flight,2,{0,0,0})&&g.air.strikes.empty());
    age(GUNSHIP_LINK_TIME+.1f);
    const Vec3 body=g.player.pos;const float bodyYaw=g.player.yaw;g.keys[g_set.key[ACT_FORWARD]]=true;g.player.vel={5,0,3};g.mouseDX=10;
    g.updatePlayer(.1f);g.clearGameplayInput();
    ck("remote camera cannot move or turn the seated body",length(g.player.pos-body)<.001f&&std::fabs(g.player.yaw-bodyYaw)<.001f&&length(g.player.vel)<.001f);
    int magazine=g.weapons[g.curWeapon].mag;g.tryFire();
    ck("operator cannot fire the handheld weapon while linked",g.weapons[g.curWeapon].mag==magazine);
    Vec3 outOfBounds(g.bounds.maxX+100,0,0);float nan=std::numeric_limits<float>::quiet_NaN();
    ck("nonfinite, off-map and elevated fake strike targets are rejected",!g.gunshipStrike(owner,life,flight,3,{nan,0,0})&&!g.gunshipStrike(owner,life,flight,4,outOfBounds)&&!g.gunshipStrike(owner,life,flight,5,{0,25,0})&&g.gunshipLocalFlight()->shots==2);
    ck("first accepted command creates one red air-support strike",g.gunshipStrike(owner,life,flight,6,{0,0,0})&&g.air.strikes.size()==1&&g.air.strikes[0].gunship&&g.gunshipLocalFlight()->shots==1);
    ck("duplicate request and fire-rate bypass cannot consume more rounds",!g.gunshipStrike(owner,life,flight,6,{0,0,0})&&!g.gunshipStrike(owner,life,flight,7,{2,0,0})&&g.air.strikes.size()==1);
    ck("an active flight cannot consume the second sortie",!g.gunshipBegin(owner,life,8)&&g.grenadeCount(GT_GUNSHIP)==1);
    age(GUNSHIP_SHOT_DELAY+.1f);bool second=g.gunshipStrike(owner,life,flight,9,{2,0,0});
    ck("two strikes end the first sortie while preserving its unused life charge",second&&g.air.strikes.size()==2&&!g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==1);
    ck("third strike and replayed launch cannot refill the first sortie",!g.gunshipStrike(owner,life,flight,10,{0,0,0})&&!g.gunshipBegin(owner,life,1));
    ck("next sortie waits for the previous aircraft's scheduled rack releases",!g.gunshipBegin(owner,life,11));age(AIR_RELEASE_DELAY+(AIR_BOMB_COUNT-1)*AIR_RELEASE_SPACING+.1f);
    g.gunship.request=11;g.gunshipLaunch();
    const int secondFlight=g.gunshipLocalFlight()?g.gunshipLocalFlight()->id:0;
    ck("second sortie in the same life gets a new aircraft and two rounds",g.gunshipActive()&&secondFlight>flight&&g.grenadeCount(GT_GUNSHIP)==0&&g.gunshipLocalFlight()->shots==2);
    age(GUNSHIP_LINK_TIME+.1f);bool third=g.gunshipStrike(owner,life,secondFlight,13,{4,0,0});
    age(GUNSHIP_SHOT_DELAY+.1f);bool fourth=g.gunshipStrike(owner,life,secondFlight,14,{-4,0,0});
    ck("four total strikes exhaust exactly two sorties",third&&fourth&&g.air.strikes.size()==4&&!g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==0);
    ck("third sortie and fifth strike are refused",!g.gunshipBegin(owner,life,15)&&!g.gunshipStrike(owner,life,secondFlight,16,{0,0,0}));
    age(AIR_RELEASE_DELAY+(AIR_BOMB_COUNT-1)*AIR_RELEASE_SPACING+.1f);
    g.pvpSpawnLocal();g.gunshipUpdate(0);
    ck("normal authoritative respawn grants two fresh sorties",g.airLife(owner)>life&&g.grenadeCount(GT_GUNSHIP)==2);
    g.player.pos={0,0,0};g.player.vel={};g.player.onGround=true;g.pvpm.find(owner)->pos=g.player.pos;g.gunshipLaunch();age(GUNSHIP_LINK_TIME+.1f);
    g.pressed[g_set.key[ACT_GRENADE_TYPE]]=true;g.update(.02f);g.clearGameplayInput();
    ck("Y exit forfeits that sortie but preserves the second charge",!g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==1);
    g.gunshipLaunch();g.gunshipExit();
    ck("leaving both sorties cannot refund either per-life charge",!g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==0);

    // Real host flight, planned trajectory and impact-driven gameplay agree.
    ready(PVP_TDM);owner=g.gunshipLocalId();life=g.airLife(owner);
    g.player.pos=g.pvpm.find(owner)->pos={30,0,0};g.gunshipLaunch();age(GUNSHIP_LINK_TIME+.1f);
    flight=g.gunshipLocalFlight()->id;
    auto& impactTarget=g.pvpm.addPlayer(50,1-g.pvpm.find(owner)->team,"IMPACT_TARGET");impactTarget.life=1;impactTarget.alive=true;impactTarget.health=100;impactTarget.pos={0,0,0};impactTarget.protectUntil=0;
    ck("real designation builds three immutable physical bomb paths",g.gunshipStrike(owner,life,flight,++g.gunship.request,{0,0,0})&&g.air.strikes.back().planned&&std::all_of(g.air.strikes.back().bombs.begin(),g.air.strikes.back().bombs.end(),[](const AirBomb& b){return b.valid;}));
    auto physical=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.01f);i++){g.gameTime+=.01f;g.gunshipUpdate(.01f);g.airUpdate(.01f);}};
    if(!g.air.strikes.empty()){
        auto& planned=g.air.strikes.back();const auto first=planned.bombs[0];GunshipFlight release=*g.gunshipLocalFlight();release.age=planned.flightAge+first.releaseAt;
        ck("bomb begins at the real banked belly rack and inherits aircraft velocity",length(first.release-gunshipBombRelease(release,0))<.001f&&length(airBombVelocity(first,first.releaseAt)-(gunshipPlaneVelocity(release)+Vec3(0,-2.5f,0)))<.001f);
        ck("flight gives readable acquisition time and accelerates under gravity",first.impactAt>=4&&first.impactAt<=7&&airWarningStage(planned,0)==AIR_ACQUIRED&&airBombVelocity(first,first.releaseAt+1).y<airBombVelocity(first,first.releaseAt).y-9);
        bool transforms=true;
        for(const auto& b:planned.bombs)for(float u:{0.f,.2f,.6f,.95f}){
            const float t=b.releaseAt+(b.impactAt-b.releaseAt)*u;const Mat4 matrix=airBombTransform(b,t);
            const Vec3 x=matrix.transformDir({1,0,0}),y=matrix.transformDir({0,1,0}),z=matrix.transformDir({0,0,1});
            transforms=transforms&&length(matrix.transformPoint({})-airBombPosition(b,t))<.001f&&dot(normalize(matrix.transformDir({0,-1,0})),normalize(airBombVelocity(b,t)))>.999f&&std::fabs(length(x)-1)<.001f&&std::fabs(length(y)-1)<.001f&&std::fabs(length(z)-1)<.001f&&std::fabs(dot(x,y))<.001f&&dot(cross(x,y),z)>.999f;
        }
        ck("bomb model transforms align with physical velocity using a finite right-handed frame",transforms);
        physical(first.releaseAt+.1f);ck("released bomb is incoming and the shared aircraft clock remains coupled",airWarningStage(planned,0)==AIR_INCOMING&&std::fabs(g.gunshipLocalFlight()->age-planned.flightAge-planned.age)<.015f);
        while(planned.age<first.impactAt-.03f)physical(.01f);
        ck("every warning frame before impact leaves the target undamaged",g.pvpm.find(50)->health==100&&planned.impactMask==0&&airWarningStage(planned,0)==AIR_IMMINENT_STAGE);
        physical(.06f);ck("only the actual first physical impact applies lethal C130 damage",!g.pvpm.find(50)->alive&&(planned.impactMask&1)&&airWarningStage(planned,0)==AIR_IMPACTED);
        const int deaths=g.pvpm.find(50)->deaths;g.airDamage(planned,&planned.bombs[0]);physical(.7f);
        ck("staggered bombs and duplicate callbacks cannot repeat a life or kill credit",planned.impactMask==7&&planned.impacts==3&&g.pvpm.find(50)->deaths==deaths);
        const Vec3 shielded=first.impact+Vec3(4,-first.impact.y,0);
        g.colliders.push_back({{first.impact.x+1.8f,0,-3},{first.impact.x+2.2f,4,3}});g.buildCollisionGrid();
        ck("a substantial wall protects an otherwise exposed target within the bomb radius",!g.airExposed(planned,shielded,&first));
        floor();AirStrike obstructed;obstructed.gunship=true;obstructed.pos={0,0,0};g.airPrepareStrike(obstructed,*g.gunshipLocalFlight());const auto clear=obstructed.bombs[0];
        const Vec3 intercept=airBombPosition(clear,clear.impactAt-.6f);g.colliders.push_back({intercept-Vec3(.6f,.1f,.6f),intercept+Vec3(.6f,.1f,.6f)});g.buildCollisionGrid();
        g.airPrepareStrike(obstructed,*g.gunshipLocalFlight());
        ck("trajectory sweep lands on an intervening solid surface instead of passing through it",obstructed.bombs[0].valid&&obstructed.bombs[0].impactAt<clear.impactAt-.3f&&obstructed.bombs[0].impact.y>1);
        floor();physical(airStrikeEnd(planned)-planned.age+.1f);ck("physical strike and aftermath timeline retires its runtime state",g.air.strikes.empty());
    }
    ready(PVP_TDM);g.player.pos=g.pvpm.find(g.gunshipLocalId())->pos={30,0,0};g.gunshipLaunch();age(GUNSHIP_LINK_TIME+.1f);
    flight=g.gunshipLocalFlight()->id;g.gunshipStrike(g.gunshipLocalId(),g.airLife(g.gunshipLocalId()),flight,++g.gunship.request,{0,0,0});g.gunshipDamage(51,g.gunshipLocalId(),flight,GUNSHIP_HEALTH);physical(6);
    ck("shooting down the aircraft before release cancels every planned bomb without impact",g.air.strikes.size()==1&&g.air.strikes[0].cancelMask==7&&g.air.strikes[0].impactMask==0&&g.air.strikes[0].hit.empty());
    ready(PVP_TDM);owner=g.gunshipLocalId();g.player.pos=g.pvpm.find(owner)->pos={30,0,0};g.gunshipLaunch();age(GUNSHIP_LINK_TIME+.1f);
    auto& releasedTarget=g.pvpm.addPlayer(52,1-g.pvpm.find(owner)->team,"RELEASED_TARGET");releasedTarget.life=1;releasedTarget.alive=true;releasedTarget.health=100;releasedTarget.pos={0,0,0};releasedTarget.protectUntil=0;
    flight=g.gunshipLocalFlight()->id;g.gunshipStrike(owner,g.airLife(owner),flight,++g.gunship.request,{0,0,0});g.gunshipExit();physical(1.0f);
    ck("operator exit leaves the actual aircraft present until scheduled rack releases finish",!g.gunshipActive()&&g.gunshipLocalFlight()->depart==0&&g.air.strikes.size()==1&&g.air.strikes[0].releaseMask==1);
    g.gunshipDamage(51,owner,flight,GUNSHIP_HEALTH);physical(5);
    ck("destroyed aircraft cancels only unreleased bombs while airborne ordnance still hits",g.air.strikes.size()==1&&g.air.strikes[0].cancelMask==6&&g.air.strikes[0].impactMask==1&&!g.pvpm.find(52)->alive);

    ready(PVP_TDM);owner=g.gunshipLocalId();life=g.airLife(owner);const int team=g.pvpm.find(owner)->team;
    for(int id=20;id<=25;id++){auto& p=g.pvpm.addPlayer(id,id==20?team:1-team,"TARGET");p.life=1;p.alive=true;p.health=100;p.armor=80;p.protectUntil=0;p.pos={(float)(id-20),0,0};}
    g.pvpm.find(21)->pos={10.1f,0,0};g.pvpm.find(22)->pos={0,0,5};g.pvpm.find(23)->pos={0,0,-5};g.pvpm.find(23)->protectUntil=100;
    g.pvpm.find(24)->pos={0,0,2};g.pvpm.find(25)->pos={2,0,2};g.pvpm.find(25)->health=50;
    g.colliders.push_back({{-1,2.4f,4},{1,3,6}});g.buildCollisionGrid();g.pvpm.find(owner)->armor=80;
    AirStrike strike;strike.id=700;strike.owner=owner;strike.team=team;strike.life=life;strike.gunship=true;strike.pos={0,.1f,0};strike.age=AIR_WARNING;
    g.airDamage(strike);
    ck("one C130 strike kills full-health armored operator, ally and enemy",g.player.health==0&&!g.pvpm.find(owner)->alive&&g.pvpm.find(20)->health==0&&g.pvpm.find(24)->health==0&&g.pvpm.find(24)->armor==80);
    ck("radius, real roof cover and legitimate spawn protection remain effective",g.pvpm.find(21)->health==100&&g.pvpm.find(22)->health==100&&g.pvpm.find(23)->health==100);
    ck("only enemy deaths award kills while friendly death is recorded separately",!g.pvpm.find(25)->alive&&g.pvpm.find(owner)->kills==2&&g.pvpm.find(owner)->teamKills==1);
    const int scored=g.pvpm.find(owner)->kills,teamKills=g.pvpm.find(owner)->teamKills;
    g.airDamage(strike);
    ck("repeated barrage callbacks never repeat death or kill credit",g.player.health==0&&g.pvpm.find(owner)->kills==scored&&g.pvpm.find(owner)->teamKills==teamKills);
    auto& ally=g.pvpm.addPlayer(30,team,"NORMAL_AIR_ALLY");ally.life=1;ally.health=100;ally.alive=true;ally.protectUntil=0;ally.pos={0,0,0};
    AirStrike ordinary=strike;ordinary.id+=2;ordinary.hit.clear();ordinary.gunship=false;g.airDamage(ordinary);
    ck("ordinary purple air support still protects teammates",g.pvpm.find(30)->health==100);

    ready(PVP_TDM);owner=g.gunshipLocalId();g.gunshipLaunch();age(GUNSHIP_LINK_TIME+.1f);
    auto& attacker=g.pvpm.addPlayer(31,1-g.pvpm.find(owner)->team,"ATTACKER");attacker.life=1;attacker.health=100;attacker.alive=true;attacker.pos={0,0,-5};
    const bool hurt=g.pvpDamage(31,owner,30,false,attacker.pos,W_M4);const float injured=g.player.health;
    const bool killed=g.pvpDamage(31,owner,150,false,attacker.pos,W_M4);g.gunshipUpdate(.02f);
    ck("a seated operator takes real weapon damage and death cancels the uplink",hurt&&injured<100&&killed&&g.state==ST_DEAD&&!g.gunshipActive());
    ready(PVP_TDM);g.gunshipLaunch();age(GUNSHIP_DURATION+.2f);ck("unused gunship expires after its bounded sortie",!g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==1);
    ready(PVP_TDM);g.curWeapon=W_KATANA;g.weapons[W_KATANA]=WeaponState();g.grenadeType=GT_GUNSHIP;g.player.stamina=1;
    g.pressed[g_set.key[ACT_GRENADE]]=g.keys[g_set.key[ACT_GRENADE]]=true;
    g.pressed[g_set.key[ACT_AIM]]=g.keys[g_set.key[ACT_AIM]]=true;g.mousePressed[1]=g.mouseDown[1]=true;
    g.updateWeapons(.02f);g.clearGameplayInput();
    ck("same-frame G deployment and right-click cannot start a katana attack",g.gunshipActive()&&g.katanaDashT==0&&g.meleeTimer==0&&g.player.stamina==1&&g.hfx.stats.shotsFired==0);
    ck("a linked operator cannot invoke a direct katana power attack",!g.katanaPowerAttack()&&g.katanaDashT==0&&g.player.stamina==1);
    ready(PVP_TDM);reviveDown(g.revive[2]);g.revivePos[2]=g.player.pos+Vec3(1,0,0);g.keys['F']=true;g.updateRevive(.4f);const bool rescuing=g.revive[2].progress>0;
    g.gunshipLaunch();g.updateRevive(.2f);g.clearGameplayInput();
    ck("linking cancels an already held ground revive and lets bleed-out resume",rescuing&&g.gunshipActive()&&g.revive[2].progress==0&&g.revive[2].bleed<REVIVE_BLEED);
    ready(PVP_EVOLUTION);g.grenadeType=GT_GUNSHIP;g.throwGrenade();ck("Gun Game cannot enter the gunship or emit a strike",!g.gunshipActive()&&g.gunship.flights.empty()&&g.air.strikes.empty());
    g.pvpStop();
    for(int mode:{MODE_SURVIVAL,MODE_DEATHMATCH,MODE_PRACTICE,MODE_ZOMBIE,MODE_EXTRACTION}) {
        g.gameMode=(GameMode)mode;g.resetGame();g.state=ST_PLAY;g.ex.result=0;g.hostilesEnabled=false;g.player.pos={0,0,0};g.player.vel={};g.player.onGround=true;floor();if(mode==MODE_EXTRACTION)g.extractionLifeReset();
        g.gunshipLaunch();ck(MODE_NAMES[mode],g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==1);g.gunshipExit();
        g.gunshipLaunch();ck("each solo mode permits the second sortie",g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==0);g.gunshipExit();
        if(mode==MODE_SURVIVAL||mode==MODE_ZOMBIE||mode==MODE_EXTRACTION) {
            g.enemies.clear();Enemy target;target.netId=1800;target.pos={0,0,2};target.health=target.maxHealth=1000;target.passive=true;
            if(mode==MODE_ZOMBIE){target.zombie=true;target.zKind=ZK_TANK;target.armorMul=.22f;}
            if(mode==MODE_EXTRACTION){target.creature=XC_BRUTE;target.health=target.maxHealth=EX_CREATURES[XC_BRUTE].hp;target.exArmor=target.maxHealth*.20f;}
            g.enemies.push_back(target);g.player.pos={30,0,0};
            AirStrike ai;ai.id=1800;ai.owner=1;ai.life=g.airLife(1);ai.pos={0,.1f,0};ai.gunship=true;
            g.airDamage(ai);
            ck(mode==MODE_EXTRACTION?"one C130 strike breaks and kills a full-health Extraction brute":mode==MODE_ZOMBIE?"one C130 strike kills a full-health armored zombie tank":"one C130 strike kills a full-health PvE soldier",!g.enemies.front().alive);
        }
        g.player.pos={0,0,0};g.player.health=100;g.player.armor=80;g.spawnShield=0;
        if(mode==MODE_EXTRACTION){auto& local=g.exLife.slots[1];local.health=100;local.armor=80;local.shield=0;local.status=XL_ACTIVE;}
        AirStrike lethal;lethal.id=1900;lethal.owner=1;lethal.life=g.airLife(1);lethal.pos={0,.1f,0};lethal.gunship=true;g.airDamage(lethal);
        ck(mode==MODE_EXTRACTION?"lethal C130 damage preserves Extraction downed state":"one C130 strike kills a full-health armored solo player",g.player.health==0&&g.state==ST_DEAD&&(mode!=MODE_EXTRACTION||g.exLife.slots[1].status==XL_DOWN));
        const int deaths=g.netDeaths;const double deadline=g.exLife.slots[1].deadline;g.airDamage(lethal);
        ck("repeated solo strike callback does not repeat death or reset bleed-out",g.netDeaths==deaths&&(mode!=MODE_EXTRACTION||g.exLife.slots[1].deadline==deadline));
        if(mode==MODE_EXTRACTION){g.exLife.slots[1].life++;g.exLife.slots[1].status=XL_ACTIVE;g.gunshipUpdate(0);ck("Blackwater reviving is not a fresh gunship respawn",g.grenadeCount(GT_GUNSHIP)==0&&!g.gunshipBegin(1,g.airLife(1),100));}
    }
    g.resetGame();g.state=ST_PLAY;g.gameMode=MODE_EXTRACTION;g.ex=ExtractionState();g.ex.stage=6;g.bounds={-50,50,-350,50};floor();g.player.pos=EX_MEDICINE[0];g.player.onGround=true;g.extractionLifeReset();
    auto& patient=g.exLife.slots[1];patient.health=g.player.health=50;patient.kits=1;patient.quiet=1;patient.shield=0;g.gunshipLaunch();
    g.keys['H']=g.keys['E']=true;int medicine=g.exLife.medicine[0];for(int i=0;i<180;i++)g.extractionLifeUpdate(.02f);
    ck("Blackwater uplink blocks healing and nearby medical resupply despite held H/E",g.gunshipActive()&&patient.health==50&&patient.kits==1&&patient.heal==0&&g.exLife.medicine[0]==medicine);
    ck("long campaign raises aircraft while keeping ground within sensor range",g.gunshipLocalFlight()&&g.gunshipLocalFlight()->altitude>=200&&length(g.gunshipCameraPos()-g.player.pos)<500);
    g.gunshipExit();g.keys['E']=false;for(int i=0;i<180;i++)g.extractionLifeUpdate(.02f);g.keys['H']=false;g.keys['E']=true;g.extractionLifeUpdate(.02f);g.clearGameplayInput();
    ck("leaving the uplink restores normal healing and medical resupply",patient.health>50&&g.exLife.medicine[0]<medicine);
    for(int variant=0;variant<2;variant++){
        MeshBuilder ordnance;buildAirBomb(ordnance,variant!=0);bool valid=ordnance.vertices.size()>200&&ordnance.indices.size()>500;Vec3 lo(1e6f),hi(-1e6f);
        for(const auto& v:ordnance.vertices){const float normal=length(v.normal);valid=valid&&std::isfinite(v.pos.x+v.pos.y+v.pos.z+normal)&&normal>.5f&&normal<1.5f;lo.x=std::min(lo.x,v.pos.x);lo.y=std::min(lo.y,v.pos.y);lo.z=std::min(lo.z,v.pos.z);hi.x=std::max(hi.x,v.pos.x);hi.y=std::max(hi.y,v.pos.y);hi.z=std::max(hi.z,v.pos.z);}
        for(auto index:ordnance.indices)valid=valid&&index<ordnance.vertices.size();
        ck("finned ordnance has complete finite geometry, lighting normals and consistent physical scale",valid&&hi.y-lo.y>2.2f&&hi.y-lo.y<2.8f&&hi.x-lo.x>.95f&&hi.x-lo.x<1.2f&&hi.z-lo.z>.95f&&hi.z-lo.z<1.2f);
    }
    for(int model=0;model<2;model++) {
        MeshBuilder b;if(model)buildGunshipController(b);else buildGunshipPlane(b);bool valid=b.indices.size()>60&&b.vertices.size()<40000;
        Vec3 lo(1e6f),hi(-1e6f);
        for(const auto& v:b.vertices){valid&=std::isfinite(v.pos.x+v.pos.y+v.pos.z+v.normal.x+v.normal.y+v.normal.z);lo.x=std::min(lo.x,v.pos.x);lo.y=std::min(lo.y,v.pos.y);lo.z=std::min(lo.z,v.pos.z);hi.x=std::max(hi.x,v.pos.x);hi.y=std::max(hi.y,v.pos.y);hi.z=std::max(hi.z,v.pos.z);}
        for(auto index:b.indices)valid&=index<b.vertices.size();
        if(!model)valid&=b.vertices.size()>3000&&lo.x<-19&&hi.x>19&&lo.z<-14&&hi.z>14&&hi.y>7&&hi.y<10;
        else valid&=(hi.x-lo.x)>.35f&&(hi.x-lo.x)<.7f&&(hi.z-lo.z)>.2f&&(hi.z-lo.z)<.6f;
        logLine("[gunship] mesh %d vertices=%u bounds %.3f %.3f %.3f -> %.3f %.3f %.3f",model,(unsigned)b.vertices.size(),lo.x,lo.y,lo.z,hi.x,hi.y,hi.z);
        ck(model?"controller is valid compact 3D geometry":"four-engine aircraft has finite indexed geometry and full-size silhouette",valid);
    }
    Enemy seated;seated.operatorId=0;seated.operatorWeapon=0;seated.passive=true;seated.alive=true;seated.gunshipOperator=true;
    for(int i=0;i<180;i++)enemyAnimUpdate(seated,1.f/60,i/60.f);
    std::vector<Vec3> pose;enemyPoseSignature(seated,3,pose);bool finite=!pose.empty();for(auto p:pose)finite&=std::isfinite(p.x+p.y+p.z);
    const float head=enemyHeadMatrix(seated,3).transformPoint({}).y,gap=enemyAnkleGroundGap(seated,3,0);
    ck("operator blends into a grounded finite seated pose below crouch capsule",seated.gunshipSit>.99f&&finite&&std::fabs(gap)<.12f&&head>.65f&&head<1.3f);
    seated.gunshipOperator=false;for(int i=0;i<180;i++)enemyAnimUpdate(seated,1.f/60,3+i/60.f);
    ck("leaving the controller smoothly restores a standing operator",seated.gunshipSit<.01f&&enemyHeadMatrix(seated,6).transformPoint({}).y>1.4f);
    // Actual imported Dust II asset: its original movement hull seals the sky,
    // while aerial support must query visible floors, roofs and walls instead.
    const int restoreMap=g.mapIndex;g.pvpStop();g.gunshipReset();g.gameMode=MODE_PRACTICE;g.mapIndex=23;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.clearGameplayInput();g.pvpStart(PVP_TDM);
    ck("Dust II aerial regression loads the actual BSP and triangle BVH",dust2Active()&&g.ballisticWorld.ready());
    std::vector<Vec3> outdoors,covered;
    for(float z=g.bounds.minZ+3;z<g.bounds.maxZ-3;z+=3)for(float x=g.bounds.minX+3;x<g.bounds.maxX-3;x+=3) {
        std::vector<float> ys;dust2Floors(x,z,ys);
        for(float y:ys) {
            Vec3 p(x,y,z);if(g.circleBlocked(x,z,y,.4f,1.9f,0))continue;
            AirStrike check;check.pos=p;
            if(g.airExposed(check,p))outdoors.push_back(p);
            else {float roof;Vec3 n;if(g.airRay(p+Vec3(0,1.75f,0),{0,1,0},20,roof,n)&&roof<12)covered.push_back(p);}
        }
    }
    const Vec3 center(g.bounds.cx(),0,g.bounds.cz());
    std::sort(outdoors.begin(),outdoors.end(),[&](Vec3 a,Vec3 b){return length2(a-center)<length2(b-center);});
    ck("actual Dust floors contain both exposed courtyards and real roof cover",!outdoors.empty()&&!covered.empty());
    if(!outdoors.empty()&&!covered.empty()) {
        const Vec3 open=outdoors.front(),roofed=covered.front();float hit;Vec3 normal;
        AirStrike openStrike;openStrike.pos=open;AirStrike roofStrike;roofStrike.pos=roofed;
        ck("aerial roof checks ignore the Dust sky but retain actual tunnel ceilings",g.airExposed(openStrike,open)&&!g.airExposed(roofStrike,roofed));
        ck("original Dust BSP sky collision remains intact for movement and normal weapons",g.rayWorld(open+Vec3(0,1.75f,0),{0,1,0},160,hit,normal));
        owner=g.gunshipLocalId();g.player.pos=g.pvpm.find(owner)->pos=open;g.player.vel={};g.player.onGround=true;g.player.health=g.pvpm.find(owner)->health=100;g.spawnShield=0;g.pvpm.find(owner)->protectUntil=0;
        g.gunshipLaunch();age(GUNSHIP_LINK_TIME+.1f);
        bool designated=false,validated=false;Vec3 target;
        if(g.gunshipActive())for(const Vec3& candidate:outdoors) {
            Vec3 direction=normalize(candidate-g.gunshipCameraPos());g.gunship.yaw=std::atan2(-direction.x,-direction.z);g.gunship.pitch=std::asin(clampf(direction.y,-1,1));
            if(!g.gunshipTarget(target)||length(target-candidate)>.4f)continue;
            designated=true;const auto* f=g.gunshipLocalFlight();validated=g.gunshipStrike(owner,f->life,f->id,++g.gunship.request,target);if(validated)break;
        }
        ck("real aerial camera reaches a visible Dust floor from aircraft altitude",designated);
        ck("actual Dust ground designation consumes one of two rounds",validated&&g.gunshipLocalFlight()&&g.gunshipLocalFlight()->shots==1&&g.air.strikes.size()==1);
        if(validated) {
            // Put real authoritative players on a designated courtyard and an
            // independent roofed floor. Both strikes use the identical damage path.
            auto& exposed=g.pvpm.addPlayer(20,1-g.pvpm.find(owner)->team,"DUST_EXPOSED");exposed.life=1;exposed.health=100;exposed.armor=80;exposed.alive=true;exposed.protectUntil=0;exposed.pos=target;
            const float remaining=g.air.strikes.front().bombs[0].impactAt-g.air.strikes.front().age+.05f;
            for(int i=0;i<(int)std::ceil(remaining/.02f);i++){g.gunshipUpdate(.02f);g.airUpdate(.02f);}
            ck("real Dust outdoor armored player is killed by one gunship strike",g.pvpm.find(20)->health==0&&g.pvpm.find(20)->armor==80);
            auto& sheltered=g.pvpm.addPlayer(21,1-g.pvpm.find(owner)->team,"DUST_SHELTERED");sheltered.life=1;sheltered.health=100;sheltered.armor=0;sheltered.alive=true;sheltered.protectUntil=0;sheltered.pos=roofed;
            roofStrike.owner=owner;roofStrike.id=900;roofStrike.gunship=true;roofStrike.team=g.pvpm.find(owner)->team;g.airDamage(roofStrike);
            ck("real Dust tunnel roof protects its player from the same gunship damage",g.pvpm.find(21)->health==100);
        }
        logLine("[gunship] Dust outdoors=%u covered=%u cameraTarget=%d strike=%d firstFloor=%.2f %.2f %.2f",(unsigned)outdoors.size(),(unsigned)covered.size(),designated,validated,open.x,open.y,open.z);
    }
    g.pvpStop();g.mapIndex=restoreMap;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;
    ck("Dust regression restores the previous map and clears global BSP state",!dust2Active()&&g.mapIndex==restoreMap);
    g.gunshipReset();g.air.strikes.clear();g.pvpStop();g.gameMode=MODE_PRACTICE;prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;
    logLine("[gunship] ---- %d pass, %d fail ----",pass,fail);return fail;
}

int runGunshipNetTests(Game&) {
    int pass=0,fail=0;auto ck=[&](const char* n,bool ok){(ok?pass:fail)++;logLine("[gunshipnet] %s %s",ok?"PASS":"FAIL",n);};
    auto profile=prog::g_prof;bool ro=prog::g_profReadOnly,dirty=prog::g_profDirty;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),ally=std::make_unique<Game>();auto& h=*host;auto& c=*client;auto& a=*ally;
    auto cleanup=[&](){for(auto* g:{&h,&c,&a}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;};
    for(auto* g:{&h,&c,&a}){g->mapIndex=worldWarMapId();g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->ballisticWorld.clear();g->colliders.clear();g->colliders.push_back({{-500,-2,-500},{500,0,500}});g->buildCollisionGrid();g->clearGameplayInput();}
    constexpr int port=25984;h.net.setPreferredTeam(0);c.net.setPreferredTeam(1);a.net.setPreferredTeam(1);
    if(!h.net.host(port,false,h.mapIndex,"C130_HOST")){ck("UDP host binds",false);cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1","C130_CALLER");a.net.beginJoin(port,"127.0.0.1","C130_ALLY");
    DWORD deadline=GetTickCount()+800;do{for(auto* g:{&h,&c,&a})g->net.update(0);Sleep(2);}while((int)(deadline-GetTickCount())>0);
    ck("three real UDP participants join",c.net.status()==NET_READY&&a.net.status()==NET_READY&&h.net.peerCount()==3);
    if(c.net.status()!=NET_READY||a.net.status()!=NET_READY){cleanup();return fail;}
    h.pvpStart(PVP_WW2);
    auto step=[&](float dt){for(auto* g:{&h,&c,&a}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float s){for(int i=0;i<(int)std::ceil(s/.02f);i++)step(.02f);drain(120);};
    auto publish=[&](){for(auto* g:{&h,&c,&a}){g->player.vel={};g->player.onGround=true;g->netPushLocal();}drain(200);};
    drain(700);advance(2.2f);int cid=c.net.myId(),hid=h.net.myId(),aid=a.net.myId();
    ck("all participants receive two C130 sorties in WWII",h.grenadeCount(GT_GUNSHIP)==2&&c.grenadeCount(GT_GUNSHIP)==2&&a.grenadeCount(GT_GUNSHIP)==2&&c.worldWarOn());
    c.player.pos={25,0,0};h.player.pos={0,0,0};a.player.pos={2,0,0};publish();
    c.grenadeType=GT_GUNSHIP;c.throwTimer=c.meleeTimer=0;c.throwGrenade();drain(250);
    ck("remote launch consumes exactly one sortie and replicates to both observers",c.gunshipActive()&&h.gunshipOperator(cid)&&a.gunshipOperator(cid)&&c.grenadeCount(GT_GUNSHIP)==1);
    if(!c.gunshipLocalFlight()){cleanup();return fail+1;}
    const int life=c.airLife(cid),flight=c.gunshipLocalFlight()->id;const Vec3 body=c.player.pos;
    const GunshipFlight initial=*c.gunshipLocalFlight();
    auto snapshot=[&](const GunshipFlight& f){std::ostringstream out;out<<"GS "<<c.throwEpoch<<' '<<f.owner<<' '<<f.life<<' '<<f.id<<' '<<f.seq<<' '<<f.request<<' '<<(f.active?1:0)<<' '<<f.shots<<' '<<f.age<<' '<<f.body.x<<' '<<f.body.y<<' '<<f.body.z<<' '<<f.bodyYaw<<' '<<f.center.x<<' '<<f.center.y<<' '<<f.center.z<<' '<<f.altitude<<' '<<std::quoted(f.name)<<' '<<f.team<<' '<<f.depart<<' '<<f.remaining<<' '<<f.health<<' '<<f.destroyed<<' '<<f.colorSlot<<' '<<f.lockCount<<' '<<f.incoming<<' '<<f.damageFlash;return out.str();};
    c.net.pushLocal(body.x+15,body.y,body.z+15,1,0,100,true,c.curWeapon,0,0);c.net.update(c.gameTime);
    c.net.hitPlayer(hid,10,false,false,c.curWeapon);drain(200);
    const auto* locked=h.net.findById(cid);
    ck("host rejects moving or firing the handheld weapon while remotely linked",locked&&locked->gunshipLocked&&length(Vec3(locked->x,locked->y,locked->z)-body)<.05f&&h.player.health==100);
    c.net.hitPlayer(hid,475,false,false,GUNSHIP_WEAPON);drain(180);
    ck("raw client damage cannot impersonate the lethal gunship weapon",h.player.health==100);
    auto request=[&](int op,int req,const Vec3& target,int requestLife=-1,int epoch=-1){std::ostringstream out;out<<"GR "<<(epoch<0?c.throwEpoch:epoch)<<' '<<(requestLife<0?life:requestLife)<<' '<<req<<' '<<op<<' '<<flight<<' '<<target.x<<' '<<target.y<<' '<<target.z;return out.str();};
    c.net.sendThrowable(request(0,++c.gunship.request,{}),true);drain(150);
    ck("overlapping client launch cannot consume the second sortie",h.gunship.flights.size()==1&&c.grenadeCount(GT_GUNSHIP)==1&&h.gunship.flights[cid].id==flight);
    advance(GUNSHIP_LINK_TIME+.1f);
    const int firstRequest=++c.gunship.request;const std::string first=request(1,firstRequest,{0,0,0});c.net.sendThrowable(first,true);drain(200);
    ck("client ground designation creates the same red strike everywhere",h.air.strikes.size()==1&&c.air.strikes.size()==1&&a.air.strikes.size()==1&&h.air.strikes[0].gunship&&c.air.strikes[0].gunship&&h.air.strikes[0].id==c.air.strikes[0].id);
    if(!h.air.strikes.empty()&&!c.air.strikes.empty()&&!a.air.strikes.empty()){
        bool equal=c.air.strikes[0].receivedMask==7&&a.air.strikes[0].receivedMask==7;
        for(int i=0;i<AIR_BOMB_COUNT;i++)for(const auto* peer:{&c,&a}){const auto& first=h.air.strikes[0].bombs[i];const auto& other=peer->air.strikes[0].bombs[i];equal=equal&&first.valid==other.valid&&length(first.release-other.release)<.001f&&length(first.impact-other.impact)<.001f&&std::fabs(first.impactAt-other.impactAt)<.001f&&length(airBombPosition(first,first.releaseAt+1)-airBombPosition(other,first.releaseAt+1))<.003f;}
        ck("reliable bomb plans reproduce every release, curved path and physical impact on both clients",equal);
        const auto& s=c.air.strikes[0];std::ostringstream stale;stale<<"TX "<<c.throwEpoch<<' '<<s.id<<' '<<s.owner<<' '<<s.team<<' '<<s.life<<" 0 "<<s.pos.x<<' '<<s.pos.y<<' '<<s.pos.z<<' '<<((s.ww2?1:0)|2)<<' '<<std::quoted(s.name)<<' '<<s.seq<<' '<<s.flight<<' '<<s.flightAge<<" 0 0";
        const float ageBefore=s.age;ck("duplicate plan headers and oversized payloads cannot rewind or replace ordnance",!c.airRead(stale.str())&&!c.airRead(std::string(701,'X'))&&c.air.strikes[0].age==ageBefore);
    }
    c.net.sendThrowable(first,true);c.net.sendThrowable(request(1,++c.gunship.request,{0,0,0},life-1),true);c.net.sendThrowable(request(1,++c.gunship.request,{0,0,0},life,c.throwEpoch-1),true);drain(180);
    ck("replay, stale life and old epoch do not create extra strikes",h.air.strikes.size()==1&&h.gunship.flights[cid].shots==1);
    if(h.air.strikes.empty()){cleanup();return fail+1;}
    h.pvpm.find(hid)->armor=80;h.pvpm.find(aid)->armor=80;h.pvpSyncVitals(hid);h.pvpSyncVitals(aid);drain(100);
    while(h.air.strikes.front().age<h.air.strikes.front().bombs[0].impactAt-.15f)step(.02f);
    ck("all participants observe the real red warning before damage",h.player.health==100&&a.player.health==100&&c.player.health==100);
    advance(.35f);
    ck("one strike kills full-health armored host enemy and remote teammate",h.player.health==0&&a.player.health==0&&c.player.health==100&&h.state==ST_DEAD&&a.state==ST_DEAD&&c.pvpm.find(hid)->health==0&&c.pvpm.find(aid)->health==0);
    ck("operator body stays seated at the published location during bombardment",c.gunshipActive()&&length(c.player.pos-body)<.01f&&length(Vec3(h.net.findById(cid)->x,h.net.findById(cid)->y,h.net.findById(cid)->z)-body)<.05f);
    advance(.3f);ck("replication never duplicates barrage deaths or team/enemy kill credit",h.pvpm.find(hid)->deaths==1&&h.pvpm.find(aid)->deaths==1&&h.pvpm.find(cid)->kills==1&&h.pvpm.find(cid)->teamKills==1);
    // Reconnect an observer during the active sortie: same flight, no stock reset.
    a.pvpStop();a.net.leave();a.throwReset();a.net.setPreferredTeam(1);a.net.beginJoin(port,"127.0.0.1","C130_LATE");drain(800);advance(.3f);
    ck("late observer reconstructs the first aircraft, one round and one unused sortie",a.gunshipOperator(cid)&&a.gunship.flights[cid].id==flight&&a.gunship.flights[cid].shots==1&&a.gunship.flights[cid].remaining==1&&c.grenadeCount(GT_GUNSHIP)==1);
    for(const auto* peer:{&h,&a})for(const auto& s:peer->air.strikes)logLine("[gunshipnet] late-plan observer=%d epoch=%d id=%d seq=%d received=%d impact=%d presented=%d age=%.3f impactAt=%.3f/%.3f/%.3f queued=%u",peer->net.myId(),peer->throwEpoch,s.id,s.seq,s.receivedMask,s.impactMask,s.presentedMask,s.age,s.bombs[0].impactAt,s.bombs[1].impactAt,s.bombs[2].impactAt,(unsigned)peer->net.evThrowable.size());
    ck("late observer receives immutable bomb geometry and suppresses past impact playback",!a.air.strikes.empty()&&a.air.strikes[0].receivedMask==7&&a.air.strikes[0].impactMask==7&&a.air.strikes[0].presentedMask==7);
    advance(2.2f);a.player.pos={-25,0,0};h.player.pos={-25,0,4};publish();
    c.net.sendThrowable(request(1,++c.gunship.request,{15,0,-15}),true);drain(200);
    ck("second strike closes the first flight and preserves one sortie",!c.gunshipActive()&&!h.gunshipOperator(cid)&&!a.gunshipOperator(cid)&&h.gunship.flights[cid].shots==0&&c.grenadeCount(GT_GUNSHIP)==1);
    {
        GunshipFlight stale=c.gunship.flights[cid];stale.seq+=100;stale.active=true;stale.shots=1;stale.depart=0;
        ck("a delayed active snapshot cannot resurrect an acknowledged departure",!c.gunshipRead(0,snapshot(stale))&&!c.gunshipActive());
        ck("peer-origin snapshots cannot impersonate the host",!c.gunshipRead(cid,snapshot(stale)));
    }
    c.net.sendThrowable(request(0,initial.request,{}),true);drain(150);
    ck("replayed first launch cannot spend or duplicate the second sortie",!c.gunshipActive()&&c.grenadeCount(GT_GUNSHIP)==1&&h.gunship.flights[cid].id==flight);
    advance(AIR_RELEASE_DELAY+(AIR_BOMB_COUNT-1)*AIR_RELEASE_SPACING+.1f);
    c.gunshipLaunch();drain(200);advance(GUNSHIP_LINK_TIME+.1f);
    const int secondFlight=c.gunshipLocalFlight()?c.gunshipLocalFlight()->id:0;
    ck("same-life second launch gets a new aircraft with exactly two rounds",c.gunshipActive()&&secondFlight>flight&&c.airLife(cid)==life&&c.grenadeCount(GT_GUNSHIP)==0&&c.gunshipLocalFlight()->shots==2&&a.gunship.flights[cid].id==secondFlight);
    const std::string oldAck="GA "+std::to_string(c.throwEpoch)+" "+std::to_string(life)+" "+std::to_string(initial.request)+" 1 1";
    ck("older sortie snapshots and acknowledgements cannot refill the second sortie",!c.gunshipRead(0,snapshot(initial))&&!c.gunshipRead(0,oldAck)&&c.grenadeCount(GT_GUNSHIP)==0&&c.gunshipLocalFlight()->id==secondFlight);
    auto secondRequest=[&](int op,const Vec3& target){std::ostringstream out;out<<"GR "<<c.throwEpoch<<' '<<life<<' '<<++c.gunship.request<<' '<<op<<' '<<secondFlight<<' '<<target.x<<' '<<target.y<<' '<<target.z;return out.str();};
    c.net.sendThrowable(secondRequest(1,body),true);drain(200);advance(GUNSHIP_SHOT_DELAY+.1f);
    c.net.sendThrowable(secondRequest(1,{15,0,-15}),true);drain(200);
    ck("four accepted strikes exhaust both sorties and close operator poses",!c.gunshipActive()&&!h.gunshipOperator(cid)&&h.gunship.flights[cid].shots==0&&c.grenadeCount(GT_GUNSHIP)==0);
    c.net.sendThrowable(secondRequest(0,{}),true);c.net.sendThrowable(secondRequest(1,{0,0,0}),true);drain(150);
    ck("host refuses a third sortie and a fifth strike",!c.gunshipActive()&&h.gunship.flights[cid].id==secondFlight&&h.gunship.flights[cid].shots==0&&c.grenadeCount(GT_GUNSHIP)==0);
    float selfImpact=0;for(const auto& s:h.air.strikes)if(s.owner==cid&&length(s.pos-body)<.1f)selfImpact=std::max(0.f,s.bombs[0].impactAt-s.age);advance(selfImpact+.15f);
    ck("already-fired ordnance kills the full-health caller after camera exit",c.player.health==0&&c.state==ST_DEAD&&!h.pvpm.find(cid)->alive);
    advance(2.2f);ck("real two-second respawn grants exactly two new client sorties",c.airLife(cid)>life&&c.grenadeCount(GT_GUNSHIP)==2&&c.state==ST_PLAY);
    c.gunshipLaunch();drain(200);advance(GUNSHIP_LINK_TIME+.1f);ck("new-life client can link again",c.gunshipActive());
    h.pvpm.find(cid)->protectUntil=0;h.pvpm.find(cid)->armor=0;h.pvpSyncVitals(cid);drain(100);
    const Vec3 seatedBody=c.player.pos;const float seatedYaw=c.gunshipLocalFlight()?c.gunshipLocalFlight()->bodyYaw:0;const Mat4 seatedRoot=Mat4::translation(seatedBody)*Mat4::rotationY(seatedYaw);
    h.player.pos=seatedRoot.transformPoint({8,0,-.7f});h.player.vel={};h.player.crouched=false;h.player.eye=1.7f;h.curWeapon=W_GARAND;h.aiming=true;h.adsT=1;h.bloom=0;h.weapons[W_GARAND].mag=8;h.weapons[W_GARAND].reloading=false;h.weapons[W_GARAND].switchTimer=0;publish();
    auto shoot=[&](Vec3 target){Vec3 direction=normalize(target-h.cameraPos());h.player.yaw=std::atan2(-direction.x,-direction.z);h.player.pitch=std::asin(clampf(direction.y,-1,1));h.player.recoilYaw=h.player.recoilPitch=0;h.weapons[W_GARAND].cooldown=0;h.bloom=0;h.tryFire();drain(150);};
    shoot(seatedBody+Vec3(0,1.85f,0));ck("real hitscan above a seated head misses the old standing hitbox",c.player.health==100);
    shoot(seatedRoot.transformPoint({0,.25f,-.7f}));logLine("[gunshipnet] seated leg shot yaw=%.3f health=%.2f",seatedYaw,c.player.health);ck("real hitscan can hit the seated operator's extended legs",c.player.health>0&&c.player.health<100);
    Enemy pose;pose.pos=seatedBody;pose.yaw=c.gunshipLocalFlight()?c.gunshipLocalFlight()->bodyYaw:0;pose.operatorId=2;pose.operatorWeapon=c.curWeapon;pose.worldWarFaction=c.net.myTeam();pose.gunshipOperator=true;pose.gunshipSit=pose.animCrouch=1;pose.passive=true;
    shoot(enemyHeadMatrix(pose,h.gameTime).transformPoint({0,.20f,0}));advance(.1f);
    ck("real headshot kills the linked body and every peer exits its operator state",c.state==ST_DEAD&&!c.gunshipActive()&&!h.gunshipOperator(cid)&&!a.gunshipOperator(cid));
    advance(2.2f);c.gunshipLaunch();drain(200);ck("client sortie starts before disconnect test",c.gunshipActive());c.net.leave();drain(600);advance(.1f);
    ck("disconnect ends the abandoned aircraft control state",!h.gunshipOperator(cid)&&!a.gunshipOperator(cid)&&!c.gunshipActive());
    h.pvpStart(PVP_EVOLUTION);drain(700);ck("Gun Game match transition removes flights and disables C130",h.gunship.flights.empty()&&a.gunship.flights.empty()&&h.grenadeCount(GT_GUNSHIP)==0&&a.grenadeCount(GT_GUNSHIP)==0);
    // A fresh match isolates remote kill attribution from the earlier self/team
    // damage checks. The actual UDP PK event must survive the Armory weapon field.
    h.pvpStart(PVP_WW2);drain(700);advance(2.2f);
    // A mode change rebuilds client geometry. Restore this fixture's open test
    // ground on every peer before placing the operator and strike target.
    for(auto* g:{&h,&c,&a}){g->ballisticWorld.clear();g->colliders.clear();g->colliders.push_back({{-500,-2,-500},{500,0,500}});g->buildCollisionGrid();}
    const int caller=a.net.myId();
    h.player.pos={0,0,0};a.player.pos={25,0,0};publish();
    h.spawnShield=0;a.throwTimer=a.meleeTimer=0;a.gunshipLaunch();drain(250);advance(GUNSHIP_LINK_TIME+.1f);
    // Full health and armor must still produce one authoritative lethal strike.
    if(auto* target=h.pvpm.find(hid)){target->health=100;target->armor=80;target->lastDamage=0;target->protectUntil=0;h.pvpSyncVitals(hid);}
    const auto beforeCredit=prog::g_prof;
    const int beforeConfirmation=a.hfx.pvpKill.newest;
    bool sent=false;
    if(const auto* sortie=a.gunshipLocalFlight()) {
        std::ostringstream fire;fire<<"GR "<<a.throwEpoch<<' '<<sortie->life<<' '<<++a.gunship.request<<" 1 "<<sortie->id<<" 0 0 0";
        a.net.sendThrowable(fire.str(),true);sent=true;
    }
    drain(200);advance(h.air.strikes.empty()?6.f:h.air.strikes.back().bombs[0].impactAt-h.air.strikes.back().age+.2f);
    const auto* creditedHost=h.pvpm.find(caller);const auto* creditedClient=a.pvpm.find(caller);
    const int confirmed=a.hfx.pvpKill.newest;
    logLine("[gunshipnet] remote credit sent=%d health=%.1f kills=%d/%d confirmation=%d/%d strikes=%u",
            sent,h.player.health,creditedHost?creditedHost->kills:-1,creditedClient?creditedClient->kills:-1,confirmed,h.pvpKillSeq,(unsigned)h.air.strikes.size());
    ck("remote C130 enemy kill replicates score and authoritative elimination feedback",
       sent&&h.state==ST_DEAD&&creditedHost&&creditedHost->kills==1&&creditedClient&&creditedClient->kills==1&&
       confirmed>beforeConfirmation&&confirmed==h.pvpKillSeq&&a.hfx.pvpKill.combo==1);
    bool sameWeaponXp=true;for(int w=0;w<prog::WPN_MAX;w++)sameWeaponXp&=prog::g_prof.wxp[w]==beforeCredit.wxp[w];
    ck("remote C130 kill grants player XP without attributing it to the held weapon",
       confirmed>beforeConfirmation&&prog::g_prof.xp>beforeCredit.xp&&sameWeaponXp);
    const long creditedXp=prog::g_prof.xp;
    if(confirmed>beforeConfirmation)h.net.sendPvp(pvpEncodeKill(caller,hid,false,h.pvpm.epoch,confirmed,true,GUNSHIP_WEAPON),true);
    drain(250);
    ck("replayed C130 kill confirmation cannot duplicate feedback or progression",
       confirmed>beforeConfirmation&&a.hfx.pvpKill.newest==confirmed&&a.hfx.pvpKill.combo==1&&prog::g_prof.xp==creditedXp);
    // The same transport and blast implementation must also work in real co-op.
    for(auto* g:{&h,&c,&a}){g->pvpStop();g->net.leave();g->gameMode=MODE_SURVIVAL;g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->player.pos={25,0,0};g->clearGameplayInput();}
    ck("co-op host binds the existing multiplayer transport",h.net.host(port,true,h.mapIndex,"GUNSHIP_COOP"));h.throwReset();
    c.net.beginJoin(port,"127.0.0.1","COOP_CALLER");a.net.beginJoin(port,"127.0.0.1","COOP_FRIEND");drain(800);advance(.3f);
    c.player.pos={25,0,0};h.player.pos={0,0,0};a.player.pos={2,0,0};for(auto* g:{&h,&c,&a}){g->spawnShield=0;g->player.armor=0;}publish();
    c.gunshipLaunch();drain(200);advance(GUNSHIP_LINK_TIME+.1f);
    ck("co-op client links and its vulnerable operator replicates",c.gunshipActive()&&h.gunshipOperator(c.net.myId())&&a.gunshipOperator(c.net.myId()));
    if(const auto* coop=c.gunshipLocalFlight()) {
        Enemy target;target.netId=1990;target.pos={0,0,2};target.health=target.maxHealth=100;target.armorMul=1;target.passive=true;h.enemies.push_back(target);
        std::ostringstream fire;fire<<"GR "<<c.throwEpoch<<' '<<coop->life<<' '<<++c.gunship.request<<" 1 "<<coop->id<<" 0 0 0";c.net.sendThrowable(fire.str(),true);drain(200);advance(h.air.strikes.empty()?6.f:h.air.strikes.back().bombs[0].impactAt-h.air.strikes.back().age+.2f);
        ck("co-op gunship kills full-health friendly host and remote player",h.player.health==0&&a.player.health==0&&c.player.health==100);
        bool hostHit=false,mirrored=false;for(const auto& e:h.enemies)if(e.netId==1990)hostHit=!e.alive;for(const auto& e:c.enemies)if(e.netId==1990)mirrored=!e.alive;
        ck("co-op gunship kills actual AI and replicates death",hostHit&&mirrored);
        c.pressed[g_set.key[ACT_GRENADE_TYPE]]=true;c.update(.02f);c.clearGameplayInput();drain(250);
        ck("co-op Y exit preserves its remaining sortie without refunding the used one",!c.gunshipActive()&&!h.gunshipOperator(c.net.myId())&&c.grenadeCount(GT_GUNSHIP)==1);
        c.gunshipLaunch();drain(200);advance(GUNSHIP_LINK_TIME+.1f);
        if(const auto* second=c.gunshipLocalFlight();second&&second->active){
            const int secondId=second->id;std::ostringstream pending;pending<<"GR "<<c.throwEpoch<<' '<<second->life<<' '<<++c.gunship.request<<" 1 "<<secondId<<" 0 0 0";c.net.sendThrowable(pending.str(),true);drain(200);
            const int pendingId=h.air.strikes.empty()?0:h.air.strikes.back().id;h.gunshipDamage(h.net.myId(),c.net.myId(),secondId,GUNSHIP_HEALTH);drain(250);advance(6);
            bool canceled=pendingId>0;for(const auto* peer:{&h,&c,&a}){bool found=false;for(const auto& s:peer->air.strikes)if(s.id==pendingId){found=true;canceled=canceled&&s.cancelMask==7&&s.impactMask==0;}canceled=canceled&&found;}
            ck("host aircraft destruction cancels unreleased bombs consistently on all UDP peers",canceled);
        }else ck("remaining co-op sortie launches for cancellation validation",false);
    }
    // Exercise receive dependencies over the actual authenticated UDP channel,
    // deliberately sending application packets in an order the normal sender
    // does not choose. No synthetic damage or bypass of the receive pump.
    if(!h.air.strikes.empty()) {
        AirStrike fixture=h.air.strikes.back();fixture.id=9000001;fixture.seq=1;fixture.age=.2f;fixture.impactMask=fixture.cancelMask=0;
        const int observer=a.net.myId(),epoch=h.throwEpoch;
        auto header=[&](int round,const AirStrike& s){std::ostringstream out;out<<std::fixed<<std::setprecision(4)<<"TX "<<round<<' '<<s.id<<' '<<s.owner<<' '<<s.team<<' '<<s.life<<' '<<s.age<<' '<<s.pos.x<<' '<<s.pos.y<<' '<<s.pos.z<<' '<<((s.ww2?1:0)|2)<<' '<<std::quoted(s.name)<<' '<<s.seq<<' '<<s.flight<<' '<<s.flightAge<<' '<<s.impactMask<<' '<<s.cancelMask;return out.str();};
        auto plan=[&](int round,const AirStrike& s,int index){const auto& b=s.bombs[index];std::ostringstream out;out<<std::fixed<<std::setprecision(4)<<"TP "<<round<<' '<<s.id<<' '<<s.flight<<' '<<index<<' '<<(b.valid?1:0);for(const Vec3* p:{&b.release,&b.velocity,&b.target,&b.impact,&b.normal})out<<' '<<p->x<<' '<<p->y<<' '<<p->z;out<<' '<<b.releaseAt<<' '<<b.flightTime<<' '<<b.impactAt<<' '<<b.radius;return out.str();};
        auto find=[&](int id)->const AirStrike*{for(const auto& s:a.air.strikes)if(s.id==id)return &s;return nullptr;};
        auto queued=[&](const char* tag){return (int)std::count_if(a.net.evThrowable.begin(),a.net.evThrowable.end(),[&](const Net::ThrowableEvent& e){return e.line.compare(0,3,tag)==0;});};
        auto receiveOnly=[&](int ms){const DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&a})g->net.update(g->gameTime);Sleep(2);}while((int)(end-GetTickCount())>0);};
        // Compact state confirmations must not republish the immutable geometry.
        drain(180);a.net.evThrowable.clear();h.airSync(true);receiveOnly(180);
        ck("impact-state sync sends headers without redundant immutable plans",queued("TX ")>0&&queued("TP ")==0);
        a.throwPump();c.throwPump();h.airSync(true,true);receiveOnly(180);
        int planned=0;for(const auto& s:h.air.strikes)if(s.planned)planned++;
        ck("explicit late-join sync republishes exactly three plans per active strike",planned>0&&queued("TP ")==planned*AIR_BOMB_COUNT);
        a.throwPump();c.throwPump();drain(100);
        for(int i:{2,0,1,2})h.net.sendThrowable(plan(epoch,fixture,i),true,observer);
        drain(220);
        ck("scrambled plans wait across frames for their delayed header without duplicates",!find(fixture.id)&&queued("TP ")==AIR_BOMB_COUNT);
        h.net.sendThrowable(header(epoch,fixture),true,observer);drain(180);
        const auto* reordered=find(fixture.id);
        ck("delayed header immediately reconstructs every queued trajectory and warning",reordered&&reordered->receivedMask==7&&reordered->cancelMask==0&&airWarningStage(*reordered,0)==AIR_ACQUIRED&&queued("TP ")==0);
        // The accepted cancellation is terminal even when old valid geometry or
        // an older active header arrives after it.
        AirStrike canceled=fixture;canceled.seq=3;canceled.cancelMask=7;
        h.net.sendThrowable(header(epoch,canceled),true,observer);drain(100);
        h.net.sendThrowable(header(epoch,fixture),true,observer);for(int i=0;i<AIR_BOMB_COUNT;i++)h.net.sendThrowable(plan(epoch,fixture,i),true,observer);drain(160);
        const auto* terminal=find(fixture.id);
        ck("late active headers and duplicate plans cannot undo a canceled release",terminal&&terminal->cancelMask==7&&terminal->impactMask==0&&airWarningStage(*terminal,0)==AIR_IMPACTED&&queued("TP ")==0);
        const auto hostCount=h.air.strikes.size();c.net.sendModeInput(plan(epoch,fixture,0));receiveOnly(120);
        ck("an authenticated client cannot inject authoritative bomb plans into the host",h.air.strikes.size()==hostCount&&h.net.evThrowable.empty());
        SOCKET rogue=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);const auto* target=h.net.findById(observer);
        bool forgedSent=false;
        if(rogue!=INVALID_SOCKET&&target){AirStrike spoof=fixture;spoof.id+=25;const std::string forged=plan(epoch,spoof,0);forgedSent=sendto(rogue,forged.c_str(),(int)forged.size(),0,(const sockaddr*)&target->addr,sizeof target->addr)>0;}
        if(rogue!=INVALID_SOCKET)closesocket(rogue);receiveOnly(120);
        ck("a peer-origin UDP packet cannot impersonate host trajectory state",forgedSent&&queued("TP ")==0&&find(fixture.id)&&find(fixture.id)->cancelMask==7);
        // Changing only the observer's epoch is intentional; the following
        // independent PvP fixture reopens the sockets after these co-op checks.
        const int future=epoch+1;fixture.id++;fixture.seq=1;
        for(int i:{1,2,0})h.net.sendThrowable(plan(future,fixture,i),true,observer);
        h.net.sendThrowable(header(future,fixture),true,observer);drain(180);
        ck("future-round trajectories and header remain bounded while TY is delayed",a.throwEpoch==epoch&&!find(fixture.id)&&queued("TP ")==3&&queued("TX ")==1);
        h.net.sendThrowable("TY "+std::to_string(future),true,observer);drain(180);
        ck("round epoch arriving last reconstructs all three future-round trajectories",a.throwEpoch==future&&find(fixture.id)&&find(fixture.id)->receivedMask==7&&a.net.evThrowable.empty());
        h.net.sendThrowable(plan(epoch,fixture,0),true,observer);
        h.net.sendThrowable("TP "+std::to_string(future+1)+" 9000003 1 3 1",true,observer);
        h.net.sendThrowable("TP "+std::to_string(future+1)+" 9000003 1 0 1 nan 0 0",true,observer);drain(120);
        ck("stale and malformed future packets are discarded instead of retained forever",a.net.evThrowable.empty());
        // Orphaned but structurally valid plans cannot starve unrelated events.
        for(int i=0;i<132;i++){AirStrike orphan=fixture;orphan.id=9100000+i;h.net.sendThrowable(plan(future+1,orphan,0),true,observer);if(i%24==23)drain(40);}
        drain(240);ck("orphaned plan buffer is bounded and leaves half the receive queue free",a.net.evThrowable.size()==128);
        h.net.sendThrowable("TY "+std::to_string(future+2),true,observer);drain(180);
        ck("a later round clears all abandoned trajectory dependencies",a.throwEpoch==future+2&&a.net.evThrowable.empty());
        // The same epoch race during PvP must wait for match initialization,
        // which resets throwable state after the network pump in the frame.
        // A PvpMatch alone does not convert a co-op transport into a PvP lobby.
        for(auto* g:{&h,&c,&a}){g->pvpStop();g->net.leave();g->gameMode=MODE_PRACTICE;g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
        ck("round reorder fixture binds a non-coop UDP host",h.net.host(port,false,h.mapIndex,"ROUND_REORDER"));
        c.net.beginJoin(port,"127.0.0.1","ROUND_CALLER");a.net.beginJoin(port,"127.0.0.1","ROUND_OBSERVER");drain(800);
        h.pvpStart(PVP_WW2);drain(700);
        const int roundObserver=a.net.myId();
        ck("round reorder fixture adopts the same live PvP epoch on all peers",h.pvpOn()&&c.pvpOn()&&a.pvpOn()&&!h.net.coop()&&!c.net.coop()&&!a.net.coop()&&c.pvpm.epoch==h.pvpm.epoch&&a.pvpm.epoch==h.pvpm.epoch&&a.throwEpoch==h.throwEpoch);
        const int pvpBefore=a.pvpm.epoch,throwBefore=a.throwEpoch,nextThrow=h.throwEpoch+1;
        fixture.id=9200001;fixture.seq=1;fixture.impactMask=fixture.cancelMask=0;
        fixture.owner=c.net.myId();fixture.team=c.net.myTeam();fixture.life=c.airLife(c.net.myId());
        h.net.sendThrowable("TY "+std::to_string(nextThrow),true,roundObserver);
        for(int i:{2,1,0})h.net.sendThrowable(plan(nextThrow,fixture,i),true,roundObserver);
        h.net.sendThrowable(header(nextThrow,fixture),true,roundObserver);drain(160);
        logLine("[gunshipnet] round-wait pvp=%d/%d throw=%d/%d/%d pendingPlans=%d strike=%d coop=%d",a.pvpm.epoch,pvpBefore,a.throwEpoch,throwBefore,nextThrow,queued("TP "),find(fixture.id)!=nullptr,a.net.coop());
        ck("new PvP round plans wait without applying before the matching match transition",a.pvpm.epoch==pvpBefore&&a.throwEpoch==throwBefore&&!find(fixture.id)&&queued("TP ")==3);
        PvpSnapshot next=h.pvpm.snapshot();next.epoch++;next.seq=1;next.map=h.mapIndex;
        h.net.sendPvp(pvpEncodeState(next),true);drain(200);
        logLine("[gunshipnet] round-adopt pvp=%d/%d throw=%d/%d received=%d pending=%u",a.pvpm.epoch,next.epoch,a.throwEpoch,nextThrow,find(fixture.id)?find(fixture.id)->receivedMask:-1,(unsigned)a.net.evThrowable.size());
        ck("client match initialization preserves already acknowledged future-round plans",a.pvpm.epoch==next.epoch&&a.throwEpoch==nextThrow&&find(fixture.id)&&find(fixture.id)->receivedMask==7&&a.net.evThrowable.empty());
    }else ck("physical strike fixture exists for ordered-delivery regression",false);
    cleanup();logLine("[gunshipnet] ---- %d pass, %d fail ----",pass,fail);return fail;
}
