#include "game.h"
#include "pvp_drone_model.h"
#include <cmath>

namespace {
const Vec3 motor[4] = {{-.185f,.035f,-.155f},{.185f,.035f,-.155f},{-.185f,.035f,.155f},{.185f,.035f,.155f}};
float ease(float t) {t=clampf(t,0,1);return t*t*(3-2*t);}
}

void pvpBuildDroneModel(MeshBuilder& body,MeshBuilder& rotor,MeshBuilder& lights) {
    const Vec3 shell(.20f,.25f,.27f), edge(.37f,.40f,.42f), rubber(.055f,.065f,.07f);
    body.addRoundedBox({0,0,0},{.154f,.055f,.222f},.018f,shell,3);
    body.addRoundedBox({0,-.036f,.013f},{.106f,.038f,.151f},.009f,rubber,2);
    body.addRoundedBox({0,.030f,.010f},{.108f,.010f,.161f},.006f,edge,2);
    // Sloped sensor brow, vent slots and a visible replaceable battery seam.
    body.addBoxMat(Mat4::translation({0,.023f,-.094f})*Mat4::rotationX(-.22f),{.119f,.014f,.040f},shell);
    for(int i=0;i<5;i++)body.addBox({0,.036f,.018f+i*.017f},{.064f,.002f,.005f},rubber);
    body.addBox({0,-.017f,.088f},{.083f,.006f,.006f},edge);
    body.addRoundedBox({0,-.036f,-.107f},{.060f,.045f,.045f},.009f,rubber,3);
    body.addCylinderMat(Mat4::translation({0,-.036f,-.126f})*Mat4::rotationX(-PI*.5f),.018f,.015f,16,edge);
    body.addCylinderMat(Mat4::translation({0,-.036f,-.142f})*Mat4::rotationX(-PI*.5f),.014f,.002f,16,{.028f,.11f,.15f});
    body.addCapsule({.047f,.033f,.073f},{.047f,.093f,.090f},.003f,8,rubber);
    for(int i=0;i<4;i++) {
        const Vec3 p=motor[i];
        const Vec3 root(p.x<0?-.059f:.059f,.004f,p.z<0?-.064f:.064f);
        body.addCapsule(root,{p.x,.010f,p.z},.014f,8,shell);
        body.addCapsule(root+Vec3(0,.014f,0),{p.x,.022f,p.z},.004f,6,edge);
        body.addCylinder({p.x,.002f,p.z},.027f,.032f,14,rubber);
        body.addCylinder(p-Vec3(0,.006f,0),.023f,.009f,14,edge);
        body.addCapsule({p.x*.75f,-.005f,p.z*.75f},{p.x*.81f,-.074f,p.z*.81f},.006f,6,edge);
        body.addRoundedBox({p.x*.81f,-.076f,p.z*.81f},{.018f,.009f,.035f},.004f,rubber,2);
        lights.addBox({p.x,.012f,p.z+(p.z<0?-.028f:.028f)},{.023f,.010f,.003f},p.z<0?Vec3(.18f,1.35f,1.8f):Vec3(1.7f,.31f,.045f));
    }
    // Two swept blades rather than an opaque disc, with a bright hub and tips.
    rotor.addBoxMat(Mat4::rotationY(.10f),{.229f,.0035f,.017f},rubber);
    rotor.addBoxMat(Mat4::rotationY(.10f)*Mat4::translation({.091f,.002f,0}),{.023f,.002f,.018f},edge);
    rotor.addBoxMat(Mat4::rotationY(.10f)*Mat4::translation({-.091f,.002f,0}),{.023f,.002f,.018f},edge);
    rotor.addCylinder({0,-.003f,0},.009f,.010f,12,edge);
    lights.addBox({0,.038f,-.047f},{.035f,.003f,.006f},{.15f,1.2f,1.55f});
}

void pvpDrawDroneModel(Shader& shader,const Mat4& model,float rotorAngle,float light) {
    if(!wglGetCurrentContext())return;
    static Mesh body,rotor,lights;static HGLRC context=nullptr;
    if(context!=wglGetCurrentContext()) {body=Mesh();rotor=Mesh();lights=Mesh();context=wglGetCurrentContext();}
    if(!body.indexCount) {MeshBuilder b,r,l;pvpBuildDroneModel(b,r,l);body=b.build();rotor=r.build();lights=l.build();}
    shader.set1i("uUseTex",0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);
    shader.set1i("uOperatorSurface",0);shader.set1f("uEmissive",0);
    shader.set1f("uRoughness",.43f);shader.set1f("uRough",.43f);shader.set1f("uSpecular",.18f);shader.set1f("uMetal",.22f);
    shader.set3f("uBaseColor",1,1,1);shader.setMat4("uModel",model);body.draw();
    shader.set1f("uRoughness",.31f);shader.set1f("uRough",.31f);
    for(int i=0;i<4;i++) {
        float a=rotorAngle*((i==0||i==3)?1.f:-1.f)+(i&1)*.6f;
        shader.setMat4("uModel",model*Mat4::translation(motor[i]+Vec3(0,.004f,0))*Mat4::rotationY(a));rotor.draw();
    }
    shader.setMat4("uModel",model);shader.set1f("uEmissive",.7f*light);shader.set3f("uBaseColor",light,light,light);lights.draw();
    shader.set1f("uEmissive",0);shader.set1f("uMetal",0);shader.set3f("uBaseColor",1,1,1);
    shader.set1f("uRoughness",.88f);shader.set1f("uRough",.55f);shader.set1f("uSpecular",.02f);
}

