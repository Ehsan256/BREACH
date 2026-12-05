#include "game.h"
#include "classic_ak.h"
#include "weapon_handling.h"
#include "armory_game.h"
#include <cmath>
#include <cstdlib>
#include <memory>

// Exercise the real input, combat and pose paths. Imported-art assertions are
// optional on clean checkouts; CI/review builds can explicitly require assets.
int runClassicAkTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[classicaktest] %s %s",ok?"PASS":"FAIL",name);};
    const Settings settings=g_set;const UpgLevels upgrades=g_upgLocal;
    g_upgLocal=UpgLevels();g_set.autoReload=false;g_set.adsToggle=false;g_set.vmPreset=0;
    g_set.vmOffX=g_set.vmOffY=g_set.vmOffZ=0;g_set.vmFov=62;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.mute=true;g.state=ST_PLAY;g.gameMode=MODE_SURVIVAL;g.waveScaling=false;
    g.width=1600;g.height=900;g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();
    auto setup=[&]() {
        g.curWeapon=W_AK;g.weapons[W_AK]=WeaponState();auto& w=g.weapons[W_AK];
        w.mag=30;w.reserve=90;w.armoryConfigured=true;w.configuration.weapon=W_AK;
        g.player=PlayerState();g.player.pos={};g.player.onGround=true;g.player.health=100;
        g.vm=ViewmodelState();g.vm.dbgInit=true;g.vm.dbgReload=-1;
        g.enemies.clear();g.droppedMags.clear();g.grenadesList.clear();g.fx.ps.clear();
        g.adsT=0;g.aiming=false;g.adsLatch=false;g.scopeFade=0;g.vmKick=g.vmFlash=g.bloom=0;
        g.recoilShot=0;g.recoilIdleT=0;g.sprintOutT=g.fireBufT=0;
        g.throwTimer=g.meleeTimer=0;g.cooking=false;g.wpnMenuOpen=false;
        g.gameTime=0;g.frameTime=1.f/120;
        for(bool& key:g.keys)key=false;for(bool& key:g.pressed)key=false;
        for(int i=0;i<3;i++)g.mouseDown[i]=g.mousePressed[i]=false;
    };
    auto poseTick=[&](float dt=1.f/120){g.frameTime=dt;g.gameTime+=dt;g.updateViewmodel(dt);};
    auto inputTick=[&](float dt=1.f/120){g.frameTime=dt;g.gameTime+=dt;g.updateWeapons(dt);g.fovNow=g.currentFov();for(bool& down:g.mousePressed)down=false;};
    const auto* imported=classicAkGeometry();const auto& profile=weaponHandling(W_AK);
    if(std::getenv("MW4_REQUIRE_CLASSIC_AK"))check("requested original asset pack is installed and validated",imported!=nullptr);
    check("AK balance remains 37 damage, 600 RPM and 30 rounds",WEAPONS[W_AK].damage==37&&WEAPONS[W_AK].rpm==600&&WEAPONS[W_AK].magSize==30&&WEAPONS[W_AK].automatic);

    setup();g.mouseDown[1]=g.mousePressed[1]=true;
    for(int i=0;i<90;i++)inputTick();
    check("actual right mouse input raises stock irons without a scope mask",g.aiming&&g.adsT>.999f&&g.scopeFade<.001f&&!g.vm.scoped&&std::fabs(g.fovNow-62)<.05f);
    g.mouseDown[1]=false;for(int i=0;i<90;i++)inputTick();
    check("releasing right mouse returns to hip fire",!g.aiming&&g.adsT<.001f);
    setup();g_set.adsToggle=true;g.mouseDown[1]=g.mousePressed[1]=true;inputTick();g.mouseDown[1]=false;
    for(int i=0;i<60;i++)inputTick();const bool latched=g.aiming&&g.adsT>.999f;
    g.mousePressed[1]=true;inputTick();for(int i=0;i<60;i++)inputTick();
    check("the existing toggle-aim preference also works with the replacement AK",latched&&!g.aiming&&g.adsT<.001f);g_set.adsToggle=false;
    setup();g.mouseDown[0]=g.mousePressed[0]=true;float first=-1,second=-1;int previous=30;
    for(int i=0;i<250;i++) {
        inputTick(1.f/240);
        if(g.weapons[W_AK].mag<previous){previous=g.weapons[W_AK].mag;if(first<0)first=g.gameTime;else if(second<0)second=g.gameTime;}
    }
    check("holding the real trigger retains automatic fire and its 100ms cadence",second-first>=.099f&&second-first<.109f&&g.weapons[W_AK].mag>=19&&g.weapons[W_AK].mag<=20);
    setup();rnd01Seed(831);g.mouseDown[1]=true;for(int i=0;i<90;i++)inputTick();
    g.player.eye=g.player.eyeTarget=1.2f;
    Enemy target=g.makeZombie(ZK_SHAMBLER,{0,0,-10});target.passive=true;
    target.health=target.maxHealth=10000;target.armorMul=1;g.enemies.push_back(target);
    g.mouseDown[0]=g.mousePressed[0]=true;inputTick();
    const float damage=10000-g.enemies[0].health;
    logLine("[classicaktest] measured RMB hitscan body damage %.3f",damage);
    check("RMB shot still hits the crosshair target with the existing AK damage falloff",std::fabs(damage-37*weaponFalloff(WEAPONS[W_AK],10))<.5f&&g.weapons[W_AK].mag==29);

    bool reloads=true,timing=true,cancels=true;
    for(bool empty:{false,true})for(float dt:{1.f/240,1.f/60,1.f/15,.37f}) {
        WeaponState w;w.mag=empty?0:11;w.reserve=90;const int total=w.mag+w.reserve;
        reloadStart(w,W_AK);const float nominal=w.rl.total;int commits=0,drops=0,charges=0;float elapsed=0;
        for(int i=0;i<1000&&w.reloading;i++) {
            const int events=reloadAdvance(w,W_AK,dt);elapsed+=dt;
            commits+=(events&RE_COMMIT)!=0;drops+=(events&RE_DROP_MAG)!=0;charges+=(events&RE_CHARGE)!=0;
        }
        reloads&=w.mag==30&&w.mag+w.reserve==total&&commits==1&&drops==1&&charges==(empty?1:0)&&!w.reloading;
        timing&=std::fabs(nominal-(empty?2.75f:2.35f))<.001f&&elapsed>=nominal-.001f&&elapsed<nominal+dt+.001f;
        for(bool committed:{false,true}) {
            WeaponState cancel;cancel.mag=empty?0:11;cancel.reserve=90;const int start=cancel.mag;
            reloadStart(cancel,W_AK);
            reloadAdvance(cancel,W_AK,reloadPhaseStart(cancel.rl,RP_MAG_IN)+cancel.rl.dur[RP_MAG_IN]+(committed?.001f:-.001f));
            reloadCancel(cancel);reloadAdvance(cancel,W_AK,5);
            cancels&=cancel.mag+cancel.reserve==start+90&&cancel.mag==(committed?30:start)&&!cancel.reloading;
        }
    }
    check("empty and tactical reloads commit and drop once across variable frame rates",reloads);
    check("reload pacing stays 2.35 seconds tactical / 2.75 seconds empty",timing);
    check("interrupting reload before or after commit conserves ammunition",cancels);
    bool fixedCommit=true;
    for(bool empty:{false,true}) {
        WeaponState w;w.mag=empty?0:11;w.reserve=90;const int before=w.mag;
        reloadStart(w,W_AK);
        const float commitAt=reloadPhaseStart(w.rl,RP_MAG_IN)+w.rl.dur[RP_MAG_IN];
        fixedCommit&=std::fabs(commitAt-1.880f)<.0001f;
        const int early=reloadAdvance(w,W_AK,1.879f);
        fixedCommit&=w.mag==before&&!(early&RE_COMMIT);
        const int seated=reloadAdvance(w,W_AK,.002f);
        fixedCommit&=w.mag==30&&(seated&RE_COMMIT)&&w.rl.commitCount==1;
        reloadCancel(w);
        fixedCommit&=w.mag==30&&w.mag+w.reserve==before+90;
    }
    check("AK ammunition commits at the original 1.880-second boundary regardless of local model installation",fixedCommit);
    setup();g.weapons[W_AK].mag=11;g.mouseDown[1]=true;for(int i=0;i<90;i++)inputTick();
    g.startReload();for(int i=0;i<30;i++)inputTick();
    check("reload blocks aiming even while right mouse remains held",g.weapons[W_AK].reloading&&!g.aiming&&g.adsT<.01f);

    if(imported) {
        bool geometry=true;size_t triangles=0;
        for(int part=0;part<5;part++){MeshBuilder mesh;geometry&=classicAkBuildPart(part,mesh)&&!mesh.indices.empty();triangles+=mesh.indices.size()/3;}
        check("weapon-only original geometry includes separate wood, magazine and bolt",geometry&&triangles>=400&&triangles<2000);
        check("hand and muzzle sockets use imported geometry",length(profile.primary.H-imported->primary)<.00001f&&length(profile.geometry.gripL-imported->support)<.00001f&&length(profile.geometry.muzzle-imported->muzzle)<.00001f);
        bool sights=true,axis=true,optics=true,adsReach=true;
        for(int preset=0;preset<VMPRESET_COUNT;preset++) {
            g_set.vmPreset=preset;setup();g.mouseDown[1]=true;
            for(int i=0;i<90;i++)inputTick();
            g.gameTime=0;g.updateViewmodel(0);
            const Vec3 rear=g.vm.model.transformPoint(imported->ironRear),front=g.vm.model.transformPoint(imported->ironFront);
            sights&=std::fabs(rear.x)<.001f&&std::fabs(front.x)<.001f&&std::fabs(rear.y)<.001f&&std::fabs(front.y)<.001f&&std::fabs(rear.z+.36f)<.001f&&front.z<rear.z;
            const Vec3 worldSight=normalize(g.vmToWorld(front)-g.vmToWorld(rear));
            axis&=dot(worldSight,g.cameraForward(false))>.99999f;
            const auto pose=handlingSample(g.vm.handling);adsReach&=pose.arms[0].reachError<.025f&&pose.arms[1].reachError<.025f;
            for(int optic:{armory::RED_DOT,armory::ACOG}) {
                setup();g.weapons[W_AK].configuration.attachments[armory::OPTIC]=optic;g.mouseDown[1]=true;
                for(int i=0;i<90;i++)inputTick();g.gameTime=0;g.updateViewmodel(0);
                const Vec3 sight=g.vm.model.transformPoint(imported->optic+Vec3(0,.044f,0));
                optics&=std::fabs(sight.x)<.001f&&std::fabs(sight.y)<.001f&&std::fabs(sight.z+.36f)<.001f&&g.scopeFade<.001f;
            }
        }
        g_set.vmPreset=0;
        check("stock notch and front post align in every framing preset",sights);
        check("original iron-sight line matches the gameplay ballistic axis",axis);
        check("attached reflex and ACOG sights remain centered after framing changes",optics);
        check("imported ADS hand contacts remain within human arm reach",adsReach);

        bool anatomy=true,contacts=true,continuous=true,actionContact=false;float maxReach=0;
        for(bool empty:{false,true}) {
            setup();auto& w=g.weapons[W_AK];w.mag=empty?0:11;reloadStart(w,W_AK);
            for(int frame=0;frame<600&&w.reloading;frame++) {
                reloadAdvance(w,W_AK,1.f/120);poseTick();const auto pose=handlingSample(g.vm.handling);
                for(int side=0;side<2;side++) {
                    const auto& arm=pose.arms[side];maxReach=std::max(maxReach,arm.reachError);
                    anatomy&=std::isfinite(arm.wrist.x)&&std::isfinite(arm.wrist.y)&&std::isfinite(arm.wrist.z)&&arm.reachError<.025f;
                    anatomy&=std::fabs(length(arm.elbow-arm.shoulder)-.33f)<.001f&&std::fabs(length(arm.wrist-arm.elbow)-.31f)<.001f;
                }
                contacts&=length(pose.wrist[0].transformPoint({0,HAND_BAR_Y,profile.primary.s.radius})-g.vm.model.transformPoint(profile.primary.H))<.001f;
                if(pose.contacts[1]==WHC_MAGAZINE)contacts&=length(pose.wrist[1].transformPoint({0,HAND_BAR_Y,-profile.magazineSocket.radius})-g.vm.magM.transformPoint(profile.magazineContact))<.001f;
                if(pose.contacts[1]==WHC_ACTION) {
                    actionContact=true;const Vec3 handle=g.vm.model.transformPoint(imported->charge+Vec3(0,0,g.vm.slideBack));
                    contacts&=length(pose.wrist[1].transformPoint({0,HAND_BAR_Y,-.012f})-handle)<.001f;
                }
            }
        }
        for(float elapsed:{.3f,.6f,1.f,1.6f,2.1f,2.3f}) {
            setup();auto& w=g.weapons[W_AK];w.mag=0;reloadStart(w,W_AK);
            for(float t=0;t<elapsed;t+=1.f/120){reloadAdvance(w,W_AK,1.f/120);poseTick();}
            const Vec3 before=handlingSample(g.vm.handling).landmarks[1].wrist;reloadCancel(w);poseTick();
            continuous&=length(handlingSample(g.vm.handling).landmarks[1].wrist-before)<.08f;
        }
        logLine("[classicaktest] maximum reload arm reach error %.6fm",maxReach);
        check("rock-in reload keeps fixed-length arm anatomy",anatomy);
        check("gloves grip the moving magazine and charging handle without drifting",contacts&&actionContact);
        check("strip, swap, insertion and handle-rack cancellation return smoothly",continuous);

        auto actionTravel=[&](int flags,int phase=RP_NONE,int phaseU=0,int actionU=0) {
            WeaponPresentation state;state.flags=flags;state.phase=phase;state.phaseU=phaseU;state.actionU=actionU;
            const auto pose=worldWeaponPose(W_AK,state);return length(pose.action.transformPoint({})-pose.gun.transformPoint({}));
        };
        check("remote empty reload racks the bolt and tactical reload leaves it closed",
            actionTravel(WP_RELOAD|WP_EMPTY,RP_CHARGE,660)>imported->boltTravel*.99f&&actionTravel(WP_RELOAD|WP_EMPTY,RP_CHARGE,800)<.0001f&&actionTravel(WP_RELOAD,RP_MAG_IN,500)<.0001f);
        check("remote fire cycles the original bolt; empty idle does not lock it open",
            actionTravel(WP_FIRE,RP_NONE,0,180)>imported->boltTravel*.99f&&actionTravel(WP_FIRE,RP_NONE,0,900)<.0001f&&actionTravel(WP_EMPTY)<.0001f);
        setup();g.weapons[W_AK].cooldown=.1f-.018f;poseTick();const float open=g.vm.slideBack;
        g.weapons[W_AK].cooldown=.1f-.09f;poseTick();const float closed=g.vm.slideBack;
        g.weapons[W_AK].cooldown=0;g.weapons[W_AK].mag=0;poseTick();
        check("first-person bolt closes before the next shot and stays closed when empty",open>imported->boltTravel*.99f&&closed<.0001f&&g.vm.slideBack<.0001f);
        setup();g.weapons[W_AK].mag=0;reloadStart(g.weapons[W_AK],W_AK);
        for(int frame=0;frame<255;frame++){reloadAdvance(g.weapons[W_AK],W_AK,1.f/120);poseTick();}
        const bool committed=g.weapons[W_AK].mag==30&&g.weapons[W_AK].rl.phase==RP_CHARGE;
        g.cancelReload();g.mouseDown[0]=g.mousePressed[0]=true;inputTick();g.mouseDown[0]=false;
        for(int frame=0;frame<12;frame++)inputTick();
        check("firing after committed-reload cancellation owns the bolt while the hand returns",committed&&g.weapons[W_AK].mag==29&&g.vm.handling.trackReturnAge>0&&g.vm.slideBack<.0001f);
        setup();g.vm.inspectT=.001f;for(int i=0;i<60;i++)poseTick();
        const bool inspecting=g.vm.handling.inspect>.5f;g.mouseDown[1]=true;for(int i=0;i<90;i++)inputTick();
        check("right mouse cleanly interrupts inspection and restores the aiming pose",inspecting&&g.vm.inspectT==0&&g.vm.handling.inspect<.001f&&g.adsT>.999f);
        setup();g.vmFire(WEAPONS[W_AK].recoil);float peak=0;
        for(int i=0;i<120;i++){poseTick();peak=std::max(peak,g.vm.kickRX);}
        check("weighted rifle recoil settles without lasting displacement",peak>.025f&&std::fabs(g.vm.kickRX)<.001f&&std::fabs(g.vm.kickZ)<.001f&&std::fabs(g.vm.kickRY)<.001f&&std::fabs(g.vm.kickRZ)<.001f);
    } else {
        logLine("[classicaktest] SKIP imported mesh, contact and sight checks: local CS1.6 assets unavailable or disabled");
        check("missing optional assets retain the complete original AK fallback",length(profile.primary.H-Vec3(.002f,-.125f,-.452f))<.0001f&&profile.geometry.slideTravel==0);
    }
    g_set=settings;g_upgLocal=upgrades;
    logLine("[classicaktest] end: %d passed, %d failed",passed,failed);return failed;
}
