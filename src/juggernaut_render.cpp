#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
std::string relayName(const std::string& value) {
    std::string text;
    for(unsigned char c:value)if(c>=32&&c<127){text.push_back((char)c);if(text.size()==22)break;}
    return text.empty()?"PLAYER":text;
}
void relayShield(HUD& hud,float x,float y,float r,const Vec4& color) {
    const Vec2 p[]={{-.72f,-.68f},{0,-1},{.72f,-.68f},{.62f,.3f},{0,1},{-.62f,.3f},{-.72f,-.68f}};
    for(int i=0;i<6;i++)hud.line(x+p[i].x*r,y+p[i].y*r,x+p[i+1].x*r,y+p[i+1].y*r,std::max(1.f,r*.10f),color);
    hud.line(x-r*.32f,y-r*.28f,x+r*.32f,y-r*.28f,std::max(1.f,r*.15f),color);
    hud.line(x-r*.24f,y+r*.2f,x,y+r*.42f,std::max(1.f,r*.08f),color);
    hud.line(x,y+r*.42f,x+r*.24f,y+r*.2f,std::max(1.f,r*.08f),color);
}
Vec3 relayPosition(const PvpPlayer& owner,const Net& net) {
    const auto* peer=net.findById(owner.id);
    return peer&&!peer->local&&peer->motion.accepted>0?Vec3(peer->rx,peer->ry,peer->rz):owner.pos;
}
}

void Game::juggernautHud() {
    if(!pvpm.active||pvpm.mode!=PVP_JUGGERNAUT||state==ST_MENU||pvpm.over)return;
    const auto layout=hudLayout((float)width,(float)height);
    const float u=layout.ui,cx=width*.5f;
    const auto* me=pvpm.find(pvpLocalId());
    const auto* owner=pvpm.find(pvpm.juggernautId);
    const bool valid=owner&&owner->present&&owner->alive,own=valid&&owner->id==pvpLocalId();
    const Vec4 gold(1,.68f,.23f,1),red(1,.34f,.20f,1),white(.95f,.97f,.98f,1),dim(.64f,.73f,.77f,1);
    const Vec4 accent=own?gold:red;
    if(juggernautSeenEvent!=pvpm.juggernautEvent) {
        juggernautSeenEvent=pvpm.juggernautEvent;juggernautAnnounce=valid?3.4f:0;
        if(valid&&!mute)audio.play(own?SND_POWERUP:SND_EQUIP,own?.52f:.34f);
    }
    // Both cards use the banner zone. Give the confirmed kill its full beat,
    // then animate the armor handover instead of drawing two titles together.
    const bool elimination=hfx.pvpKill.active();
    if(state!=ST_PAUSE&&!elimination)juggernautAnnounce=std::max(0.f,juggernautAnnounce-frameTime);
    // These panels own the left/centre of the screen. Keep handovers and their
    // lifetime current while hidden, rather than painting over their controls.
    if(wpnMenuOpen||gadgetPickOpen||upg.open||scopeFade>.5f)return;

    const auto& objective=layout[HE_OBJECTIVE];
    hud.centered(fontSmall,cx,objective.y+7*u,.30f*u,dim,
        !valid?"WAITING FOR TWO PLAYERS":own?"SURVIVE +1 / SECOND  |  ANY WEAPON / ALL GADGETS":"DEFEAT THE TARGET +25  |  TAKE THE ARMOR");
    const auto& bar=layout[HE_BOSS];
    hud.rect(bar.x,bar.y,bar.w,bar.h,{.015f,.023f,.03f,.90f});
    hud.rect(bar.x,bar.y,3*u,bar.h,valid?accent:dim);
    relayShield(hud,bar.x+23*u,bar.y+23*u,14*u,valid?accent:dim);
    const std::string label=!valid?"ARMOR AWAITING A CHALLENGER":own?"YOU ARE THE JUGGERNAUT":relayName(owner->name)+" / JUGGERNAUT";
    const float labelScale=hudFit(.38f*u,fontSmall.measure(label,.38f*u),bar.w-140*u);
    hud.text(fontSmall,bar.x+47*u,bar.y+7*u,labelScale,white,label);
    char hp[48];std::snprintf(hp,sizeof hp,"%.0f / %d",valid?owner->health:0,pvpm.juggernautHealth);
    hud.text(fontSmall,bar.r()-fontSmall.measure(hp,.27f*u)-10*u,bar.y+11*u,.27f*u,valid?accent:dim,hp);
    const float fill=valid?clampf(owner->health/std::max(1,pvpm.juggernautHealth),0,1):0;
    const float bx=bar.x+47*u,bw=bar.w-59*u,by=bar.y+30*u;
    hud.rect(bx,by,bw,7*u,{.25f,.28f,.30f,.62f});
    hud.rect(bx,by,bw*fill,7*u,fill<.25f?red:gold);
    for(int i=1;i<10;i++)hud.rect(bx+bw*i/10,by,u,7*u,{.02f,.03f,.04f,.8f});

    const auto& card=layout[HE_TEAMMATES];
    hud.rect(card.x,card.y,card.w,85*u,{.013f,.024f,.032f,.90f});
    hud.rect(card.x,card.y,card.w,2*u,valid?accent:dim);
    hud.text(fontSmall,card.x+10*u,card.y+10*u,.33f*u,valid?accent:dim,!valid?"RELAY / GET READY":own?"ARMORED / STAY ALIVE":"CHALLENGER / TAKE IT");
    hud.text(fontSmall,card.x+10*u,card.y+32*u,.70f*u,white,std::to_string(me?me->score:0));
    hud.text(fontSmall,card.x+78*u,card.y+42*u,.27f*u,dim,"YOUR POINTS");
    hud.text(fontSmall,card.x+10*u,card.y+68*u,.25f*u,dim,own?"+1 EACH SECOND YOU SURVIVE":"OTHER CHALLENGERS ARE ALLIES");
    if(own) {
        const float progress=std::fmod(std::max(0.f,pvpm.t),1.f);
        hud.rect(card.x,card.y+83*u,card.w*progress,2*u,gold);
    }

    // A public target beacon makes the relay easy to follow without revealing
    // the challengers. It uses the same interpolated origin as their model.
    if(valid&&!own&&me&&me->alive&&state==ST_PLAY) {
        const Vec3 at=relayPosition(*owner,net)+Vec3(0,2.20f,0);
        const Vec4 clip=sceneFrame.vp*Vec4(at,1);
        if(std::isfinite(clip.x+clip.y+clip.z+clip.w)&&clip.w>.05f&&clip.z>=-clip.w) {
            float x=(clip.x/clip.w*.5f+.5f)*width,y=(.5f-clip.y/clip.w*.5f)*height;
            if(x>24*u&&x<width-24*u&&y>bar.b()+18*u&&y<height-125*u) {
                const float pulse=1+.08f*std::sin(gameTime*4);
                hud.rect(x-32*u,y-22*u,64*u,43*u,{.01f,.017f,.024f,.72f});
                relayShield(hud,x,y-7*u,10*u*pulse,gold);
                char distance[32];std::snprintf(distance,sizeof distance,"%.0f M",length(at-player.pos));
                hud.centered(fontSmall,x,y+7*u,.25f*u,gold,distance);
            }
        }
    }
    if(juggernautAnnounce>0&&valid&&state==ST_PLAY&&!elimination) {
        const auto& banner=layout[HE_BANNER];
        const float age=3.4f-juggernautAnnounce,enter=smoothstepf(0,.26f,age),fade=std::min(enter,clampf(juggernautAnnounce/.65f,0,1));
        const float y=banner.y+(1-enter)*-11*u,w=banner.w;
        hud.rect(banner.x,y,w,76*u,{.018f,.025f,.035f,.93f*fade});
        const Vec4 ink(accent.x,accent.y,accent.z,fade);
        hud.rect(banner.x,y,w*enter,3*u,ink);
        hud.rect(banner.x,y+73*u,w*enter,2*u,{accent.x,accent.y,accent.z,.45f*fade});
        relayShield(hud,banner.x+34*u,y+38*u,(20+2*(1-enter))*u,ink);
        const char* title=own?"THE ARMOR IS YOURS":"NEW JUGGERNAUT";
        hud.text(fontSmall,banner.x+68*u,y+12*u,.67f*u,ink,title);
        const std::string sub=own?"EVERY SECOND COUNTS / KEEP MOVING":relayName(owner->name)+" HAS THE ARMOR / TAKE THEM DOWN";
        hud.text(fontSmall,banner.x+68*u,y+48*u,hudFit(.30f*u,fontSmall.measure(sub,.30f*u),w-80*u),{.90f,.94f,.97f,fade},sub);
        // Short outward chevrons give the handover a clear impact without
        // full-screen flashes, camera shakes or concealing the crosshair.
        for(int side:{-1,1})for(int i=0;i<3;i++) {
            const float x=cx+side*(w*.5f+(8+i*8+age*12)*u);
            hud.line(x-side*5*u,y+27*u,x,y+38*u,2*u,{accent.x,accent.y,accent.z,fade*(1-i*.24f)*std::max(0.f,1-age)});
            hud.line(x,y+38*u,x-side*5*u,y+49*u,2*u,{accent.x,accent.y,accent.z,fade*(1-i*.24f)*std::max(0.f,1-age)});
        }
    }
}

