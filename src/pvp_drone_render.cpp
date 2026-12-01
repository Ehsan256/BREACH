#include "game.h"
#include "hud_layout.h"
#include "pvp_visibility.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
float ease(float value) {value=clampf(value,0,1);return value*value*(3-2*value);}
void ring(HUD& hud,float x,float y,float radius,float thickness,const Vec4& color,float turn=0) {
    constexpr int segments=24;
    for(int i=0;i<segments;i++) {
        const float a=turn+2*PI*i/segments,b=turn+2*PI*(i+1)/segments;
        hud.line(x+std::cos(a)*radius,y+std::sin(a)*radius,x+std::cos(b)*radius,y+std::sin(b)*radius,thickness,color);
    }
}
void droneIcon(HUD& hud,float x,float y,float scale,float phase,const Vec4& color) {
    hud.line(x-12*scale,y-8*scale,x+12*scale,y+8*scale,2*scale,color);
    hud.line(x-12*scale,y+8*scale,x+12*scale,y-8*scale,2*scale,color);
    hud.rect(x-5*scale,y-4*scale,10*scale,8*scale,color);
    for(int sx:{-1,1})for(int sy:{-1,1}) {
        const float px=x+sx*13*scale,py=y+sy*9*scale;
        ring(hud,px,py,5*scale,1.2f*scale,Vec4(color.x,color.y,color.z,color.w*.65f));
        const float ax=std::cos(phase+sx*sy)*5*scale,ay=std::sin(phase+sx*sy)*5*scale;
        hud.line(px-ax,py-ay,px+ax,py+ay,1.7f*scale,color);
    }
}
std::string cleanName(const std::string& value) {
    std::string out;for(unsigned char c:value)if(c>=32&&c<127){out.push_back((char)c);if(out.size()==24)break;}
    return out.empty()?"AN ENEMY DRONE":out;
}
}

