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
}
