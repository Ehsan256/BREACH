#include "game.h"
#include "christmas_models.h"
#include "hud_layout.h"
#include <cmath>

void Game::evoDogsDraw(Shader& shader,bool shadow){
    if(!evoDogsOn()||pvpm.over)return;
    shader.use();if(!shadow){shader.set3f("uBaseColor",1,1,1);shader.set1f("uEmissive",0);shader.set1f("uHeat",.85f);}
    for(const auto& pair:evoDogs.owners){const auto* owner=pvpm.find(pair.first);if(!owner||owner->life!=pair.second.life)continue;
        for(const auto& d:pair.second.dogs){
            const bool down=d.phase==DOG_DOWN,expired=d.phase==DOG_EXPIRED;
            const float ended=clampf((pvpm.t-d.ended)/.8f,0,1);
            if((down||expired)&&ended>=1)continue;
            Vec3 at=net.active()&&!net.isHost()?d.visual:d.pos;if(length2(at-cameraPos())>130*130)continue;
            const float fall=down?smoothstepf(0,.3f,pvpm.t-d.ended):0;
            const float scale=.75f*((down||expired)?std::max(.02f,1-ended):1);
            const Mat4 base=Mat4::translation(at+Vec3(0,-.20f*fall,0))*Mat4::rotationY(d.yaw)*Mat4::rotationZ(fall*1.25f)*Mat4::scaling(Vec3(scale));
            christmasDogModel(shader,base,d.gait,false,shadow,d.phase==DOG_CHASING?1.f:0.f,true);
        }
    }
    if(!shadow){shader.set1i("uUseTex",0);shader.set1f("uHeat",0);shader.set3f("uBaseColor",1,1,1);}
}
void Game::evoDogsHud(){
    if(!evoDogsOn()||pvpm.over||state!=ST_PLAY)return;
    const float u=hudLayout((float)width,(float)height).ui;int pursuing=0;bool incoming=false;
    for(const auto& pair:evoDogs.owners)for(const auto& d:pair.second.dogs){
        if(d.phase!=DOG_CHASING&&d.phase!=DOG_REVEALING)continue;
        if(pair.first==pvpLocalId()&&d.phase==DOG_CHASING)++pursuing;
        if(d.target==pvpLocalId()&&d.targetLife==pvpAppliedLife&&d.phase==DOG_CHASING&&length2(d.visual-player.pos)<12*12)incoming=true;
        const Vec3 at=(net.active()&&!net.isHost()?d.visual:d.pos)+Vec3(0,1.3f,0);
        if(length2(at-cameraPos())>24*24||!lineOfSight(cameraPos(),at))continue;
        const Vec4 clip=sceneFrame.vp*Vec4(at,1);if(clip.w<=.1f||clip.z< -clip.w)continue;
        const float x=(clip.x/clip.w*.5f+.5f)*width,y=(.5f-clip.y/clip.w*.5f)*height;
        if(x<30*u||x>width-30*u||y<15*u||y>height-15*u)continue;
        const Vec4 color=pair.first==pvpLocalId()?Vec4(.35f,.85f,.65f,1):Vec4(1,.50f,.22f,1);
        hud.centered(fontSmall,x,y-12*u,.25f*u,color,pair.first==pvpLocalId()?"YOUR TRACKER":"TRACKER DOG");
        hud.rect(x-22*u,y+2*u,44*u,3*u,{.025f,.03f,.035f,.85f});hud.rect(x-22*u,y+2*u,44*u*d.health/EVO_DOG_HEALTH,3*u,color);
    }
    if(pursuing&&!pvpDroneScanning()){
        char text[64];std::snprintf(text,sizeof text,"TRACKERS HUNTING: %d / REVEAL ON CONTACT",pursuing);
        hud.centered(fontSmall,width*.5f,height*.79f,.32f*u,{.58f,.88f,.70f,1},text);
    }
    if(incoming&&pvpDroneExposedUntil<=pvpm.t)hud.centered(fontSmall,width*.5f,height*.68f,.36f*u,{1,.63f,.26f,.85f+.15f*std::sin(gameTime*10)},"TRACKER APPROACHING / SHOOT THE DOG");
}

