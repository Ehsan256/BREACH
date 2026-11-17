#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
const char* riotZoneName(int zone) {
    static const char* names[]={"A / THE CRUCIBLE","B / WEST ROOF","C / NORTH LOADING","D / EAST ROOF","E / SOUTH LOADING"};
    return names[clampInt(zone,0,4)];
}
void riotDiamond(HUD& hud,float x,float y,float radius,const Vec4& color) {
    hud.line(x,y-radius,x+radius,y,2,color);hud.line(x+radius,y,x,y+radius,2,color);
    hud.line(x,y+radius,x-radius,y,2,color);hud.line(x-radius,y,x,y-radius,2,color);
}
}

void Game::rocketRiotHud() {
    if(!rocketRiotOn()||pvpm.over||state==ST_MENU||!pvpm.rules||pvpm.rules->points.empty())return;
    const auto L=hudLayout((float)width,(float)height);const float u=L.ui;
    const auto* me=pvpm.find(pvpLocalId());const int points=me?me->score:0;
    if(riotSeenEpoch!=pvpm.epoch) {riotSeenEpoch=pvpm.epoch;riotSeenEvent=-1;riotSeenScore=points;riotScorePulse=0;}
    if(riotSeenEvent!=pvpm.riotEvent) {
        riotSeenEvent=pvpm.riotEvent;riotAnnounce=2.6f;
        if(!mute&&!pvpm.riotWaiting)audio.play(SND_EQUIP,.35f,0,1.15f);
    }
    if(points>riotSeenScore) {
        riotSeenScore=points;riotScorePulse=.65f;
        if(!mute)audio.play(SND_UI,.15f,0,1.25f);
    }
    if(state!=ST_PAUSE) {
        riotScorePulse=std::max(0.f,riotScorePulse-frameTime);
        if(!hfx.pvpKill.active())riotAnnounce=std::max(0.f,riotAnnounce-frameTime);
    }
    if(wpnMenuOpen||gadgetPickOpen||upg.open||scopeFade>.5f)return;
    const bool holding=pvpm.riotOccupant==pvpLocalId()&&!pvpm.riotContested&&!pvpm.riotWaiting;
    const Vec4 cyan(.24f,.94f,.91f,1),orange(1,.65f,.18f,1),red(1,.3f,.17f,1),white(.95f,.97f,.97f,1),dim(.65f,.76f,.78f,1);
    const Vec4 ink=pvpm.riotWaiting?dim:pvpm.riotContested?red:holding?cyan:orange;
    const auto& panel=L[HE_BOSS];
    hud.rect(panel.x,panel.y,panel.w,panel.h,{.015f,.03f,.035f,.94f});
    hud.rect(panel.x,panel.y,3*u,panel.h,ink);
    riotDiamond(hud,panel.x+23*u,panel.y+22*u,12*u*(1+.07f*std::sin(gameTime*5)),ink);
    hud.text(fontSmall,panel.x+45*u,panel.y+6*u,.37f*u,white,riotZoneName(pvpm.riotZone));
    char timer[48];std::snprintf(timer,sizeof timer,"MOVE IN %02d",(int)std::ceil(pvpm.riotZoneLeft));
    hud.text(fontSmall,panel.r()-fontSmall.measure(timer,.27f*u)-10*u,panel.y+10*u,.27f*u,ink,timer);
    const char* status=pvpm.riotWaiting?"WAITING FOR TWO PLAYERS":pvpm.riotContested?"CONTESTED / BLAST THEM OUT":holding?"SCORING +1 / SECOND":"GET INSIDE THE BLAST ZONE";
    hud.text(fontSmall,panel.x+45*u,panel.y+25*u,.25f*u,ink,status);
    hud.rect(panel.x,panel.b()-2*u,panel.w*clampf(pvpm.riotZoneLeft/25,0,1),2*u,ink);
    hud.centered(fontSmall,width*.5f,L[HE_OBJECTIVE].y+7*u,.29f*u,pvpm.riotOvertime?red:dim,
        pvpm.riotOvertime?"SUDDEN DEATH / TAKE THE LEAD TO WIN":"HOLD THE ZONE TO SCORE / KILLS CLEAR THE WAY");

    const auto& card=L[HE_TEAMMATES];
    hud.rect(card.x,card.y,card.w,110*u,{.014f,.028f,.034f,.92f});
    hud.rect(card.x,card.y,card.w,2*u,ink);
    hud.text(fontSmall,card.x+11*u,card.y+10*u,.31f*u,ink,"BLAST ZONE POINTS");
    hud.text(fontSmall,card.x+11*u,card.y+33*u,(.91f+.15f*riotScorePulse)*u,white,std::to_string(points));
    hud.text(fontSmall,card.x+77*u,card.y+46*u,.37f*u,dim,"/ 75");
    if(riotScorePulse>0)hud.text(fontSmall,card.r()-40*u,card.y+(32-12*(1-riotScorePulse/.65f))*u,.58f*u,{cyan.x,cyan.y,cyan.z,riotScorePulse/.65f},"+1");
    hud.rect(card.x+11*u,card.y+70*u,card.w-22*u,4*u,{.2f,.3f,.32f,1});
    hud.rect(card.x+11*u,card.y+70*u,(card.w-22*u)*clampf(points/75.f,0,1),4*u,cyan);
    hud.text(fontSmall,card.x+11*u,card.y+85*u,.25f*u,riot.jumpFlash>0?cyan:dim,riot.jumpFlash>0?"BLAST JUMP / AIRBORNE":"AIM DOWN / BLAST TO JUMP");
    hud.text(fontSmall,card.x+11*u,card.y+98*u,.23f*u,dim,"RAMPS REACH EVERY ZONE");

    // The objective marker is public. It never reveals the positions of players.
    const auto& zone=pvpm.rules->points[clampInt(pvpm.riotZone,0,(int)pvpm.rules->points.size()-1)];
    const Vec4 clip=sceneFrame.vp*Vec4(zone.pos+Vec3(0,1.2f,0),1);
    if(state==ST_PLAY&&!keys[VK_TAB]&&clip.w>.05f&&clip.z>=-clip.w) {
        float x=(clip.x/clip.w*.5f+.5f)*width,y=(.5f-clip.y/clip.w*.5f)*height;
        x=clampf(x,L.safe.x+22*u,L.safe.r()-22*u);y=clampf(y,L[HE_BANNER].b()+10*u,height-155*u);
        const float distance=length(zone.pos-player.pos);
        if(distance>zone.radius+1) {
            riotDiamond(hud,x,y,11*u,ink);
            char label[48];std::snprintf(label,sizeof label,"%c  %.0f M",zone.name,distance);
            hud.centered(fontSmall,x,y+16*u,.28f*u,ink,label);
        }
    }
    if(riotAnnounce>0&&!pvpm.riotWaiting&&state==ST_PLAY&&!hfx.pvpKill.active()&&!keys[VK_TAB]) {
        const auto& b=L[HE_BANNER];const float enter=smoothstepf(0,.22f,2.6f-riotAnnounce),alpha=std::min(enter,riotAnnounce/.6f);
        const float y=b.y-(1-enter)*10*u;
        hud.rect(b.x,y,b.w,68*u,{.015f,.034f,.04f,.92f*alpha});
        hud.rect(b.x,y,b.w*enter,3*u,{cyan.x,cyan.y,cyan.z,alpha});
        riotDiamond(hud,b.x+33*u,y+34*u,18*u,{cyan.x,cyan.y,cyan.z,alpha});
        hud.text(fontSmall,b.x+65*u,y+10*u,.62f*u,{.95f,.97f,.97f,alpha},"BLAST ZONE MOVED");
        hud.text(fontSmall,b.x+65*u,y+43*u,.32f*u,{cyan.x,cyan.y,cyan.z,alpha},riotZoneName(pvpm.riotZone));
    }
}

