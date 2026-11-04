#include "game.h"
#include "wooden_palace.h"
#include "level_kit.h"
#include "mapdef.h"
#include <cmath>
#include <cstring>
#include <chrono>

// Real physics/nav/world-ray regression coverage. Run with --palace-test --mute.
int runWoodenPalaceTests(Game& g) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok) {
        logLine("[palace-test] %s %s",ok?"PASS":"FAIL",name);ok?++passed:++failed;
    };
    const int oldMap=g.mapIndex,oldMode=g.gameMode;
    const GameState oldState=g.state;
    const PlayerState oldPlayer=g.player;
    g.mapIndex=woodenPalaceMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();
    const MapDef& d=mapDef(g.mapIndex);
    const PvpRules* rules=pvpRulesForMap(d.id);
    check("registry, bounds and ordinary game-mode support",g.mapIndex>=0&&d.bounds.maxX-d.bounds.minX>=200.f&&
          d.bounds.maxZ-d.bounds.minZ>=150.f&&(d.modes&MM_COOP_ALL)==MM_COOP_ALL);
    bool allModes=rules!=nullptr;
    if(rules)for(int mode=0;mode<PVP_COUNT;mode++)allModes=allModes&&(rules->supports(mode)==(mode!=PVP_HUNT&&mode!=PVP_TRAIN));
    check("authored rules preserve ordinary PvP including Castel and WWII while excluding unauthored Hunt",allModes);
    bool safe=rules&&rules->castleAuthored,flags=true;
    for(int team=0;team<2;team++) {
        const auto& spawns=team?d.teamB:d.teamA;
        safe=safe&&spawns.size()>=8;
        for(const Vec3& p:spawns)safe=safe&&WoodenPalace::insideCastle(p,team)&&
            !g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,.5f);
        Vec3 f=WoodenPalace::flag(team);
        flags=flags&&!g.circleBlocked(f.x,f.z,f.y,.34f,1.8f,.5f)&&
            std::fabs(g.groundHeightAt(f.x,f.z,.34f,f.y,.5f)-15.f)<.01f;
    }
    check("all team spawns are clear and inside their own ground-floor safe room",safe);
    check("both fourth-floor flag circles have a real supporting floor and standing clearance",flags);
    int visibleSpawns=0;
    for(const Vec3& a:d.teamA)for(const Vec3& b:d.teamB)
        if(g.lineOfSight(a+Vec3(0,1.6f,0),b+Vec3(0,1.6f,0)))++visibleSpawns;
    check("opposing team spawn rooms never see each other",visibleSpawns==0);

    auto reach=[&](const Vec3& from,const Vec3& to) {
        std::vector<Vec3> path;
        int expanded=0;const auto started=std::chrono::steady_clock::now();
        bool ok=g.nav.findPath(from,to,path,&expanded)&&!g.nav.lastPathPartial()&&!path.empty();
        const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        if(ok)ok=length(path.back()-to)<1.2f;
        if(!ok||expanded>25000)logLine("[palace-test] route (%.1f,%.1f,%.1f)->(%.1f,%.1f,%.1f), complete=%d partial=%d expanded=%d cost=%.2fms",
            from.x,from.y,from.z,to.x,to.y,to.z,ok?1:0,(int)g.nav.lastPathPartial(),expanded,ms);
        return ok;
    };
    // A global query deliberately retains the engine's per-search work cap.
    // Production Castel bots use architectural legs, so validate the entire
    // connected journey the same way instead of requiring an unbounded A* scan.
    for(int team=0;team<2;team++) {
        const Vec3 spawn=(team?d.teamB:d.teamA).front();
        reach(spawn,WoodenPalace::flag(team));
        reach(spawn,WoodenPalace::flag(1-team));
        reach(WoodenPalace::flag(1-team),WoodenPalace::flag(team));
    }
    auto ascent=[&](std::vector<Vec3>& route,int team,int stairs) {
        const float s=WoodenPalace::side(team),z=stairs?30.f:-30.f,outer=stairs?35.f:-35.f;
        route.push_back({s*78.8f,0,z});
        for(int floor=1;floor<4;floor++) {
            const float y=floor*5.f;
            route.push_back({s*68.54f,y,z});
            if(floor<3) {
                route.push_back({s*66.f,y,z});route.push_back({s*66.f,y,outer});
                route.push_back({s*79.f,y,outer});route.push_back({s*78.8f,y,z});
            }
        }
        route.push_back(WoodenPalace::flag(team));
    };
    auto descent=[&](std::vector<Vec3>& route,int team,int stairs) {
        const float s=WoodenPalace::side(team),z=stairs?30.f:-30.f,outer=stairs?35.f:-35.f;
        route.push_back({s*68.54f,15,z});
        for(int floor=2;floor>=0;floor--) {
            const float y=floor*5.f;
            route.push_back({s*78.8f,y,z});
            if(floor>0) {
                route.push_back({s*79.f,y,outer});route.push_back({s*66.f,y,outer});
                route.push_back({s*66.f,y,z});route.push_back({s*68.54f,y,z});
            }
        }
    };
    auto crossYard=[&](std::vector<Vec3>& route,int fromTeam,int stairs) {
        const float s=WoodenPalace::side(fromTeam),z=stairs?30.f:-30.f;
        route.push_back({s*47.f,0,z});route.push_back({s*38.f,0,z});
        route.push_back({-s*38.f,0,z});route.push_back({-s*47.f,0,z});
    };
    int routeLegs=0,failedLegs=0,completeRoutes=0;
    auto walkSegment=[&](Vec3& position,const Vec3& goal) {
        const Vec3 start=position;Vec3 delta=goal-start;delta.y=0;
        const int steps=std::max(1,(int)std::ceil(length(delta)/.06f));
        for(int step=1;step<=steps;step++) {
            Vec3 wanted=start+delta*((float)step/steps);
            const float beforeY=position.y;
            g.moveCircle(position,.34f,{wanted.x-position.x,0,wanted.z-position.z},1.8f,.5f);
            position.y=g.groundHeightAt(position.x,position.z,.34f,position.y,.5f);
            if(std::fabs(position.x-wanted.x)>.09f||std::fabs(position.z-wanted.z)>.09f||
               beforeY-position.y>1.21f||g.circleBlocked(position.x,position.z,position.y,.34f,1.8f,.5f)) {
                logLine("[palace-test] physical route obstruction at(%.3f,%.3f,%.3f), wantedXZ(%.3f,%.3f)",
                    position.x,position.y,position.z,wanted.x,wanted.z);
                return false;
            }
        }
        return std::fabs(position.y-goal.y)<.6f;
    };
    auto connectedRoute=[&](const Vec3& from,const std::vector<Vec3>& goals) {
        Vec3 cursor=from;bool good=true;
        for(const Vec3& goal:goals) {
            std::vector<Vec3> path;int expanded=0;++routeLegs;
            bool complete=g.nav.findPath(cursor,goal,path,&expanded)&&!g.nav.lastPathPartial()&&!path.empty();
            complete=complete&&length(path.back()-goal)<.8f;
            // Every returned segment must be physically walkable. NavGrid::los
            // uses a conservative .55m sampled rise: two .278m palace risers
            // in one .5m cell can fail that shortcut despite valid graph edges.
            // Replay the actual hull at 6cm intervals, just as movement does.
            // The next
            // query starts at the previous query's actual endpoint, with no
            // teleport between landings, floors, castle doors or flag rooms.
            Vec3 walked=cursor;
            if(complete)for(const Vec3& p:path){if(!walkSegment(walked,p)){complete=false;break;}}
            if(!complete) {
                ++failedLegs;good=false;
                Vec3 end=path.empty()?cursor:path.back();
                logLine("[palace-test] broken route leg (%.2f,%.2f,%.2f)->(%.2f,%.2f,%.2f), partial=%d expanded=%d points=%d endpoint=(%.2f,%.2f,%.2f)",
                    cursor.x,cursor.y,cursor.z,goal.x,goal.y,goal.z,(int)g.nav.lastPathPartial(),expanded,(int)path.size(),end.x,end.y,end.z);
                break;
            }
            cursor=walked;
        }
        if(good)++completeRoutes;
    };
    for(int team=0;team<2;team++) {
        const Vec3 spawn=(team?d.teamB:d.teamA).front();
        std::vector<Vec3> own;ascent(own,team,team);connectedRoute(spawn,own);
        std::vector<Vec3> enemy;crossYard(enemy,team,1-team);ascent(enemy,1-team,1-team);connectedRoute(spawn,enemy);
        std::vector<Vec3> home;descent(home,1-team,team);crossYard(home,1-team,team);ascent(home,team,team);
        connectedRoute(WoodenPalace::flag(1-team),home);
    }
    logLine("[palace-test] connected objective routes=%d/6 legs=%d failedLegs=%d (direct capped searches above are diagnostic)",
        completeRoutes,routeLegs,failedLegs);
    check("six complete connected routes reach own/enemy flags and return through real stair galleries",completeRoutes==6&&failedLegs==0);

    int walkFailures=0,headFailures=0,navFailures=0;
    const auto stairs=g_stairRecs;
    for(const StairRec& sr:stairs) {
        const Vec3 along(sr.dir==0?1.f:-1.f,0,0);
        Vec3 start=sr.foot-along*.8f,goal=sr.foot+along*(sr.run+sr.landing*.6f)+Vec3(0,sr.rise,0);
        g.player=PlayerState();g.player.pos=start;g.player.onGround=true;
        std::memset(g.keys,0,sizeof(g.keys));g.state=ST_PLAY;g.mouseDX=g.mouseDY=0;g.keys['W']=true;
        bool reached=false;
        for(int tick=0;tick<360;tick++) {
            Vec3 delta=goal-g.player.pos;
            g.player.yaw=std::atan2(-delta.x,-delta.z);
            g.updatePlayer(1.f/60.f);
            if(std::fabs(g.player.pos.x-goal.x)<.18f&&std::fabs(g.player.pos.z-goal.z)<.18f) {reached=true;break;}
        }
        g.keys['W']=false;for(int tick=0;tick<30;tick++)g.updatePlayer(1.f/60.f);
        if(!reached||!g.player.onGround||std::fabs(g.player.pos.y-goal.y)>.05f) {
            ++walkFailures;logLine("[palace-test] stair walk failed foot=(%.2f,%.2f,%.2f) end=(%.2f,%.2f,%.2f) targetY=%.2f",
                sr.foot.x,sr.foot.y,sr.foot.z,g.player.pos.x,g.player.pos.y,g.player.pos.z,goal.y);
        }
        if(!reach(start,goal))++navFailures;
        for(int step=1;step<=sr.steps;step++) {
            Vec3 p=sr.foot+along*(sr.tread*(step-.5f));p.y+=sr.rise*step/sr.steps;
            float hit=0;Vec3 normal;
            if(g.rayWorld(p+Vec3(0,.06f,0),{0,1,0},2.05f,hit,normal))++headFailures;
        }
        // The return gallery joins this landing to the next flight without
        // hopping a railing or falling through a stairwell floor cutout.
        if(sr.foot.y<10.f) {
            Vec3 next=sr.foot-along*.8f+Vec3(0,5.f,0);
            if(!reach(goal,next))++navFailures;
        }
    }
    check("twelve real stair flights walk to correct floor using updatePlayer",stairs.size()==12&&walkFailures==0);
    check("all stacked flights retain standing headroom above every tread",headFailures==0);
    check("both stair routes connect every floor and the next-flight return gallery",navFailures==0);

    int blockedWindows=0,windowCount=0;
    for(int floor=1;floor<4;floor++)for(float z:{-36.f,-24.f,-12.f,0.f,12.f,24.f,36.f}) {
        Vec3 a(-43.6f,floor*5.f+1.6f,z),b(43.6f,floor*5.f+1.6f,z);
        float hit=0;Vec3 normal;float dist=length(b-a);
        if(!g.lineOfSight(a,b)||g.rayWorld(a,(b-a)/dist,dist-.05f,hit,normal))++blockedWindows;
        ++windowCount;
    }
    check("all 42 opposing upper-floor sniper windows are open to vision and bullets",windowCount==21&&blockedWindows==0);

    bool roofs=true;
    for(int team=0;team<2;team++)for(float x:{44.f,55.f,72.f,86.f,94.f})for(float z:{-43.f,-30.f,0.f,30.f,43.f}) {
        float hit=0;Vec3 normal;
        const Vec3 p(WoodenPalace::side(team)*x,35.f,z);
        if(!g.rayWorld(p,{0,-1,0},35.f,hit,normal)||std::fabs(35.f-hit-WoodenPalace::roofY)>.03f)roofs=false;
    }
    check("continuous solid roofs cover both palaces including every stairwell",roofs);
    bool outdoor=woodenPalaceCourtyard({0,0,-12})&&woodenPalaceCourtyard({-30,0,55})&&
        !woodenPalaceCourtyard({-70,0,0})&&!woodenPalaceCourtyard({70,15,0})&&!woodenPalaceCourtyard({0,12,0});
    check("courtyard classification distinguishes ground outdoors from castle interiors",outdoor);
    bool anchors=true;
    for(const auto& h:WoodenPalace::hazards()) {
        anchors=anchors&&!g.circleBlocked(h.pos.x,h.pos.z,h.pos.y,.2f,.7f,.5f);
        for(const Vec3& p:d.teamA)anchors=anchors&&length(p-h.pos)>7.f;
        for(const Vec3& p:d.teamB)anchors=anchors&&length(p-h.pos)>7.f;
    }
    check("all 28 hazard anchors are on optional routes, clear of geometry and spawn rooms",anchors);
    logLine("[palace-test] %d passed, %d failed, stairs walk=%d headroom=%d nav=%d windows=%d",
        passed,failed,walkFailures,headFailures,navFailures,blockedWindows);
    std::memset(g.keys,0,sizeof(g.keys));g.player=oldPlayer;g.state=oldState;g.gameMode=oldMode;
    g.mapIndex=oldMap;g.buildLevel();return failed;
}
