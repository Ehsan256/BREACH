#include "game.h"
#include "mapdef.h"
#include "models.h"
#include "death_race_cockpit.h"
#include "death_race_rush.h"
#include "death_race_hazards.h"
#include "menu_internal.h"

void testDeathRaceAdditions(const circuit::Check&);
#include <cmath>
#include <limits>
#include <memory>

// A car turned into a barrier used to keep the new heading and stay blocked.
static void barrierTests(const std::function<void(const char*,bool)>& check){
    const auto road=deathRaceTrackAt(300);
    const Vec3 right(-road.tangent.z,0,road.tangent.x);
    const float heading=std::atan2(-road.tangent.x,-road.tangent.z),limit=5;
    auto blocked=[&](const Vec3& p,float r){return dot(p-road.pos,right)+r>limit;};
    auto inside=[&](const DeathRaceCar& c){const Vec3 f(-std::sin(c.yaw),0,-std::cos(c.yaw));
        for(float end:{-1.55f,0.f,1.55f})if(blocked(c.pos+f*end,1.18f))return true;
        return false;};
    DeathRaceConfig config;DeathRaceCar car;car.pos=road.pos+right*3.6f;car.yaw=heading;car.speed=10;car.vel=road.tangent*10;car.driverAlive=true;
    DeathRaceInput in;in.throttle=1;in.steer=1;bool solid=true;
    for(int i=0;i<100;++i){deathRaceDrive(car,in,.02f,config,blocked);solid&=!inside(car);}
    check("steering into a barrier never enters it",solid);
    const Vec3 pinned=car.pos;in.throttle=-1;in.steer=0;
    for(int i=0;i<100;++i)deathRaceDrive(car,in,.02f,config,blocked);
    check("a car turned into a barrier can reverse away",length(car.pos-pinned)>2&&!inside(car));
    car.pos=road.pos+right*3.5f;car.yaw=heading-.6f;car.speed=0;car.vel={};
    check("fixture starts overlapping the barrier",inside(car));
    for(int i=0;i<100;++i)deathRaceDrive(car,DeathRaceInput(),.02f,config,blocked);
    check("an already overlapping car is eased back toward the road",!inside(car));
}

static void threeCarTests(const std::function<void(const char*,bool)>& check){
    std::vector<DeathRaceActor> actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true}};
    DeathRaceState s;s.reset(12);
    std::array<DeathRaceInput,DeathRaceState::MAX_CARS> inputs;
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));i++)s.tick(.02f,actors,inputs);};
    advance(5.2f);
    check("three people each drive their own car, whatever their team",s.carCount==3&&s.phase==DR_RACING&&
        s.solo(0)&&s.solo(1)&&s.solo(2)&&s.teamOf(1)==0&&s.teamOf(2)==1&&s.teamOf(3)==2);
    check("three spawn lanes do not overlap",length(s.cars[0].pos-s.cars[1].pos)>2.55f&&length(s.cars[1].pos-s.cars[2].pos)>2.55f);
    DeathRaceState copy;const auto wire=deathRaceEncode(s);
    check("three-car snapshot fits two datagrams and roundtrips",wire.size()<2700&&deathRaceDecode(wire,copy)&&
        copy.carCount==3&&copy.cars[2].driver==3&&std::fabs(copy.cars[2].health-s.cars[2].health)<.01f);
    actors.push_back({4,0,1,true,true});advance(.1f);
    int rear=0;for(int t=0;t<3;++t)rear+=s.cars[t].gunner==4;
    check("a fourth arrival mid-race rides along without adding or removing cars",s.carCount==3&&rear==1&&s.roleOf(4)==DR_GUNNER);
    actors.pop_back();actors[2].connected=false;advance(15.2f);
    check("one solo leaver does not end the race",s.phase==DR_RACING);
    actors[1].connected=false;advance(15.2f);
    check("the last solo car present wins",s.phase==DR_FINISHED&&s.winner==0);
    actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true}};
    s.reset(13);s.phase=DR_COUNTDOWN;s.countdown=3;advance(3.2f);s.cars[2].passed=5;s.recover(2,false);s.time=s.config.seconds-.01f;advance(.02f);
    check("the third car can win on the clock",s.phase==DR_FINISHED&&s.winner==2&&deathRaceDecode(deathRaceEncode(s),copy)&&copy.winner==2);
    s.reset(14);actors.push_back({4,1,1,true,true});advance(.02f);actors.pop_back();advance(.02f);actors.push_back({4,1,1,true,true});advance(.02f);
    check("the layout follows the head count until the green light",s.carCount==2&&s.cars[0].driver==1&&s.cars[0].gunner==2&&s.cars[1].driver==3&&s.cars[1].gunner==4&&!s.cars[2].driver);
}