void Game::rocketRiotDrawWorld() {
    if(!rocketRiotOn()||pvpm.over||!pvpm.rules||pvpm.rules->points.empty())return;
    static Mesh ring;
    if(!ring.indexCount&&glGenVertexArrays) {
        MeshBuilder b;
        for(int i=0;i<64;i++) {
            const float a=2*PI*i/64,z=a+2*PI/64*.82f;
            const Vec3 p(std::cos(a),0,std::sin(a)),q(std::cos(z),0,std::sin(z));
            b.addQuad(p*.96f,q*.96f,q,p,{0,1,0},{0,0},{1,0},{1,1},{0,1},{1,1,1});
        }
        ring=b.build();
    }
    const auto& point=pvpm.rules->points[clampInt(pvpm.riotZone,0,(int)pvpm.rules->points.size()-1)];
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);sceneShader.set1f("uHeat",0);
    sceneShader.set3f("uBaseColor",pvpm.riotContested?1:.22f,pvpm.riotContested?.25f:.93f,pvpm.riotContested?.12f:.86f);
    sceneShader.set1f("uEmissive",.55f+.12f*std::sin(gameTime*4));sceneShader.set1f("uRoughness",.8f);sceneShader.set1f("uSpecular",.02f);
    sceneShader.setMat4("uModel",Mat4::translation(point.pos+Vec3(0,.045f,0))*Mat4::scaling({point.radius,1,point.radius}));ring.draw();
    sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
}