void Game::pvpDrawDroneWorld() {
    if(!pvpOn()||pvpm.over)return;
    sceneShader.use();
    for(const auto& p:pvpm.pl) {
        if(evoDogsOn())continue;
        if(!p.present||!p.alive||p.health<=0||p.droneLife!=p.life||p.droneEvent<=0||p.droneUntil<=p.droneStarted)continue;
        const float age=pvpm.t-p.droneStarted,duration=p.droneUntil-p.droneStarted;
        if(age<0||age>duration+.45f||length2(p.droneOrigin-cameraPos())>110.f*110.f)continue;
        // The local hand presents the device first; the world path takes over
        // as the palm opens. Remote observers see its entire ascent.
        if(p.id==pvpLocalId()&&age<.28f)continue;
        const Vec3 forward(-std::sin(p.droneYaw),0,-std::cos(p.droneYaw));
        const float rise=ease((age-.20f)/.85f),depart=ease((age-duration)/.45f);
        Vec3 travel=forward*(.10f+2.10f*rise)+Vec3(0,1.15f*rise+3.0f*depart,0);
        float distance=length(travel),hit=0;Vec3 normal;
        if(distance>.001f&&rayWorld(p.droneOrigin,travel/distance,distance+.14f,hit,normal))travel=travel/distance*std::max(0.f,hit-.14f);
        Vec3 position=p.droneOrigin+travel;
        position.y+=std::sin(age*6.5f+p.id)*.022f*rise*(1-depart);
        const float lean=(1-rise)*-.14f+std::sin(age*3.2f)*.028f;
        const float scale=.78f*(1-.65f*depart);
        Mat4 model=Mat4::translation(position)*Mat4::rotationY(p.droneYaw)*Mat4::rotationZ(lean)*Mat4::scaling(Vec3(scale));
        pvpDrawDroneModel(sceneShader,model,age*136.f,.85f+.15f*std::sin(age*15.f));
    }
    // Finalists cannot hide their last stage behind a tied score, a spent
    // recon charge, or spawn protection. The match state owns this warning;
    // it never deploys a recon scan or mutates a player's equipment.
    for(const auto& p:pvpm.pl) {
        if(!pvpEvolutionKatanaMarked(pvpm,p))continue;
        Vec3 feet=p.pos;float yaw=0,head=1.85f;
        if(p.id==pvpLocalId()) {feet=player.pos;yaw=player.yaw;head=player.eye+.15f;}
        else if(const auto* peer=net.findById(p.id)) {
            const bool interpolated=peer->motion.accepted>0;
            feet=interpolated?Vec3(peer->rx,peer->ry,peer->rz):Vec3(peer->x,peer->y,peer->z);
            yaw=interpolated?peer->rYaw:peer->yaw;
            auto pose=remoteAnimations.find(p.id);
            head-=.75f*(pose!=remoteAnimations.end()?pose->second.animCrouch:(peer->presentation.flags&WP_CROUCH?1.f:0.f));
        } else for(const auto& bot:enemies)if(bot.pvpBotId==p.id&&bot.pvpBotLife==p.life) {
            feet=bot.pos;yaw=bot.yaw;head-=.75f*bot.animCrouch;break;
        }
        if(!std::isfinite(feet.x)||!std::isfinite(feet.y)||!std::isfinite(feet.z)||!std::isfinite(yaw))continue;
        const float phase=gameTime*5.f+p.id*.7f;
        float height=head+.65f+std::sin(phase)*.035f;
        // Start below the crown, including while crouched, and probe the rotor
        // footprint so the warning stays under tunnel roofs and stair landings.
        const Vec3 probes[]={{0,0,0},{-.31f,0,-.31f},{.31f,0,-.31f},{-.31f,0,.31f},{.31f,0,.31f}};
        for(const auto& offset:probes) {
            float hit=0;Vec3 normal;
            if(rayWorld(feet+offset+Vec3(0,.65f,0),{0,1,0},height-.65f+.18f,hit,normal))
                height=std::min(height,std::max(.65f,hit+.65f-.18f));
        }
        const Mat4 model=Mat4::translation(feet+Vec3(0,height,0))*Mat4::rotationY(yaw+std::sin(phase*.3f)*.12f)*
            Mat4::rotationZ(std::sin(phase)*.025f)*Mat4::scaling(Vec3(1.15f));
        sceneShader.set1f("uHeat",0);
        pvpDrawDroneModel(sceneShader,model,gameTime*152.f+p.id,0.f);
        // Warning lamps remain red in thermal vision. They still use normal
        // depth testing: only the minimap announces targets behind cover.
        sceneShader.set1i("uThermal",0);
        const float strobe=.22f+.78f*std::pow(std::max(0.f,std::sin(gameTime*10.f+p.id*.7f)),2.f);
        sceneShader.set1f("uEmissive",1.1f*strobe);
        sceneShader.set3f("uBaseColor",2.8f*strobe,.035f*strobe,.018f*strobe);
        for(const auto& lamp:motor) {
            sceneShader.setMat4("uModel",model*Mat4::translation(lamp+Vec3(0,.018f,0))*Mat4::scaling({.055f,.035f,.055f}));
            cubeMesh.draw();
        }
        sceneShader.setMat4("uModel",model*Mat4::translation({0,.075f,0})*Mat4::scaling({.075f,.055f,.075f}));
        sphereMesh.draw();
        sceneShader.set1i("uThermal",sceneThermalActive()?1:0);
        sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
    }
}
