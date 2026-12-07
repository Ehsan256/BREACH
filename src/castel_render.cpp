#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
struct FlagMeshes { Mesh pole,cloth[12];bool ready=false; };
FlagMeshes& flagMeshes() {
    static FlagMeshes m;
    if(!m.ready) {
        MeshBuilder p;
        p.addCylinder({0,.05f,0},.034f,2.1f,12,{.44f,.43f,.37f});
        p.addCylinder({0,.05f,0},.21f,.10f,16,{.23f,.24f,.25f});
        p.addSphere({0,2.15f,0},{.065f,.065f,.065f},{.76f,.65f,.39f},10,8);
        m.pole=p.build();
        for(int frame=0;frame<12;frame++) {
            MeshBuilder cloth;
            auto at=[&](float x,float y){return Vec3(x,1.35f+y,.12f*x*std::sin(x*5+y*2+frame*2*PI/12));};
            for(int x=0;x<12;x++)for(int y=0;y<5;y++) {
                const float a=.05f+x*.09f,b=a+.09f,c=y*.135f,d=c+.135f;
                Vec3 p0=at(a,c),p1=at(b,c),p2=at(b,d),p3=at(a,d);
                Vec3 n=normalize(cross(p1-p0,p3-p0));
                const Vec3 color=x==0||y==0||y==4?Vec3(.74f,.74f,.74f):Vec3(1,1,1);
                cloth.addQuad(p0,p1,p2,p3,n,{a,c},{b,c},{b,d},{a,d},color);
                cloth.addQuad(p3,p2,p1,p0,-n,{a,d},{b,d},{b,c},{a,c},color);
            }
            m.cloth[frame]=cloth.build();
        }
        m.ready=true;
    }
    return m;
}
}

void Game::castelDrawWorld() {
    if(!castelOn())return;
    auto& meshes=flagMeshes();
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);
    sceneShader.set1i("uOperatorSurface",0);sceneShader.set1f("uHeat",0);sceneShader.set1f("uRoughness",.82f);sceneShader.set1f("uSpecular",.10f);
    sceneShader.set1f("uEmissive",0);
    for(int team=0;team<2;team++) {
        Vec3 pos=pvpm.rules->castleFlag[team];float yaw=team==0?0:PI;
        const int carrier=pvpm.castleCarrier[team];
        if(carrier>=0) {
            const auto* p=pvpm.find(carrier);if(!p||!p->alive)continue;
            // First-person arms should not be hidden by the objective on our back.
            if(carrier==pvpLocalId()&&!gunshipActive())continue;
            pos=p->pos;
            if(const auto* peer=net.findById(carrier)) {
                yaw=peer->motion.accepted?peer->rYaw:peer->yaw;
                if(peer->motion.accepted)pos={peer->rx,peer->ry,peer->rz};
            }
            for(const auto& bot:enemies)if(bot.pvpBotId==carrier){yaw=bot.yaw;pos=bot.pos;}
            pos+=Mat4::rotationY(yaw).transformDir({0,.65f,.22f});
        }
        Mat4 model=Mat4::translation(pos)*Mat4::rotationY(yaw);
        sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",model);meshes.pole.draw();
        Vec4 tint=pvpTeamColor(team);sceneShader.set3f("uBaseColor",tint.x,tint.y,tint.z);
        const int frame=(int)(gameTime*12+team*3)%12;
        meshes.cloth[frame].draw();
        // A small visible stand marks the delivery circle even when its flag is stolen.
        if(carrier>=0) {
            sceneShader.setMat4("uModel",Mat4::translation(pvpm.rules->castleFlag[team]+Vec3(0,.035f,0))*Mat4::scaling({.75f,.035f,.75f}));
            cubeMesh.draw();
        }
    }
    sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uEmissive",0);sceneShader.set1f("uHeat",0);
}

void Game::castelDrawHud(const Mat4& vp) {
    if(!castelOn()||pvpm.over||gunshipActive())return;
    const auto* me=pvpm.find(pvpLocalId());if(!me)return;
    const int own=me->team,enemy=1-own;const bool carrying=pvpm.castleCarrier[enemy]==me->id;
    const float ui=hud720((float)width,(float)height),cx=width*.5f;
    const Vec4 ink(.93f,.93f,.88f,.98f),gold(1,.79f,.34f,1),panel(.025f,.032f,.04f,.83f);
    hud.rect(cx-238*ui,93*ui,476*ui,48*ui,panel);
    hud.rect(cx-238*ui,93*ui,3*ui,48*ui,carrying?gold:pvpTeamColor(own));
    hud.centered(fontSmall,cx,101*ui,.34f*ui,carrying?gold:ink,carrying?"FLAG SECURED / RETURN TO YOUR FOURTH FLOOR":"CASTEL / STEAL AND RETURN THE ENEMY FLAG");
    std::string status;
    if(pvpm.castleCarrier[own]>=0) {
        const auto* p=pvpm.find(pvpm.castleCarrier[own]);
        status="YOUR FLAG STOLEN BY "+(p?p->name:std::string("ENEMY"))+" / DEFEAT THEM TO RESET IT";
    } else if(pvpm.castleCarrier[enemy]>=0 && !carrying) {
        const auto* p=pvpm.find(pvpm.castleCarrier[enemy]);
        status="ESCORT "+(p?p->name:std::string("YOUR CARRIER"))+" TO YOUR FOURTH-FLOOR FLAG POINT";
    } else status=carrying?"RETURN TO THE HOME STAND / DEATH RESETS THE FLAG":"BOTH FLAGS ON FLOOR 4 / RESPAWN ONLY INSIDE YOUR OWN CASTLE";
    hud.centered(fontSmall,cx,124*ui,.22f*ui,pvpm.castleCarrier[own]>=0?Vec4(1,.43f,.38f,1):ink,status);

    // Fixed objective markers guide vertical traversal. Enemy carriers only
    // receive a marker when actually visible, preserving normal PvP concealment.
    for(int team=0;team<2;team++) {
        Vec3 at=pvpm.rules->castleFlag[team]+Vec3(0,2.4f,0);
        int carrier=pvpm.castleCarrier[team];
        bool runner=false;
        if(carrier>=0) {
            const auto* p=pvpm.find(carrier);if(!p||carrier==me->id)continue;
            at=p->pos+Vec3(0,3.0f,0);runner=true;
            if(p->team!=own&&!lineOfSight(cameraPos(),p->pos+Vec3(0,1.5f,0)))continue;
        }
        Vec4 clip=vp*Vec4(at,1);if(clip.w<=.1f||clip.z< -clip.w||clip.z>clip.w)continue;
        float x=(clip.x/clip.w*.5f+.5f)*width,y=(.5f-clip.y/clip.w*.5f)*height;
        if(x<55*ui||x>width-55*ui||y<155*ui||y>height-150*ui)continue;
        Vec4 color=pvpTeamColor(team);float r=7*ui;
        hud.line(x-r,y,x,y-r,1.5f*ui,color);hud.line(x,y-r,x+r,y,1.5f*ui,color);
        hud.line(x+r,y,x,y+r,1.5f*ui,color);hud.line(x,y+r,x-r,y,1.5f*ui,color);
        char label[96];snprintf(label,sizeof label,"%s / %.0fm",runner?"FLAG CARRIER":team==own?(carrying?"RETURN HERE - F4":"DEFEND - F4"):"STEAL - F4",length(at-player.pos));
        hud.centered(fontSmall,x,y+12*ui,.23f*ui,color,label);
    }
}
