// Opt-in renderer/benchmark fixtures. These are not a multiplayer test.
#include "game.h"
#include "mapdef.h"
#include "gfx_perf.h"
#include <cstdlib>
#include <cmath>
#include <string_view>

void infectionNativeProbe(Game& g,float){
    const char* value=std::getenv("MW4_INFECTION_FORMS");if(!value||!g.demo)return;
    static int map=-1;static Vec3 origin;const bool benchmark=benchActive();
    const std::string_view view(value);
    const bool survivor=view!="infected" && view!="attack";
    if(map!=g.mapIndex||!g.infectionOn()){
        map=g.mapIndex;g.pvpStop();g.net.leave();if(!g.net.host(0,false,map,"OBSERVER"))return;
        g.net.setPassword("CAPTURE_"+std::to_string(GetTickCount64()));
        for(int id=2;id<=5;id++){NetPlayer p;p.id=id;p.name=id==5?"SURVIVOR":infectionClassDef(id-2).name;p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
        if(!g.pvpStart(PVP_INFECTION))return;
        g.pvpm.infectionStarters={1,3,4,5};g.pvpUpdate(10);g.pvpm.infection.first=-1;
        origin=g.playerSpawn;
        // Choose a clear local lane from the map's authored spawn positions.
        bool found=false;for(const Vec3& p:mapDef(map).ffaSpawns){
            bool clear=true;for(float x:{-1.8f,0.f,1.8f})for(float z:{0.f,-4.f})clear&=!g.circleBlocked(p.x+x,p.z+z,p.y,.4f,1.9f,0);
            if(clear&&g.lineOfSight(p+Vec3(0,1.4f,0),p+Vec3(0,1.4f,-4))){origin=p;found=true;break;}
        }
        g.player.pos=origin;g.player.yaw=0;g.player.pitch=-.06f;g.player.vel={};g.flashOn=true;g.deployFade=0;g.enemies.clear();g.hostilesEnabled=false;
        for(auto& p:g.pvpm.pl){p.team=p.id==5||p.id==1&&survivor?0:1;p.infection.kind=p.infection.selected=p.id>=2&&p.id<=4?p.id-2:0;p.health=g.pvpm.infectionHealth(p.id);p.protectUntil=g.pvpm.t+900;g.net.applyPvpTeam(p.id,p.team);}
        logLine("[infection-render] map=%s lane=%d form=%s draw-distance=%.0f transport=fixture",mapDef(map).key,found,value,g.infectionDrawDistance());
    }
    if(!g.infectionOn())return;
    if(!benchmark){g.player.pos=origin;g.player.vel={};g.player.yaw=0;g.player.pitch=-.06f;g.freecam=false;}
    for(int id=2;id<=5;id++){
        auto* peer=g.net.findById(id);auto* p=g.pvpm.find(id);if(!peer||!p)continue;
        Vec3 pos=origin+Vec3((id-3)*1.8f,0,-4);if(id==5)pos=origin+Vec3(0,0,20);
        p->pos=pos;peer->x=peer->rx=pos.x;peer->y=peer->ry=pos.y;peer->z=peer->rz=pos.z;
        peer->yaw=peer->rYaw=PI;peer->pitch=0;peer->pvpLife=peer->ownerLife=p->life;peer->alive=p->alive=true;peer->health=p->health;peer->lastHeard=netSnapshotAge(0);
        peer->presentation.flags=0;peer->presentation.actionU=0;
        if(std::string_view(value)=="attack"){peer->presentation.flags=WP_MELEE;peer->presentation.actionU=int(std::fmod(g.gameTime*.8f,1.f)*1000);}
    }
    if(view=="nightvision") {auto* p=g.pvpm.find(g.pvpLocalId());p->infection.visionUsed=1;p->infection.visionUntil=g.pvpm.t+2;g.pvpAppliedLife=p->life;}
    if(view=="flares") {
        auto* p=g.pvpm.find(g.pvpLocalId());p->infection.flaresUsed=3;
        for(int i=0;i<3;++i) {auto& f=p->infection.flares[i];f.born=g.pvpm.t-1;f.flight=.7f;f.start=origin+Vec3(0,1.2f,0);f.end=origin+Vec3((i-1)*2.f,.1f,-3);f.arc=.4f;}
    }
    if(view=="picker") {g.state=ST_PAUSE;g.mu.pausePage=1;g.mu.operatorChoosing=g.mu.infectedChoosing=true;g.mu.operatorChoice=1;}
    if(!benchmark&&g.frameNo==g.shotFrame-1)logLine("[infection-render] PASS real scene, three infected forms, health %.0f",g.player.health);
}