static void arcadeTests(const std::function<void(const char*,bool)>& check){
    const std::vector<DeathRaceActor> actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};
    DeathRaceState s;
    auto& blue=s.cars[0];auto& red=s.cars[1];
    std::array<DeathRaceInput,DeathRaceState::MAX_CARS> inputs;
    const float lap=deathRaceTrackLength(),leg=lap/DEATH_RACE_GATES;
    auto start=[&](int epoch=60){
        // Fixtures start past the fair-start spawn protection (8s) so pulse
        // targeting etc. behave as mid-race; the lock itself is tested below.
        inputs={};s.reset(epoch);s.roster(actors);s.phase=DR_RACING;
        s.cars[0].protect=s.cars[1].protect=0;
    };
    auto place=[&](DeathRaceCar& c,float distance,float lateral=0,float speed=30){
        const auto road=deathRaceTrackAt(distance);
        c.pos=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*lateral;
        c.speed=speed;c.vel=road.tangent*speed;c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);
        c.passed=int(distance/leg);
    };
    auto step=[&](int frames){for(int i=0;i<frames;++i)s.tick(.02f,actors,inputs);};
    start();s.phase=DR_COUNTDOWN;s.countdown=1;
    inputs[1].throttle=1;step(30);inputs[0].throttle=1;step(25);
    check("only a late throttle press earns a launch and accelerates faster",blue.arcade.cue==DR_LAUNCH&&red.arcade.burst==0&&blue.speed>red.speed);
    step(80);check("launch boost expires",blue.arcade.burst==0);
    start();place(blue,600,-2);place(red,630,2);
    inputs[0].throttle=inputs[1].throttle=1;step(150);
    const float gap=deathRaceProgress(red)-deathRaceProgress(blue);
    logLine("[death-race-pursuit] equal throttle 30m gap after 3s %.2fm, speeds %.2f %.2f",gap,blue.speed,red.speed);
    check("trailing car closes a real 30m gap and gains extra charge without slowing the leader",
        gap<25&&gap>0&&blue.nitro>red.nitro&&blue.speed>red.speed&&red.speed>=29.99f&&red.arcade.pursuit==0);
    inputs[0].nitro=true;step(145);
    logLine("[death-race-pursuit] after 2.9s of nitro, new lead %.2fm, bonuses %.3f %.3f",
        deathRaceProgress(blue)-deathRaceProgress(red),blue.arcade.pursuit,red.arcade.pursuit);
    check("a clean nitro pass removes the former chaser bonus",deathRaceProgress(blue)>deathRaceProgress(red)&&blue.arcade.pursuit==0&&red.arcade.pursuit>0);
    // Neither crew has a bottle or any starting Nitro. Both hold full throttle.
    // Pull out of the wake as soon as it has charged the burst.
    start();place(blue,555);place(red,570);blue.nitro=red.nitro=0;
    inputs[0].throttle=inputs[1].throttle=1;
    float closest=100;
    for(int i=0;i<210;++i){
        const auto road=deathRaceTrackAt(deathRaceProject(blue.pos).distance+14);
        const auto target=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*(blue.arcade.serial?-3.6f:0);
        const auto direction=target-blue.pos;
        const float angle=std::atan2(-direction.x,-direction.z)-blue.yaw;
        inputs[0].steer=clampf(-std::remainder(angle,2*PI)*3,-1,1);
        step(1);
        closest=std::min(closest,length(red.pos-blue.pos));
    }
    logLine("[death-race-pursuit] empty tanks, 15m behind to %.2fm ahead, minimum separation %.2fm",
        deathRaceProgress(blue)-deathRaceProgress(red),closest);
    check("a draft pass from an empty tank beats a full-throttle leader without contact",
        deathRaceProgress(blue)>deathRaceProgress(red)&&closest>2.55f&&!blue.impactEvent&&!red.impactEvent&&red.speed>=29.99f);
    start();place(blue,530,2.5f);place(red,670,2.5f); // off the boost-pad lane
    inputs[0].throttle=inputs[1].throttle=1;step(100);
    check("a large lead caps pursuit at the tuned bonus",blue.arcade.pursuit==1&&blue.speed>36&&blue.speed<=30*(1+s.config.pursuitSpeed)+.01f);
    start();place(blue,lap-9);place(red,lap+8);
    inputs[0].throttle=inputs[1].throttle=1;step(1);
    check("pursuit follows validated progress across the lap seam",blue.arcade.pursuit>0&&red.arcade.pursuit==0);
    inputs[0].throttle=-1;step(1);check("reverse cannot earn pursuit",blue.arcade.pursuit==0);
    start();place(blue,600);place(red,623);inputs[0].throttle=inputs[1].throttle=1;
    step(25);check("following in the wake fills the slipstream meter",blue.arcade.draft>.45f&&red.arcade.draft==0);
    step(23);check("slipstream pays a short burst with a lockout",blue.arcade.cue==DR_SLINGSHOT&&blue.arcade.burst>1&&blue.arcade.draftLock>4&&blue.arcade.draft==0);
    start();place(blue,600,-3);place(red,623,3);inputs[0].throttle=inputs[1].throttle=1;step(48);
    check("adjacent lanes cannot farm slipstream",blue.arcade.draft==0&&blue.arcade.burst==0);
    start();place(blue,300,0,25);inputs[0].throttle=1;inputs[0].brake=true;inputs[0].steer=.35f;step(50);
    inputs[0].brake=false;step(1);
    check("actual controlled drift release awards one burst",blue.arcade.cue==DR_DRIFT_EXIT&&blue.arcade.burst>1&&blue.driftTime==0);
    inputs[0].brake=true;step(1);inputs[0].brake=false;step(1);
    check("tapping the brake cannot farm drift boosts",blue.arcade.serial==1);
    start();place(blue,2*leg-1,-2.8f);place(red,2*leg-1,2.8f);red.health=850;red.tires[1]=0;
    inputs[0].throttle=inputs[1].throttle=1;step(4);
    check("crossing opposite sides of a split gate awards speed or service",blue.arcade.cue==DR_FAST_LANE&&red.arcade.cue==DR_SERVICE&&red.health>850&&red.tires[1]==s.config.tireHealth);
    step(3);check("split awards cannot repeat after the checkpoint",red.arcade.serial==1&&blue.arcade.serial==1);
    for(int i=0;i<2;++i){
        start();const auto hoop=deathRaceHoop(i);
        place(blue,hoop.distance-40);inputs[0].throttle=1;blue.nitro=0;step(73);
        check(i?"second ramp awards a midair ring":"first ramp awards a midair ring",
            blue.arcade.cue==DR_RING&&blue.arcade.ringMask==(1<<i)&&blue.nitro>=15);
        blue.pos=hoop.pos+hoop.tangent;blue.grounded=false;
        s.arcadeCross(0,hoop.pos-hoop.tangent,-1);
        check("repeat ring sweep earns nothing on the same lap",blue.arcade.serial==1);
        start();place(blue,hoop.distance-40,3);inputs[0].throttle=1;step(73);
        check("a jump outside the ring earns no ring burst",blue.arcade.ringMask==0);
    }
    start();place(blue,600,0,0);place(red,630,0,0);
    check("rear gunner can pulse but the driver shares its cooldown",s.use(2,DR_PULSE)&&!s.use(1,DR_PULSE)&&red.arcade.warning>1);
    step(20);check("either defender can time a guard with no stacking",s.use(3,DR_GUARD)&&!s.use(4,DR_GUARD));
    step(48);check("a blocked pulse gives a counter boost",red.arcade.jam==0&&red.arcade.cue==DR_COUNTER&&red.arcade.burst>1);
    step(840);check("both crew abilities recharge on race time",blue.arcade.pulseCooldown==0&&red.arcade.guardCooldown==0);
    start();place(blue,600,0,0);place(red,630,0,0);s.use(1,DR_PULSE);step(67);
    inputs[1].throttle=1;inputs[1].nitro=true;step(10);
    check("unblocked pulse briefly jams nitro but leaves driving intact",red.arcade.jam>2&&!red.boosting&&red.speed>1);
    step(125);check("nitro works again after jam",red.arcade.jam==0&&red.boosting);
    start();place(blue,600,0,0);place(red,650,0,0);
    check("out of range actions and unknown actors spend nothing",!s.use(1,DR_PULSE)&&!s.use(99,DR_GUARD)&&!s.use(2,73)&&blue.arcade.pulseCooldown==0);
    place(red,640);s.use(1,DR_PULSE);inputs[1].throttle=1;step(68);
    check("the defending car can outrun a pulse",red.arcade.cue==DR_ESCAPED&&red.arcade.jam==0);
    start();s.time=16;blue.nitro=0;inputs[0].throttle=1;inputs[0].nitro=true;step(3);
    check("nitro frenzy permits an empty tank",blue.boosting&&blue.nitro==0);
    s.time=26;step(1);check("frenzy ends on race time",!blue.boosting&&blue.arcade.trackEvent==DR_NORMAL);
    start();blue.pos=deathRacePickups()[0].pos+Vec3(6,0,0);blue.nitro=0;
    check("ordinary pickup is out of range",!s.collect(0,0));s.time=42;step(1);
    check("magnet collects across lanes once",blue.pickupEvent==1&&blue.arcade.trackEvent==DR_MAGNET&&!s.collect(0,0));
    start();s.time=68;place(blue,leg-1);inputs[0].throttle=1;step(5);
    check("moon gates pop moving cars into the air",blue.arcade.trackEvent==DR_MOON&&!blue.grounded&&blue.vel.y>4);
    step(40);check("moon jump returns to the road",blue.grounded&&blue.landingEvent==1);
    start();s.time=17;place(blue,630);place(red,600);inputs[1].throttle=1;s.use(2,DR_PULSE);step(3);
    DeathRaceState copy;
    check("snapshot preserves warning, cooldown, chase and race event",deathRaceDecode(deathRaceEncode(s),copy)&&copy.cars[1].arcade.warning>1&&
        copy.cars[0].arcade.pulseCooldown>17&&copy.cars[1].arcade.pursuit>0&&copy.cars[1].arcade.trackEvent==DR_FRENZY);
    blue.arcade.draft=2;check("reject malformed draft meter",!deathRaceDecode(deathRaceEncode(s),copy));
    blue.arcade.draft=0;blue.roll=PI;check("reject inverted seat snapshots",!deathRaceDecode(deathRaceEncode(s),copy));
    s.reset(65);check("rematch clears all crew effects",blue.arcade.pulseCooldown==0&&red.arcade.warning==0&&red.arcade.pursuit==0);
}

