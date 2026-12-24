#include "game.h"
#include "weapon_handling.h"
#include <cmath>
#include <memory>

// Exercises the actual input, hitscan, reload and articulated-hand paths.
int runDeagleTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[deagletest] %s %s",ok?"PASS":"FAIL",label);};
    const Settings settings=g_set;const UpgLevels upgrades=g_upgLocal;
    g_upgLocal=UpgLevels();g_set.autoReload=false;g_set.vmPreset=0;
    g_set.vmOffX=g_set.vmOffY=g_set.vmOffZ=0;g_set.vmFov=62;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.mute=true;g.state=ST_PLAY;g.gameMode=MODE_SURVIVAL;g.waveScaling=false;
    g.width=1600;g.height=900;g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();
    auto setup=[&]() {
        g.curWeapon=W_DEAGLE;g.weapons[W_DEAGLE]=WeaponState();auto& w=g.weapons[W_DEAGLE];
        w.mag=7;w.reserve=21;w.armoryConfigured=true;w.configuration.weapon=W_DEAGLE;
        g.player=PlayerState();g.player.pos={};g.player.onGround=true;g.player.health=100;
        g.vm=ViewmodelState();g.vm.dbgInit=true;g.vm.dbgReload=-1;
        g.enemies.clear();g.droppedMags.clear();g.grenadesList.clear();g.fx.ps.clear();
        g.adsT=0;g.aiming=false;g.scopeFade=0;g.vmKick=g.vmFlash=g.bloom=0;
        g.recoilShot=0;g.recoilIdleT=0;g.sprintOutT=g.fireBufT=0;
        g.throwTimer=g.meleeTimer=0;g.cooking=false;g.wpnMenuOpen=false;
        g.gameTime=0;g.frameTime=1.f/120;
        for(bool& key:g.keys)key=false;for(bool& key:g.pressed)key=false;
        for(int i=0;i<3;i++)g.mouseDown[i]=g.mousePressed[i]=false;
    };
    auto poseTick=[&](float dt=1.f/120){g.frameTime=dt;g.gameTime+=dt;g.updateViewmodel(dt);};
    auto inputTick=[&](float dt){g.frameTime=dt;g.gameTime+=dt;g.updateWeapons(dt);g.mousePressed[0]=false;};
    auto shotDamage=[&](float dist,float height) {
        setup();rnd01Seed(831);g.adsT=1;g.aiming=true;
        g.player.eye=g.player.eyeTarget=height;
        Enemy target=g.makeZombie(ZK_SHAMBLER,{0,0,-dist});target.passive=true;
        target.health=target.maxHealth=10000;target.armorMul=1;g.enemies.push_back(target);
        g.tryFire();return 10000-g.enemies[0].health;
    };
    const float body=shotDamage(10,1.2f),head=shotDamage(10,1.75f),farBody=shotDamage(40,1.2f);
    logLine("[deagletest] measured hitscan body %.3f head %.3f 40m body %.3f",body,head,farBody);
    check("actual close hitscan deals 98 body / 196 head damage",std::fabs(body-98)<.2f&&std::fabs(head-196)<.2f);
    check("actual distant shot follows bounded hand-cannon falloff",std::fabs(farBody-98*weaponFalloff(WEAPONS[W_DEAGLE],40))<.5f&&farBody<body);
    check("full damage inside18m, long-range body shots never one-shot",weaponFalloff(WEAPONS[W_DEAGLE],18)==1&&std::fabs(weaponFalloff(WEAPONS[W_DEAGLE],75)-.6f)<.0001f&&98*weaponFalloff(WEAPONS[W_DEAGLE],75)<100);

    setup();g.mousePressed[0]=g.mouseDown[0]=true;inputTick(1.f/240);
    for(int i=0;i<240;i++)inputTick(1.f/240);
    check("holding a trigger fires exactly one round",g.weapons[W_DEAGLE].mag==6);
    g.mousePressed[0]=true;inputTick(1.f/240);
    check("a fresh trigger press fires the next round",g.weapons[W_DEAGLE].mag==5);
    setup();float first=-1,second=-1;int last=7;
    for(int i=0;i<240&&second<0;i++) {
        g.mousePressed[0]=g.mouseDown[0]=true;inputTick(1.f/240);
        if(g.weapons[W_DEAGLE].mag<last){last=g.weapons[W_DEAGLE].mag;if(first<0)first=g.gameTime;else second=g.gameTime;}
    }
    logLine("[deagletest] measured cadence %.4fs",second-first);
    check("real input cannot exceed180RPM despite repeated trigger presses",second>0&&second-first>=.332f&&second-first<.342f);
    setup();g.weapons[W_DEAGLE].mag=0;g.weapons[W_DEAGLE].reserve=0;g.tryFire();poseTick();
    check("dry fire preserves ammunition and visibly holds the empty slide",g.weapons[W_DEAGLE].mag==0&&!g.weapons[W_DEAGLE].reloading&&std::fabs(g.vm.slideBack-.055f)<.0001f);

    bool reloads=true,timing=true,cancels=true;
    for(bool empty:{false,true})for(float dt:{1.f/240,1.f/60,1.f/15,.37f}) {
        WeaponState w;w.mag=empty?0:3;w.reserve=21;int total=w.mag+w.reserve;
        reloadStart(w,W_DEAGLE);const float nominal=w.rl.total;int commits=0,drops=0,charges=0;float elapsed=0;
        for(int i=0;i<1000&&w.reloading;i++) {
            const int ev=reloadAdvance(w,W_DEAGLE,dt);elapsed+=dt;
            commits+=(ev&RE_COMMIT)!=0;drops+=(ev&RE_DROP_MAG)!=0;charges+=(ev&RE_CHARGE)!=0;
        }
        reloads&=w.mag==7&&w.mag+w.reserve==total&&commits==1&&drops==1&&charges==(empty?1:0)&&!w.reloading;
        timing&=std::fabs(nominal-(empty?1.94f:1.60f))<.001f&&elapsed>=nominal-.001f&&elapsed<nominal+dt+.001f;
        for(bool afterCommit:{false,true}) {
            WeaponState canceled;canceled.mag=empty?0:3;canceled.reserve=21;const int original=canceled.mag;
            reloadStart(canceled,W_DEAGLE);
            const float stop=reloadPhaseStart(canceled.rl,RP_MAG_IN)+canceled.rl.dur[RP_MAG_IN]+(afterCommit?.001f:-.001f);
            reloadAdvance(canceled,W_DEAGLE,stop);reloadCancel(canceled);reloadAdvance(canceled,W_DEAGLE,5);
            cancels&=canceled.mag+canceled.reserve==original+21&&canceled.mag==(afterCommit?7:original)&&!canceled.reloading;
        }
    }
    check("empty and tactical reloads commit/drop once across low and high frame rates",reloads);
    check("weighted reload takes 1.60s or 1.94s with empty slide release",timing);
    check("cancellation on either side of commit cannot duplicate or lose ammunition",cancels);

    const auto& profile=weaponHandling(W_DEAGLE);bool anatomy=true,contacts=true,continuous=true;
    for(bool empty:{false,true}) {
        setup();auto& w=g.weapons[W_DEAGLE];w.mag=empty?0:3;reloadStart(w,W_DEAGLE);
        for(int frame=0;frame<600&&w.reloading;frame++) {
            reloadAdvance(w,W_DEAGLE,1.f/120);poseTick();auto pose=handlingSample(g.vm.handling);
            for(int side=0;side<2;side++) {
                const auto& arm=pose.arms[side];
                anatomy&=std::isfinite(arm.wrist.x)&&std::isfinite(arm.wrist.y)&&std::isfinite(arm.wrist.z)&&arm.reachError<.025f;
                anatomy&=std::fabs(length(arm.elbow-arm.shoulder)-.33f)<.001f&&std::fabs(length(arm.wrist-arm.elbow)-.31f)<.001f;
            }
            const Vec3 primary=pose.wrist[0].transformPoint({0,HAND_BAR_Y,profile.primary.s.radius});
            contacts&=length(primary-g.vm.model.transformPoint(profile.primary.H))<.001f;
            if(pose.contacts[1]==WHC_MAGAZINE) {
                Vec3 palm=pose.wrist[1].transformPoint({0,HAND_BAR_Y,-profile.magazineSocket.radius});
                contacts&=length(palm-g.vm.magM.transformPoint(profile.magazineContact))<.001f;
            }
        }
    }
    for(float elapsed:{.3f,.7f,1.3f,1.65f,1.83f}) {
        setup();auto& w=g.weapons[W_DEAGLE];w.mag=0;reloadStart(w,W_DEAGLE);
        for(float t=0;t<elapsed;t+=1.f/120){reloadAdvance(w,W_DEAGLE,1.f/120);poseTick();}
        Vec3 wrist=handlingSample(g.vm.handling).landmarks[1].wrist;reloadCancel(w);poseTick();
        continuous&=length(handlingSample(g.vm.handling).landmarks[1].wrist-wrist)<.08f;
    }
    check("new reload preserves reachable fixed-length arm anatomy",anatomy);
    check("primary grip and moving magazine remain attached to rendered glove contacts",contacts);
    check("canceling at strip, swap, seating or release returns without teleporting the support hand",continuous);

    bool locked=true,released=true,tacticalClosed=true;
    for(int phase:{RP_MAG_OUT,RP_MAG_SWAP,RP_MAG_IN,RP_CHARGE}) {
        WeaponPresentation state;state.flags=WP_RELOAD|WP_EMPTY;state.phase=phase;state.phaseU=phase==RP_CHARGE?600:500;
        auto pose=worldWeaponPose(W_DEAGLE,state);
        locked&=std::fabs(length(pose.action.transformPoint({})-pose.gun.transformPoint({}))-.055f)<.0001f;
        state.flags=WP_RELOAD;state.phase=RP_MAG_IN;auto tactical=worldWeaponPose(W_DEAGLE,state);
        tacticalClosed&=length(tactical.action.transformPoint({})-tactical.gun.transformPoint({}))<.0001f;
    }
    WeaponPresentation state;state.flags=WP_RELOAD|WP_EMPTY;state.phase=RP_CHARGE;state.phaseU=780;
    auto closed=worldWeaponPose(W_DEAGLE,state);released=length(closed.action.transformPoint({})-closed.gun.transformPoint({}))<.0001f;
    state.flags=WP_EMPTY;state.phase=RP_NONE;auto empty=worldWeaponPose(W_DEAGLE,state);
    locked&=std::fabs(length(empty.action.transformPoint({})-empty.gun.transformPoint({}))-.055f)<.0001f;
    check("remote reload and empty idle retain lockback until the thumb releases it",locked&&released&&tacticalClosed);
    setup();g.weapons[W_DEAGLE].cooldown=60.f/180-.022f;poseTick();float open=g.vm.slideBack;
    g.weapons[W_DEAGLE].cooldown=60.f/180-.12f;poseTick();
    check("heavy rear action cycles rapidly then returns before the next shot",open>.053f&&g.vm.slideBack<.0001f);
    setup();g.weapons[W_DEAGLE].mag=0;reloadStart(g.weapons[W_DEAGLE],W_DEAGLE);
    for(int frame=0;frame<190;frame++){reloadAdvance(g.weapons[W_DEAGLE],W_DEAGLE,1.f/120);poseTick();}
    const bool committed=g.weapons[W_DEAGLE].mag==7&&g.weapons[W_DEAGLE].rl.phase==RP_CHARGE;
    g.cancelReload();g.mousePressed[0]=g.mouseDown[0]=true;inputTick(1.f/120);
    for(int frame=0;frame<15;frame++)inputTick(1.f/120);
    check("a shot after committed-reload cancellation owns the slide while the hand returns",
          committed&&g.weapons[W_DEAGLE].mag==6&&g.vm.handling.trackReturnAge>0&&g.vm.slideBack<.0001f);
    setup();g.vmFire(WEAPONS[W_DEAGLE].recoil);float peak=0;
    for(int i=0;i<120;i++){poseTick();peak=std::max(peak,g.vm.kickRX);}
    check("distinct sharp recoil settles without persistent yaw or roll",peak>.07f&&std::fabs(g.vm.kickRX)<.001f&&std::fabs(g.vm.kickZ)<.001f&&std::fabs(g.vm.kickRY)<.001f&&std::fabs(g.vm.kickRZ)<.001f);
    float pitch=0,yaw=0;bool drift=false;
    for(int i=0;i<35;i++){recoilPatternStep(W_DEAGLE,i,pitch,yaw);drift|=std::fabs(yaw)>.00001f;}
    check("successive semi-auto shots never inherit a rifle spray pattern",!drift);
    g_set=settings;g_upgLocal=upgrades;
    logLine("[deagletest] end: %d passed, %d failed",passed,failed);return failed;
}
