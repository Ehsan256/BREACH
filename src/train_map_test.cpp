#include "game.h"
#include "train_layout.h"
#include "level_kit.h"
#include "mapdef.h"
#include <cmath>
#include <cstring>

// Real movement/collision coverage for the authored train. No fabricated nav or
// geometry substitutes: these are the same hulls, steps and rays used in play.
int runTrainMapTests(Game& g) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok) {
        logLine("[train-map-test] %s %s",ok?"PASS":"FAIL",name);ok?++passed:++failed;
    };
    const int oldMap=g.mapIndex,oldMode=g.gameMode;
    const GameState oldState=g.state;
    const PlayerState oldPlayer=g.player;
    g.mapIndex=trainMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();
    const MapDef& d=mapDef(g.mapIndex);
    const PvpRules* r=pvpRulesForMap(g.mapIndex);
    check("registered 256m twelve-car map supports The Train, practice and ordinary PvP",
        g.mapIndex>=0&&r&&r->trainAuthored&&r->supports(PVP_TRAIN)&&r->supports(PVP_TDM)&&r->supports(PVP_FFA)&&
        (d.modes&MM_PRACTICE)&&TrainLayout::carMax(11)-TrainLayout::carMin(0)==256.f);

    bool spans=true;
    for(int i=0;i<12;i++) {
        spans=spans&&TrainLayout::carAt(TrainLayout::carCenter(i))==i;
        if(i<11)spans=spans&&TrainLayout::carMax(i)==TrainLayout::carMin(i+1);
    }
    check("all carriage spans join exactly with no coupler gaps",spans);

    auto clearStanding=[&](const Vec3& p) {
        return !g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,.5f)&&
            std::fabs(g.groundHeightAt(p.x,p.z,.34f,p.y,.5f)-p.y)<.04f;
    };
    bool homes=true,ffa=true;
    for(int team=0;team<2;team++) {
        const auto& list=team?d.teamB:d.teamA;
        homes=homes&&list.size()>=8;
        for(const Vec3& p:list) {
            bool ok=TrainLayout::insideHome(p,team)&&clearStanding(p)&&!TrainLayout::insideHome(p,1-team);
            if(!ok)logLine("[train-map-test] obstructed home team=%d at %.2f %.2f %.2f",team,p.x,p.y,p.z);
            homes=homes&&ok;
        }
    }
    for(const Vec3& p:d.ffaSpawns) {
        bool ok=clearStanding(p);ffa=ffa&&ok;
        if(!ok)logLine("[train-map-test] obstructed FFA at %.2f %.2f %.2f",p.x,p.y,p.z);
    }
    check("all 16 team spawn candidates stand clear inside their own home",homes);
    check("every ordinary FFA spawn stands on a real deck or roof",ffa&&d.ffaSpawns.size()>=12);
    bool spawnSight=false,redControlSight=false;
    for(const Vec3& a:d.teamA)for(const Vec3& b:d.teamB)
        spawnSight=spawnSight||g.lineOfSight(a+Vec3(0,1.6f,0),b+Vec3(0,1.6f,0));
    for(const Vec3& b:d.teamB)
        redControlSight=redControlSight||g.lineOfSight(b+Vec3(0,1.6f,0),TrainLayout::control()+Vec3(0,1.6f,0));
    check("spawn bulkheads block opposing homes and protected Red views of the brake controls",!spawnSight&&!redControlSight);
    check("brake interaction position has standing clearance and a supporting deck",clearStanding(TrainLayout::control()));

    int samples=0;
    auto walkSegment=[&](Vec3& position,const Vec3& goal) {
        const Vec3 start=position;Vec3 delta=goal-start;delta.y=0;
        const int steps=std::max(1,(int)std::ceil(length(delta)/.06f));
        for(int step=1;step<=steps;step++) {
            Vec3 wanted=start+delta*((float)step/steps);
            float beforeY=position.y;
            g.moveCircle(position,.34f,{wanted.x-position.x,0,wanted.z-position.z},1.8f,.5f);
            position.y=g.groundHeightAt(position.x,position.z,.34f,position.y,.5f);
            ++samples;
            if(std::fabs(position.x-wanted.x)>.09f||std::fabs(position.z-wanted.z)>.09f||
               beforeY-position.y>.51f||g.circleBlocked(position.x,position.z,position.y,.34f,1.8f,.5f)) {
                logLine("[train-map-test] blocked physical route from(%.2f,%.2f,%.2f) to(%.2f,%.2f,%.2f) at(%.3f,%.3f,%.3f) wanted(%.3f,%.3f)",
                    start.x,start.y,start.z,goal.x,goal.y,goal.z,position.x,position.y,position.z,wanted.x,wanted.z);
                return false;
            }
        }
        return std::fabs(position.y-goal.y)<.05f;
    };
    auto walkRoute=[&](Vec3 p,const std::vector<Vec3>& goals) {
        for(const Vec3& goal:goals)if(!walkSegment(p,goal))return false;
        return true;
    };
    const float y=TrainLayout::deckY,ry=TrainLayout::roofY;
    const Vec3 start=d.teamA.front();
    std::vector<Vec3> mainRoute={{-2.6f,y,108.7f},{0,y,108.7f}};
    for(int car:{8,5,2}) {
        const float c=TrainLayout::carCenter(car),offset=car%2?-1.15f:1.15f;
        mainRoute.push_back({0,y,c+5.3f});mainRoute.push_back({offset,y,c+4.3f});
        mainRoute.push_back({offset,y,c+1.4f});mainRoute.push_back({0,y,c+.6f});
    }
    mainRoute.push_back(TrainLayout::control());
    bool central=walkRoute(start,mainRoute);
    check("Blue can walk from its protected home through every carriage to the controls",central);
    bool sides=true;
    for(int side:{-1,1}) {
        std::vector<Vec3> route={{-2.6f,y,108.7f},{0,y,108.7f},{0,y,104.f},{side*4.8f,y,104.f}};
        for(int car:{8,5,2}) {
            const float c=TrainLayout::carCenter(car);
            route.push_back({side*4.8f,y,c+8.5f});route.push_back({side*5.4f,y,c+8.5f});
            route.push_back({side*5.4f,y,c+6.6f});route.push_back({side*4.8f,y,c+6.6f});
        }
        route.push_back({side*4.8f,y,-108.f});route.push_back({0,y,-108.f});route.push_back(TrainLayout::control());
        bool ok=walkRoute(start,route);
        sides=sides&&ok;
    }
    check("both continuous side catwalk routes enter the controls independently",sides);
    bool longSight=false;
    for(float x:{-4.8f,0.f,4.8f})
        longSight=longSight||g.lineOfSight({x,y+1.6f,96.f},{x,y+1.6f,-96.f});
    check("authored cover breaks all three full-length deck firing lines",!longSight);
    bool redExits=true;
    for(int side:{-1,1}) {
        const Vec3 p(side*2.5f,y,-120.f);
        bool ok=walkRoute(p,{{side*2.6f,y,-114.7f},{0,y,-114.7f},{0,y,-112.5f},
            {side*1.65f,y,-112.5f},{side*1.65f,y,-110.f},TrainLayout::control()});
        redExits=redExits&&ok;
    }
    check("Red has two physically walkable exits around the protected-home baffles",redExits);

    auto navRoute=[&](Vec3 cursor,const std::vector<Vec3>& goals) {
        for(const Vec3& goal:goals) {
            std::vector<Vec3> path;int expanded=0;
            bool ok=g.nav.findPath(cursor,goal,path,&expanded)&&!g.nav.lastPathPartial()&&!path.empty();
            if(ok)ok=length(path.back()-goal)<.8f;
            if(ok)for(const Vec3& point:path)if(!walkSegment(cursor,point)){ok=false;break;}
            if(!ok) {
                logLine("[train-map-test] bot route failed towards %.2f %.2f %.2f, partial=%d expanded=%d points=%d",
                    goal.x,goal.y,goal.z,(int)g.nav.lastPathPartial(),expanded,(int)path.size());return false;
            }
        }
        return true;
    };
    std::vector<Vec3> advance;
    for(float z=97.f;z>=-103.f;z-=20.f)advance.push_back({0,y,z});
    advance.push_back(TrainLayout::control());
    check("Blue bot navigation completes the whole push in physical twenty-metre legs",navRoute(start,advance));
    check("Red bot navigation exits its home and reaches the controls",navRoute(d.teamB.front(),{TrainLayout::control()}));

    // Follow the roof's staggered cover channels from the rear guard to the
    // front roof staircase, then actually descend and continue to the brakes.
    std::vector<Vec3> roofRoute;
    for(int car=11;car>=1;car--) {
        const float c=TrainLayout::carCenter(car);
        if(!TrainLayout::openCar(car)&&car!=11) {
            const float offset=car%2?-1.1f:1.1f;
            roofRoute.push_back({0,ry,c+7.f});
            roofRoute.push_back({offset,ry,c+5.3f});
            roofRoute.push_back({offset,ry,c+2.f});
            roofRoute.push_back({0,ry,c-1.f});
        }
        if(car>1)roofRoute.push_back({0,ry,TrainLayout::carMin(car)+1.2f});
    }
    const Vec3 frontStair=TrainLayout::stairFoot(1);
    roofRoute.push_back({0,ry,frontStair.z+TrainLayout::stairRun+TrainLayout::stairLanding+.55f});
    roofRoute.push_back({frontStair.x,ry,frontStair.z+TrainLayout::stairRun+TrainLayout::stairLanding+.55f});
    roofRoute.push_back({frontStair.x,ry,frontStair.z+TrainLayout::stairRun+TrainLayout::stairLanding*.5f});
    roofRoute.push_back(frontStair-Vec3(0,0,.8f));
    roofRoute.push_back({0,y,frontStair.z-.8f});
    roofRoute.push_back(TrainLayout::control());
    check("rear-to-front roof path crosses all freight gantries and descends to the objective",walkRoute({0,ry,124.f},roofRoute));

    int stairFailures=0,headFailures=0;
    const auto stairs=g_stairRecs;
    for(const StairRec& sr:stairs) {
        const Vec3 along(0,0,1);
        const Vec3 begin=sr.foot-along*.8f,goal=sr.foot+along*(sr.run+sr.landing*.6f)+Vec3(0,sr.rise,0);
        g.player=PlayerState();g.player.pos=begin;g.player.onGround=true;
        std::memset(g.keys,0,sizeof(g.keys));g.state=ST_PLAY;g.mouseDX=g.mouseDY=0;g.keys[g_set.key[ACT_FORWARD]]=true;
        bool reached=false;
        for(int tick=0;tick<360;tick++) {
            Vec3 delta=goal-g.player.pos;g.player.yaw=std::atan2(-delta.x,-delta.z);
            g.updatePlayer(1.f/60.f);
            if(std::fabs(g.player.pos.x-goal.x)<.18f&&std::fabs(g.player.pos.z-goal.z)<.18f){reached=true;break;}
        }
        g.keys[g_set.key[ACT_FORWARD]]=false;for(int tick=0;tick<30;tick++)g.updatePlayer(1.f/60.f);
        if(!reached||!g.player.onGround||std::fabs(g.player.pos.y-goal.y)>.05f) {
            ++stairFailures;logLine("[train-map-test] actual stair walking failed at %.2f %.2f %.2f",g.player.pos.x,g.player.pos.y,g.player.pos.z);
        }
        for(int step=1;step<=sr.steps;step++) {
            Vec3 p=sr.foot+along*(sr.tread*(step-.5f));p.y+=sr.rise*step/sr.steps;
            float hit=0;Vec3 normal;
            if(g.rayWorld(p+Vec3(0,.06f,0),{0,1,0},2.05f,hit,normal))++headFailures;
        }
    }
    check("all four stair flights climb to the roof through updatePlayer without jumping",stairs.size()==4&&stairFailures==0);
    check("all 60 stair treads retain full standing headroom",headFailures==0);

    bool exterior=true,roofs=true;
    for(float z:{-110.f,-50.f,10.f,70.f,110.f})for(float x:{-7.f,7.f})
        exterior=exterior&&g.groundHeightAt(x,z,.34f,y,.5f)<TrainLayout::fallY;
    for(int car:{2,5,8}) {
        float hit=0;Vec3 normal;
        // Start below the moving tunnel ceiling so this specifically measures
        // the authored carriage cover, regardless of the scenery clock.
        roofs=roofs&&g.rayWorld({0,ry+2.5f,TrainLayout::carCenter(car)},{0,-1,0},3.f,hit,normal)&&std::fabs(2.5f-hit)<.05f;
    }
    check("off-train ground has no safe authored floor",exterior);
    check("enclosed carriage roofs provide real overhead collision cover",roofs);
    logLine("[train-map-test] %d passed, %d failed, physical movement samples=%d",passed,failed,samples);
    std::memset(g.keys,0,sizeof(g.keys));g.player=oldPlayer;g.state=oldState;g.gameMode=oldMode;
    g.mapIndex=oldMap;g.buildLevel();return failed;
}
