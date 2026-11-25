#include "game.h"
#include "knockout.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

int runKnockoutTests(Game&){
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[knockout] %s %s",ok?"PASS":"FAIL",name);};
    KnockoutState wire;wire.epoch=5;wire.seq=1;wire.resetSerial=1;wire.waiting=false;wire.kickoff=0;wire.pos={3,2,-4};wire.vel={7,3,-5};
    KnockoutState decoded;const auto packet=knockoutEncode(wire);
    check("ball snapshot round-trips its position velocity and kickoff state",knockoutDecode(packet,5,decoded)&&length(decoded.pos-wire.pos)<.001f&&length(decoded.vel-wire.vel)<.001f&&!decoded.waiting&&decoded.kickoff==0);
    check("duplicate snapshots cannot restart interpolation or a goal animation",!knockoutDecode(packet,5,decoded));
    check("a previous round cannot inject its ball into a rematch",!knockoutDecode(packet,6,decoded));
    check("trailing network data is rejected",!knockoutDecode(packet+" junk",5,decoded));
    auto invalid=[&](KnockoutState bad){bad.seq=wire.seq+1;KnockoutState copy=decoded;return !knockoutDecode(knockoutEncode(bad),5,copy)&&length(copy.pos-decoded.pos)<.00001f&&copy.seq==decoded.seq;};
    auto bad=wire;bad.pos={41,1,0};check("out-of-arena network ball positions are rejected",invalid(bad));
    bad=wire;bad.vel={100,0,0};check("unbounded network ball velocity is rejected",invalid(bad));
    bad=wire;bad.pos.y=std::numeric_limits<float>::quiet_NaN();check("NaN cannot enter ball physics through a snapshot",invalid(bad));
    bad=wire;bad.kickoff=9;check("network kickoff time remains bounded",invalid(bad));
    bad=wire;bad.goalSerial=1;check("goal serial must agree with both goal totals",invalid(bad));
    bad=wire;bad.goals[0]=bad.goalSerial=1;bad.teamScore[0]=4;check("a five-point goal cannot arrive with fewer than five team points",invalid(bad));
    wire.seq=2;wire.goalSerial=1;wire.goals[0]=1;wire.teamScore[0]=5;wire.resetSerial=2;wire.pos={0,KNOCKOUT_BALL_RADIUS,0};wire.vel={};wire.kickoff=3;
    check("a goal reset snaps the replica to midfield instead of crossing the stadium",knockoutDecode(knockoutEncode(wire),5,decoded)&&length(decoded.renderPos-wire.pos)<.001f&&decoded.goalPulse==3);
    bad=wire;bad.seq=3;bad.goals[0]=bad.goalSerial=bad.teamScore[0]=0;check("an old goal count cannot overwrite newer score state",!knockoutDecode(knockoutEncode(bad),5,decoded));

    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();auto& g=*fixture;
    auto cleanup=[&](){g.pvpStop();g.net.leave();g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("knockout_stadium");
    if(!map){check("dedicated stadium exists",false);cleanup();return failed;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.enemies.clear();g.pvpBotCount=0;g.botRosterCustom=false;g.clearGameplayInput();
    check("stadium starts the real team mode",g.pvpStart(PVP_KNOCKOUT));
    const int local=g.pvpLocalId();
    for(int id:{local,70}){auto& p=g.pvpm.addPlayer(id,id==local?0:1,id==local?"BLUE":"RED");p.team=id==local?0:1;p.life=std::max(1,p.life);p.present=p.connected=p.alive=true;p.health=100;p.armor=0;p.protectUntil=0;p.pos={id==local?-17.f:17.f,0,id==local?-24.f:24.f};}
    g.player.pos=g.pvpm.find(local)->pos;g.player.health=100;g.spawnShield=0;g.pvpm.riotWaiting=false;g.knockoutUpdate(0);
    check("initial kickoff keeps the ball safe at midfield",g.knockoutWaiting()&&g.knockout.kickoff==3&&length(g.knockout.pos-Vec3(0,.85f,0))<.001f);
    g.knockoutBlast({0,.85f,-1},4.5f,local,1);
    check("rockets cannot move the ball during kickoff",length2(g.knockout.vel)==0);
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.005f);i++){g.pvpm.t+=.005f;g.knockoutUpdate(.005f);}};
    advance(3.05f);check("three-second kickoff releases the real ball",!g.knockoutWaiting()&&g.knockout.kickoff==0);
    Vec3 hit;
    check("a swept RPG segment hits the actual ball sphere",g.knockoutBallHit({0,.85f,-10},{0,.85f,10},hit)&&hit.z<-.8f&&hit.z> -1);
    check("a nearby rocket misses when its segment does not touch the ball",!g.knockoutBallHit({2,1,-10},{2,1,10},hit));
    g.knockoutBlast({0,.85f,-1},4.5f,local,2);const Vec3 impulse=g.knockout.vel;
    check("an actual host blast accelerates the ball toward the opposing goal",impulse.z>15&&impulse.y>0&&length(impulse)<=30.01f&&g.knockout.lastTouch==local);
    g.knockoutBlast({0,.85f,-1},4.5f,local,2);
    check("duplicate projectile detonation cannot boost the ball twice",length(g.knockout.vel-impulse)<.0001f);
    g.knockoutBlast({0,.85f,20},4.5f,local,3);
    check("a distant blast cannot move the ball",length(g.knockout.vel-impulse)<.0001f);
    const auto authoredColliders=g.colliders;const auto authoredRamps=g.ramps;
    g.ballisticWorld.clear();g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();
    auto ball=[&](const Vec3& pos,const Vec3& velocity){g.knockout.pos=g.knockout.renderPos=pos;g.knockout.vel=velocity;g.knockout.kickoff=0;g.knockout.waiting=false;g.pvpm.riotWaiting=false;g.knockout.unstickTime=0;};
    g.colliders.push_back({{-.2f,0,-2},{.2f,4,2}});g.buildCollisionGrid();ball({-2,.85f,0},{30,0,0});advance(.1f);
    check("maximum-speed ball cannot tunnel through a thin wall",g.knockout.pos.x< -1&&g.knockout.vel.x<0);
    ball({0,1,0},{});advance(.01f);
    check("embedded ball is depenetrated from solid geometry",std::fabs(g.knockout.pos.x)>1);
    g.colliders.clear();g.ramps.push_back({{0,0,0},{6,0,12},2,3});g.buildCollisionGrid();ball({0,2,0},{0,-5,0});advance(.2f);
    check("ball collides with the physical ramp surface",g.knockout.pos.y>1.5f);
    g.ramps.clear();g.buildCollisionGrid();ball({38.8f,4,0},{30,0,0});advance(.1f);
    check("round perimeter returns hard shots to the playable stadium",g.knockout.pos.x<=39.151f&&g.knockout.vel.x<0);
    ball({0,22.9f,0},{0,30,0});advance(.1f);
    check("high shots remain below the stadium containment net",g.knockout.pos.y<=23.151f&&g.knockout.vel.y<0);
    ball({4,1,0},{0,-10,0});advance(.1f);check("floor collision rebounds the ball without losing it underground",g.knockout.pos.y>=.849f);
    g.colliders.push_back({{-2,0,-2.2f},{2,4,-1.8f}});g.buildCollisionGrid();ball({0,.85f,0},{});g.knockoutBlast({0,.85f,-3},4.5f,local,4);
    check("solid cover blocks ball blast impulses",length2(g.knockout.vel)==0);
    g.colliders=authoredColliders;g.ramps=authoredRamps;g.buildCollisionGrid();
    ball({0,.85f,32.7f},{0,0,12});g.knockout.lastTouch=local;g.knockout.lastTouchTeam=0;g.knockout.touchAge=0;
    const int before=g.pvpm.teamScore[0],objectives=g.pvpm.find(local)->objective;
    advance(.2f);
    check("whole ball crossing the opponent goal awards five team points",g.pvpm.teamScore[0]==before+5&&g.knockout.goals[0]==1&&g.knockout.goalSerial==1&&g.pvpm.find(local)->objective==objectives+1);
    check("goal resets ball and velocity with a safe visible kickoff",g.knockout.kickoff>2.8f&&length(g.knockout.pos-Vec3(0,.85f,0))<.001f&&length2(g.knockout.vel)==0&&g.knockout.lastScorer==local);
    g.knockoutScoreGoal(0);check("goal cannot score again during its reset",g.pvpm.teamScore[0]==before+5&&g.knockout.goalSerial==1);
    advance(3.05f);ball({0,.85f,-32.7f},{0,0,-12});g.knockout.lastTouch=local;g.knockout.lastTouchTeam=0;g.knockout.touchAge=0;advance(.2f);
    check("own goal awards the opposing team and no personal goal credit",g.knockout.goals[1]==1&&g.pvpm.teamScore[1]==5&&g.knockout.lastScorer==-1&&g.pvpm.find(local)->objective==objectives+1);
    advance(3.05f);const int goals=g.knockout.goalSerial;ball({10,.85f,32.7f},{0,0,12});advance(.4f);
    check("shots outside goal posts do not score",g.knockout.goalSerial==goals);
    ball({0,6,32.7f},{0,0,12});advance(.2f);check("shots over the crossbar do not score",g.knockout.goalSerial==goals);
    ball({0,.85f,0},{});g.pvpm.find(70)->connected=false;g.knockoutScoreGoal(0);
    check("a disconnect between ticks cannot create a phantom goal",g.knockout.goalSerial==goals&&g.knockout.kickoff==0);
    g.pvpm.find(70)->connected=true;
    g.knockout.projectileFloor=50;g.knockoutBlast({0,.85f,-1},4.5f,local,49);
    check("a rocket launched before the goal cannot move the next kickoff ball",length2(g.knockout.vel)==0);
    g.knockoutBlast({0,.85f,-1},4.5f,local,50);
    check("new post-kickoff rockets can still interact with the ball",g.knockout.vel.z>10);
    ball({0,.85f,0},{4,0,0});g.pvpm.riotWaiting=true;const Vec3 stopped=g.knockout.pos;advance(.5f);
    check("missing opposing team freezes the ball and kickoff clock",g.knockout.waiting&&length(g.knockout.pos-stopped)<.001f);
    g.pvpm.riotWaiting=false;advance(.1f);check("returning opposition resumes ball motion",!g.knockout.waiting&&g.knockout.pos.x>stopped.x+.1f);
    ball({std::numeric_limits<float>::infinity(),3,0},{});advance(.01f);
    check("invalid state safely recovers at midfield",std::isfinite(g.knockout.pos.x)&&length(g.knockout.pos-Vec3(0,.85f,0))<.001f&&g.knockout.kickoff>0);
    advance(3.05f);ball({0,.85f,0},{26,15,8});bool contained=true;
    for(int frame=0;frame<120*30;frame++){g.knockoutUpdate(1.f/120);const auto& p=g.knockout.pos;contained&=std::isfinite(p.x+p.y+p.z)&&p.x*p.x+p.z*p.z<40*40&&p.y>=.849f&&p.y<24;}
    check("thirty seconds of full stadium collisions retain a finite recoverable ball",contained);
    g.pvpm.over=true;ball({0,.85f,0},{10,0,0});const Vec3 ended=g.knockout.pos;advance(.5f);
    check("finished match cannot move or score its ball",length(g.knockout.pos-ended)<.001f&&g.knockoutWaiting());
    g.pvpStop();g.pvpStart(PVP_KNOCKOUT);g.knockoutUpdate(0);
    check("rematch clears goals and resets kickoff and projectile history",g.knockout.goalSerial==0&&g.knockout.goals[0]==0&&g.knockout.goals[1]==0&&g.knockout.blasts.empty()&&g.knockout.kickoff==3);
    g.pvpStop();check("leaving the mode disables ball interaction",!g.knockoutOn()&&!g.knockoutBallHit({0,1,-5},{0,1,5},hit));
    cleanup();logLine("[knockout] ---- %d pass, %d fail ----",passed,failed);return failed;
}
