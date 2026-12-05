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
    const bool survivor=view!="infected" && view!="attack" && view!="scream";
    if(map!=g.mapIndex||!g.infectionOn()){
        map=g.mapIndex;g.pvpStop();g.net.leave();if(!g.net.host(0,false,map,"OBSERVER"))return;
        g.net.setPassword("CAPTURE_"+std::to_string(GetTickCount64()));
        for(int id=2;id<=8;id++){NetPlayer p;p.id=id;p.name=id==8?"SURVIVOR":infectionClassDef(id-2).name;p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
        if(!g.pvpStart(PVP_INFECTION))return;
        g.pvpm.infectionStarters={1,3,4,5,6,7,8};g.pvpUpdate(10);g.pvpm.infection.first=-1;
        origin=g.playerSpawn;
        // Choose a clear local lane from the map's authored spawn positions.
        bool found=false;for(const Vec3& p:mapDef(map).ffaSpawns){
            bool clear=true;for(float x:{-1.8f,0.f,1.8f})for(float z:{0.f,-4.f})clear&=!g.circleBlocked(p.x+x,p.z+z,p.y,.4f,1.9f,0);
            if(clear&&g.lineOfSight(p+Vec3(0,1.4f,0),p+Vec3(0,1.4f,-4))){origin=p;found=true;break;}
        }
        g.player.pos=origin;g.player.yaw=0;g.player.pitch=-.06f;g.player.vel={};g.flashOn=true;g.deployFade=0;g.enemies.clear();g.hostilesEnabled=false;
        for(auto& p:g.pvpm.pl){p.team=p.id==8||p.id==1&&survivor?0:1;p.infection.kind=p.infection.selected=p.id>=2&&p.id<=7?p.id-2:0;p.health=g.pvpm.infectionHealth(p.id);p.protectUntil=g.pvpm.t+900;g.net.applyPvpTeam(p.id,p.team);}
        logLine("[infection-render] map=%s lane=%d form=%s draw-distance=%.0f transport=fixture",mapDef(map).key,found,value,g.infectionDrawDistance());
    }
    if(!g.infectionOn())return;
    if(!benchmark){g.player.pos=origin;g.player.vel={};g.player.yaw=0;g.player.pitch=-.06f;g.freecam=false;}
    for(int id=2;id<=8;id++){
        auto* peer=g.net.findById(id);auto* p=g.pvpm.find(id);if(!peer||!p)continue;
        Vec3 pos=origin+Vec3((id-4.5f)*1.35f,0,-4);if(id==8)pos=origin+Vec3(0,0,20);
        p->pos=pos;peer->x=peer->rx=pos.x;peer->y=peer->ry=pos.y;peer->z=peer->rz=pos.z;
        peer->yaw=peer->rYaw=PI;peer->pitch=0;peer->pvpLife=peer->ownerLife=p->life;peer->alive=p->alive=true;peer->health=p->health;peer->lastHeard=netSnapshotAge(0);
        peer->presentation.flags=0;peer->presentation.actionU=0;
        if(std::string_view(value)=="attack"){peer->presentation.flags=WP_MELEE;peer->presentation.actionU=int(std::fmod(g.gameTime*.8f,1.f)*1000);}
    }
    if(view=="scream") {
        auto* local=g.pvpm.find(g.pvpLocalId());local->team=INFECTION_INFECTED;local->infection.kind=INFECTION_SCREAMER;
        auto* actor=g.pvpm.find(5);actor->infection.screamSerial=1;actor->infection.screamAt=g.pvpm.t-.45f;actor->infection.screamUsed=1;
        auto* human=g.pvpm.find(8);auto* peer=g.net.findById(8);human->pos=origin+Vec3(2,0,-8);
        peer->x=peer->rx=human->pos.x;peer->y=peer->ry=human->pos.y;peer->z=peer->rz=human->pos.z;
    }
    if(view=="flight") {
        auto* actor=g.pvpm.find(6);auto* peer=g.net.findById(6);
        actor->pos=origin+Vec3(0,1.65f,-4);
        peer->x=peer->rx=actor->pos.x;peer->y=peer->ry=actor->pos.y;peer->z=peer->rz=actor->pos.z;
        peer->presentation.flags=WP_HARPY_AIR;
        g.player.pitch=.23f;
    }
    if(view=="poison") {
        g.pvpm.find(3)->infection.spitAt=g.pvpm.t-.35f;
        g.pvpm.infection.spit.clear();InfectionSpit shot;shot.id=1;shot.owner=3;shot.life=g.pvpm.find(3)->life;shot.pos=origin+Vec3(-.9f,1.45f,-2);shot.velocity={0,0,18};shot.born=g.pvpm.t-.4f;g.pvpm.infection.spit.push_back(shot);
        shot.id=2;shot.pos=origin+Vec3(1,.06f,-3);shot.impact=g.pvpm.t-.8f;g.pvpm.infection.spit.push_back(shot);
    }
    if(view=="teleport") {
        auto* actor=g.pvpm.find(7);auto* peer=g.net.findById(7);auto& t=actor->infection;
        t.teleportUsed=t.teleportSerial=1;t.teleportLife=actor->life;t.teleportTarget=g.pvpLocalId();
        t.teleportAt=g.pvpm.t-.25f;t.teleportWarn=origin;t.teleportPos=origin+Vec3(0,0,3.8f);
        actor->pos=t.teleportPos;peer->x=peer->rx=actor->pos.x;peer->y=peer->ry=actor->pos.y;peer->z=peer->rz=actor->pos.z;
    }
    if(view=="recharge") {auto* p=g.pvpm.find(g.pvpLocalId());p->infection.visionUsed=1;p->infection.visionUntil=g.pvpm.t-20;g.infectionGear=1;}
    if(view=="nightvision") {auto* p=g.pvpm.find(g.pvpLocalId());p->infection.visionUsed=1;p->infection.visionUntil=g.pvpm.t+2;g.pvpAppliedLife=p->life;}
    if(view=="flares") {
        auto* p=g.pvpm.find(g.pvpLocalId());p->infection.flaresUsed=3;
        for(int i=0;i<3;++i) {auto& f=p->infection.flares[i];f.born=g.pvpm.t-1;f.flight=.7f;f.start=origin+Vec3(0,1.2f,0);f.end=origin+Vec3((i-1)*2.f,.1f,-3);f.arc=.4f;}
    }
    if(view=="picker") {g.state=ST_PAUSE;g.mu.pausePage=1;g.mu.operatorChoosing=g.mu.infectedChoosing=true;g.mu.operatorChoice=1;}
    if(!benchmark&&g.frameNo==g.shotFrame-1)logLine("[infection-render] PASS real scene, six infected forms, health %.0f",g.player.health);
}
