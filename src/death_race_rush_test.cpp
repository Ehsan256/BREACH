#include "death_race_hazards.h"
#include "death_race_rush.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

extern void logLine(const char*,...);
namespace circuit {
static const std::vector<DeathRaceActor> teams={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};
static void place(DeathRaceCar& c,float distance,float speed=0,float lane=0){
    const auto road=deathRaceTrackAt(distance);
    c.pos=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*lane;
    c.speed=speed;c.vel=road.tangent*speed;c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);
    c.passed=int(distance*DEATH_RACE_GATES/deathRaceTrackLength());
}
void testRush(const Check& check){
    DeathRaceState s,copy;
    auto& a=s.cars[0];auto& b=s.cars[1];
    std::array<DeathRaceInput,DeathRaceState::MAX_CARS> in;
    // Fixtures start past the fair-start spawn protection (8s); the weapons
    // lock itself is covered in death_race_test.cpp. Damage fixtures below
    // also advance the clock past the lock before shooting a car.
    auto reset=[&](){s.reset(109);s.phase=DR_RACING;s.roster(teams);in={};place(a,500);place(b,535);a.protect=b.protect=0;};
    auto step=[&](int n){for(int i=0;i<n;++i)s.tick(.02f,teams,in);};
    reset();s.potato.next=.02f;step(1);
    check("hot potato starts on the leader with a thirty-second fuse and 6000 HP",s.potato.carrier==1&&s.potato.fuse==30&&s.potato.health==6000);
    place(b,504);step(1);
    check("real car contact transfers once and retains the countdown",s.potato.carrier==0&&s.potato.lock==1&&s.potato.fuse<30);
    place(b,515);step(5);place(b,504);step(1);
    check("transfer lock rejects a second impact in the first second",s.potato.carrier==0);
    place(b,535);step(50);place(b,504);step(1);
    check("new contact after the lock transfers it back",s.potato.carrier==1);
    place(b,535);step(1444);
    check("expiry drains the holder and deals exactly 18% hull damage",b.nitro==0&&std::fabs(b.health-s.config.health*.82f)<.01f&&
          a.health==s.config.health&&s.potato.carrier==-1&&s.potato.blasts==1&&s.potato.lastBlast==1);
    const float hp=b.health;step(40);
    check("no duplicate detonation and a future randomized event",b.health==hp&&s.potato.next>s.time);
    reset();s.potato.carrier=1;s.potato.fuse=3;s.time=DEATH_RACE_WEAPONS_GRACE;s.damage(1,9999,1);step(1);
    check("a wreck cancels a carried potato",s.potato.carrier==-1&&s.potato.blasts==0);
    {
        reset();s.time=DEATH_RACE_WEAPONS_GRACE;s.potato.carrier=1;s.potato.fuse=20;s.potato.health=DEATH_RACE_POTATO_HEALTH;
        const Vec3 at=deathRaceTransform(b).transformPoint(deathRacePotatoLocal()),from=at+Vec3(0,6,0);float hit=0;
        check("only the carrying crew can aim at the rear-deck potato",
              s.rayPotato(3,b,from,{0,-1,0},20,hit)&&hit>5&&hit<6&&!s.rayPotato(1,b,from,{0,-1,0},20,hit));
        check("rivals cannot damage the potato",!s.shootPotato(1,500)&&s.potato.health==6000);
        check("its crew wears the potato down",s.shootPotato(3,5999)&&s.potato.carrier==1&&s.potato.health==1);
        check("6000 damage shoots the potato off without a blast",s.shootPotato(4,40)&&s.potato.carrier==-1&&s.potato.blasts==0&&s.potato.next>s.time&&b.health==s.config.health);
    }
    {
        // A post clipped at full speed must not stop the car.
        DeathRaceCar car;const auto road=deathRaceTrackAt(300);
        car.pos=road.pos;car.yaw=std::atan2(-road.tangent.x,-road.tangent.z);car.speed=30;car.vel=road.tangent*30;car.driverAlive=true;
        const Vec3 post=deathRaceTrackAt(312).pos+Vec3(-road.tangent.z,0,road.tangent.x)*1.6f;
        DeathRaceInput gas;gas.throttle=1;
        for(int i=0;i<50;++i)deathRaceDrive(car,gas,.02f,DeathRaceConfig(),[&](const Vec3& p,float r){
            Vec3 d=p-post;d.y=0;return length(d)<r+.4f;});
        check("a clipped obstacle deflects the car instead of stopping it",dot(car.pos-road.pos,road.tangent)>20&&car.speed>15);
    }
    {
        // Clip each shortcut mouth, then steer back: never thrown upward.
        float worst=0;
        for(int i=0;i<circuit::routeCount;++i)for(float late:{2.f,14.f,26.f}){
            const auto& lane=circuit::routes()[i];
            DeathRaceCar car;const auto road=deathRaceTrackAt(lane.begin+late);
            car.pos=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*(lane.side*5.f);
            car.yaw=std::atan2(-road.tangent.x,-road.tangent.z);car.speed=30;car.vel=road.tangent*30;car.driverAlive=true;
            DeathRaceInput drive;drive.throttle=1;
            for(int n=0;n<300;++n){
                float side=0;const auto at=deathRaceProject(car.pos,&side);
                const float want=std::atan2(-at.tangent.x,-at.tangent.z)+(n>10&&side*lane.side>1?-lane.side*.3f:0);
                drive.steer=clampf(std::remainder(car.yaw-want,2*PI)*4,-1,1);
                deathRaceDrive(car,drive,.02f,DeathRaceConfig());
                worst=std::max(worst,car.vel.y);
            }
        }
        check("leaving or joining a shortcut never launches the car",worst<10);
    }
    {
        reset();a.tires[0]=0;a.health=700;in[0].repair=true;step(50);
        check("the pit crew mends a tyre and the hull",a.repairing&&a.tires[0]>20&&a.health>720&&b.health==s.config.health);
        in={};step(1);check("repairs stop when the key is released",!a.repairing);
        reset();s.time=DEATH_RACE_WEAPONS_GRACE;s.leader=1;a.nitro=10;s.damage(1,100,1);
        const float paid=a.nitro;a.nitro=10;s.leader=0;s.damage(1,100,1);
        check("hitting the leader pays extra nitro",paid>a.nitro+5);
        reset();check("horn and taunt count once and cool down",s.use(1,DR_HORN)&&!s.use(2,DR_HORN)&&a.horns==1);
        a.shout=0;check("a taunt records who sent it",s.use(2,DR_TAUNT)&&a.taunts==1&&a.tauntBy==2);
        std::array<Vec3,hazard::DEBRIS_MAX> rocks;
        reset();check("the road is clear before the last lap",hazard::debris(s,rocks)==0);
        s.finalAt=0;s.time=hazard::collapseDelay+.1f;const int n=hazard::debris(s,rocks);
        check("the last lap drops rock on the road",n==9&&hazard::debrisHit(s,rocks[0],1.18f));
        bool open=true;for(int i=0;i<6;++i)open&=!hazard::debrisHit(s,deathRaceTrackAt(deathRaceProject(rocks[i]).distance).pos+Vec3(0,.65f,0),1.18f);
        check("the middle of the road stays passable past every rock",open);
    }
    reset();in[0].throttle=in[1].throttle=1;
    check("only the paired rear gunner can fire the hook",!s.use(1,DR_GRAPPLE)&&s.use(2,DR_GRAPPLE)&&!s.use(2,DR_GRAPPLE));
    step(48);
    check("hook accelerates toward the rival and preserves steering",a.speed>b.speed+12&&a.rush.hook>2&&a.rush.hookCooldown>23);
    check("guard cuts the other crew's cable",s.use(3,DR_GUARD)&&a.rush.hook==0);
    reset();place(b,601);check("hook rejects a target beyond range",!s.use(2,DR_GRAPPLE));
    place(b,540,24);s.use(2,DR_GRAPPLE);in[1].steer=1;step(10);
    check("sharp moving turn breaks the cable",a.rush.hook==0&&a.rush.hookCooldown>24);
    reset();s.roster({teams[0],teams[2]});
    check("solo driver inherits the hook",s.use(1,DR_GRAPPLE));
    reset();s.use(2,DR_GRAPPLE);step(1252);
    check("hook recharges in 25 seconds",a.rush.hookCooldown==0);
    reset();b.rush.route=lake;
    check("hook cannot pull across separate roads",!s.use(2,DR_GRAPPLE)&&a.rush.hookCooldown==0);
    reset();s.time=9.5f;
    const auto rail=train(0,s.time).rail;
    place(a,rail.distance-12,20);place(b,rail.distance+12,20);
    check("hook cannot tow a car through a passing train",!s.use(2,DR_GRAPPLE)&&a.rush.hookCooldown==0);
    reset();place(a,515,24);place(b,500,28);in[1].throttle=1;
    s.use(2,DR_OIL);s.use(4,DR_GUARD);step(25);
    check("guard crosses oil without skidding or consuming the patch",b.rush.skid==0&&a.rush.slicks[0].life>0);
    reset();place(a,515,24);place(b,500,28);in[1].throttle=1;
    check("one oil charge per action shared by both seats",s.use(2,DR_OIL)&&!s.use(1,DR_OIL)&&a.rush.oils==1);
    step(25);
    check("following car hits the slick once while the owner stays in control",b.rush.skid!=0&&a.rush.skid==0&&a.rush.slicks[0].life==0);
    in[1].steer=b.rush.skid>0?-.5f:.5f;step(105);
    check("oil skid wears off with steering still enabled",b.rush.skid==0&&std::fabs(b.steer)>.2f);
    a.speed=16;check("second oil charge can be deployed",s.use(1,DR_OIL)&&a.rush.oils==0);
    step(130);a.speed=15;check("third oil rejected even after cooldown",!s.use(1,DR_OIL));
    s.recover(0,false);check("manual recovery grants no oil or revenge",a.rush.oils==0&&a.rush.revenge==0);
    step(600);check("uncollected oil expires",a.rush.slicks[0].life==0&&a.rush.slicks[1].life==0);
    reset();a.nitro=0;a.rush.oils=0;s.time=DEATH_RACE_WEAPONS_GRACE;
    check("wreck starts the five-second vehicle respawn",s.damage(0,2000,3)&&a.respawn==s.config.respawn&&s.config.respawn==5);
    step(252);
    check("wreck recovery starts eight seconds of revenge with three protected",a.rush.revenge>7.9f&&a.protect>2.9f&&a.rush.oils==0&&!s.damage(0,50,3));
    in[0].throttle=1;in[0].nitro=true;step(155);
    check("empty tank allows revenge boost after protection ends",a.boosting&&a.nitro==0&&s.damage(0,50,3));
    step(250);check("revenge ends on race time",a.rush.revenge==0&&!a.boosting);
    reset();a.rush.oils=0;b.rush.oils=1;a.launchers=0;b.launchers=1;place(a,deathRaceTrackLength()-.4f,23);
    step(2);
    check("lap crossing refreshes only the crossing crew's oil and launchers and enables global madness",
        a.rush.oils==2&&b.rush.oils==1&&a.launchers==DEATH_RACE_LAUNCHERS_PER_LAP&&b.launchers==1&&
        a.rush.finalLap&&b.rush.finalLap&&s.finalAt>=0);
    place(b,550,20);place(a,510,20);a.nitro=b.nitro=0;in[0].throttle=in[1].throttle=1;
    a.rush.hookCooldown=25;a.arcade.guardCooldown=14;b.arcade.pulseCooldown=18;step(50);
    check("final lap halves recharge times without shortening effects",
        std::fabs(a.rush.hookCooldown-23)<.01f&&std::fabs(a.arcade.guardCooldown-12)<.01f&&std::fabs(b.arcade.pulseCooldown-16)<.01f);
    check("final lap improves driving charge by thirty percent",std::fabs(b.nitro-s.config.driveCharge*1.3f)<.03f);
    s.time=8.5f;check("final lap launches the next event in half the quiet time",window(s).active!=DR_NORMAL);
    reset();s.time=19;const auto old=window(s);s.finalAt=19;
    check("crossing into madness keeps the ongoing track event",window(s).active==old.active&&window(s).seconds==old.seconds);
    for(int j=0;j<2;++j){
        reset();const float offset=j?18.f:0.f;
        s.time=7+(j?27:0)-offset;
        check("railway signals warn before a crossing closes",train(j,s.time).approach&&!train(j,s.time).blocked);
        const auto tr=train(j,s.time+2.2f);
        s.time+=2.2f;place(a,tr.rail.distance-9,40);in[0].throttle=1;step(20);
        check("train stops a fast car without crash damage",a.rush.trainStop&&a.speed==0&&a.health==s.config.health);
        step(285);check("barrier releases and traffic resumes automatically",!a.rush.trainStop&&a.speed>2&&dot(a.pos-tr.rail.pos,tr.rail.tangent)>-6);
    }
    reset();s.time=s.finalAt=84.0625f;
    check("a half-millisecond lap start survives the text clock roundtrip",deathRaceDecode(deathRaceEncode(s),copy)&&
          copy.finalAt<=copy.time&&copy.cars[1].rush.finalLap);
    reset();s.potato.carrier=1;s.potato.fuse=8.75f;s.potato.lock=.88f;s.finalAt=0;
    a.rush.route=roof;a.rush.hook=1.45f;a.rush.hookCooldown=23;a.rush.revenge=6.75f;
    b.rush.skid=-1.29f;b.rush.slicks[1]={{-123.54f,4.23f,456.78f},12.65f};b.rush.oils=0;
    a.launchers=0;b.launchers=1;a.rush.resetCd=7.5f;b.rush.resetCd=.25f;
    const auto packet=deathRaceEncode(s);
    check("rush snapshot covers all new timers, routes and slick positions",deathRaceDecode(packet,copy)&&
        copy.potato.carrier==1&&copy.potato.fuse==8.75f&&copy.cars[0].rush.route==roof&&copy.cars[0].rush.hook>1.4f&&
        copy.cars[1].rush.finalLap&&copy.cars[1].rush.skid< -1.28f&&copy.cars[1].rush.oils==0&&
        copy.cars[0].launchers==0&&copy.cars[1].launchers==1&&
        std::fabs(copy.cars[0].rush.resetCd-7.5f)<.01f&&std::fabs(copy.cars[1].rush.resetCd-.25f)<.01f&&
        length(copy.cars[1].rush.slicks[1].pos-b.rush.slicks[1].pos)<.01f);
    check("truncated and corrupt rush snapshots rejected",!deathRaceDecode(packet.substr(0,packet.size()-1),copy)&&
        !deathRaceDecode(packet.substr(0,packet.size()-1)+"!",copy));
    a.rush.route=routeCount;
    check("invalid branch cannot enter the renderer",!deathRaceDecode(deathRaceEncode(s),copy));
    // Next-gate guidance: forward, wrong way, and stranded past a plane.
    reset();place(a,500,20);
    const float leg=deathRaceTrackLength()/DEATH_RACE_GATES;
    auto guide=guidance(s,0);
    check("guidance points at the next gate with its distance",guide.gate==5&&!guide.wrongWay&&!guide.missed&&
        std::fabs(guide.distance-(5*leg-500))<1&&std::fabs(guide.heading)<.35f);
    a.yaw+=PI;a.vel=deathRaceTrackAt(500).tangent*-20;
    guide=guidance(s,0);
    check("guidance flags driving the wrong way",guide.wrongWay&&std::fabs(guide.heading)>2.5f);
    reset();place(a,5*leg+30,20);a.passed=4;guide=guidance(s,0);
    check("guidance flags a missed gate behind the car",guide.missed&&guide.gate==5&&guide.distance<-10);
    place(a,5*leg+leg*.75f,20);a.passed=4;guide=guidance(s,0);
    check("guidance retargets the following gate once well past a missed plane",
        guide.missed&&guide.gate==6&&guide.distance>0&&guide.distance<leg);
    // Fair reset: rolling restart on the road, never a progress gain, with a
    // ten-second cooldown carried in rush.resetCd (replicated to clients).
    reset();s.time=100;place(a,540,0,6.5f);
    const float stuckAt=deathRaceProgress(a);const int stuckGate=a.passed;
    check("fair reset restarts a stuck car rolling on its own lane",fairReset(s,0)&&a.speed==resetRollingSpeed&&
        a.protect>=resetProtect&&a.passed==stuckGate&&deathRaceProgress(a)<=stuckAt+.01f);
    float resetSide=0;deathRaceProject(a.pos,&resetSide);
    check("fair reset places the car inside the paved edge",std::fabs(resetSide)<3.5f&&a.rush.route<0);
    a.speed=0;
    check("fair reset cooldown blocks an immediate second reset",!fairReset(s,0)&&resetCooldownLeft(s,0)>9&&
        guidance(s,0).cooldown>9&&!guidance(s,0).canReset);
    step(int((resetCooldown+.2f)/.02f));
    a.speed=0;
    check("fair reset is ready again after the cooldown ticks down",a.rush.resetCd==0&&fairReset(s,0)&&resetCooldownLeft(s,0)>9);
    // Guidance reads the replicated field, so a client that only received a
    // snapshot shows the same cooldown the host enforces.
    reset();place(a,540,0);a.rush.resetCd=4.25f;
    check("guidance cooldown comes from the replicated resetCd field",
        std::fabs(guidance(s,0).cooldown-4.25f)<.001f&&!guidance(s,0).canReset&&!fairReset(s,0));
    a.rush.resetCd=0;
    check("clearing resetCd re-enables the fair reset",guidance(s,0).canReset&&fairReset(s,0));
    reset();s.time=200;place(a,5*leg-5,0);
    check("fair reset before a gate cannot skip or gain on that gate",fairReset(s,0)&&a.passed==4&&
        deathRaceProgress(a)<=5*leg-14&&deathRaceProgress(a)>=4*leg);
    reset();s.time=300;place(a,540,20);
    check("fair reset rejects a car still moving at speed",!fairReset(s,0)&&!guidance(s,0).canReset);
    // Forgiving branch entry: late at the mouth, deep in the corridor, and
    // with a missed gate behind the car (no exact gate-index lockout).
    reset();const auto& lakeLane=routes()[lake];
    place(a,lakeLane.begin+20,25,-5.5f);a.passed=0;in[0].throttle=1;step(1);
    check("late branch entry past the mouth is accepted despite a missed gate",a.rush.route==lake);
    reset();const auto corridor=branch(lake,lakeLane.begin+80);
    a.pos=corridor.pos;a.speed=25;a.vel=corridor.tangent*25;
    a.yaw=std::atan2(-corridor.tangent.x,-corridor.tangent.z);a.passed=1;in[0].throttle=1;step(1);
    check("rejoining the branch corridor mid-route is accepted",a.rush.route==lake);
    // Main-road boost pad pays the split-gate burst in its own lane only.
    reset();const auto pad=boostPads()[0];
    place(a,pad.distance-10,25,pad.side);in[0].throttle=1;step(25);
    check("main-road boost pad grants a burst in its lane",a.arcade.cue==DR_FAST_LANE&&a.arcade.burst>0);
    reset();place(a,pad.distance-10,25,-pad.side);in[0].throttle=1;step(25);
    check("boost pad does not pay the opposite lane",a.arcade.serial==0&&a.arcade.burst==0);
    // Shortcut edge is +12% top speed: a branch car holds 33.6 m/s under
    // throttle while a main-road car at the same speed decays to the cap.
    reset();const auto branchRoad=branch(lake,270);
    a.pos=branchRoad.pos;a.rush.route=lake;a.speed=33.6f;a.vel=branchRoad.tangent*33.6f;
    a.yaw=std::atan2(-branchRoad.tangent.x,-branchRoad.tangent.z);
    place(b,270,33.6f);a.passed=b.passed=2;in[0].throttle=in[1].throttle=1;step(25); // level progress: no pursuit bonus
    logLine("[death-race-route] shortcut cap speeds branch %.2f main %.2f",a.speed,b.speed);
    check("shortcut holds only the +12% top-speed edge",a.speed>32.5f&&a.speed<=30*1.12f+.05f&&b.speed<31);
    reset();check("rematch clears rush state",s.finalAt<0&&s.potato.carrier==-1&&a.rush.hookCooldown==0&&b.rush.oils==2&&b.rush.skid==0);
}

