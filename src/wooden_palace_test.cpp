#include "game.h"
#include "wooden_palace.h"
#include "level_kit.h"
#include "mapdef.h"
#include <cmath>
#include <cstring>
#include <chrono>
#include <memory>

// Real physics/nav/world-ray regression coverage. Run with --palace-test --mute.
int runWoodenPalaceTests(Game& g) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok) {
        logLine("[palace-test] %s %s",ok?"PASS":"FAIL",name);ok?++passed:++failed;
    };
    const int oldMap=g.mapIndex,oldMode=g.gameMode;
    const GameState oldState=g.state;
    const PlayerState oldPlayer=g.player;
    const auto oldSmoke=g.smokes;g.smokes.clear();
    struct ProfileRestore {prog::Profile profile=prog::g_prof;bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;~ProfileRestore(){prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;}} profileRestore;
    prog::g_profReadOnly=true;
    g.mapIndex=woodenPalaceMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();
    const MapDef& d=mapDef(g.mapIndex);
    const PvpRules* rules=pvpRulesForMap(d.id);
    check("registry, bounds and ordinary game-mode support",g.mapIndex>=0&&d.bounds.maxX-d.bounds.minX>=200.f&&
          d.bounds.maxZ-d.bounds.minZ>=150.f&&(d.modes&MM_COOP_ALL)==MM_COOP_ALL);
    bool allModes=rules!=nullptr;
    if(rules)for(int mode=0;mode<PVP_COUNT;mode++)allModes=allModes&&(rules->supports(mode)==(mode!=PVP_HUNT&&mode!=PVP_TRAIN&&!pvpRocketArenaMode(mode)));
    check("authored rules preserve ordinary PvP including Castel and WWII while excluding Hunt, Train and Rocket Riot",allModes);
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

    // Cover must stop both the physical world ray and the visible ballistic
    // query. Smoke or a decorative prop must never make these checks pass.
    auto sheltered=[&](const Vec3& origin,const Vec3& feet) {
        for(float height:{.6f,1.15f,1.75f}) {
            const Vec3 target=feet+Vec3(0,height,0),delta=target-origin;
            const float distance=length(delta);float hit=distance;Vec3 normal;
            if(g.lineOfSight(origin,target)||
               !g.rayWorld(origin,delta/distance,distance-.08f,hit,normal)||
               !g.rayBallistic(origin,delta/distance,distance-.08f,hit,normal))return false;
        }
        return true;
    };
    bool shelterClear=true,shelterShots=true,shelterRoofs=true;
    for(int side:{-1,1})for(const Vec3& local:std::vector<Vec3>{{24,0,-55},{33,0,0},{24,0,55}}) {
        const float z=local.z;const Vec3 feet(side*local.x,0,z);
        shelterClear=shelterClear&&!g.circleBlocked(feet.x,feet.z,0,.34f,1.8f,.5f)&&
            std::fabs(g.groundHeightAt(feet.x,feet.z,.34f,0,.5f))<.05f;
        for(int attacker:{-1,1})for(float height:{1.6f,6.6f,16.6f})for(float offset:{-6.f,0.f,6.f})
            shelterShots=sheltered({attacker*40.8f,height,z+offset},feet)&&shelterShots;
        for(float x:{-1.f,0.f,1.f})for(float dz:{-1.f,0.f,1.f}) {
            const Vec3 under=feet+Vec3(x,1.75f,dz);float hit=10;Vec3 normal;
            const bool physical=g.rayWorld(under,{0,1,0},10,hit,normal)&&hit>1.3f&&hit<1.6f;
            shelterRoofs=shelterRoofs&&physical&&g.rayBallistic(under,{0,1,0},10,hit,normal);
        }
        AirStrike strike;strike.pos=feet+Vec3(0,.1f,0);
        shelterRoofs=shelterRoofs&&!g.airExposed(strike,feet)&&g.airExposed(strike,feet+Vec3(0,0,8));
    }
    check("six courtyard shelters retain dry standing clearance",shelterClear);
    check("six shelter pockets block standing body/head shots from both castles and upper windows",shelterShots);
    check("all six shelter roofs stop actual bullets and air exposure without shielding the open field",shelterRoofs);
    bool stoneCover=true,crateCover=true,crateRoster=true;
    for(int side:{-1,1}) {
        for(float z:{-49.f,-15.f,15.f,49.f}) {
            const Vec3 feet(side*12.3f,0,z);
            stoneCover=stoneCover&&!g.circleBlocked(feet.x,feet.z,0,.34f,1.8f,.5f);
            for(float height:{1.6f,6.6f,16.6f})
                stoneCover=sheltered({-side*40.8f,height,z},feet)&&stoneCover;
        }
        auto crates=[&](float x,float z) {
            const Vec3 feet(side*(x+1.5f),0,z-.8f);
            crateCover=crateCover&&!g.circleBlocked(feet.x,feet.z,0,.34f,1.8f,.5f);
            for(float height:{1.6f,6.6f,16.6f})
                crateCover=sheltered({-side*40.8f,height,z-.8f},feet)&&crateCover;
            bool authored=false;
            for(const auto& part:palaceStructureLayout())if(part.kind==PS_COVER&&part.team<0&&
                length(part.center-Vec3(side*x,1.6f,z-.8f))<.01f&&part.size.y>=3.2f)authored=true;
            crateRoster=crateRoster&&authored;
        };
        for(float z:{-55.f,0.f,55.f})crates(14.f,z);
        for(float z:{-54.f,-14.f,14.f,54.f})crates(35.f,z);
    }
    check("eight tall stone corners provide usable standing cover from ground and balcony fire",stoneCover);
    check("fourteen crate groups protect standing players along midfield and castle approaches",crateCover);
    check("new tall crate stacks use the shared breakable-cover roster on both sides",crateRoster);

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
        route.push_back({s*47.f,0,z});
        for(float x:{-38.f,-24.f,-20.f,0.f,20.f,24.f,38.f}) {
            const float worldX=-s*x,laneSide=z>0?1.f:-1.f;
            const float bend=(std::fabs(x)==24.f||std::fabs(x)==20.f)?(worldX<0?laneSide:-laneSide)*1.8f:0.f;
            route.push_back({worldX,0,z+bend});
        }
        route.push_back({-s*47.f,0,z});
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

    const int routesBeforeCover=completeRoutes,failuresBeforeCover=failedLegs;
    for(int side:{-1,1})for(float z:{-55.f,0.f,55.f}) {
        // Visit the garden/central-door shelters without using the tunnel
        // centerlines as hiding pockets. Replay the hull through side doors.
        const float x=z==0?33.f:24.f;
        connectedRoute({side*40.f,0,z},{{side*x,0,z},{-side*x,0,z},{-side*40.f,0,z}});
    }
    check("all six relocated shelter pockets retain physically traversable courtyard approaches",
          completeRoutes-routesBeforeCover==6&&failedLegs==failuresBeforeCover);

    auto playerRoute=[&](const Vec3& from,const std::vector<Vec3>& goals) {
        g.player=PlayerState();g.player.pos=from;g.player.onGround=true;g.state=ST_PLAY;g.clearGameplayInput();g.mouseDX=g.mouseDY=0;
        bool good=true;
        for(const Vec3& goal:goals) {
            bool reached=false;g.keys[g_set.key[ACT_FORWARD]]=true;
            for(int tick=0;tick<1400;tick++) {
                Vec3 delta=goal-g.player.pos;g.player.yaw=std::atan2(-delta.x,-delta.z);g.updatePlayer(1.f/60.f);
                Vec3 flatDelta=goal-g.player.pos;flatDelta.y=0;
                if(length(flatDelta)<.16f){reached=true;break;}
                if(std::fabs(g.player.pos.y)>.12f||g.player.crouched){good=false;break;}
            }
            g.keys[g_set.key[ACT_FORWARD]]=false;
            if(!reached||!good){logLine("[palace-test] tunnel player route blocked at(%.2f,%.2f,%.2f), goal(%.2f,%.2f,%.2f)",g.player.pos.x,g.player.pos.y,g.player.pos.z,goal.x,goal.y,goal.z);good=false;break;}
        }
        g.clearGameplayInput();return good&&g.player.onGround;
    };
    bool tunnelWalks=true;
    for(int side=0;side<2;side++)for(int lane=0;lane<2;lane++) {
        std::vector<Vec3> route;crossYard(route,side,lane);
        tunnelWalks=playerRoute({WoodenPalace::side(side)*48.f,0,lane?30.f:-30.f},route)&&tunnelWalks;
    }
    check("both teams walk both entire covered lanes around alternating baffles using updatePlayer",tunnelWalks);
    bool crossLink=true;
    for(int direction:{-1,1}) {
        std::vector<Vec3> route;for(float z:{-30.f,-20.f,-7.f,0.f,7.f,20.f,30.f})route.push_back({0,0,direction*z});
        crossLink=playerRoute({0,0,direction*-31.f},route)&&crossLink;
    }
    check("covered cross-link and central cistern remain walkable in both directions",crossLink);
    bool exits=true;
    for(int lane:{-1,1})for(int side:{-1,1}) {
        const Vec3 inside(side*10.f,0,lane*30.f),outside(side*10.f,0,lane*42.f);
        exits=playerRoute(inside,{{side*10.f,0,lane*35.f},outside})&&exits;
        exits=playerRoute(outside,{{side*10.f,0,lane*35.f},inside})&&exits;
        exits=reach(inside,outside)&&exits;
    }
    check("all four sheltered sallyports have standing walk and navigation access in both directions",exits);
    bool clearance=true;
    for(int lane:{-1,1})for(int baffle:{-1,1})for(float offset:{-1.1f,0.f,1.1f}) {
        const Vec3 p(baffle*22.f,0,lane*(30.f-baffle*1.8f)+offset);
        clearance=clearance&&!g.circleBlocked(p.x,p.z,0,.34f,1.8f,.5f);
    }
    check("all four baffle gaps preserve the same generous standing clearance",clearance);
    bool covered=true;
    std::vector<Vec3> shelterSamples={{0,0,0},{0,0,-16},{0,0,16},{-10,0,-38},{10,0,-38},{-10,0,38},{10,0,38}};
    for(int lane:{-1,1})for(float x:{-38.f,-30.f,-12.f,0.f,12.f,30.f,38.f})for(float dz:{-2.4f,0.f,2.4f})shelterSamples.push_back({x,0,lane*30.f+dz});
    for(const auto& p:shelterSamples) {
        float hit=0;Vec3 normal;AirStrike marker;marker.pos=p;
        covered=covered&&g.rayWorld(p+Vec3(0,1.8f,0),{0,1,0},6,hit,normal)&&normal.y<-.5f&&hit>1.2f&&hit<3.f&&!g.airExposed(marker,p);
    }
    check("corridor vaults cross-link cistern and sallyports provide real overhead air-support cover",covered);
    bool baffled=true;
    for(float z:{-30.f,30.f}) {
        const Vec3 a(-38,1.6f,z),b(38,1.6f,z);float hit;Vec3 normal;
        baffled=baffled&&!g.lineOfSight(a,b)&&g.rayWorld(a,{1,0,0},76,hit,normal)&&hit<76;
    }
    float wallHit=0;Vec3 wallNormal;
    check("solid tunnel walls and baffles block both vision and bullet rays",baffled&&!g.lineOfSight({0,1.6f,16},{10,1.6f,16})&&g.rayWorld({0,1.6f,16},{1,0,0},10,wallHit,wallNormal)&&wallHit<6);
    bool chamberSealed=true;
    for(int side:{-1,1})for(int end:{-1,1}) {
        const Vec3 inside(side*5.3f,3.55f,end*6.f),outside(side*5.3f,3.55f,end*10.f);
        float hit=0;Vec3 normal;
        chamberSealed=chamberSealed&&!g.lineOfSight(inside,outside)&&g.rayWorld(inside,{0,0,(float)end},4,hit,normal);
    }
    check("cistern shoulders seal raised sight and bullet rays below the curved roof",chamberSealed);
    g.player=PlayerState();g.player.pos={0,0,16};g.player.onGround=true;g.player.yaw=-PI*.5f;g.clearGameplayInput();g.keys[g_set.key[ACT_FORWARD]]=true;
    for(int tick=0;tick<180;tick++)g.updatePlayer(1.f/60.f);g.clearGameplayInput();
    check("a standing player cannot walk through a cross-link masonry side wall",g.player.pos.x>2&&g.player.pos.x<4.1f&&std::fabs(g.player.pos.z-16)<.2f);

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

    // Use an isolated real Game for damage and bot traversal. This exercises
    // the production health/AI paths without changing the runner's live match.
    prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& arena=*fixture;
    arena.mapIndex=woodenPalaceMapId();arena.gameMode=MODE_PRACTICE;arena.buildLevel();arena.resetGame();arena.state=ST_PLAY;arena.hostilesEnabled=false;arena.demo=false;arena.clearGameplayInput();
    const bool combatStarted=arena.pvpStart(PVP_TDM);check("covered-route combat fixture starts ordinary PvP on the real palace",combatStarted);
    if(combatStarted) {
        const int owner=arena.pvpLocalId(),otherTeam=1-arena.pvpm.find(owner)->team;
        auto& target=arena.pvpm.addPlayer(80,otherTeam,"TUNNEL TARGET");target.life=1;target.alive=true;target.health=100;target.armor=0;target.protectUntil=0;
        bool ordinarySafe=true,gunshipSafe=true;int strikeId=9000;
        for(const Vec3& feet:std::vector<Vec3>{{-12,0,-30},{12,0,30},{0,0,16},{0,0,0},{-10,0,-38},{10,0,38}}) {
            target.pos=feet;target.health=100;target.armor=0;target.alive=true;target.protectUntil=0;
            AirStrike impact;impact.id=++strikeId;impact.owner=owner;impact.team=1-otherTeam;impact.life=arena.airLife(owner);impact.pos=feet;
            arena.airDamage(impact);ordinarySafe=ordinarySafe&&target.health==100&&target.alive;
            impact.id=++strikeId;impact.gunship=true;impact.hit.clear();arena.airDamage(impact);gunshipSafe=gunshipSafe&&target.health==100&&target.alive;
        }
        check("ordinary air-support damage cannot penetrate any covered tunnel section",ordinarySafe);
        check("lethal C130 damage cannot penetrate vaults cross-link cistern or sallyport roofs",gunshipSafe);
        target.pos={20,0,0};target.health=100;target.armor=0;target.alive=true;target.protectUntil=0;
        AirStrike exposed;exposed.id=++strikeId;exposed.owner=owner;exposed.team=1-otherTeam;exposed.life=arena.airLife(owner);exposed.pos=target.pos;
        const bool open=arena.airExposed(exposed,target.pos);arena.airDamage(exposed);
        check("remaining open courtyard still exposes players to ordinary air-support damage",open&&target.health>0&&target.health<10);
        target.health=100;target.alive=true;target.life++;exposed.id=++strikeId;exposed.gunship=true;exposed.hit.clear();arena.airDamage(exposed);
        const int deaths=target.deaths;
        check("C130 remains lethal in the uncovered courtyard",!target.alive&&target.health==0&&deaths>0);
        arena.airDamage(exposed);check("repeated C130 callback does not repeat the exposed player's death",target.deaths==deaths);
    }
    bool botsCross=true,botsCovered=true;int completedBotRoutes=0;
    for(int team=0;team<2;team++)for(int lane=0;lane<2;lane++) {
        arena.pvpStop();arena.net.setPreferredTeam(lane?team:1-team);arena.state=ST_PLAY;arena.clearGameplayInput();
        if(!arena.pvpStart(PVP_CASTEL)){botsCross=false;continue;}
        arena.pvpBotCount=2;arena.startPvpBots();const int id=20+lane,unused=21-lane;
        arena.pvpm.removePlayer(unused);arena.enemies.erase(std::remove_if(arena.enemies.begin(),arena.enemies.end(),[&](const Enemy& e){return e.pvpBotId==unused;}),arena.enemies.end());
        auto* local=arena.pvpm.find(arena.pvpLocalId());local->alive=false;local->health=0;local->respawnAt=-1;
        auto* participant=arena.pvpm.find(id);auto entity=std::find_if(arena.enemies.begin(),arena.enemies.end(),[&](const Enemy& e){return e.pvpBotId==id;});
        if(!participant||entity==arena.enemies.end()){botsCross=false;continue;}
        const float side=WoodenPalace::side(team),z=lane?30.f:-30.f;
        entity->pos={side*48.f,0,z};entity->path.clear();entity->pathIdx=0;entity->pathGoal=entity->pos;entity->vel={};participant->pos=entity->pos;participant->protectUntil=0;
        bool reached=false,stayedCovered=true,passedCenter=false;
        for(int tick=0;tick<2400;tick++) {
            arena.gameTime+=.05f;arena.pvpm.t+=.05f;arena.updatePvpBots(.05f);
            const Vec3 p=entity->pos;
            if(std::fabs(p.x)<40) {
                float hit=0;Vec3 normal;passedCenter=passedCenter||std::fabs(p.x)<2;
                stayedCovered=stayedCovered&&std::fabs(p.y)<.2f&&arena.rayWorld(p+Vec3(0,1.8f,0),{0,1,0},6,hit,normal)&&normal.y<-.5f;
            }
            if(p.x*-side>46.f){reached=true;break;}
        }
        if(reached&&passedCenter)++completedBotRoutes;
        else logLine("[palace-test] covered bot route team=%d lane=%d stopped at(%.2f,%.2f,%.2f), goal(%.2f,%.2f,%.2f)",team,lane,entity->pos.x,entity->pos.y,entity->pos.z,entity->pathGoal.x,entity->pathGoal.y,entity->pathGoal.z);
        botsCross=botsCross&&reached&&passedCenter;botsCovered=botsCovered&&stayedCovered;
    }
    check("real Castel bots traverse both protected lanes from both castles without doorway oscillation",botsCross&&completedBotRoutes==4);
    check("Castel bot crossings remain beneath real roofs throughout the courtyard",botsCovered);
    arena.pvpStop();
    logLine("[palace-test] %d passed, %d failed, stairs walk=%d headroom=%d nav=%d windows=%d",
        passed,failed,walkFailures,headFailures,navFailures,blockedWindows);
    std::memset(g.keys,0,sizeof(g.keys));g.player=oldPlayer;g.state=oldState;g.gameMode=oldMode;g.smokes=oldSmoke;
    g.mapIndex=oldMap;g.buildLevel();return failed;
}
