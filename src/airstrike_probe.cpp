#include "game.h"
#include "models.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

// Explicit native-render validation only; normal gameplay never enters this path.
void airstrikeNativeProbe(Game& g,float dt) {
    const char* value=getenv("MW4_AIRSTRIKE_PROBE");
    if(!g.demo||!value||!*value||g.shotPath.empty()||g.frameNo<2)return;
    static Game* owner=nullptr;static std::string mode;static bool initialized=false,failed=false,designated=false,second=false,scheduled=false,finalLogged=false;
    static Vec3 target,observer,covered;static int pilot=0,victim=50,flightId=0,captureFrame=0,firstBomb=0;static float firstImpact=0,firstRelease=0;
    if(owner&&owner!=&g)return;
    auto fail=[&](const char* reason){if(!failed)logLine("[airstrike-probe] FAILED %s: %s",value,reason);failed=true;g.shotFrame=g.frameNo;};
    if(failed)return;
    if(!initialized) {
        owner=&g;mode=value;initialized=true;
        const bool recognized=mode=="acquire"||mode=="release"||mode=="separate"||mode=="fall"||mode=="imminent"||mode=="impact"||mode=="peak"||mode=="aftermath"||mode=="sensor-impact"||mode=="night"||mode=="night-impact"||mode=="roof"||mode=="multi"||mode=="ultrawide"||mode=="small";
        if(!recognized){fail("unknown capture stage");return;}
        g.demoStatic=true;g.clearGameplayInput();g.hostilesEnabled=false;g.pvpBotCount=0;g.enemies.clear();g.deployFade=0;
        if(!g.pvpOn()&&!g.pvpStart(g.mapIndex==worldWarMapId()?PVP_WW2:PVP_TDM)){fail("selected map cannot start PvP");return;}
        if(mode=="night"||mode=="night-impact") {
            // Keep a supported battlefield and use the real Night Depot lighting
            // preset. This is a rendering test, not an invented PvP map rule.
            const auto& light=mapDef(MAP_NIGHT).light;g.skyNight=light.skyNight;g.noSun=light.noSun;g.pointLimit=light.pointLimit;
            g.vmLightScale=light.vmLightScale;g.lampRadius=light.lampRadius;g.lampGain=light.lampGain;
            g.fogColor=light.fog;g.fogDensity=light.fogDensity;g.sunDir=light.sunDir;g.sunColor=light.sunColor;g.ambient=light.ambient;g.updateShadowVP();
            logLine("[airstrike-probe] supported map=%d uses existing Night Depot environmental preset",g.mapIndex);
        }
        std::vector<int> remove;for(const auto& p:g.pvpm.pl)if(p.id!=g.pvpLocalId())remove.push_back(p.id);for(int id:remove)g.pvpm.removePlayer(id);
        const int local=g.pvpLocalId();pilot=mode=="sensor-impact"?local:2;
        struct Candidate {Vec3 target,observer,covered;float score;};std::vector<Candidate> candidates;
        auto surface=[&](float x,float z,Vec3& p){float hit;Vec3 n;const Vec3 top(x,800,z);if(!g.airRay(top,{0,-1,0},1600,hit,n)||n.y<.40f)return false;p=top+Vec3(0,-hit+.003f,0);return true;};
        auto standing=[&](Vec3 p){return p.x>g.bounds.minX+1&&p.x<g.bounds.maxX-1&&p.z>g.bounds.minZ+1&&p.z<g.bounds.maxZ-1&&!g.circleBlocked(p.x,p.z,p.y,.36f,1.8f,.25f)&&std::fabs(g.groundHeightAt(p.x,p.z,.36f,p.y,.25f)-p.y)<.1f;};
        for(float z=g.bounds.minZ+8;z<g.bounds.maxZ-8;z+=4)for(float x=g.bounds.minX+8;x<g.bounds.maxX-8;x+=4) {
            Vec3 p;if(!surface(x,z,p)||!standing(p))continue;
            const bool roof=mode=="roof";if((roof&&p.y<3)||(!roof&&p.y>1.5f))continue;
            Vec3 shelter=p;
            if(roof) {
                float hit;Vec3 n;const Vec3 start=p-Vec3(0,1.25f,0);
                if(!g.airRay(start,{0,-1,0},30,hit,n)||n.y<.4f)continue;
                shelter=start+Vec3(0,-hit+.003f,0);
                if(!standing(shelter)||p.y-shelter.y<2.4f||!g.airRay(shelter+Vec3(0,1.8f,0),{0,1,0},30,hit,n))continue;
            }
            for(Vec3 offset:{Vec3(0,0,18),Vec3(18,0,0),Vec3(0,0,-18),Vec3(-18,0,0),Vec3(13,0,13),Vec3(-13,0,13)}) {
                Vec3 eye;if(!surface(p.x+offset.x,p.z+offset.z,eye)||!standing(eye)||eye.y>1.5f)continue;
                float wall;Vec3 normal;const Vec3 from=eye+Vec3(0,1.7f,0),to=p+Vec3(0,.25f,0),d=to-from;
                if(!roof&&g.airRay(from,normalize(d),std::max(.1f,length(d)-.3f),wall,normal))continue;
                GunshipFlight preview;preview.owner=pilot;preview.age=GUNSHIP_LINK_TIME+.22f;preview.center={g.bounds.cx(),0,g.bounds.cz()};preview.altitude=std::max(80.f,.60f*std::max(g.bounds.width(),g.bounds.depth()))+std::max(0.f,eye.y);
                const Vec3 source=gunshipPlanePosition(preview)+Vec3(0,-3,0),delta=p-source;
                if(g.airRay(source,normalize(delta),length(delta),wall,normal)&&wall<length(delta)-.8f)continue;
                const float score=length2(Vec3(p.x-g.bounds.cx(),0,p.z-g.bounds.cz()))+p.y*10+std::fabs(offset.x)*.1f;
                candidates.push_back({p,eye,shelter,score});break;
            }
        }
        if(candidates.empty()){fail("no real surface/standing/visibility combination for this scenario");return;}
        std::stable_sort(candidates.begin(),candidates.end(),[](const Candidate& a,const Candidate& b){return a.score<b.score;});
        target=candidates[0].target;observer=candidates[0].observer;covered=candidates[0].covered;
        g.player.pos=observer;g.player.vel={};g.player.onGround=true;g.spawnShield=0;g.throwTimer=g.meleeTimer=0;
        auto* self=g.pvpm.find(local);self->pos=observer;self->health=100;self->armor=0;self->protectUntil=0;self->team=0;g.player.health=100;g.player.armor=0;
        if(pilot!=local){auto& operatorState=g.pvpm.addPlayer(pilot,0,"AIR SUPPORT");operatorState.pos=observer;operatorState.life=1;operatorState.health=100;operatorState.armor=0;operatorState.protectUntil=0;operatorState.alive=true;}
        auto& targetState=g.pvpm.addPlayer(victim,1,mode=="roof"?"ROOF COVER TARGET":"BLAST TARGET");targetState.pos=mode=="roof"?covered:target;targetState.life=1;targetState.health=100;targetState.armor=0;targetState.protectUntil=0;targetState.alive=true;
        Enemy model;model.netId=99050;model.operatorId=1;model.operatorWeapon=g.worldWarOn()?17:0;model.worldWarFaction=g.worldWarOn()?1:-1;model.pos=targetState.pos;model.health=model.maxHealth=100;model.passive=true;model.targetId=-2;model.yaw=0;model.seed=.47f;model.speed=0;g.enemies.push_back(model);
        if(!g.gunshipBegin(pilot,g.airLife(pilot),1)){fail("actual gunship reservation rejected");return;}
        flightId=g.gunship.flights.at(pilot).id;
        logLine("[airstrike-probe] initialized mode=%s map=%d pilot=%d flight=%d target=%.3f,%.3f,%.3f observer=%.3f,%.3f,%.3f covered=%.3f,%.3f,%.3f realGeometry=1",mode.c_str(),g.mapIndex,pilot,flightId,target.x,target.y,target.z,observer.x,observer.y,observer.z,covered.x,covered.y,covered.z);
    }
    auto flight=g.gunship.flights.find(pilot);if(flight==g.gunship.flights.end()){fail("actual aircraft disappeared");return;}
    if(!designated&&flight->second.age>=GUNSHIP_LINK_TIME+.22f) {
        designated=g.gunshipStrike(pilot,flight->second.life,flightId,2,target);
        if(!designated){fail("actual designation/trajectory validation rejected");return;}
        const auto& strike=g.air.strikes.back();firstImpact=1e6f;firstRelease=1e6f;
        for(int i=0;i<AIR_BOMB_COUNT;i++)if(strike.bombs[i].valid){firstRelease=std::min(firstRelease,strike.bombs[i].releaseAt);if(strike.bombs[i].impactAt<firstImpact){firstImpact=strike.bombs[i].impactAt;firstBomb=i;}}
        for(int i=0;i<AIR_BOMB_COUNT;i++){const auto& b=strike.bombs[i];logLine("[airstrike-probe] bomb=%d valid=%d release=%.3f,%.3f,%.3f impact=%.3f,%.3f,%.3f releaseAt=%.3f impactAt=%.3f radius=%.2f",i,b.valid?1:0,b.release.x,b.release.y,b.release.z,b.impact.x,b.impact.y,b.impact.z,b.releaseAt,b.impactAt,b.radius);}
    }
    if(mode=="multi"&&designated&&!second&&flight->second.cooldown<=0) {
        // The ordinary second command consumes the remaining strike; no injected bombs.
        second=g.gunshipStrike(pilot,flight->second.life,flightId,3,target);
        if(!second){fail("actual second designation rejected");return;}
    }
    const AirStrike* strike=nullptr;for(const auto& s:g.air.strikes)if(s.owner==pilot&&s.flight==flightId){strike=&s;break;}
    Vec3 focus=target+Vec3(0,1.1f,0);g.freecam=false;
    if(mode=="release"||mode=="separate") {
        const Mat4 plane=gunshipPlaneTransform(flight->second);g.freecam=true;g.freecamPos=plane.transformPoint({28,-10,10});focus=plane.transformPoint({0,-3,1.5f});
        if(strike&&mode=="separate")focus=lerp(focus,airBombPosition(strike->bombs[firstBomb],strike->age),.45f);
    }else if(mode=="fall"&&strike)focus=airBombPosition(strike->bombs[firstBomb],strike->age);
    else if(mode=="roof"){g.freecam=true;g.freecamPos=observer+Vec3(0,target.y+4,0);focus=target;}
    if(mode=="sensor-impact") {
        const Vec3 d=normalize(focus-g.gunshipCameraPos());g.gunship.yaw=std::atan2(-d.x,-d.z);g.gunship.pitch=std::asin(clampf(d.y,-1.f,1.f));g.gunship.zoom=.35f;
    }else {
        const Vec3 eye=g.freecam?g.freecamPos:g.cameraPos(),d=normalize(focus-eye);
        g.player.yaw=g.freecamYaw=std::atan2(-d.x,-d.z);g.player.pitch=g.freecamPitch=std::asin(clampf(d.y,-1.f,1.f));
    }
    if(auto* health=g.pvpm.find(victim))for(auto& e:g.enemies)if(e.netId==99050) {
        if(e.alive&&!health->alive){g.enemyDeathReact(e,false,strike?strike->bombs[firstBomb].impact:target);e.alive=false;e.deathTime=0;}
        e.health=health->health; // The displayed rig follows actual authoritative damage only.
    }
    float desired=mode=="acquire"||mode=="small"?.32f:mode=="release"?firstRelease+.025f:mode=="separate"?firstRelease+.48f:mode=="fall"?firstRelease+1.8f:mode=="imminent"||mode=="night"||mode=="ultrawide"?firstImpact-.40f:mode=="aftermath"?firstImpact+3.8f:mode=="peak"?firstImpact+.35f:mode=="multi"?firstImpact+.44f:firstImpact+.10f;
    if(!scheduled&&strike&&strike->age>=desired-6*std::max(.001f,dt)) {
        scheduled=true;captureFrame=g.frameNo+6;g.shotFrame=g.frameNo;
        logLine("[airstrike-probe] scheduled mode=%s desiredAge=%.3f currentAge=%.3f captureFrame=%d",mode.c_str(),desired,strike->age,captureFrame);
    }
    if(!scheduled)g.shotFrame=g.frameNo+600;
    if(scheduled&&!finalLogged&&g.frameNo>=captureFrame) {
        finalLogged=true;const auto* p=g.pvpm.find(victim);
        const bool impactView=mode=="impact"||mode=="peak"||mode=="aftermath"||mode=="sensor-impact"||mode=="night-impact"||mode=="roof"||mode=="multi";
        const bool wanted=designated&&strike&&std::fabs(strike->age-desired)<.18f&&(!impactView||strike->impactMask!=0)&&(mode!="multi"||second)&&(mode!="roof"||(p&&p->alive&&p->health==100));
        logLine("[airstrike-probe] mode=%s capture=%d age=%.3f impacts=%d mask=%d targetHP=%.1f alive=%d deaths=%d localHP=%.1f strikes=%u particles=%u debris=%u lights=%u camera=%.2f,%.2f,%.2f dimensions=%dx%d",mode.c_str(),wanted?1:0,strike?strike->age:-1,strike?strike->impacts:0,strike?strike->impactMask:0,p?p->health:-1,p?(p->alive?1:0):-1,p?p->deaths:-1,g.player.health,(unsigned)g.air.strikes.size(),(unsigned)g.fx.ps.size(),(unsigned)g.combat.debris.size(),(unsigned)g.lightFx.size(),g.freecam?g.freecamPos.x:g.cameraPos().x,g.freecam?g.freecamPos.y:g.cameraPos().y,g.freecam?g.freecamPos.z:g.cameraPos().z,g.width,g.height);
    }
    if(g.frameNo>1500&&!scheduled)fail("normal simulation did not reach the requested capture phase");
}