static void overhaulTests(const std::function<void(const char*,bool)>& check){
    const std::vector<DeathRaceActor> actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};
    DeathRaceState s;std::array<DeathRaceInput,DeathRaceState::MAX_CARS> inputs;
    const float leg=deathRaceTrackLength()/DEATH_RACE_GATES;
    auto& blue=s.cars[0];auto& red=s.cars[1];
    auto place=[&](DeathRaceCar& c,float distance,float speed=0,float lane=0){
        const auto road=deathRaceTrackAt(distance);
        c.pos=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*lane;
        c.speed=speed;c.vel=road.tangent*speed;c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);
        c.passed=int(distance/leg);
    };
    auto live=[&](int epoch=70){
        inputs={};s.reset(epoch);s.roster(actors);s.phase=DR_RACING;
        s.time=DEATH_RACE_WEAPONS_GRACE;blue.passed=red.passed=DEATH_RACE_WEAPONS_GATE;
        blue.protect=red.protect=0;place(blue,300);place(red,310);blue.passed=red.passed=2;
    };
    auto step=[&](int frames,const std::vector<DeathRaceActor>& who){for(int i=0;i<frames;++i)s.tick(.02f,who,inputs);};
    // Fair start: locked at green, both conditions required, per car.
    inputs={};s.reset(70);s.roster(actors);s.phase=DR_RACING;
    check("spawn protection matches the eight-second weapons lock",blue.protect==DEATH_RACE_WEAPONS_GRACE&&
        red.protect==DEATH_RACE_WEAPONS_GRACE&&!s.weaponsLive(0)&&s.weaponsLiveIn(0)==DEATH_RACE_WEAPONS_GRACE);
    check("locked weapons cannot damage a car or spend a launcher",!s.damage(1,500,1,DR_BODY,DR_DMG_BLAST)&&
        red.health==s.config.health&&!s.consumeLauncher(1)&&s.launcherAmmo(0)==DEATH_RACE_LAUNCHERS_PER_LAP);
    blue.passed=red.passed=DEATH_RACE_WEAPONS_GATE;blue.protect=red.protect=0;s.time=DEATH_RACE_WEAPONS_GRACE-.01f;
    check("passing gate two early does not unlock weapons before eight seconds",!s.weaponsLive(0)&&s.weaponsLiveIn(0)>0);
    s.time=DEATH_RACE_WEAPONS_GRACE;blue.passed=DEATH_RACE_WEAPONS_GATE-1;
    check("eight seconds alone does not unlock weapons before gate two",!s.weaponsLive(0)&&s.weaponsLiveIn(0)==0&&s.weaponsLive(1));
    check("a live car still cannot hurt a car whose weapons are locked",
        !s.damage(0,100,3,DR_BODY,DR_DMG_BULLET)&&blue.health==s.config.health);
    blue.passed=DEATH_RACE_WEAPONS_GATE;
    check("weapons go live at eight seconds past gate two",s.weaponsLive(0)&&s.weaponsLiveIn(0)==0);
    // Weapon damage scaling, with the cars close so gap scaling stays neutral.
    live();
    check("bullet hull damage is scaled by 0.55",s.damage(1,100,1,DR_BODY,DR_DMG_BULLET)&&
        std::fabs(red.health-(s.config.health-55))<.01f);
    check("bullet zone damage is scaled by 0.55",s.damage(1,100,1,DR_FRONT,DR_DMG_BULLET)&&
        std::fabs(red.zones[DR_FRONT]-(s.config.zoneHealth-55))<.01f);
    live();
    check("one blast cannot deal more than 320 hull damage",s.damage(1,1008,1,DR_BODY,DR_DMG_BLAST)&&
        std::fabs(red.health-(s.config.health-DEATH_RACE_BLAST_HULL_CAP))<.01f);
    live();
    check("blast tire damage caps at 45 with no hull spill",s.damage(1,1000,1,DR_TIRE_FL,DR_DMG_BLAST)&&
        std::fabs(red.tires[0]-(s.config.tireHealth-DEATH_RACE_BLAST_TIRE_CAP))<.01f&&red.health==s.config.health);
    check("seated crew take half blast damage",deathRaceCrewBlastDamage(100)==50);
    live();place(blue,300);place(red,500);blue.passed=2;red.passed=4;
    const float chaserHit=100*DEATH_RACE_BULLET_HULL*1.15f,leaderHit=100*DEATH_RACE_BULLET_HULL*.85f;
    check("a trailing shooter hits harder and the leader shooting back hits softer",
        s.damage(1,100,1,DR_BODY,DR_DMG_BULLET)&&std::fabs(red.health-(s.config.health-chaserHit))<.01f&&
        s.damage(0,100,3,DR_BODY,DR_DMG_BULLET)&&std::fabs(blue.health-(s.config.health-leaderHit))<.01f);
    live();
    check("hot potato blast is capped at 18% of hull",s.damage(0,9999,0,DR_BODY,DR_DMG_POTATO)&&
        std::fabs(blue.health-s.config.health*.82f)<.01f);
    blue.health=s.config.health;
    // Launcher budget: two per lap shared by both seats, refilled on the lap.
    live();
    check("launcher budget is two rockets shared by both seats",s.consumeLauncher(1)&&s.consumeLauncher(2)&&
        !s.consumeLauncher(1)&&s.launcherAmmo(0)==0&&s.launcherAmmo(1)==DEATH_RACE_LAUNCHERS_PER_LAP);
    place(blue,deathRaceTrackLength()-5,25,-2.6f);blue.passed=DEATH_RACE_GATES-1;place(red,300);
    step(15,actors);
    check("crossing into a new lap refills the launcher budget",blue.passed==DEATH_RACE_GATES&&
        s.launcherAmmo(0)==DEATH_RACE_LAUNCHERS_PER_LAP);
    // Gate forgiveness: crossing the following gate credits a missed one, and
    // a branch checkpoint credits its gate from the branch road.
    live();place(blue,6*leg-1,20);blue.passed=4;inputs[0].throttle=1;step(3,actors);
    check("crossing the following gate auto-credits a missed gate",blue.passed==6);
    live();const auto ridgeGate=circuit::branch(circuit::pass,9*leg-1);
    blue.pos=ridgeGate.pos;blue.rush.route=circuit::pass;blue.speed=25;blue.vel=ridgeGate.tangent*25;
    blue.yaw=std::atan2(-ridgeGate.tangent.x,-ridgeGate.tangent.z);blue.passed=8;inputs[0].throttle=1;step(3,actors);
    check("a branch checkpoint credits its gate from the branch road",blue.passed==9);
    // Dead driver: coast with no gate credit, gunner may swap after one second.
    live();place(blue,5*leg-3,20);blue.passed=4;
    auto crew=actors;crew[0].alive=false;step(10,crew);
    check("driverless car coasts across a gate plane without credit",blue.passed==4&&blue.speed>0&&blue.speed<20&&!s.swap(2));
    step(45,crew);
    check("gunner can swap into the driver seat after one second",s.swap(2)&&blue.driver==2&&blue.gunner==1&&blue.driverAlive);
    // Seated eye heights and the local camera modes.
    check("driver and gunner eye heights are the seated constants",
        DEATH_RACE_DRIVER_EYE_Y==2.00f&&DEATH_RACE_GUNNER_EYE_Y==2.65f&&
        deathRaceEyeLocal(DR_DRIVER).y==2.00f&&deathRaceEyeLocal(DR_GUNNER).y==2.65f&&
        std::fabs(deathRaceEyeOffset(DR_DRIVER)-1.45f)<.001f&&std::fabs(deathRaceEyeOffset(DR_GUNNER)-1.35f)<.001f);
    check("driver eye clears the dash and stays under the roof",
        DEATH_RACE_DRIVER_EYE_Y>1.67f&&DEATH_RACE_DRIVER_EYE_Y<2.225f);
    check("gunner eye sees over the roof inside the head hitbox",
        DEATH_RACE_GUNNER_EYE_Y>2.36f&&DEATH_RACE_GUNNER_EYE_Y>2.40f&&DEATH_RACE_GUNNER_EYE_Y<2.85f);
    DeathRaceCar parked;parked.pos={10,0,20};
    check("world eye follows the seat anchor",length(deathRaceEye(parked,DR_DRIVER)-Vec3(9.55f,2.00f,19.65f))<.001f&&
        length(deathRaceEye(parked,DR_GUNNER)-Vec3(10,2.65f,21.45f))<.001f);
    deathRaceViewReset();
    const Vec3 fpEye=deathRaceEye(parked,DR_DRIVER);
    const auto fp=deathRaceViewCamera(parked,DR_DRIVER,0,0,fpEye,{0,0,-1});
    check("first person is the default camera",length(fp.pos-fpEye)<.001f&&fp.forward.z<-0.99f&&deathRaceViewInCabin());
    deathRaceViewUpdate(false,true,0);
    const auto back=deathRaceViewCamera(parked,DR_DRIVER,0,0,fpEye,{0,0,-1});
    check("held look-back flips the view from the same eye",length(back.pos-fpEye)<.001f&&back.forward.z>0.99f);
    deathRaceViewUpdate(true,false,2);
    const auto chase=deathRaceViewCamera(parked,DR_DRIVER,0,0,fpEye,{0,0,-1});
    check("V toggles a chase camera behind and above the car",deathRaceViewState().chase&&!deathRaceViewInCabin()&&
        chase.pos.z>fpEye.z+5&&chase.pos.y>fpEye.y+1&&chase.forward.z<0);
    // Chase collision: a wall 3 m behind the eye pulls the camera in front
    // of it (fast), and clearing the wall eases it back out (slow).
    auto wall=[](const Vec3&,const Vec3&,float,float& hit){hit=3;return true;};
    DeathRaceCamera pulled=chase;
    for(int i=0;i<30;i++)pulled=deathRaceViewCamera(parked,DR_DRIVER,0,0,fpEye,{0,0,-1},wall);
    check("chase camera pulls in front of a wall behind the car",
        length(pulled.pos-fpEye)>2.4f&&length(pulled.pos-fpEye)<2.85f&&pulled.forward.z<0);
    auto clear=[](const Vec3&,const Vec3&,float,float&){return false;};
    const auto easing=deathRaceViewCamera(parked,DR_DRIVER,0,0,fpEye,{0,0,-1},clear);
    check("chase camera eases back out slowly instead of popping",
        length(easing.pos-fpEye)>length(pulled.pos-fpEye)&&length(easing.pos-fpEye)<4.5f);
    for(int i=0;i<200;i++)deathRaceViewCamera(parked,DR_DRIVER,0,0,fpEye,{0,0,-1},clear);
    check("chase camera returns to full distance with a clear view",
        std::fabs(deathRaceViewState().chaseDist-7.42f)<.05f);
    // Look-back chase collides on the flipped side too, and a point-blank
    // wall still leaves the minimum 1.2 m.
    deathRaceViewUpdate(false,true,0);
    auto pointBlank=[](const Vec3&,const Vec3& dir,float,float& hit){hit=dir.z<0?.5f:99;return dir.z<0;};
    DeathRaceCamera backChase=chase;
    for(int i=0;i<30;i++)backChase=deathRaceViewCamera(parked,DR_DRIVER,0,0,fpEye,{0,0,-1},pointBlank);
    check("look-back chase camera respects walls with a 1.2 m floor",
        backChase.pos.z<fpEye.z&&length(backChase.pos-fpEye)>=1.19f&&length(backChase.pos-fpEye)<1.35f);
    deathRaceViewReset();
}

