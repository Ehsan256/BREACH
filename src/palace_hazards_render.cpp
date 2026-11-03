#include "game.h"
#include "hud_layout.h"
#include <cmath>
#include <cstdio>

void Game::palaceDrawWorld() {
    if(!palaceOn())return;
    if(palaceHazards.map!=mapIndex)palaceReset();
    static Mesh keg,hoops,plate;
    if(!keg.indexCount) {
        MeshBuilder wood,metal,trap;
        wood.addLathe({{.30f,.04f},{.39f,.12f},{.44f,.45f},{.44f,.85f},{.38f,1.18f},{.30f,1.25f}},24,{.55f,.37f,.19f});
        wood.addCylinder({0,1.23f,0},.29f,.035f,24,{.38f,.25f,.13f});
        for(float y:{.16f,.57f,1.04f})metal.addCylinder({0,y,0},y==.57f?.452f:.416f,.075f,24,{.15f,.17f,.18f});
        metal.addBox({0,.74f,-.445f},{.29f,.25f,.018f},{.60f,.12f,.045f});
        metal.addBoxMat(Mat4::translation({0,.74f,-.459f})*Mat4::rotationZ(.7854f),{.10f,.10f,.013f},{1,.68f,.18f});
        metal.addBox({0,1.30f,0},{.035f,.14f,.035f},{.23f,.20f,.12f});
        trap.addBox({0,.065f,0},{1.12f,.10f,1.12f},{.18f,.20f,.17f});
        for(int x:{-1,1})for(int z:{-1,1})trap.addCylinder({x*.44f,.12f,z*.44f},.035f,.025f,10,{.45f,.43f,.32f});
        trap.addBox({0,.125f,0},{.76f,.03f,.76f},{.40f,.31f,.16f});
        for(int i=-2;i<=2;i++)trap.addBox({i*.14f,.146f,0},{.025f,.012f,.7f},{.13f,.13f,.11f});
        trap.addBox({.44f,.13f,0},{.10f,.07f,.30f},{.62f,.14f,.045f});
        keg=wood.build();hoops=metal.build();plate=trap.build();
    }
    sceneShader.use();sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);
    sceneShader.set1f("uRoughness",.82f);sceneShader.set1f("uSpecular",.12f);
    for(const auto& h:palaceHazards.items) {
        if(length2(h.pos-player.pos)>155.f*155.f&&!gunshipActive()&&!freecam)continue;
        if(h.spent) {
            sceneShader.set1i("uUseTex",0);sceneShader.set3f("uBaseColor",.11f,.085f,.055f);
            sceneShader.setMat4("uModel",Mat4::translation(h.pos+Vec3(0,.025f,0))*Mat4::scaling({.8f,.035f,.8f}));cubeMesh.draw();
            sceneShader.set3f("uBaseColor",1,1,1);continue;
        }
        sceneShader.setMat4("uModel",Mat4::translation(h.pos));
        if(h.kind){sceneShader.set1i("uUseTex",0);plate.draw();}
        else {
            sceneShader.set1i("uUseTex",1);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texWood.id);keg.draw();
            sceneShader.set1i("uUseTex",0);hoops.draw();
        }
        const float pulse=h.fuse>=0?.7f+.3f*std::sin(gameTime*28):.25f;
        sceneShader.set1f("uEmissive",h.fuse>=0?1.8f:0);
        sceneShader.set3f("uBaseColor",1,pulse*.38f,.025f);
        sceneShader.setMat4("uModel",Mat4::translation(h.pos+(h.kind?Vec3(.44f,.19f,0):Vec3(0,1.39f,0)))*Mat4::scaling(h.kind?Vec3(.05f,.035f,.12f):Vec3(.035f,.07f,.035f)));cubeMesh.draw();
        sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
    }
    sceneShader.set1i("uUseTex",0);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);
}
void Game::palaceDrawHud() {
    if(!palaceOn()||state!=ST_PLAY||gunshipActive()||(pvpOn()&&pvpm.over))return;
    const float ui=hudLayout((float)width,(float)height).ui;
    const PalaceHazard* close=nullptr;float distance=9.f;
    for(const auto& h:palaceHazards.items)if(!h.spent&&h.fuse>=0&&std::fabs(h.pos.y-player.pos.y)<2.2f) {
        float d=length(h.pos-player.pos);if(d<distance){distance=d;close=&h;}
    }
    if(!close)return;
    char text[96];snprintf(text,sizeof text,"%s / %.1fs / MOVE AWAY",close->kind?"PRESSURE TRAP":"POWDER KEG",close->fuse);
    float x=width*.5f-205*ui,y=height*.29f;
    hud.rect(x,y,410*ui,32*ui,{.14f,.025f,.008f,.9f});hud.rect(x,y,3*ui,32*ui,{1,.35f,.07f,1});
    hud.centered(fontSmall,width*.5f,y+7*ui,.43f*ui,{1,.68f,.28f,1},text);
}
