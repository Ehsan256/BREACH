#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
void wing(MeshBuilder& b,Vec3 a,Vec3 c,Vec3 d,Vec3 e,Vec3 color) {
    if(cross(c-a,d-a).y<0)std::swap(c,e);
    const Vec3 up(0,.055f,0),normal(0,1,0);
    Vec3 v[]={a,c,d,e};
    b.addQuad(a+up,c+up,d+up,e+up,normal,{0,0},{1,0},{1,1},{0,1},color);
    b.addQuad(e-up,d-up,c-up,a-up,-normal,{0,0},{1,0},{1,1},{0,1},color*.75f);
    for(int i=0;i<4;i++){Vec3 p=v[i],q=v[(i+1)%4];b.addQuad(p-up,q-up,q+up,p+up,normalize(cross(q-p,up)),{0,0},{1,0},{1,1},{0,1},color*.8f);}
}
void body(MeshBuilder& b,Vec3 at,float scale,Vec3 color) {
    MeshBuilder part;part.addLathe({{0,-4},{.22f,-3.4f},{.46f,-2.1f},{.50f,-.2f},{.36f,2.1f},{.14f,3.8f},{0,4}},20,color);
    const Mat4 m=Mat4::translation(at)*Mat4::rotationX(PI*.5f)*Mat4::scaling(Vec3(scale));
    const uint32_t offset=(uint32_t)b.vertices.size();
    for(auto v:part.vertices){v.pos=m.transformPoint(v.pos);v.normal=normalize(Vec3(v.normal.x,-v.normal.z,v.normal.y));b.vertices.push_back(v);}
    for(auto i:part.indices)b.indices.push_back(i+offset);
}
}
void buildAirMarker(MeshBuilder& b) {
    const Vec3 purple(.46f,.12f,.60f),metal(.19f,.22f,.20f);
    b.addLathe({{0,-.05f},{.031f,-.05f},{.034f,-.044f},{.034f,.040f},{.027f,.05f},{0,.05f}},18,metal);
    b.addCylinder({0,-.028f,0},.0345f,.046f,18,purple);
    b.addCylinder({0,.05f,0},.011f,.013f,12,{.38f,.39f,.35f});
    b.addBox({.034f,.012f,0},{.006f,.09f,.016f},{.30f,.32f,.27f});
    b.addBox({0,.020f,-.035f},{.041f,.009f,.002f},{.9f,.84f,.66f});
}
void buildAirAircraft(MeshBuilder& b,bool ww2) {
    Vec3 paint=ww2?Vec3(.25f,.29f,.20f):Vec3(.27f,.31f,.34f);
    body(b,{},1,paint);
    b.addSphere({0,.37f,-1.65f},{.31f,.27f,.86f},{.13f,.22f,.27f},14,8);
    for(int side:{-1,1}) {
        float s=(float)side;
        if(ww2) {
            wing(b,{s*.25f,0,-.85f},{s*5.7f,0,-.25f},{s*5.5f,0,1.05f},{s*.25f,0,1.1f},paint);
            body(b,{s*2.25f,-.05f,-.55f},.40f,paint*.85f);

        } else {
            wing(b,{s*.25f,0,-1.8f},{s*4.3f,0,1.65f},{s*3.9f,0,2.2f},{s*.25f,0,1.1f},paint);
            b.addCylinderMat(Mat4::translation({s*.40f,-.18f,.55f})*Mat4::rotationX(PI*.5f),.26f,1.8f,16,paint*.65f);
            b.addBox({s*1.9f,-.18f,.4f},{.12f,.4f,.8f},paint*.6f);
        }
        wing(b,{s*.12f,.12f,2.65f},{s*1.9f,.12f,3.30f},{s*1.8f,.12f,3.8f},{s*.1f,.12f,3.6f},paint);
    }
    b.addBoxMat(Mat4::translation({0,.65f,3.05f})*Mat4::rotationX(-.25f),{.12f,1.4f,1.15f},paint);
}
void buildAirBomb(MeshBuilder& b,bool missile) {
    b.addLathe({{0,-.65f},{.11f,-.52f},{.14f,-.30f},{.14f,.36f},{.08f,.48f},{.08f,.62f}},14,missile?Vec3(.65f,.66f,.60f):Vec3(.22f,.26f,.16f));
    b.addBox({0,.47f,0},{.55f,.27f,.04f},{.30f,.32f,.26f});
    b.addBox({0,.47f,0},{.04f,.27f,.55f},{.30f,.32f,.26f});
    b.addCylinder({0,-.35f,0},.145f,.07f,14,{.74f,.58f,.10f});
}
void Game::airDrawWorld() {
    if(air.strikes.empty()||!airAvailable())return;
    static Mesh aircraft[2],bombs[2],marker,redMarker;
    if(!marker.indexCount){MeshBuilder b;buildAirMarker(b);marker=b.build();for(auto& v:b.vertices)if(v.color.z>v.color.y*2)v.color={.76f,.045f,.018f};redMarker=b.build();for(int i=0;i<2;i++){MeshBuilder a,c;buildAirAircraft(a,i!=0);buildAirBomb(c,i==0);aircraft[i]=a.build();bombs[i]=c.build();}}
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set3f("uBaseColor",1,1,1);
    sceneShader.set1f("uRoughness",.55f);sceneShader.set1f("uSpecular",.16f);
    for(const auto& s:air.strikes) {
        sceneShader.setMat4("uModel",Mat4::translation(s.pos)*Mat4::scaling(Vec3(1.7f)));(s.gunship?redMarker:marker).draw();
        const float travel=(s.age-AIR_WARNING)*26.f;
        if(!s.gunship&&s.age>AIR_WARNING-2&&s.age<AIR_WARNING+3) {
            Vec3 p=s.pos+Vec3(0,s.ww2?27.f:32.f,-travel);
            Mat4 plane=Mat4::translation(p)*Mat4::rotationZ(std::sin(s.age)*.035f);
            sceneShader.setMat4("uModel",plane);aircraft[s.ww2?1:0].draw();
            if(s.ww2)for(int side:{-1,1})for(int blade=0;blade<2;blade++){sceneShader.set3f("uBaseColor",.13f,.14f,.12f);sceneShader.setMat4("uModel",plane*Mat4::translation({side*2.25f,0,-2.2f})*Mat4::rotationZ(s.age*120+blade*PI*.5f)*Mat4::scaling({1.7f,.07f,.07f}));cubeMesh.draw();}sceneShader.set3f("uBaseColor",1,1,1);
        }
        for(int i=0;i<7;i++) {
            float remaining=AIR_WARNING+i*.34f-s.age;
            if(remaining<=0||remaining>1.2f)continue;
            float a=i*2.39996f,r=i?2.5f+(i%3)*2.1f:0;
            Vec3 at=s.pos+Vec3(std::cos(a)*r,0,std::sin(a)*r);float hit;Vec3 normal;
            if(!palaceAirTarget(at))continue;
            const Vec3 above=at+Vec3(0,90,0);if(airRay(above,{0,-1,0},100,hit,normal))at=above+Vec3(0,-hit+.12f,0);
            const bool missile=(s.gunship||!s.ww2)&&(i%2==1);
            Vec3 p=at+Vec3(missile?remaining*6:0,remaining*remaining*22,0);
            sceneShader.setMat4("uModel",Mat4::translation(p)*Mat4::rotationZ(missile?-.2f:0));bombs[missile?0:1].draw();
            if(missile) {
                sceneShader.set1f("uEmissive",2);sceneShader.set3f("uBaseColor",1,.40f,.10f);
                sceneShader.setMat4("uModel",Mat4::translation(p+Vec3(0,1.2f,0))*Mat4::scaling({.11f,.65f,.11f}));sphereMesh.draw();
                sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
            }
        }
    }
    sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);
}
void Game::airDrawHud(const Mat4& vp) {
    if(air.strikes.empty()||!airAvailable()||state==ST_MENU)return;
    const float ui=hudLayout((float)width,(float)height).ui;
    const AirStrike* closest=nullptr;float nearestDistance=28.f;
    auto project=[&](Vec3 at,Vec2& out){Vec4 c=vp*Vec4(at,1);if(c.w<=.1f||c.z< -c.w)return false;out={(c.x/c.w*.5f+.5f)*width,(.5f-c.y/c.w*.5f)*height};return true;};
    for(const auto& s:air.strikes)if(s.age<AIR_WARNING+AIR_BARRAGE) {
        float dist=length(player.pos-s.pos);if(dist<nearestDistance){nearestDistance=dist;closest=&s;}
        const Vec4 tint=s.gunship?Vec4(1,.18f,.07f,.65f+.20f*std::sin(s.age*8)):Vec4(.80f,.30f,1,.55f+.20f*std::sin(s.age*8));
        for(int i=0;i<48;i++) {
            float a=2*PI*i/48,b=2*PI*(i+1)/48;Vec2 p,q;
            if(project(s.pos+Vec3(std::cos(a)*AIR_RADIUS,.12f,std::sin(a)*AIR_RADIUS),p)&&project(s.pos+Vec3(std::cos(b)*AIR_RADIUS,.12f,std::sin(b)*AIR_RADIUS),q))hud.line(p.x,p.y,q.x,q.y,1.5f*ui,tint);
        }
        Vec2 p;if(project(s.pos+Vec3(0,3.7f,0),p)&&p.x>40&&p.x<width-40&&p.y>30&&p.y<height-100){
            char txt[64];snprintf(txt,sizeof txt,s.age<AIR_WARNING?"AIR SUPPORT / %.1fs":"BARRAGE / CLEAR THE AREA",std::max(0.f,AIR_WARNING-s.age));
            hud.centered(fontSmall,p.x,p.y,.36f*ui,s.gunship?Vec4(1,.4f,.22f,1):Vec4(.94f,.63f,1,1),s.gunship?std::string("C130 / FRIENDLY FIRE / ")+txt:txt);
        }
    }
    if(!closest)return;
    const auto& s=*closest;const int me=net.active()?net.myId():pvpOn()?pvpLocalId():1;
    const auto* local=pvpm.find(me);const bool friendly=!s.gunship&&s.owner!=me&&((net.active()&&net.coop())||(pvpOn()&&pvpm.teamMode()&&local&&local->team==s.team));
    const bool exposed=!friendly&&airExposed(s,player.pos);
    const float x=width*.5f-190*ui,y=height*.20f,w=380*ui;
    hud.rect(x,y,w,57*ui,s.gunship?Vec4(.09f,.015f,.01f,.90f):Vec4(.06f,.015f,.08f,.90f));hud.rect(x,y,3*ui,57*ui,s.gunship?Vec4(1,.18f,.08f,1):Vec4(.85f,.3f,1,1));
    char text[80];snprintf(text,sizeof text,s.age<AIR_WARNING?"AIR SUPPORT INBOUND / %.1fs":"AIR SUPPORT / BOMBS FALLING",std::max(0.f,AIR_WARNING-s.age));
    hud.centered(fontSmall,width*.5f,y+7*ui,.46f*ui,s.gunship?Vec4(1,.55f,.35f,1):Vec4(1,.72f,1,1),text);
    std::string detail=s.gunship?(exposed?"C130 / RED ZONE / FRIENDLY FIRE / MOVE":"C130 / RED SMOKE / FRIENDLY FIRE"):friendly?"FRIENDLY AIR SUPPORT":exposed?"DANGER / LEAVE THE PURPLE ZONE":"KEEP CLEAR OF PURPLE SMOKE";
    hud.centered(fontSmall,width*.5f,y+29*ui,.34f*ui,exposed?Vec4(1,.34f,.25f,1):Vec4(.75f,.7f,.8f,1),detail);
}