void Game::pvpDrawDroneHud(const Mat4& vp) {
    if(!pvpOn()||pvpm.over||state!=ST_PLAY)return;
    const HudLayout layout=hudLayout((float)width,(float)height);
    const float ui=layout.ui,clock=pvpm.t;
    const bool scanning=pvpDroneScanning();
    const float scanSeconds=evoDogsOn()?EVO_DOG_REVEAL:PVP_DRONE_SECONDS;
    const Vec4 cyan(.35f,.94f,1,1),amber(1,.66f,.20f,1);
    if(scanning) {
        const auto* me=pvpm.find(pvpLocalId());
        const auto contacts=pvpRadarContacts(pvpm,net.players(),pvpLocalId(),me?me->team:net.myTeam(),net.active(),net.ffa());
        const float remaining=clampf(pvpDroneScanUntil-clock,0,scanSeconds),fade=clampf(remaining/.18f,0,1);
        const float acquire=1-ease((scanSeconds-remaining)/.18f),pulse=.84f+.16f*std::sin(clock*11);
        for(const auto& contact:contacts) {
            if(contact.friendly||!pvpDroneCanReveal(contact.id))continue;
            float left=(float)width,right=0,top=(float)height,bottom=0;bool front=true;
            // Match the existing human body/head bounds without altering collision.
            for(int x:{-1,1})for(int y:{0,1})for(int z:{-1,1}) {
                const Vec3 point=contact.pos+Vec3(x*.38f,y?1.94f:0,z*.38f);
                const Vec4 clip=vp*Vec4(point,1);
                if(!std::isfinite(clip.x+clip.y+clip.z+clip.w)||clip.w<=.05f||clip.z< -clip.w){front=false;continue;}
                const float sx=(clip.x/clip.w*.5f+.5f)*width,sy=(.5f-clip.y/clip.w*.5f)*height;
                left=std::min(left,sx);right=std::max(right,sx);top=std::min(top,sy);bottom=std::max(bottom,sy);
            }
            if(!front||right<0||left>width||bottom<0||top>height||right-left<3||bottom-top<5)continue;
            const float pad=(2+7*acquire)*ui;
            left=clampf(left-pad,3*ui,width-3*ui);right=clampf(right+pad,3*ui,width-3*ui);
            top=clampf(top-pad,3*ui,height-3*ui);bottom=clampf(bottom+pad,3*ui,height-3*ui);
            if(right<=left||bottom<=top)continue;
            const float corner=std::min({14*ui,(right-left)*.33f,(bottom-top)*.22f});
            const Vec4 outline(amber.x,amber.y,amber.z,.18f*fade),strong(amber.x,amber.y,amber.z,pulse*fade);
            hud.line(left,top,right,top,ui,outline);hud.line(left,bottom,right,bottom,ui,outline);
            hud.line(left,top,left,bottom,ui,outline);hud.line(right,top,right,bottom,ui,outline);
            for(int side:{0,1})for(int end:{0,1}) {
                const float x=side?right:left,y=end?bottom:top,dx=side?-corner:corner,dy=end?-corner:corner;
                hud.line(x,y,x+dx,y,2*ui,strong);hud.line(x,y,x,y+dy,2*ui,strong);
            }
            const float sweep=top+(bottom-top)*std::fmod(std::max(0.f,clock)*1.45f,1.f);
            hud.line(left,sweep,right,sweep,ui,Vec4(cyan.x,cyan.y,cyan.z,.25f*fade));
            char metres[24];std::snprintf(metres,sizeof metres,"%.0f M",length(contact.pos-player.pos));
            if(bottom+13*ui<height-3*ui)hud.centered(fontSmall,(left+right)*.5f,bottom+2*ui,.30f*ui,strong,metres);
        }
    }
    if(scanning||pvpDroneLaunchT>0) {
        const float remaining=scanning?clampf(pvpDroneScanUntil-clock,0,scanSeconds):0;
        const float entering=1-ease((PVP_DRONE_LAUNCH_SECONDS-clampf(pvpDroneLaunchT,0,PVP_DRONE_LAUNCH_SECONDS))/.22f);
        const float alpha=scanning?clampf(remaining/.18f,0,1):clampf(pvpDroneLaunchT/.15f,0,1);
        const float w=220*ui,h=58*ui;
        float x=layout[HE_MINIMAP].r()+12*ui,y=layout[HE_MINIMAP].y+(12+8*entering)*ui;
        if(x+w>layout[HE_COMPASS].x-10*ui){x=width*.5f-w*.5f;y=height*.55f;}
        hud.rect(x,y,w,h,Vec4(.012f,.035f,.045f,.90f*alpha));
        hud.rect(x,y,2*ui,h,Vec4(cyan.x,cyan.y,cyan.z,alpha));
        if(evoDogsOn()){
            ring(hud,x+29*ui,y+31*ui,8*ui,3*ui,Vec4(cyan.x,cyan.y,cyan.z,alpha));
            for(int toe=0;toe<3;toe++)ring(hud,x+(19+toe*10)*ui,y+(toe==1?14:18)*ui,3*ui,2*ui,Vec4(cyan.x,cyan.y,cyan.z,alpha));
        }else droneIcon(hud,x+29*ui,y+27*ui,.85f*ui,clock*38,Vec4(cyan.x,cyan.y,cyan.z,alpha));
        hud.text(fontSmall,x+58*ui,y+8*ui,.39f*ui,Vec4(.91f,.98f,1,alpha),scanning?(evoDogsOn()?"DOG TARGET FOUND":"DRONE SCAN"):"DRONE DEPLOYED");
        char timer[32];std::snprintf(timer,sizeof timer,scanning?"TARGETS EXPOSED  %.1fs":"UPLINK ESTABLISHED",remaining);
        const float scale=hudFit(.29f*ui,fontSmall.measure(timer,.29f*ui),w-68*ui);
        hud.text(fontSmall,x+58*ui,y+27*ui,scale,Vec4(.55f,.81f,.86f,alpha),timer);
        hud.rect(x+10*ui,y+h-7*ui,w-20*ui,2*ui,Vec4(.3f,.5f,.55f,.25f*alpha));
        hud.rect(x+10*ui,y+h-7*ui,(w-20*ui)*(scanning?remaining/scanSeconds:1),2*ui,Vec4(cyan.x,cyan.y,cyan.z,.85f*alpha));
    }
    const float exposed=pvpDroneExposedUntil-clock;
    if(exposed>0) {
        const float alpha=ease((scanSeconds-exposed)/.12f)*ease(exposed/.25f),pulse=.78f+.22f*std::sin(clock*9);
        const float w=386*ui,h=61*ui,x=width*.5f-w*.5f,y=height*.68f;
        hud.rect(x,y,w,h,Vec4(.075f,.025f,.01f,.91f*alpha));
        hud.rect(x,y,3*ui,h,Vec4(1,.43f,.14f,pulse*alpha));
        hud.centered(fontSmall,width*.5f,y+8*ui,.43f*ui,Vec4(1,.71f,.35f,alpha),"YOU HAVE BEEN EXPOSED");
        const std::string by="BY "+cleanName(pvpDroneExposedBy);
        const float scale=hudFit(.42f*ui,fontSmall.measure(by,.42f*ui),w-36*ui);
        hud.centered(fontSmall,width*.5f,y+29*ui,scale,Vec4(1,.94f,.86f,alpha),by);
        hud.rect(x+12*ui,y+h-5*ui,(w-24*ui)*clampf(exposed/scanSeconds,0,1),2*ui,Vec4(1,.43f,.14f,.75f*alpha));
    }
}