// Native renderer fixture only; gameplay and networking checks use real launches.
void evolutionDogProbe(Game& g,float){
    char value[24];if(!GetEnvironmentVariableA("MW4_DOG_PROBE",value,sizeof value)||!g.demo||g.shotPath.empty())return;
    static bool initialized=false;static Vec3 camera;
    if(!initialized&&g.frameNo>=2){
        g.pvpStop();g.net.leave();g.gameMode=MODE_PRACTICE;g.enemies.clear();g.hostilesEnabled=false;g.pvpBotCount=0;
        g.matchApplied.evolutionDogs=true;if(!g.pvpStart(PVP_EVOLUTION))return;
        bool found=false;
        for(float z=g.bounds.minZ+12;z<g.bounds.maxZ-3&&!found;z+=3)for(float x=g.bounds.minX+5;x<g.bounds.maxX-5&&!found;x+=3){
            Vec3 at(x,g.groundHeightAt(x,z,.4f,0,.4f),z);bool clear=true;
            for(float dx=-3;dx<=3&&clear;dx+=.5f)for(float dz=0;dz>=-8&&clear;dz-=.5f){
                const Vec3 p=at+Vec3(dx,0,dz);clear&=!g.circleBlocked(p.x,p.z,p.y,.4f,1.9f,0)&&std::fabs(g.groundHeightAt(p.x,p.z,.4f,p.y,.4f)-p.y)<.1f&&g.lineOfSight(at+Vec3(0,1.6f,0),p+Vec3(0,.4f,0));
            }
            if(clear){camera=at;found=true;}
        }
        if(!found){logLine("[evolution-dog-probe] FAIL no clear showcase");return;}
        auto& other=g.pvpm.addPlayer(80,0,"NIGHT RUNNER");other.life=1;other.alive=true;other.health=100;other.protectUntil=0;
        initialized=true;logLine("[evolution-dog-probe] initialized");
    }
    if(!initialized)return;
    g.clearGameplayInput();g.player.pos=camera;g.player.vel={};g.player.health=100;g.player.yaw=0;g.player.pitch=-.19f;g.deployFade=0;g.state=ST_PLAY;
    const int id=g.pvpLocalId();auto* p=g.pvpm.find(id);auto* other=g.pvpm.find(80);if(!p||!other)return;
    p->protectUntil=0;p->pos=camera;other->pos=camera+Vec3(2.4f,0,-5.4f);g.pvpm.over=false;g.evoDogsUpdate(0);
    auto& own=g.evoDogs.owners[id];own.owner=id;own.life=p->life;own.charges=1;own.request=2;own.dogs.resize(2);
    auto& opponent=g.evoDogs.owners[80];opponent.owner=80;opponent.life=1;opponent.charges=2;opponent.request=1;opponent.dogs.resize(1);
    for(int i=0;i<3;i++){
        auto& d=i<2?own.dogs[i]:opponent.dogs[0];d.serial=i<2?i+1:1;d.target=i<2?80:id;d.targetLife=i<2?1:p->life;
        d.phase=i==1?DOG_REVEALING:DOG_CHASING;d.health=100-i*28;d.started=g.pvpm.t-1;d.reached=i==1?g.pvpm.t-.6f:0;d.ended=0;
        d.pos=camera+Vec3(i==0?-2.3f:i==1?2.4f:0.f,0,i==2?-4.5f:-5.4f);d.visual=d.pos;
        d.yaw=i==0?-1.15f:i==1?1.2f:PI;d.gait=g.gameTime*.65f;
    }
    const bool command=std::string(value)=="deploy";
    if(command){g.evoDogs.launchT=g.throwTimer=.22f;g.grenadeType=GT_DRONE;}
    const bool pose=!command||(g.vm.handling.throwHandL.on&&!g.vm.handling.grenadeOn&&!g.vm.handling.pinOn&&!g.vm.handling.droneOn);
    if(g.frameNo==g.shotFrame-1)logLine("[evolution-dog-probe] capture=%d dogs=3 command=%d",g.evoDogsReveal(id,80)&&pose?1:0,command?1:0);
}