void Game::juggernautDrawWorld() {
    if(!pvpm.active||pvpm.over||pvpm.mode!=PVP_JUGGERNAUT)return;
    const auto* owner=pvpm.find(pvpm.juggernautId);
    if(!owner||!owner->present||!owner->alive||owner->id==pvpLocalId())return;
    const Vec3 at=relayPosition(*owner,net);
    if(length2(at-cameraPos())>125*125)return;
    static Mesh marker;
    if(!marker.indexCount&&glGenVertexArrays) {
        MeshBuilder b;
        for(int i=0;i<16;i++) {
            const float a=2*PI*i/16,beta=a+2*PI/16*.60f;
            const Vec3 p(std::cos(a),0,std::sin(a)),q(std::cos(beta),0,std::sin(beta));
            b.addQuad(p*.61f,q*.61f,q*.68f,p*.68f,{0,1,0},{0,0},{1,0},{1,1},{0,1},{1,.50f,.10f});
        }
        marker=b.build();
    }
    sceneShader.use();sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uEmissive",.34f);sceneShader.set1f("uRoughness",.68f);sceneShader.set1f("uSpecular",.08f);sceneShader.set1f("uHeat",0);
    sceneShader.setMat4("uModel",Mat4::translation(at+Vec3(0,.035f,0))*Mat4::rotationY(gameTime*.25f));marker.draw();
    sceneShader.set1f("uEmissive",0);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);sceneShader.set3f("uBaseColor",1,1,1);
}
