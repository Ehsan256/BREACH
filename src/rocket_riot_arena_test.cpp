#include <vector>
#include <string>
#include <map>
#include <set>
#include <deque>
#include <array>
#include <memory>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <windows.h>
#include "game.h"
#include "mapdef.h"
#include "level_rocket_riot.h"
#include "rocket_riot_cover.h"

int runRocketRiotArenaTests(Game& g) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[riotarena] %s %s",ok?"PASS":"FAIL",name);};
    const int oldMap=g.mapIndex;const auto oldMode=g.gameMode;const auto oldState=g.state;
    const PlayerState oldPlayer=g.player;const bool oldMute=g.mute;
    g.net.leave();g.pvpStop();g.mute=true;
    const auto* d=mapDefByKey("rocket_riot");
    check("Blast Foundry appends stable map ID28 without altering Pool Day",d&&d->id==28&&rocketRiotMapId()==28&&mapDef(27).key==std::string("pool_day"));
    if(!d){logLine("[riotarena] %d pass, %d fail",pass,fail);return fail;}
    g.mapIndex=d->id;g.buildLevel();g.state=ST_PLAY;g.player.pos=d->playerSpawn;
    const auto* r=pvpRulesForMap(d->id);std::string error;
    check("arena supports authored Rocket Riot",r&&r->supports(PVP_ROCKET_RIOT)&&r->riotAuthored);
    check("arena rule table validates",r&&pvpValidateRules(*r,error));
    if(!error.empty())logLine("[riotarena] %s",error.c_str());
    check("sixteen FFA spawn choices and five distributed zones",r&&r->ffa.size()==16&&r->points.size()==5);
    check("four six-metre wide permanent walking ramps",g.ramps.size()==4&&std::all_of(g.ramps.begin(),g.ramps.end(),[](const Ramp& ramp){return ramp.size.x>=5.9f&&std::fabs(ramp.rise-3.5f)<.01f;}));
    check("sixteen destructible cover colliders generated",g.riotCover.items.size()==16);
    bool coverValid=true;
    const auto& defs=rocketRiotCoverLayout();
    for(size_t i=0;i<g.riotCover.items.size();i++) {
        const auto& p=g.riotCover.items[i];
        coverValid&=p.collider>=0&&p.collider<(int)g.colliders.size()&&p.health==defs[i].health;
        if(p.collider>=0&&p.collider<(int)g.colliders.size())coverValid&=g.colliders[p.collider].flags==0&&length(g.colliders[p.collider].center()-defs[i].center)<.001f;
    }
    check("cover collision volumes exactly align with visible geometry",coverValid);
    std::vector<Vec3> points=d->ffaSpawns;
    for(const Vec3& p:rocketRiotZones())points.push_back(p);
    int blocked=0,floating=0,unreachable=0;
    for(const Vec3& p:points) {
        const bool collision=g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,0);
        const float ground=g.groundHeightAt(p.x,p.z,.34f,p.y);
        std::vector<Vec3> route;
        const bool reachable=g.nav.findPath(d->playerSpawn,p,route)&&!g.nav.lastPathPartial()&&!route.empty()&&length(route.back()-p)<1.2f;
        blocked+=collision;floating+=std::fabs(ground-p.y)>.06f;unreachable+=!reachable;
        if(collision||!reachable||std::fabs(ground-p.y)>.06f)
            logLine("[riotarena] point %.2f %.2f %.2f blocked=%d ground=%.2f reachable=%d",p.x,p.y,p.z,collision,ground,reachable);
    }
    check("all sixteen spawns and five zones have standing clearance",blocked==0);
    check("all spawn and objective feet sit on actual floors",floating==0);
    check("bots can route to every spawn and objective without blast-jumping",unreachable==0);
    auto walk=[&](const char* name,Vec3 start,Vec3 goal) {
        Vec3 p=start;std::vector<Vec3> path;bool ok=g.nav.findPath(p,goal,path)&&!g.nav.lastPathPartial();
        for(const Vec3& target:path) {
            for(int n=0;ok&&n<1200;n++) {
                Vec3 delta=target-p;delta.y=0;const float dist=length(delta);if(dist<.045f)break;
                const Vec3 before=p;g.moveCircle(p,.34f,delta*(std::min(.06f,dist)/dist),1.8f);
                p.y=g.groundHeightAt(p.x,p.z,.34f,p.y);
                if(length(p-before)<.00001f){ok=false;break;}
            }
            if(length(p-target)>.35f){ok=false;break;}
        }
        ok&=length(p-goal)<1.2f;check(name,ok);
        if(!ok)logLine("[riotarena] movement stopped %.2f %.2f %.2f goal %.2f %.2f %.2f",p.x,p.y,p.z,goal.x,goal.y,goal.z);
    };
    walk("standing player climbs west north ramp to rooftop",{-20,0,-21},{-20,3.5f,0});
    walk("standing player descends west south ramp without getting stuck",{-20,3.5f,0},{-20,0,21});
    walk("standing player climbs east south ramp to rooftop",{20,0,21},{20,3.5f,0});
    walk("standing player descends east north ramp without getting stuck",{20,3.5f,0},{20,0,-21});
    walk("north zone can reach centre through open cross lanes",{0,0,-18},{0,0,0});
    walk("centre zone can reach south zone through open cross lanes",{0,0,0},{0,0,18});
    float hit=0;Vec3 normal;
    check("twelve-metre outer wall blocks stray rounds",g.rayWorld({0,6,0},{0,0,1},40,hit,normal)&&hit>25&&hit<29);
    Vec3 rim{0,7,26};g.moveCircle(rim,.34f,{0,0,5},1.8f,.12f);
    check("outer wall contains an airborne player at rocket-jump height",rim.z<28&&rim.z>26);
    check("raised roofs remain valid blast-jump landing surfaces",std::fabs(g.groundHeightAt(-20,0,.34f,8)-3.5f)<.01f&&std::fabs(g.groundHeightAt(20,0,.34f,8)-3.5f)<.01f);
    g.clearGameplayInput();g.player=PlayerState();g.player.pos={-13.5f,3.5f,0};g.player.vel={};g.player.onGround=false;g.player.health=100;g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;
    for(int frame=0;frame<180;frame++)g.updatePlayer(1.f/120.f);
    check("missed roof landing safely falls onto the courtyard without sinking",g.player.onGround&&std::fabs(g.player.pos.y)<.03f&&g.player.health==100);
    if(g.riotCover.items.size()==16) {
        const int index=0,roof=2;const auto& def=defs[index];const auto& roofDef=defs[roof];
        g.riotCoverBlast({-26,1,-5.8f},10,300,1);
        check("solid warehouse wall shields rooftop cover from external blast",g.riotCover.items[roof].health==roofDef.health);
        const Vec3 source=def.center+Vec3(0,0,-2.f);
        const bool before=g.rayWorld(source,{0,0,1},3,hit,normal);
        g.riotCoverBlast(source,4,55,1);
        check("first hit weakens cover without removing its collision",g.riotCover.items[index].health>0&&g.riotCover.items[index].health<def.health&&g.colliders[g.riotCover.items[index].collider].flags==0);
        g.riotCoverBlast(source,4,200,1);
        const auto destroyed=g.riotCover.items[index];
        check("connected launcher blast destroys cover",before&&destroyed.stage==2&&destroyed.health==0);
        const auto flags=g.colliders[destroyed.collider].flags;
        check("destroyed cover immediately clears player bullet vision and navigation collision",(flags&(CF_NO_PLAYER|CF_NO_BULLET|CF_NO_VISION|CF_NO_NAV))==(CF_NO_PLAYER|CF_NO_BULLET|CF_NO_VISION|CF_NO_NAV));
        check("destroyed cover opens the actual bullet ray",!g.rayWorld(source,{0,0,1},3,hit,normal));
        check("destroyed cover leaves no movement obstacle",!g.circleBlocked(def.center.x,def.center.z,def.center.y-def.size.y*.5f,.34f,1.8f,0));
        g.riotCoverApply(index,def.health,destroyed.seq+1,true);
        g.riotCoverApply(index,def.health,1,true);
        g.riotCoverBlast(source,4,200,1);
        check("stale states and repeated blasts cannot resurrect or re-destroy cover",g.riotCover.items[index].seq==destroyed.seq&&g.riotCover.items[index].health==0);
        g.riotCoverReset();
        bool restored=true;for(size_t i=0;i<defs.size();i++)restored&=g.riotCover.items[i].health==defs[i].health&&g.riotCover.items[i].seq==0&&g.colliders[g.riotCover.items[i].collider].flags==0;
        check("rematch restores every cover and collider without duplicate geometry",restored&&g.riotCover.items.size()==16);
        g.riotCoverBlast(source,-1,200,1);g.riotCoverBlast(source,4,NAN,1);
        check("invalid blast geometry and damage are rejected",g.riotCover.items[index].health==def.health);
    }
    g.mapIndex=MAP_STREET;g.buildLevel();
    check("leaving Blast Foundry removes all Riot cover state",g.riotCover.items.empty());
    g.player=oldPlayer;g.gameMode=oldMode;g.state=oldState;g.mute=oldMute;
    if(oldMap!=MAP_STREET){g.mapIndex=oldMap;g.buildLevel();}
    logLine("[riotarena] %d pass, %d fail",pass,fail);return fail;
}