void testBranches(const Check& check,const DeathRaceObstacle& obstacle){
    for(int i=0;i<routeCount;++i){
        const auto& lane=routes()[i];
        DeathRaceState s;s.reset(78);s.phase=DR_RACING;s.roster(teams);
        constexpr float approach=45;
        auto& car=s.cars[0];place(car,lane.begin-approach,30);
        const int next=int(lane.end*DEATH_RACE_GATES/deathRaceTrackLength());
        bool entered=false,air=false,ice=false,under=false;float height=0,maxStep=0;
        const bool crosses=i==timber||(i==tunnel&&def().crossings>1);
        if(crosses){
            const int index=i==timber?0:1;
            s.time=(index?18.f:9.f)-(train(index,0).rail.distance-lane.begin)/44-approach/30;
        }
        const float start=s.time;
        for(int frame=0;frame<800;++frame){
            const float d=deathRaceProject(car.pos).distance;
            if(d>lane.end+3)break;
            const float look=d+17;
            const auto goal=lerp(deathRaceTrackAt(look).pos,branch(i,look).pos,
                                 smoothstepf(lane.begin-42,lane.begin-6,look));
            const auto toward=goal-car.pos;
            const float turn=std::remainder(std::atan2(-toward.x,-toward.z)-car.yaw,2*PI);
            std::array<DeathRaceInput,DeathRaceState::MAX_CARS> inputs;
            inputs[0].throttle=1;inputs[0].steer=clampf(-turn*3.4f,-1,1);
            const auto old=car.pos;
            const int impacts=car.impactEvent;
            s.tick(.02f,teams,inputs,obstacle);
            if(impacts!=car.impactEvent)logLine("[death-race-route] contact %s at %.2f severity %.2f turn %.3f speed %.2f part %d",
                lane.name,d,car.pendingImpact,turn,car.speed,car.pendingPart);
            entered|=car.rush.route==i;air|=!car.grounded;ice|=car.surface==1;
            if(crosses){
                const auto tr=train(i==timber?0:1,s.time);
                under|=tr.blocked&&std::fabs(d-tr.rail.distance)<2&&car.pos.y<1;
            }
            height=std::max(height,car.pos.y);maxStep=std::max(maxStep,length(car.pos-old));
        }
        const float elapsed=s.time-start;
        const float saving=(lane.end-lane.begin+approach+3)/30-elapsed;
        logLine("[death-race-route] %s time=%.2f saved=%.2f entered=%d air=%d under=%d boards=%d gates=%d/%d height=%.2f step=%.2f impacts=%d d=%.2f",
            lane.name,elapsed,saving,entered,air,under,car.rush.planks,car.passed,next,height,maxStep,car.impactEvent,deathRaceProject(car.pos).distance);
        // The branch top-speed edge is only +12% now, so a clean shortcut
        // saves well under the old multi-second margins but still pays.
        check(lane.name,entered&&car.rush.route<0&&car.passed==next&&maxStep<1.5f&&elapsed<15&&car.impactEvent==0&&saving>.4f);
        if(i==lake)check("ice road uses reduced traction",ice);
        if(i==timber)check("all three wooden barricades break for both crews",car.rush.planks==7&&s.cars[1].rush.planks==7);
        if(i==pass)check("ridge climbs above the road",height>5);
        if(i==roof)check("rooftop jump takes off and lands",height>6&&air&&car.grounded);
        if(crosses)check("alternate route clears a moving train underneath",under);
    }
}
}
