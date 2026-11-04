#include "train_mode.h"
#include <cmath>
#include <limits>
#include <vector>

extern void logLine(const char* fmt,...);

int runTrainModeTests(){
    int passed=0,failed=0;auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[train-mode-test] %s %s",ok?"PASS":"FAIL",name);};
    auto actor=[](int id,int team,Vec3 pos){TrainActor a;a.id=id;a.team=team;a.life=a.holdLife=1;a.alive=a.present=a.clearControlSight=true;a.pos=pos;return a;};
    const Vec3 console=trainControlPosition();
    const TrainActor blue=actor(1,0,{0,2.2f,110}),red=actor(2,1,{0,2.2f,-119});
    auto roster=[&](){return std::vector<TrainActor>{blue,red};};
    auto advance=[](TrainMatch& m,float seconds,std::vector<TrainActor>& actors){
        const int frames=(int)std::ceil(seconds/.05f);
        for(int i=0;i<frames&&!m.finished();i++){
            const float dt=std::min(.05f,seconds-i*.05f);if(dt<=0)break;
            for(auto& a:actors)if(a.holding)a.holdUntil=float(m.clock)+.3f;
            m.tick(dt,actors);
        }
    };
    TrainMatch m;m.reset(9);auto a=roster();
    m.tick(30,{blue});check("one-sided lobby waits without consuming the ten-minute clock",!m.started&&m.clock==0&&m.remaining()==600);
    m.tick(.1f,a);check("both represented teams start the constantly moving train",m.started&&m.speed()==TRAIN_SPEED&&m.clock>0);
    m.reset(10);a=roster();a[1].pos=console;a[1].holding=true;advance(m,3.05f,a);
    check("Red must operate the route wheel for three seconds",m.routeArmed&&m.routeProgress==1&&!m.finished());
    a[1].holding=false;a[1].pos=red.pos;advance(m,597.f,a);
    check("armed Red route crashes exactly at ten minutes",m.finished()&&m.winner==1&&m.outcome==TRAIN_CRASHED&&std::fabs(m.clock-600)<.00001&&m.speed()==0);
    const float endDistance=m.distance();m.tick(60,a);m.finish(0,TRAIN_BRAKED);
    check("results are immutable and travel stops at the result",m.winner==1&&m.outcome==TRAIN_CRASHED&&m.distance()==endDistance);
    m.reset(11);a=roster();m.tick(600,a);
    check("unarmed route reaches safety instead of awarding Red an idle victory",m.winner==0&&m.outcome==TRAIN_DIVERTED&&m.clock==600);
    m.reset(12);a=roster();a[0].pos=console;a[0].holding=true;advance(m,10.05f,a);
    check("ten seconds of valid Blue control applies the brakes and wins",m.winner==0&&m.outcome==TRAIN_BRAKED&&m.brake==1&&m.latched==1&&m.clock<10.1);

    m.reset(13);a=roster();a[0].pos=console;a[0].holding=true;advance(m,3.4f,a);
    check("Blue latches its first quarter of brake pressure",m.brake>.33f&&m.brake<.35f&&m.latched==.25f);
    a[0].holding=false;advance(m,12,a);
    check("abandoned pressure decays only to the last latched milestone",std::fabs(m.brake-.25f)<.00001f&&m.latched==.25f&&!m.finished());
    a[0].holding=true;advance(m,7.55f,a);
    check("a subsequent assault can finish from retained brake progress",m.outcome==TRAIN_BRAKED);
    m.reset(14);a=roster();a[1].pos=console;a[1].holding=true;advance(m,3.05f,a);
    a[1].pos=red.pos;a[1].holding=false;a[0].pos=console;a[0].holding=true;advance(m,4.6f,a);
    a[0].pos=blue.pos;a[0].holding=false;a[1].pos=console;a[1].holding=true;advance(m,5.1f,a);
    check("Red can vent partial pressure but cannot undo a latched quarter",m.routeArmed&&m.latched==.25f&&std::fabs(m.brake-.25f)<.00001f&&!m.finished());

    m.reset(15);a=roster();a[0].pos=console;a[0].holding=true;a[1].pos=console+Vec3(2.8f,0,0);advance(m,3,a);
    check("a visible nearby defender contests the controls without requiring F",m.contested&&m.brake==0&&m.operatorId==-1);
    a[1].clearControlSight=false;advance(m,1,a);
    check("a defender through a solid wall cannot contest braking",!m.contested&&m.brake>.09f);
    m.reset(16);a=roster();a[0].pos=console+Vec3(0,4,0);a[0].holding=true;advance(m,12,a);
    check("standing on the roof cannot operate controls through the ceiling",m.brake==0&&!m.finished());
    a[0].pos=console+Vec3(2.3f,0,0);advance(m,1,a);
    check("out-of-range interaction cannot operate the wheel",m.brake==0);
    a[0].pos=console;a[0].clearControlSight=false;advance(m,1,a);
    check("interaction through solid cover is rejected",m.brake==0);
    a[0].clearControlSight=true;a[0].protectedSpawn=true;advance(m,1,a);
    check("spawn-protected players cannot work the objective",m.brake==0);
    a[0].protectedSpawn=false;a[0].alive=false;advance(m,1,a);
    check("dead actors cannot work the objective",m.brake==0&&!m.finished());

    m.reset(17);a=roster();a[0].pos=console;a[0].holding=true;a[0].holdUntil=.2f;m.tick(10,a);
    check("stale held input cannot accumulate ten seconds of progress",m.brake<=.021f&&!m.finished());
    m.reset(18);a=roster();a[0].pos=console;a[0].holding=true;a[0].life=2;a[0].holdLife=1;advance(m,1,a);
    check("held input from the previous life is rejected",m.brake==0);
    m.reset(19);a=roster();a[0].pos=console;a[0].holding=true;a[0].holdUntil=100;m.tick(1,a);
    check("unbounded future input leases are rejected",m.brake==0);
    m.reset(20);a=roster();a[0].pos=console;a[0].holding=true;a.push_back(a[0]);advance(m,1,a);
    check("duplicate actor entries cannot accelerate a single control",m.brake>.099f&&m.brake<.101f);
    a.push_back(actor(3,0,console+Vec3(1,0,0)));a.back().holding=true;advance(m,1,a);
    check("multiple teammates do not stack braking speed",m.brake>.199f&&m.brake<.201f);

    m.reset(21);a=roster();m.tick(.1f,a);a[0].alive=false;a[1].alive=false;advance(m,30,a);
    check("simultaneous deaths preserve respawn time and never forfeit the match",!m.finished()&&m.clock>30&&m.missingTeam[0]==0&&m.missingTeam[1]==0);
    a[0].present=false;advance(m,14,a);check("temporary disconnect grants a fifteen-second reconnect window",!m.finished());
    a[0].present=true;advance(m,.1f,a);check("reconnection clears the disconnect timer",m.missingTeam[0]==0);
    a[0].present=false;advance(m,15.1f,a);check("a whole disconnected team eventually forfeits",m.winner==1&&m.outcome==TRAIN_FORFEIT);
    m.reset(22);a=roster();m.tick(.1f,a);a[0].present=a[1].present=false;advance(m,15.1f,a);
    check("an empty match aborts without inventing a winning team",m.winner==-1&&m.outcome==TRAIN_ABORTED);

    m.reset(23);a=roster();m.tick(590,a);m.routeArmed=true;m.routeProgress=1;a[0].pos=console;a[0].holding=true;advance(m,10,a);
    check("braking completed at exactly the deadline wins without overtime",m.winner==0&&m.outcome==TRAIN_BRAKED&&std::fabs(m.clock-600)<.001);
    m.reset(24);a=roster();m.tick(591,a);m.routeArmed=true;m.routeProgress=1;a[0].pos=console;a[0].holding=true;advance(m,10,a);
    check("an incomplete last-second attempt cannot run beyond the deadline",m.winner==1&&m.outcome==TRAIN_CRASHED&&m.clock==600&&m.brake<1);
    m.reset(25);a=roster();m.tick(-1,a);m.tick(std::numeric_limits<float>::quiet_NaN(),a);m.tick(std::numeric_limits<float>::infinity(),a);
    check("invalid time steps cannot start or corrupt a round",!m.started&&m.clock==0&&m.brake==0);
    a[0].pos={std::numeric_limits<float>::infinity(),2.2f,-110};a[0].holding=true;advance(m,1,a);
    check("nonfinite actor positions cannot operate the objective",m.brake==0);
    m.reset(26);check("round reset clears progress, holds, outcome and disconnect state",m.epoch==26&&!m.started&&!m.routeArmed&&m.clock==0&&m.brake==0&&m.latched==0&&m.operatorId==-1&&m.winner==-1&&!m.finished());
    check("deterministic station, tunnel and bridge boundaries repeat",trainSectionAt(16)==TRAIN_STATION&&trainSectionAt(38)==TRAIN_OPEN&&trainSectionAt(58)==TRAIN_TUNNEL&&trainSectionAt(82)==TRAIN_OPEN&&trainSectionAt(100)==TRAIN_BRIDGE&&trainSectionAt(116)==TRAIN_OPEN&&trainSectionAt(178)==TRAIN_TUNNEL);
    m.clock=50;check("tunnel warning derives from the shared route clock",std::fabs(m.nextTunnel()-8)<.001f);m.clock=70;check("tunnel travel has zero remaining approach warning",m.nextTunnel()==0);
    logLine("[train-mode-test] %d passed, %d failed",passed,failed);return failed;
}