int runDeathRaceTests(){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[death-race] %s %s",ok?"PASS":"FAIL",label);};
    arcadeTests(check);
    overhaulTests(check);
    circuit::testRush(check);
    barrierTests(check);
    threeCarTests(check);
    testDeathRaceAdditions(check);
    std::vector<DeathRaceActor> actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};
    DeathRaceState s;s.reset(10);s.roster(actors);std::array<DeathRaceInput,DeathRaceState::MAX_CARS> inputs;
    check("four players receive unique front/rear seats",s.cars[0].driver==1&&s.cars[0].gunner==2&&s.cars[1].driver==3&&s.cars[1].gunner==4);
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));i++)s.tick(.02f,actors,inputs);};
    advance(5.1f);check("countdown enters racing once both teams exist",s.phase==DR_RACING);
    inputs[0].throttle=1;advance(1);check("driver acceleration actually moves the car",s.cars[0].speed>5&&length(s.cars[0].vel)>4);
    const float speed=s.cars[0].speed;check("F atomically exchanges both roles without stopping",s.swap(2)&&s.roleOf(2)==DR_DRIVER&&s.roleOf(1)==DR_GUNNER&&s.cars[0].speed==speed&&!s.swap(1));
    advance(.5f);actors[1].alive=false;const Vec3 stopped=s.cars[0].pos;const float coastSpeed=s.cars[0].speed;advance(.3f);
    check("dead driver coasts to a stop and the gunner cannot swap in the first second",
        s.cars[0].speed>0&&s.cars[0].speed<coastSpeed&&length(s.cars[0].pos-stopped)>.1f&&!s.swap(1)&&s.cars[0].driver==2);
    actors[1].alive=true;actors[1].life++;advance(.4f);check("same driver's respawn restores control",s.cars[0].driver==2&&s.cars[0].speed>0);
    actors[0].alive=false;advance(.2f);check("gunner death leaves the driver in control",s.cars[0].speed>0&&s.cars[0].gunner==1);
    actors[0].connected=false;s.roster(actors);check("three players make one car solo",s.solo(0)&&!s.solo(1));
    actors[1].connected=false;s.roster(actors);check("empty car has no stale owner",s.cars[0].driver==0&&s.cars[0].gunner==0);
    s.reset(11);actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};s.roster(actors);s.phase=DR_RACING;
    s.time=DEATH_RACE_WEAPONS_GRACE;s.cars[0].passed=s.cars[1].passed=DEATH_RACE_WEAPONS_GATE;s.cars[0].protect=s.cars[1].protect=0;
    check("damage lowers vehicle health and rejects invalid values",s.damage(0,100,3)&&s.cars[0].health==1300&&!s.damage(0,std::numeric_limits<float>::quiet_NaN(),3));
    check("vehicle destruction occurs once and starts the five-second respawn",s.damage(0,1500,3)&&s.cars[0].destructions==1&&s.cars[0].respawn==5&&s.config.respawn==5&&!s.damage(0,10,3));
    inputs={};advance(5.1f);check("wreck respawns with armor and short protection",s.cars[0].health==s.config.health&&s.cars[0].respawn==0&&s.cars[0].protect>0&&!s.damage(0,10,3));
    auto wire=deathRaceEncode(s);DeathRaceState decoded;
    check("bounded snapshot roundtrip carries cars, roles, health and gates",wire.size()<1400&&deathRaceDecode(wire,decoded)&&decoded.cars[0].driver==1&&decoded.cars[0].destructions==1&&decoded.phase==s.phase);
    auto duplicate=s;duplicate.cars[1].driver=1;check("duplicate occupants and trailing data are rejected",!deathRaceDecode(deathRaceEncode(duplicate),decoded)&&!deathRaceDecode(wire+" garbage",decoded));
    DeathRaceConfig config;std::string error;check("bounded tuning rejects unknown and malformed settings",deathRaceParseConfig("{\"laps\":3,\"topSpeed\":900}",config,&error)&&config.laps==3&&config.topSpeed==40&&!deathRaceParseConfig("{\"typo\":5}",config)&&!deathRaceParseConfig("{\"laps\":\"oops\"}",config));
    s.reset(20);s.phase=DR_RACING;s.roster(actors);inputs={};
    auto crossGate=[&](int team,int index){auto point=deathRaceTrackAt(index*deathRaceTrackLength()/DEATH_RACE_GATES);auto& c=s.cars[team];c.pos=point.pos-point.tangent*.25f+Vec3(-point.tangent.z,0,point.tangent.x)*(team?2.6f:-2.6f);c.yaw=std::atan2(-point.tangent.x,-point.tangent.z);c.speed=15;c.vel=point.tangent*15;s.tick(.05f,actors,inputs);};
    crossGate(0,8);check("skipping directly to a distant gate cannot award progress",s.cars[0].passed==0);
    for(int gate=1;gate<=s.config.laps*DEATH_RACE_GATES;gate++)crossGate(0,gate%DEATH_RACE_GATES);
    check("all ordered checkpoints and both laps produce a finish",s.phase==DR_FINISHED&&s.winner==0&&s.cars[0].passed==40);
    s.reset(21);s.phase=DR_RACING;s.roster(actors);s.cars[1].passed=3;s.recover(1,false);s.time=s.config.seconds-.01f;s.tick(.02f,actors,inputs);
    check("deadline awards greatest validated race progress",s.phase==DR_FINISHED&&s.winner==1);
    s.reset(22);s.phase=DR_RACING;s.roster(actors);actors[0].connected=actors[1].connected=false;advance(15.1f);check("team disconnect produces a graceful forfeit",s.phase==DR_FINISHED&&s.winner==1);
    auto carAt=[&](float d){DeathRaceCar c;const auto road=deathRaceTrackAt(d);c.pos=road.pos;c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);c.speed=15;c.vel=road.tangent*15;c.driverAlive=true;return c;}; // drive charge needs a living driver
    DeathRaceConfig cfg;auto normal=carAt(300),boost=normal;DeathRaceInput pedal;pedal.throttle=1;
    for(int i=0;i<100;++i){deathRaceDrive(normal,pedal,.02f,cfg);pedal.nitro=true;deathRaceDrive(boost,pedal,.02f,cfg);pedal.nitro=false;}
    check("nitro gives real acceleration while spending bounded charge",boost.speed>normal.speed+4&&boost.nitro<15&&boost.nitro>=0&&boost.speed<=48);
    pedal.nitro=true;for(int i=0;i<160;++i)deathRaceDrive(boost,pedal,.02f,cfg);
    check("holding nitro cannot sustain an unlimited boost",!boost.boosting&&boost.nitro<15&&boost.speed<cfg.topSpeed+1);
    auto idle=carAt(300);idle.speed=0;idle.vel={};idle.nitro=0;DeathRaceInput spin;spin.brake=true;spin.steer=1;
    for(int i=0;i<200;++i)deathRaceDrive(idle,spin,.02f,cfg);
    check("stationary steering and handbrake cannot farm charge",idle.nitro==0&&!idle.drifting);
    auto drift=carAt(300);drift.speed=25;drift.vel=deathRaceTrackAt(300).tangent*25;drift.nitro=10;DeathRaceInput slide;slide.throttle=1;slide.steer=.35f;slide.brake=true;
    for(int i=0;i<50;++i)deathRaceDrive(drift,slide,.02f,cfg);
    check("controlled drift slides the rear and charges faster than cruising",drift.drifting&&std::fabs(drift.slip)>.08f&&drift.nitro>10+cfg.driveCharge*2);
    s.cars[0]=drift;s.cars[0].driver=1;s.cars[0].gunner=0;s.cars[1].driver=3;s.cars[1].gunner=4;
    check("snapshot carries nitro and effective host tuning",deathRaceDecode(deathRaceEncode(s),decoded)&&std::fabs(decoded.cars[0].nitro-drift.nitro)<.01f&&decoded.config.driftCharge==cfg.driftCharge);
    s.reset(30);s.phase=DR_RACING;actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};s.roster(actors);
    s.time=DEATH_RACE_WEAPONS_GRACE;s.cars[0].passed=s.cars[1].passed=DEATH_RACE_WEAPONS_GATE;s.cars[0].protect=s.cars[1].protect=0;
    // Bullet-to-tire scale is the tuned 0.5 total (not 0.5 x 0.55): six
    // 40-damage rifle hits deal 20 each to the 120-health tire.
    const float reward=s.cars[1].nitro;for(int i=0;i<6;++i)s.damage(0,40,3,DR_TIRE_FL,DR_DMG_BULLET);
    check("rifle-sized hits progressively puncture only the targeted tire",s.cars[0].tires[0]==0&&s.cars[0].tires[1]==cfg.tireHealth&&s.cars[0].health>cfg.health-40&&s.cars[1].nitro==reward+cfg.tireReward);
    s.damage(0,40,3,DR_TIRE_FL,DR_DMG_BULLET);check("already punctured tire cannot farm nitro rewards",s.cars[1].nitro==reward+cfg.tireReward);
    normal=carAt(300);auto damaged=normal;damaged.tires[0]=damaged.tires[2]=0;pedal.nitro=false;
    for(int i=0;i<80;++i){deathRaceDrive(normal,pedal,.02f,cfg);deathRaceDrive(damaged,pedal,.02f,cfg);}
    check("punctured tires reduce speed and pull toward the damaged side",damaged.speed<normal.speed-1&&std::fabs(damaged.yaw-normal.yaw)>.04f);
    s.damage(0,100,3,DR_REAR);check("body zones record damage independently of tire health",s.cars[0].zones[DR_REAR]<cfg.zoneHealth&&s.cars[0].zones[DR_FRONT]==cfg.zoneHealth);
    s.cars[0]=carAt(300);s.cars[0].driver=1;s.cars[0].gunner=2;s.cars[0].speed=32;s.cars[0].vel=deathRaceTrackAt(300).tangent*32;s.cars[0].passed=2;inputs={};
    s.tick(.02f,actors,inputs,[](const Vec3&,float){return true;});
    const float crashed=s.cars[0].health;const int impacts=s.cars[0].impactEvent;
    check("hard obstacle collision damages a zone and leaves the car drivable",crashed<cfg.health&&s.cars[0].zones[DR_FRONT]<cfg.zoneHealth&&s.cars[0].roll<.15f&&impacts==1);
    bool upright=true;
    for(int i=0;i<60;++i){
        s.tick(.02f,actors,inputs,[](const Vec3&,float){return true;});
        const auto& c=s.cars[0];
        for(float aim:{c.yaw,c.yaw+PI,c.yaw-.5f*PI}){
            const auto up=deathRaceSeatRotation(c.yaw,c.pitch,c.roll,aim).transformDir({0,1,0});
            upright&=up.y>.85f&&length(up-deathRaceTransform(c).transformDir({0,1,0}))<.001f;
        }
    }
    check("free aim keeps both seats on the chassis up axis through a hard crash",upright);
    wire=deathRaceEncode(s);check("upright crash state and component health fit one UDP snapshot",wire.size()<1400&&deathRaceDecode(wire,decoded)&&std::fabs(decoded.cars[0].roll)<.5f&&decoded.cars[0].zones[DR_FRONT]<cfg.zoneHealth);
    advance(2);check("crash keeps health and gates without duplicate crash damage",s.cars[0].health==crashed&&s.cars[0].passed==2&&s.cars[0].impactEvent==impacts);
    s.cars[0]=carAt(300);s.cars[0].driver=1;s.cars[0].gunner=2;s.cars[0].speed=3;s.cars[0].vel=deathRaceTrackAt(300).tangent*3;s.tick(.02f,actors,inputs,[](const Vec3&,float){return true;});
    check("parking-speed obstacle contact is not a damaging crash",s.cars[0].health==cfg.health);
    s.cars[0].tires.fill(0);s.cars[0].zones.fill(0);s.recover(0,true);
    check("wreck recovery repairs all tires and armor zones",s.cars[0].tires[3]==cfg.tireHealth&&s.cars[0].zones[0]==cfg.zoneHealth);
    s.reset(31);s.phase=DR_RACING;s.roster(actors);s.cars[0].protect=s.cars[1].protect=0;
    s.cars[0].passed=s.cars[1].passed=DEATH_RACE_WEAPONS_GATE;s.potato.next=9999; // isolate pickup clocks from Hot Potato
    const auto& loot=deathRacePickups();
    s.cars[0].pos=s.cars[1].pos=loot[0].pos;s.cars[0].nitro=s.cars[1].nitro=0;
    check("each car can collect the same nitro independently",s.collect(0,0)&&s.collect(1,0)&&s.cars[0].nitro==cfg.pickupNitro&&s.cars[1].nitro==cfg.pickupNitro&&s.cars[0].pickupTimers[0]==cfg.pickupSeconds);
    s.cars[0].nitro=0;
    check("spending nitro cannot bypass the same team's pickup cooldown",!s.collect(0,0));
    s.cars[0].pos=loot[1].pos;s.cars[0].health=600;s.cars[0].tires[2]=0;s.cars[0].zones[0]=100;
    check("repair pickup restores bounded hull health and the worst tire",s.collect(0,1)&&s.cars[0].health==600+cfg.repairHealth&&s.cars[0].tires[2]==cfg.tireHealth&&s.cars[0].zones[0]>100);
    s.cars[0].pos=loot[2].pos;const bool shield=s.collect(0,2);const float hp=s.cars[0].health;s.time=DEATH_RACE_WEAPONS_GRACE;s.damage(0,100,3);
    check("temporary shield reduces incoming vehicle damage without invulnerability",shield&&std::fabs(hp-s.cars[0].health-100*(1-cfg.shieldReduction))<.01f&&s.cars[0].shield==cfg.shieldSeconds);
    s.cars[0].pos=deathRaceTrackAt(300).pos;s.cars[1].pos=deathRaceTrackAt(200).pos;inputs={};advance(cfg.shieldSeconds+.1f);const float unshielded=s.cars[0].health;s.damage(0,100,3);
    check("shield expires and normal damage resumes",s.cars[0].shield==0&&s.cars[0].health==unshielded-100);
    advance(cfg.pickupSeconds);s.cars[0].pos=loot[0].pos;s.cars[0].nitro=0;
    check("team pickup reappears after its configured cooldown",s.cars[0].pickupTimers[0]==0&&s.collect(0,0));
    check("pickup visibility and collection events survive snapshot roundtrip",deathRaceDecode(deathRaceEncode(s),decoded)&&decoded.cars[0].pickupTimers[0]>0&&decoded.cars[0].pickupEvent==s.cars[0].pickupEvent&&decoded.cars[0].lastPickup==DR_NITRO);
    auto ice=deathRaceTrackAt(deathRaceTrackLength()*.25f),snow=deathRaceTrackAt(deathRaceTrackLength()*.37f);
    check("ice and snow hazards match their authored track positions",deathRaceSurface(ice.pos)==1&&deathRaceSurface(snow.pos+Vec3(-snow.tangent.z,0,snow.tangent.x)*4.6f)==2&&deathRaceSurface(snow.pos)==0);
    auto falling=carAt(300);falling.pos.y+=5;falling.vel.y=-7;falling.grounded=false;falling.nitro=0;DeathRaceConfig jumpConfig=cfg;jumpConfig.driveCharge=0;
    for(int i=0;i<45;++i)deathRaceDrive(falling,pedal,.02f,jumpConfig);
    const float jumpCharge=falling.nitro;const int landings=falling.landingEvent;
    check("traveling jump lands with a bounded nitro reward",falling.grounded&&landings==1&&jumpCharge>0&&jumpCharge<=cfg.jumpReward*1.5f);
    falling.pos.y+=5;falling.vel.y=-7;falling.grounded=false;for(int i=0;i<45;++i)deathRaceDrive(falling,pedal,.02f,jumpConfig);
    check("repeating a jump at the same checkpoint cannot farm nitro",falling.landingEvent==landings+1&&falling.nitro==jumpCharge);
    s.reset(32);check("new round clears team pickup cooldowns",s.cars[0].pickupTimers[0]==0&&s.cars[0].pickupTimers[1]==0&&s.cars[0].pickupEvent==0);
    DeathRaceState stress;stress.reset(2147483647);stress.sequence=999999;stress.event=999999;stress.config.health=20000;
    for(const auto& setting:deathRaceTuning())stress.config.*setting.value=setting.maximum;
    for(int i=0;i<2;++i){auto& c=stress.cars[i];c.driver=999990+i*2;c.gunner=c.driver+1;c.health=20000;c.pos={-148,49.9f,-579.9f};c.vel={-48,-50,-48};c.wheels=99999;c.hitEvent=c.pickupEvent=c.landingEvent=c.impactEvent=999999;c.nitro=stress.config.nitroCapacity;c.tires.fill(stress.config.tireHealth);c.zones.fill(stress.config.zoneHealth);}
    stress.potato.carrier=0;stress.potato.fuse=12;stress.potato.lock=1;
    for(auto& car:stress.cars){
        for(auto& slick:car.rush.slicks){slick.life=14;slick.pos={-145,12.34f,577.89f};}
        car.rush.hookCooldown=25;car.rush.revenge=8;car.rush.skid=-1.45f;
        car.pickupTimers.fill(stress.config.pickupSeconds);
        auto& a=car.arcade;a.warning=1.3f;a.jam=2.5f;a.burst=2;a.pursuit=a.draft=1;
        a.guardCooldown=14;a.pulseCooldown=18;a.cue=DR_GUARDED;a.serial=999999;
    }
    wire=deathRaceEncode(stress);
    logLine("[death-race-wire] stressed snapshot %u bytes / 1400-byte payload limit",unsigned(wire.size()));
    check("complete state at tuning limits stays below the fragmentation budget",wire.size()<1400&&deathRaceDecode(wire,decoded));
    auto controlsCar=carAt(300);controlsCar.driverAlive=true;DeathRaceInput controls;controls.throttle=1;
    for(int i=0;i<20;++i)deathRaceDrive(controlsCar,controls,.02f,cfg);
    check("accelerator pedal follows held throttle even at speed",controlsCar.acceleratorPedal>.99f&&controlsCar.brakePedal==0);
    controls.throttle=-1;for(int i=0;i<15;++i)deathRaceDrive(controlsCar,controls,.02f,cfg);
    check("opposite throttle presses brake before selecting reverse",controlsCar.brakePedal>.99f&&controlsCar.acceleratorPedal<.01f&&controlsCar.speed>0);
    controls={};for(int i=0;i<20;++i)deathRaceDrive(controlsCar,controls,.02f,cfg);
    check("both pedals release smoothly after input ends",controlsCar.brakePedal<.001f&&controlsCar.acceleratorPedal<.001f);
    bool hinges=true;for(int i=0;i<2;++i){Vec3 rest=deathRacePedal(i,0).transformPoint({0,.25f,0}),pressed=deathRacePedal(i,1).transformPoint({0,.25f,0});hinges&=pressed.z<rest.z-.13f&&std::fabs(pressed.x-rest.x)<.001f;}
    check("independent pedal plates pivot away from the driver",hinges);
    const auto leftWheel=deathRaceSteering(-1).transformPoint({0,.245f,0}),rightWheel=deathRaceSteering(1).transformPoint({0,.245f,0});
    check("steering rim turns in both directions around its mounted column",leftWheel.x<-.65f&&rightWheel.x>-.25f);
    controlsCar.speed=-4;controlsCar.nitro=25;controlsCar.health=700;auto instruments=deathRaceInstruments(controlsCar,cfg);
    check("dashboard reads actual reverse speed nitro and armor",std::fabs(instruments.speed-14.4f)<.01f&&instruments.gear==-1&&instruments.rpm>=850&&instruments.nitro==.25f&&instruments.armor==.5f);
    controlsCar.speed=39;const auto fifth=deathRaceInstruments(controlsCar,cfg);controlsCar.speed=41;instruments=deathRaceInstruments(controlsCar,cfg);
    check("tachometer does not invent a sixth gear under nitro",fifth.gear==5&&instruments.gear==5&&instruments.rpm>fifth.rpm);
    controlsCar.respawn=1;instruments=deathRaceInstruments(controlsCar,cfg);check("disabled vehicles turn off ignition and tachometer",!instruments.powered&&instruments.rpm==0&&instruments.gear==0);
    stress.cars[0].acceleratorPedal=.47f;stress.cars[1].brakePedal=.83f;
    check("both pedal controls survive a complete network snapshot",deathRaceDecode(deathRaceEncode(stress),decoded)&&std::fabs(decoded.cars[0].acceleratorPedal-.47f)<.001f&&std::fabs(decoded.cars[1].brakePedal-.83f)<.001f);
    stress.cars[0].acceleratorPedal=2;check("snapshot rejects invalid pedal travel",!deathRaceDecode(deathRaceEncode(stress),decoded));
    auto sound=std::make_unique<Audio>();check("vehicle audio bank initializes without a sound device",sound->initOffline(false,false));
    bool audible=true;for(int id=SND_RACE_ENGINE;id<=SND_RACE_WOOD;++id){audible&=sound->variationCount((SoundId)id)>0;const auto& pcm=sound->variationData((SoundId)id,0);int peak=0;for(short sample:pcm)peak=std::max(peak,std::abs(int(sample)));audible&=peak>1000&&peak<32767;}
    check("all ten vehicle and circuit cues contain bounded non-silent audio",audible);
    logLine("[death-race] %d passed %d failed",pass,fail);return fail;
}

int runDeathRaceGameTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[death-race-game] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const bool readOnly=prog::g_profReadOnly;prog::g_profReadOnly=true;
    auto fixture=std::make_unique<Game>();auto& g=*fixture;g.mapIndex=deathRaceMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.pvpBotCount=0;g.clearGameplayInput();
    check("appended maps and mode preserve old identifiers",PVP_DEATH_RACE==17&&PVP_INFECTION==16&&deathRaceCanyonMapId()==mapDefCount()-1&&std::string(mapDef(deathRaceMapId()).key)=="death_race");
    check("death race offers both circuits and keeps the chosen one",menuMapAllowed(deathRaceMapId(),MODE_DEATHMATCH,PVP_DEATH_RACE)&&
        menuMapAllowed(deathRaceCanyonMapId(),MODE_DEATHMATCH,PVP_DEATH_RACE)&&!menuMapAllowed(deathRaceCanyonMapId(),MODE_DEATHMATCH,PVP_TDM)&&
        menuFixedArenaMap(PVP_DEATH_RACE,deathRaceCanyonMapId())==deathRaceCanyonMapId()&&menuFixedArenaMap(PVP_DEATH_RACE,0)==deathRaceMapId());
    check("race circuit supports only its authored vehicle mode",pvpRulesForMap(g.mapIndex)&&pvpRulesForMap(g.mapIndex)->supports(PVP_DEATH_RACE)&&!pvpRulesForMap(g.mapIndex)->supports(PVP_TDM));
    const bool started=g.pvpStart(PVP_DEATH_RACE);check("normal PvP lifecycle starts Death Race",started);
    if(!started){g_set=settings;prog::g_profReadOnly=readOnly;return fail;}
    const int me=g.pvpLocalId();g.pvpm.addPlayer(20,1,"RED DRIVER");g.pvpm.spawnNow(20,{});g.pvpm.addPlayer(21,1,"RED GUNNER");g.pvpm.spawnNow(21,{});g.pvpm.addPlayer(22,0,"BLUE GUNNER");g.pvpm.spawnNow(22,{});g.deathRaceUpdate(.02f);g.race.phase=DR_RACING;
    check("weapons stay locked at green until eight seconds and gate two",!g.deathRaceCanFire(me)&&!g.deathRaceCanFire(20)&&
        g.race.cars[0].protect==DEATH_RACE_WEAPONS_GRACE&&g.race.weaponsLiveIn(0)>0);
    g.race.time=DEATH_RACE_WEAPONS_GRACE;g.race.cars[0].passed=g.race.cars[1].passed=DEATH_RACE_WEAPONS_GATE;
    g.race.cars[0].protect=g.race.cars[1].protect=0;
    check("paired drivers and rear gunners can all fire once weapons are live",g.deathRaceCanFire(me)&&g.deathRaceCanFire(20)&&g.deathRaceCanFire(21));
    g.deathRaceUpdate(0);g.meleeTimer=0;g.race.phase=DR_COUNTDOWN;g.melee();
    check("countdown still prevents driver shooting and melee",g.meleeTimer==0&&!g.deathRaceCanFire(me));g.race.phase=DR_RACING;
    int blocked=0;for(float d=0;d<deathRaceTrackLength();d+=3){const auto point=deathRaceTrackAt(d);for(float lane:{-2.6f,0.f,2.6f}){const Vec3 at=point.pos+Vec3(-point.tangent.z,0,point.tangent.x)*lane;
        if(g.circleBlocked(at.x,at.z,at.y+.65f,1.18f,1.1f,0)){if(blocked<12)logLine("[death-race-map] blocked at %.2f %.2f %.2f distance %.2f lane %.1f",at.x,at.y,at.z,d,lane);blocked++;}
    }}check("entire circuit has a clear physical driving corridor",blocked==0);
    DeathRaceState driving;DeathRaceConfig oneLap;oneLap.laps=1;driving.reset(99,oneLap);driving.phase=DR_RACING;
    const std::vector<DeathRaceActor> drivers={{1,0,1,true,true},{2,1,1,true,true}};driving.roster(drivers);
    int airFrames=0;float maximumStep=0;const float step=.02f;
    auto steerCar=[](const DeathRaceCar& car,float lane){
        const auto road=deathRaceProject(car.pos),ahead=deathRaceTrackAt(road.distance+12+std::fabs(car.speed)*.3f);
        const Vec3 goal=ahead.pos+Vec3(-ahead.tangent.z,0,ahead.tangent.x)*lane;
        const Vec3 direction=goal-car.pos;float error=std::atan2(-direction.x,-direction.z)-car.yaw;
        while(error>PI)error-=2*PI;while(error< -PI)error+=2*PI;
        DeathRaceInput input;input.steer=clampf(-error*3,-1,1);
        const float desired=std::fabs(error)>.20f?16.f:28.f;input.throttle=car.speed<desired?1.f:0.f;
        return input;
    };
    const DeathRaceObstacle obstacle=[&](const Vec3& p,float radius){return g.circleBlocked(p.x,p.z,p.y,radius,1.1f,0);};
    for(int i=0;i<15000&&driving.phase==DR_RACING;++i){
        const auto& car=driving.cars[0];
        std::array<DeathRaceInput,DeathRaceState::MAX_CARS> input;input[0]=steerCar(car,-2.6f);
        const Vec3 before=car.pos;driving.tick(step,drivers,input,obstacle);
        maximumStep=std::max(maximumStep,length(car.pos-before));airFrames+=!car.grounded;
    }
    logLine("[death-race-driving] gates=%d time=%.2f position=%.2f %.2f %.2f airFrames=%d maximumStep=%.3f",driving.cars[0].passed,driving.time,driving.cars[0].pos.x,driving.cars[0].pos.y,driving.cars[0].pos.z,airFrames,maximumStep);
    check("continuous driving completes all gates against actual map collision",driving.phase==DR_FINISHED&&driving.winner==0&&driving.cars[0].passed==20);
    circuit::testBranches(check,obstacle);
    check("ramps launch and land without position discontinuities",airFrames>0&&driving.cars[0].grounded&&maximumStep<1.5f);
    check("both circuit ramps trigger landing feedback and valid jump progress",driving.cars[0].landingEvent>=2&&driving.cars[0].jumpRewardGate>=0);
    DeathRaceState duel;duel.reset(108);duel.phase=DR_RACING;duel.roster(drivers);
    bool cleanSnapshots=true;
    for(int frame=0;frame<15000&&duel.phase==DR_RACING;++frame){
        duel.tick(step,drivers,{steerCar(duel.cars[0],-2.6f),steerCar(duel.cars[1],2.6f)},obstacle);
        if(frame%10==0){
            DeathRaceState remote;
            cleanSnapshots&=deathRaceDecode(deathRaceEncode(duel),remote)&&remote.potato.carrier==duel.potato.carrier&&
                remote.cars[0].rush.finalLap==duel.cars[0].rush.finalLap;
        }
    }
    logLine("[death-race-duel] gates=%d/%d winner=%d finalAt=%.2f time=%.2f blasts=%d",
            duel.cars[0].passed,duel.cars[1].passed,duel.winner,duel.finalAt,duel.time,duel.potato.blasts);
    check("two moving crews race through madness to the second finish line",duel.phase==DR_FINISHED&&duel.winner>=0&&
        duel.cars[duel.winner].passed==2*DEATH_RACE_GATES&&duel.finalAt>0&&duel.time>duel.finalAt&&duel.potato.blasts>0);
    check("race snapshots stay valid across both laps",cleanSnapshots);
    check("all existing weapons remain selectable and utility gadgets stay disabled",g.weaponRows()==playableWeaponCount()&&g.pvpEvolutionAllowedWeapon(W_GARAND)&&g.pvpEvolutionAllowedWeapon(W_SPECTRE)&&g.grenadeCount(GT_FRAG)==0&&g.gadgetSlots()==0);
    auto& car=g.race.cars[1];g.raceRt.visual=g.race.cars;g.raceRt.ready=true;g.deathRaceAnchor();
    g.rpgLaunchLocal({0,14,3},g.player.pos-Vec3(2,0,0));
    check("blast impulse cannot start an on-foot tumble in the driver seat",!g.player.launch.active);
    g.player.launch.active=true;g.player.launch.roll=PI;g.player.camRoll=PI;
    g.deathRaceAnchor();
    check("seating clears stale tumble and camera rotation",!g.player.launch.active&&g.player.launch.roll==0&&g.player.camRoll==0);
    const Vec3 body=g.deathRaceBody(21);float hit;bool head;
    check("exposed gunner head hitbox follows the vehicle seat",g.deathRaceRayPlayer(21,body+Vec3(0,1.45f,-8),{0,0,1},20,hit,head)&&head);
    const Vec3 old=body;car.pos.x+=6;g.raceRt.visual=g.race.cars;g.deathRaceAnchor();
    check("old world-space body cannot be shot after car movement",!g.deathRaceRayPlayer(21,old+Vec3(0,1.45f,-8),{0,0,1},20,hit,head));
    bool wheelsHit=true;for(int i=0;i<4;++i){const Mat4 transform=deathRaceTransform(car);const Vec3 wheel=deathRaceWheel(i),outside=wheel+Vec3(i%2?4.f:-4.f,0,0);int part=-1;
        const Vec3 origin=transform.transformPoint(outside),dir=normalize(transform.transformPoint(wheel)-origin);
        wheelsHit&=g.deathRaceRayCar(origin,dir,10,hit,0,false,&part)==1&&part==DR_TIRE_FL+i;}
    check("each of four actual wheel hitboxes is separately targetable",wheelsHit);
    const auto upright=car;bool seatedHits=true,driverWeapon=false;const auto peerCount=g.net.players().size();
    for(int id:{20,21}){NetPlayer peer;peer.id=id;peer.rYaw=peer.yaw=car.yaw+.8f;g.net.players().push_back(peer);}
    for(float roll:{0.f,.36f,-.36f})for(int id:{20,21}){car.pitch=.2f;car.roll=roll;g.raceRt.visual=g.race.cars;
        Enemy actor;actor.alive=true;actor.scale=1;actor.operatorId=0;actor.operatorWeapon=W_M4;actor.raceSeat=g.race.roleOf(id);actor.racePitch=car.pitch;actor.raceRoll=car.roll;actor.raceYaw=car.yaw;actor.launch.roll=PI;actor.launch.active=true;actor.pos=g.deathRaceBody(id,true);actor.yaw=car.yaw+.8f;
        if(id==20&&roll==0){int parts=0;enemyEmitParts(actor,0,false,[&](const Mat4&,int mesh){if(enemyMeshSlot(mesh)==SL_GUN)++parts;});driverWeapon=parts>=3;}
        // Head matrices attach at the neck; the face itself is .20 above it.
        const Vec3 headPoint=enemyHeadMatrix(actor,0).transformPoint({0,.20f,0});const Vec3 across=deathRaceSeatRotation(car.yaw,car.pitch,car.roll,actor.yaw).transformDir({1,0,0});
        const bool valid=g.deathRaceRayPlayer(id,headPoint+across*8,-across,10,hit,head)&&head;
        if(!valid)logLine("[death-race-pose] id=%d roll=%.2f head=%.3f %.3f %.3f body=%.3f %.3f %.3f",id,roll,headPoint.x,headPoint.y,headPoint.z,actor.pos.x,actor.pos.y,actor.pos.z);
        seatedHits&=valid;}
    check("seated operator head geometry and hitboxes stay aligned during free aim roll and pitch",seatedHits);
    check("paired driver renders the actual weapon instead of empty steering hands",driverWeapon);
    g.net.players().resize(peerCount);car=upright;g.raceRt.visual=g.race.cars;
    // Resolve a genuine seat-to-armor shot through world and car geometry.
    g.race.cars[1].pos=g.race.cars[0].pos+deathRaceTrackAt(2).tangent*14;g.raceRt.visual=g.race.cars;g.deathRaceAnchor();
    g.curWeapon=W_M4;const Vec3 origin=g.player.pos+Vec3(0,1.45f,0),direction=normalize(g.race.cars[1].pos+Vec3(0,.7f,0)-origin);
    g.player.yaw=std::atan2(-direction.x,-direction.z);g.player.pitch=std::asin(direction.y);
    const float armor=g.race.cars[1].health;
    const bool shot=g.deathRaceShot(me,g.race.epoch,g.airLife(me),501,W_M4,0,origin,direction);
    check("existing rifle damage reaches visible car armor",shot&&g.race.cars[1].health<armor);
    const float after=g.race.cars[1].health;
    check("duplicate bullet cannot damage vehicle twice",!g.deathRaceShot(me,g.race.epoch,g.airLife(me),501,W_M4,0,origin,direction)&&g.race.cars[1].health==after);
    const Vec3 middle=origin+direction*6;const int cover=(int)g.colliders.size();
    g.colliders.push_back({middle-Vec3(1,1,1),middle+Vec3(1,1,1)});g.colGrid.dynamic.push_back(cover);g.gameTime+=.5f;
    check("solid cover blocks both vehicle shots and explosion visibility",!g.deathRaceShot(me,g.race.epoch,g.airLife(me),502,W_M4,0,origin,direction)&&g.race.cars[1].health==after&&!g.lineOfSight(origin,origin+direction*12));
    g.colGrid.dynamic.pop_back();g.colliders.pop_back();
    for(auto& p:g.pvpm.pl){p.protectUntil=0;p.armor=0;}g.spawnShield=0;
    g.race.cars[1].speed=18;g.race.cars[1].vel=deathRaceTrackAt(20).tangent*18;
    check("ordinary PvP damage kills a driver",g.pvpDamage(me,20,150,false,g.player.pos,W_M4)&&!g.pvpm.find(20)->alive);
    g.deathRaceUpdate(.02f);check("driver death coasts the actual car and cannot be bypassed by F in the first second",
        !g.race.cars[1].driverAlive&&!g.race.swap(21)&&g.race.cars[1].speed>0&&g.race.cars[1].speed<18);
    auto advance=[&](float dt){auto spawns=g.pvpm.tick(dt,{});g.deathRaceUpdate(std::min(.1f,dt));};advance(1.9f);check("driver remains dead before two seconds",!g.pvpm.find(20)->alive);advance(.11f);check("driver automatically respawns in the same role",g.pvpm.find(20)->alive&&g.race.cars[1].driver==20&&g.race.cars[1].driverAlive);
    g.deathRaceDamageCar(1,2000,me);check("vehicle destruction kills crew once and starts recovery",g.race.cars[1].destructions==1&&!g.pvpm.find(20)->alive&&!g.pvpm.find(21)->alive&&g.race.cars[1].respawn>0);
    g.race.cars[1].passed=2;check("host end-match action uses race progress rather than kill scores",g.msEndMatch()&&g.pvpm.over&&g.pvpm.winnerTeam==1);
    g.pvpStop();check("mode exit removes host seat ownership",!g.deathRaceOn()&&!g.net.vehiclePose);
    // Second circuit against its real collision, then a trap sprung by a real shot.
    g.mapIndex=deathRaceCanyonMapId();g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.pvpBotCount=0;g.clearGameplayInput();
    check("canyon circuit starts Death Race",g.pvpStart(PVP_DEATH_RACE)&&circuit::active()==circuit::CANYON);
    int walls=0;for(float d=0;d<deathRaceTrackLength();d+=3){const auto point=deathRaceTrackAt(d);for(float lane:{-2.6f,0.f,2.6f}){const Vec3 at=point.pos+Vec3(-point.tangent.z,0,point.tangent.x)*lane;
        if(g.circleBlocked(at.x,at.z,at.y+.65f,1.18f,1.1f,0)){if(walls<12)logLine("[death-race-canyon] blocked at %.2f %.2f %.2f distance %.2f lane %.1f",at.x,at.y,at.z,d,lane);walls++;}}}
    check("entire canyon circuit has a clear driving corridor",walls==0);
    DeathRaceState lap;DeathRaceConfig single;single.laps=1;lap.reset(77,single);lap.phase=DR_RACING;lap.roster(drivers);
    float jump=0;
    for(int i=0;i<15000&&lap.phase==DR_RACING;++i){const Vec3 before=lap.cars[0].pos;lap.tick(step,drivers,{steerCar(lap.cars[0],-2.6f),DeathRaceInput()},obstacle);const auto& car=lap.cars[0];jump=std::max(jump,length(car.pos-before));
        static int logged=0;if((length(car.pos-before)>1.5f||car.impactEvent>logged)&&logged<40){logged=std::max(logged+1,car.impactEvent);
            logLine("[death-race-canyon] event t=%.2f step=%.2f at %.1f %.1f %.1f d=%.1f hp=%.0f impacts=%d passed=%d",lap.time,length(car.pos-before),car.pos.x,car.pos.y,car.pos.z,deathRaceProject(car.pos).distance,car.health,car.impactEvent,car.passed);}}
    logLine("[death-race-canyon] gates=%d time=%.2f maximumStep=%.3f",lap.cars[0].passed,lap.time,jump);
    check("continuous driving completes the canyon against real collision",lap.phase==DR_FINISHED&&lap.cars[0].passed==DEATH_RACE_GATES&&jump<1.5f);
    circuit::testBranches(check,obstacle);
    g.deathRaceUpdate(.02f);const int driver=g.pvpLocalId();g.race.phase=DR_RACING;g.race.time=DEATH_RACE_WEAPONS_GRACE+1;
    g.race.cars[0].passed=g.race.cars[1].passed=DEATH_RACE_WEAPONS_GATE;g.race.cars[0].protect=g.race.cars[1].protect=0;
    {const auto zone=hazard::zone(0);auto& own=g.race.cars[g.race.teamOf(driver)];own.pos=zone.pos;own.speed=0;own.vel={};
     g.raceRt.visual=g.race.cars;g.deathRaceAnchor();g.curWeapon=W_M4;
     const Vec3 from=g.player.pos+Vec3(0,deathRaceEyeOffset(g.race.roleOf(driver)),0),aim=normalize(hazard::trigger(0)-from);
     g.player.yaw=std::atan2(-aim.x,-aim.z);g.player.pitch=std::asin(aim.y);
     float distance=0;Vec3 normal;
     check("the trap target is not hidden behind scenery",g.deathRaceRayTrap(from,aim,150,distance)==0&&!(g.rayBallistic(from,aim,distance,distance,normal)));
     check("a rifle shot springs the trap",g.deathRaceShot(driver,g.race.epoch,g.airLife(driver),900,W_M4,0,from,aim)&&g.race.trapAt[0]>=0);
     // A client's seat lags the host by a snapshot: tolerance grows with speed.
     const Vec3 lagged=from+Vec3(0,6,0),again=normalize(hazard::trigger(0)-lagged);
     g.player.yaw=std::atan2(-again.x,-again.z);g.player.pitch=std::asin(again.y);
     g.race.trapAt[0]=-1;g.race.trapSpent[0]=false;g.gameTime+=1;own.speed=0;
     const bool parkedRejects=!g.deathRaceShot(driver,g.race.epoch,g.airLife(driver),901,W_M4,0,lagged,again)&&g.race.trapAt[0]<0;
     own.speed=30;g.gameTime+=1;
     check("a lagged shot origin is accepted at speed but not when parked",parkedRejects&&
         g.deathRaceShot(driver,g.race.epoch,g.airLife(driver),902,W_M4,0,lagged,again)&&g.race.trapAt[0]>=0);own.speed=0;}
    {auto& own=g.race.cars[g.race.teamOf(driver)];own.launchers=0;g.curWeapon=W_RPG;auto& w=g.weapons[W_RPG];reloadCancel(w);w.mag=1;w.cooldown=w.switchTimer=0;
     g.raceRt.noticeTime=0;g.tryFire();
     check("an empty rocket budget says so and keeps the round",w.mag==1&&g.raceRt.notice.find("NO ROCKETS")==0);}
    {auto& own=g.race.cars[g.race.teamOf(driver)];bool finite=true;own.launchers=2;
     for(int gun:{int(W_M4),int(W_SPAS),int(W_M134),int(W_RPG)}){g.curWeapon=gun;auto& w=g.weapons[gun];reloadCancel(w);w.mag=0;w.reserve=0;g.updateWeapons(.02f);
        finite&=g.curWeapon==gun;
        if(WEAPONS[gun].kind==0){                                               // dry stays dry; a loaded gun spends its rounds
            w.cooldown=w.switchTimer=0;int shots=g.presentationShots;g.tryFire();finite&=g.presentationShots==shots&&w.mag==0&&w.reserve==0;
            w.mag=weaponMagSize(w,gun);w.reserve=weaponMaxReserve(w,gun);w.cooldown=w.switchTimer=0;shots=g.presentationShots;g.tryFire();
            finite&=g.presentationShots>shots&&w.mag==weaponMagSize(w,gun)-1;
            g.startReload();finite&=w.reloading;reloadCancel(w);}
        else{g.startReload();finite&=!w.reloading&&w.reserve>0&&w.mag==weaponMagSize(w,gun);}}
     check("guns spend magazines and reload from a finite reserve, launchers never reload",finite);
     g.curWeapon=W_RPG;auto& tube=g.weapons[W_RPG];int fired=0;
     for(int n=0;n<3;++n){reloadCancel(tube);tube.mag=1;tube.cooldown=tube.switchTimer=0;g.tryFire();if(tube.mag==0)++fired;}
     check("rockets still stop after two per lap",fired==DEATH_RACE_LAUNCHERS_PER_LAP&&own.launchers==0);
     own.launchers=2;reloadCancel(tube);tube.mag=1;tube.cooldown=tube.switchTimer=0;g.tryFire();bool idle=true;
     for(int n=0;n<200;++n){g.updateWeapons(.02f);idle&=!tube.reloading;}
     check("a fired launcher is loaded again without a reload",idle&&tube.mag>0&&own.launchers==1);
     // A rematch after one bot gave up its seat may not enter the other bot twice.
     g.botRosterCustom=true;g.pvpBotCount=2;matchset::BotSlot left;left.id=matchset::BOT_ID_BASE+1;g.botRoster={left};g.startPvpBots();
     bool unique=g.botRoster.size()>=2;for(size_t i=0;i<g.botRoster.size();++i)for(size_t j=0;j<i;++j)unique&=g.botRoster[i].id!=g.botRoster[j].id;
     check("a rematch never enters the same bot twice",unique);g.botRosterCustom=false;}
    deathRaceViewUpdate(false,true,0);
    g.curWeapon=W_M4;{auto& w=g.weapons[W_M4];reloadCancel(w);w.mag=10;w.cooldown=w.switchTimer=0;g.tryFire();
    check("looking back locks the local trigger before ammo is spent",w.mag==10&&!g.deathRaceCanFire()&&g.deathRaceCanFire(driver));}
    deathRaceViewReset();g.pvpStop();
    // One person and three bots: the race starts by itself, and bot drivers finish both circuits on every skill.
    for(int map:{deathRaceMapId(),deathRaceCanyonMapId()})for(int skill=0;skill<4;++skill){
        g.mapIndex=map;if(!skill)g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.pvpBotCount=7;g.botRosterCustom=false;g.clearGameplayInput();
        g.difficulty=(Difficulty)skill;const float dt=1/60.f;const auto step=[&]{g.gameTime+=dt;g.frameTime=dt;g.pvpUpdate(dt);};
        const bool started=g.pvpStart(PVP_DEATH_RACE);g.startPvpBots();step();step();const int me=g.pvpLocalId();
        const bool seated=g.race.carCount==2&&g.race.roleOf(me)==DR_DRIVER&&g.race.cars[0].driver&&g.race.cars[0].gunner&&g.race.cars[1].driver&&g.race.cars[1].gunner&&g.botRoster.size()==3;
        const int mate=g.race.cars[g.race.teamOf(me)].gunner;
        for(int i=0;i<30;++i)step();
        const bool swapped=g.race.use(me,DR_EXCHANGE);                           // lets the bot drive, rides as the gunner
        int bursts[2]={};float boosted[2]={};bool boosting[2]={};int frames=0,deaths=0,life=g.pvpm.find(me)->life;float peak=0,passed[2]={};
        for(;frames<60*400&&g.race.phase!=DR_FINISHED;++frames){
            step();const auto* p=g.pvpm.find(me);if(p->life!=life){life=p->life;++deaths;}if(!p->alive)g.pressed[VK_SPACE]=true;else g.pressed[VK_SPACE]=false;
            for(int t=0;t<2;++t){const bool on=g.race.cars[t].boosting;bursts[t]+=on&&!boosting[t];boosting[t]=on;boosted[t]+=on?dt:0;peak=std::max(peak,g.race.cars[t].speed);passed[t]=deathRaceProgress(g.race.cars[t]);}}
        g.pressed[VK_SPACE]=false;int shots=0,hits=0;for(const auto& p:g.pvpm.pl)if(p.id!=me){shots+=p.shots;hits+=p.hits;}
        const float lap=deathRaceTrackLength();const auto& r=g.race;
        logLine("[death-race-game] bots map %d skill %d: %.0f s, laps %.2f / %.2f, best lap %.1f / %.1f, wrecks %d / %d, damage dealt %.0f / %.0f, rider deaths %d, peak %.1f m/s, crew hits %d of %d shots",map,skill,r.time,passed[0]/lap,passed[1]/lap,r.cars[0].stats.bestLap,r.cars[1].stats.bestLap,r.cars[0].destructions,r.cars[1].destructions,r.cars[0].stats.damage,r.cars[1].stats.damage,deaths,peak,hits,shots);
        logLine("[death-race-game] bot nitro map %d skill %d: %d / %d boosts, %.1f / %.1f s",map,skill,bursts[0],bursts[1],boosted[0],boosted[1]);
        const std::string at=" ("+std::string(map==deathRaceMapId()?"winter":"canyon")+", "+matchset::skillName(skill)+")";
        check(("solo Death Race seats three bots and starts"+at).c_str(),started&&seated&&swapped&&mate>=matchset::BOT_ID_BASE);
        check(("a bot driver finishes two laps in a reasonable time"+at).c_str(),r.phase==DR_FINISHED&&r.winner>=0&&r.cars[r.winner].finishAt>0&&r.time>70&&r.time<280);
        check(("bot cars stay within the car's own limits"+at).c_str(),peak<=48.01f);
        check(("bot drivers on both teams use their nitro"+at).c_str(),std::min(boosted[0],boosted[1])>3&&boosted[0]>bursts[0]*.6f&&boosted[1]>bursts[1]*.6f);
        g.pvpStop();
    }
    g.pvpBotCount=0;g.botRoster.clear();
    g_set=settings;prog::g_profReadOnly=readOnly;
    logLine("[death-race-game] %d passed %d failed",pass,fail);return fail;
}
