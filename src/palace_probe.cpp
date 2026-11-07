// Opt-in native renderer fixture. Production matches never enter this path.
#include "game.h"
#include "wooden_palace.h"
#include <cstdlib>
#include <string>

void palaceNativeProbe(Game& g,float) {
    const char* requested=std::getenv("MW4_PALACE_PROBE");
    if(!requested||!*requested||!g.demo||g.shotPath.empty()||g.mapIndex!=woodenPalaceMapId()||g.frameNo<2)return;
    static Game* owner=nullptr;static std::string mode;static bool initialized=false,triggered=false,logged=false;
    if(owner&&owner!=&g)return;
    if(!initialized) {
        owner=&g;mode=requested;
        if(mode!="overview"&&mode!="courtyard"&&mode!="shelter"&&mode!="barricade"&&mode!="crates"&&
           mode!="interior"&&mode!="sniper"&&mode!="flag"&&mode!="stand"&&mode!="trap"&&mode!="combat"&&mode!="death"&&
             mode!="tunnel-overview"&&mode!="tunnel-entry"&&mode!="tunnel-interior"&&mode!="tunnel-junction"&&mode!="tunnel-exit")return;
        initialized=true;g.demoStatic=true;g.clearGameplayInput();g.hostilesEnabled=false;g.pvpBotCount=0;
        if(!g.pvpOn()&&!g.pvpStart(PVP_CASTEL)){logLine("[palace-probe] FAILED to start Castel");return;}
        std::vector<int> remove;for(const auto& p:g.pvpm.pl)if(p.id!=g.pvpLocalId())remove.push_back(p.id);
        for(int id:remove)g.pvpm.removePlayer(id);
        g.enemies.clear();g.player.health=100;g.player.armor=100;g.state=ST_PLAY;
        // The generic demo can leave feedback from its starter targets. Keep
        // explicitly requested HUD debugging, but discard unrelated kill marks.
        const int hudDebug=g.hfx.dbg;g.hfx=HudFx();g.hfx.dbg=hudDebug;
        g.hitmarker=0;g.dmgInds.clear();g.bannerTimer=0;g.waveClear=false;g.player.damageFlash=0;
        if(auto* me=g.pvpm.find(g.pvpLocalId())){me->team=0;me->health=100;me->armor=100;me->protectUntil=0;}
        g.palaceReset();g.combatReset();g.deployFade=0;
        if(mode=="combat"||mode=="death") {
            g.pvpm.addPlayer(20,1,"COURTYARD GUARD");g.pvpm.spawnNow(20,{});
            auto* victim=g.pvpm.find(20);victim->pos={-55,0,17};victim->protectUntil=0;victim->armor=0;
            Enemy e;e.pvpBotId=20;e.pvpBotLife=victim->life;e.pos=victim->pos;e.yaw=PI;
            e.operatorId=1;e.operatorWeapon=0;e.type=ET_RIFLEMAN;e.passive=true;e.targetId=-2;
            e.seed=.37f;e.speed=0;e.health=e.maxHealth=100;e.netId=99010;e.reaction=10000;
            g.enemies.push_back(e);
        }
        logLine("[palace-probe] initialized mode=%s, map=%d, native geometry/collision enabled",mode.c_str(),g.mapIndex);
    }
    if(!initialized)return;
    Vec3 feet(-87,0,0),eye(0,54,128),target(0,5,0);
    bool floating=true;
    if(mode=="courtyard"){feet={-39,0,-43};eye=feet+Vec3(0,1.7f,0);target={-16,1.8f,-55};floating=false;}
    else if(mode=="shelter"){feet={-21,0,-54.5f};eye=feet+Vec3(0,1.7f,0);target={-24,1.6f,-61};floating=false;}
    else if(mode=="barricade"){feet={-14.8f,0,-49.2f};eye=feet+Vec3(0,1.7f,0);target={-4,2,-49};floating=false;}
    else if(mode=="crates"){feet={-18,0,-58};eye=feet+Vec3(0,1.7f,0);target={-14,1.5f,-55};floating=false;}
    else if(mode=="interior"){feet={-79,5,-39};eye={-79,7,-39};target={-69,8,-30};}
    else if(mode=="sniper"){feet={-43.6f,15,-12};eye=feet+Vec3(0,1.7f,0);target={43.f,16.6f,-12};floating=false;}
    else if(mode=="flag"){feet={86,15,-4};eye={90,17.2f,8};target={83,16,-4};}
    else if(mode=="stand"){feet={-90,15,8};eye={-90,16.7f,8};target={-86,16,0};}
    else if(mode=="trap"){feet={-69,0,-15};eye={-69,2.2f,-15};target={-65,.2f,-9};}
    else if(mode=="combat"||mode=="death"){feet={-52,0,9};eye={-52,1.75f,9};target={-55,1,18};floating=false;}
    else if(mode=="tunnel-overview"){feet={0,0,56};eye={8,35,71};target={0,1,0};}
    else if(mode=="tunnel-entry"){feet={-47,0,30};eye=feet+Vec3(0,1.7f,0);target={-27,1.5f,30};floating=false;}
    else if(mode=="tunnel-interior"){feet={-24,0,31.8f};eye=feet+Vec3(0,1.7f,0);target={-7,1.5f,30};floating=false;}
    else if(mode=="tunnel-junction"){feet={-3,0,4.8f};eye=feet+Vec3(0,1.7f,0);target={4,1.5f,-2};floating=false;}
    else if(mode=="tunnel-exit"){feet={35,0,-30};eye=feet+Vec3(0,1.7f,0);target={52,1.5f,-30};floating=false;}
    g.player.pos=feet;g.player.vel={};g.player.onGround=true;g.state=ST_PLAY;
    g.freecam=floating;g.freecamPos=eye;
    const Vec3 view=normalize(target-eye);
    g.player.yaw=g.freecamYaw=std::atan2(-view.x,-view.z);
    g.player.pitch=g.freecamPitch=std::asin(clampf(view.y,-1.f,1.f));
    g.pvpm.setPos(g.pvpLocalId(),g.player.pos);
    if((mode=="combat"||mode=="death")&&!triggered) {
        g.pvpm.setPos(20,{-55,0,17});
        for(auto& e:g.enemies)if(e.pvpBotId==20){e.pos={-55,0,17};e.vel={};e.reaction=10000;}
    }
    if(mode=="flag"&&!triggered) {
        g.pvpm.setPos(g.pvpLocalId(),WoodenPalace::flag(1));
        g.pvpm.tickCastel([&](const Vec3& a,const Vec3& b){return g.lineOfSight(a,b);});
        triggered=g.pvpm.castleCarrier[1]==g.pvpLocalId();
        g.pvpm.setPos(g.pvpLocalId(),g.player.pos);
    }
    if(mode=="trap"&&!triggered&&g.frameNo>=g.shotFrame-9) {
        g.player.pos=g.palaceHazards.items[2].pos;g.pvpm.setPos(g.pvpLocalId(),g.player.pos);
        g.palaceUpdate(0);triggered=g.palaceHazards.items[2].fuse>=0;
    }
    if((mode=="combat"||mode=="death")&&!triggered&&g.frameNo>=g.shotFrame-(mode=="death"?60:12)) {
        g.palaceDetonate(0);triggered=g.palaceHazards.items[0].spent;
    }
    if(!logged&&g.frameNo>=g.shotFrame-1) {
        logged=true;
        const auto* victim=g.pvpm.find(20);
        bool valid=mode=="flag"?g.pvpm.castleCarrier[1]==g.pvpLocalId():mode=="trap"?g.palaceHazards.items[2].fuse>0:
            (mode=="combat"||mode=="death")?(triggered&&victim&&!victim->alive&&!g.combat.debris.empty()):true;
        if(mode=="courtyard"||mode=="crates") {
            float hit=5;Vec3 normal;
            valid=g.rayBallistic({-17,1.7f,-55.8f},{1,0,0},5,hit,normal)&&hit<3;
        } else if(mode=="shelter") {
            float hit=5;Vec3 normal;
            valid=g.rayWorld({-24,1.75f,-55},{0,1,0},5,hit,normal)&&
                !g.circleBlocked(feet.x,feet.z,feet.y,.34f,1.8f,.5f);
        } else if(mode=="barricade") {
            float hit=5;Vec3 normal;
            valid=g.rayBallistic({-14,1.7f,-49},{1,0,0},5,hit,normal)&&hit<3;
        } else if(mode.rfind("tunnel-",0)==0) {
            const bool overview=mode=="tunnel-overview";
            float roof=0;Vec3 normal;
            const bool clear=overview||!g.circleBlocked(feet.x,feet.z,feet.y,.34f,1.8f,.5f);
            const bool supported=overview||std::fabs(g.groundHeightAt(feet.x,feet.z,.34f,feet.y,.5f)-feet.y)<.1f;
            const bool sheltered=g.rayWorld(eye,{0,1,0},7,roof,normal)&&normal.y<-.5f;
            const bool needsShelter=mode=="tunnel-interior"||mode=="tunnel-junction"||mode=="tunnel-exit";
            valid=g.castelOn()&&clear&&supported&&(!needsShelter||sheltered);
            logLine("[palace-tunnels] mode=%s standing=%d supported=%d sheltered=%d roofDistance=%.3f camera=%.2f/%.2f/%.2f",mode.c_str(),clear?1:0,supported?1:0,sheltered?1:0,roof,eye.x,eye.y,eye.z);
        }
        logLine("[palace-probe] mode=%s capture=%d frame=%d flags=%d/%d debris=%d hazardFuse=%.2f victimAlive=%d",
            mode.c_str(),valid?1:0,g.frameNo,g.pvpm.castleCarrier[0],g.pvpm.castleCarrier[1],(int)g.combat.debris.size(),
            g.palaceHazards.items[2].fuse,victim?(victim->alive?1:0):-1);
    }
}
