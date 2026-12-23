#include "game.h"
#include "train_environment.h"
#include <cmath>
#include <memory>

int runTrainGameTests(Game&){
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[train-game] %s %s",ok?"PASS":"FAIL",name);};
    struct Restore {prog::Profile profile=prog::g_prof;Settings settings=g_set;bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;~Restore(){prog::g_prof=profile;g_set=settings;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;}} restore;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    const int map=trainMapId();check("The Train map is registered for real Game integration",map>=0);
    if(map<0)return fail;
    g.mapIndex=map;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.demo=false;g.pvpBotCount=0;g.clearGameplayInput();
    const int local=g.pvpLocalId(),opponent=20;
    auto reset=[&](int side){
        g.pvpStop();g.net.setPreferredTeam(side);g.state=ST_PLAY;g.clearGameplayInput();
        if(!g.pvpStart(PVP_TRAIN))return false;
        g.pvpm.addPlayer(opponent,1-side,"TRAIN OPPONENT");g.pvpm.spawnNow(opponent,[&](const Vec3& a,const Vec3& b){return g.lineOfSight(a,b);});
        for(auto& p:g.pvpm.pl)p.protectUntil=0;
        g.spawnShield=0;g.trainUpdate(.001f);return true;
    };
    auto place=[&](int id,const Vec3& p){if(auto* actor=g.pvpm.find(id))actor->pos=p;if(id==local){g.player.pos=p;g.player.vel={};g.player.onGround=true;}};
    auto advanceControl=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f)&&!g.train.finished();i++)g.trainUpdate(.02f);};
    auto advanceGame=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++){g.frameTime=.02f;g.update(.02f);}};
    const bool started=reset(0);
    check("ordinary PvP lifecycle starts Train with Blue at rear and Red at front",started&&g.trainOn()&&g.train.started&&TrainLayout::insideHome(g.player.pos,0)&&g.pvpm.find(opponent)&&TrainLayout::insideHome(g.pvpm.find(opponent)->pos,1));
    if(!started){g.pvpStop();return fail;}
    const Vec3 console=trainControlPosition();
    place(local,console);check("authored locomotive collision allows actual control access",g.trainCanUseControl(local));
    g.keys['F']=true;advanceControl(2.6f);
    check("real F input latches one quarter of emergency braking",g.train.brake>=.25f&&g.train.brake<.28f&&g.train.latched==.25f);
    g.keys['F']=false;advanceControl(5);
    check("releasing F stops accumulation and preserves the locked stage",g.train.brake==.25f&&g.train.latched==.25f);
    place(local,console+Vec3(0,4,0));g.keys['F']=true;advanceControl(.5f);
    check("a roof player cannot operate through the locomotive ceiling",!g.trainCanUseControl(local)&&g.train.brake==.25f);
    place(local,console+Vec3(0,0,3));advanceControl(.5f);
    check("distant F input cannot operate the front control",!g.trainCanUseControl(local)&&g.train.brake==.25f);
    place(local,console+Vec3(1.2f,0,0));const size_t colliders=g.colliders.size();
    g.colliders.push_back({console+Vec3(.45f,.9f,-.55f),console+Vec3(.7f,2,.55f)});g.buildCollisionGrid();advanceControl(.5f);
    check("solid map collision blocks nearby F input through a wall",!g.trainCanUseControl(local)&&g.train.brake==.25f);
    g.colliders.resize(colliders);g.buildCollisionGrid();place(local,console);
    place(opponent,console+Vec3(2.8f,0,0));advanceControl(.5f);
    check("nearby visible defender contests actual map controls",g.train.contested&&g.train.brake==.25f);
    place(opponent,{0,TrainLayout::deckY,-121});advanceControl(7.55f);
    check("completing real F braking ends match with a shared Blue victory",g.train.outcome==TRAIN_BRAKED&&g.pvpm.over&&g.pvpm.winnerTeam==0&&g.pvpm.teamScore[0]==1);

    check("Red can be selected for a fresh round",reset(1)&&TrainLayout::insideHome(g.player.pos,1));
    place(local,console);g.keys['F']=true;advanceControl(3.1f);g.keys['F']=false;
    check("Red operating the real wheel arms the dead-end route",g.train.routeArmed&&g.train.routeProgress==1);
    g.trainUpdate(600);
    check("accelerated host simulation crashes at600 without PvP kill-score ending early",g.train.outcome==TRAIN_CRASHED&&g.train.clock==600&&g.pvpm.over&&g.pvpm.winnerTeam==1);
    reset(0);g.trainUpdate(600);
    check("unarmed train takes the safe route at the same hard deadline",g.train.outcome==TRAIN_DIVERTED&&g.pvpm.winnerTeam==0);

    reset(0);const Vec3 roof(2,TrainLayout::roofY,-30);AirStrike strike;strike.pos=roof;strike.owner=opponent;strike.team=1;
    g.train.clock=1;
    check("air support can reach an exposed carriage roof in open country",g.airExposed(strike,roof));
    g.train.clock=70;
    check("moving tunnel ceiling protects that same roof from air support",!g.airExposed(strike,roof));
    float hit=0;Vec3 normal;
    check("shared moving tunnel geometry blocks real upward collision rays",g.trainEnvironmentRay(roof+Vec3(0,1.75f,0),{0,1,0},160,hit,normal)&&hit>0&&hit<5&&normal.y<0);
    g.train.clock=100;
    check("air access returns after the train leaves the tunnel",g.airExposed(strike,roof));

    // Exercise production ordnance updates, not just the exposure predicate.
    // Both combatants remain in their remote home cars throughout the blasts.
    auto bombFixture=[&](int id,float targetY){
        AirStrike s;s.id=id;s.owner=local;s.team=0;s.life=g.pvpAppliedLife;s.gunship=s.planned=true;s.receivedMask=(1<<AIR_BOMB_COUNT)-1;s.pos=roof;
        auto& b=s.bombs[0];b.valid=true;b.release={roof.x,20,roof.z};b.velocity={};b.target={roof.x,targetY,roof.z};
        b.normal={0,1,0};b.impact=b.target;b.flightTime=std::sqrt(2*(20-targetY)/AIR_BOMB_GRAVITY);b.releaseAt=1;b.impactAt=b.releaseAt+b.flightTime;
        return s;
    };
    AirStrike incoming=bombFixture(8001,TrainLayout::roofY);
    const float ceilingCrossing=1+std::sqrt(2*(20-11.f)/AIR_BOMB_GRAVITY);
    incoming.age=ceilingCrossing-.04f;g.air.strikes={incoming};g.train.clock=70;g.airUpdate(.08f);
    check("actual falling C130 bomb hits a newly arrived tunnel ceiling and revises its impact",g.air.strikes.size()==1&&g.air.strikes[0].bombs[0].revision>0&&g.air.strikes[0].requiredRevisions[0]==g.air.strikes[0].bombs[0].revision&&std::fabs(g.air.strikes[0].bombs[0].impact.y-11.04f)<.08f&&(g.air.strikes[0].impactMask&1)&&g.player.health>0&&g.pvpm.find(opponent)->alive);

    AirStrike departed=bombFixture(8002,11.f);departed.bombs[0].impact.y=11.04f;departed.age=departed.bombs[0].impactAt-.04f;
    g.air.strikes={departed};g.train.clock=100;g.airUpdate(.08f);
    check("departed tunnel surface cannot cause a midair explosion at its old planned impact",g.air.strikes.size()==1&&g.air.strikes[0].bombs[0].revision>0&&std::fabs(g.air.strikes[0].bombs[0].impact.y-(TrainLayout::roofY+.04f))<.08f&&g.air.strikes[0].bombs[0].impactAt>g.air.strikes[0].age&&!(g.air.strikes[0].impactMask&1)&&!(g.air.strikes[0].cancelMask&1));
    for(int i=0;i<40&&!g.air.strikes.empty()&&!(g.air.strikes[0].impactMask&1);i++)g.airUpdate(.02f);
    check("continued bomb flight reaches the real carriage roof and detonates there once",g.air.strikes.size()==1&&(g.air.strikes[0].impactMask&1)&&g.air.strikes[0].impacts==1&&std::fabs(g.air.strikes[0].bombs[0].impact.y-(TrainLayout::roofY+.04f))<.08f&&g.player.health>0&&g.pvpm.find(opponent)->alive);

    reset(0);const int oldLife=g.pvpAppliedLife;place(local,{8.5f,TrainLayout::deckY,0});g.trainUpdate(.02f);
    check("falling off the moving hull kills the real player exactly once",g.state==ST_DEAD&&!g.pvpm.find(local)->alive&&g.pvpm.find(local)->deaths==1);
    g.trainUpdate(.02f);check("repeated fall checks cannot duplicate deaths",g.pvpm.find(local)->deaths==1);
    advanceGame(1.8f);
    check("fall death retains the full two-second respawn delay",g.state==ST_DEAD&&g.pvpAppliedLife==oldLife);
    advanceGame(.4f);
    check("fall death waits for manual input after the cooldown",g.state==ST_DEAD&&g.pvpAppliedLife==oldLife);
    g.inputKey(VK_SPACE,true,false);advanceGame(.02f);
    g.inputKey(VK_SPACE,false,false);g.pressed[VK_SPACE]=false;advanceGame(.1f);
    check("one Space tap returns Blue to rear home in a new life",g.state==ST_PLAY&&g.pvpAppliedLife>oldLife&&TrainLayout::insideHome(g.player.pos,0));
    const Vec3 botGoal=g.trainBotGoal(local,{0,TrainLayout::deckY,110});
    check("bot navigation breaks the train push into reachable forward segments",botGoal.z<110&&botGoal.z>=85&&botGoal.y==TrainLayout::deckY);
    g.pvpStop();check("stopping Train clears objective state and leaves no active match",!g.trainOn()&&!g.train.started&&g.train.clock==0&&g.trainRt.leases.empty());
    check("the Train map also supports ordinary Team Deathmatch",g.pvpStart(PVP_TDM)&&!g.trainOn());
    g.trainUpdate(30);check("Train objectives never activate in another PvP mode",!g.train.started&&g.train.clock==0);
    g.pvpStop();
    logLine("[train-game] ---- %d pass, %d fail ----",pass,fail);return fail;
}
