// The Knightmare's landing marker. It plans a hook with the host's own rules and
// then flies it with the real rope step, so the ring stands where the body will
// end up: past walls and windows, on roofs, or at the foot of the wall it lets go of.
#include "game.h"
#include "hud_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

InfectionHookMark Game::infectionHookMark(const InfectionGrapple& route) const {
    InfectionHookMark mark;
    Vec3 anchor;
    if(!infectionGrappleAnchor(route,anchor))return mark;
    InfectionRopeBody body{player.pos,player.vel,false,false,0,0};
    if(!route.target&&anchor.y>player.pos.y+2.f)body.vel.y=std::max(body.vel.y,7.f);
    const int pane=route.window?infectionGrappleWindowPane(route):-1;
    const float dt=1.f/(route.frame?960:120);
    int result=IRS_FLYING;
    const int look=route.frame?16:2;   // the host checks the rope about sixty times a second
    bool cut=false;
    for(int i=0;i*dt<4.f&&result==IRS_FLYING&&!cut;++i) {
        result=infectionGrappleStep(route,anchor,pane,{},dt,body);
        cut=result==IRS_FLYING&&i%look==look-1&&infectionGrappleCut(route,body.pos);
    }
    mark.valid=true;mark.contact=anchor;mark.arrival=body.pos;mark.person=route.target||route.decoy;
    mark.cut=result!=IRS_ARRIVED&&result!=IRS_CRESTED;
    mark.land=body.pos;
    mark.land.y=std::min(body.pos.y,groundHeightAt(body.pos.x,body.pos.z,.36f,body.pos.y,.05f));
    mark.fall=body.pos.y-mark.land.y;
    mark.deadly=trav.deepAt(mark.land.x,mark.land.z,mark.land.y)||mark.land.y<-50;
    for(const auto& kill:trav.kills)
        for(float y=mark.land.y;y<=mark.arrival.y+.05f;y+=.5f)mark.deadly|=kill.box.contains({mark.land.x,y+.05f,mark.land.z});
    return mark;
}

void Game::infectionHookPreviewUpdate() {
    auto& view=infectionHookPreview;
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_KNIGHTMARE||pvpm.infectionSilenced(p->id)||pvpm.over||
       pvpm.infection.phase!=INFECTION_ACTIVE||state!=ST_PLAY){view={};return;}
    if(infectionGrappleActive(p->id)&&!p->infection.grapple.clinging)return; // in flight: keep the mark it was fired at
    if(gameTime>=view.scanAt-.05f&&gameTime<view.scanAt)return;
    view.scanAt=gameTime+.05f;
    const Vec3 dir(-std::sin(player.yaw)*std::cos(player.pitch),std::sin(player.pitch),-std::cos(player.yaw)*std::cos(player.pitch));
    InfectionGrapple route;
    view.hook=infectionGrapplePlan(p->id,player.pos,dir,false,route)?infectionHookMark(route):InfectionHookMark();
    view.frame=infectionFrameControl.locked?infectionHookMark(infectionFrameControl.route):InfectionHookMark();
}

void Game::infectionHookPreviewHud() {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_KNIGHTMARE||pvpm.infectionSilenced(p->id)||pvpm.over)return;
    const float u=hud720((float)width,(float)height);
    const bool ready=pvpm.t>=p->infection.grapple.ready||infectionGrappleActive(p->id);
    const auto& view=infectionHookPreview;
    const auto text=[&](float x,float y,const Vec4& color,const std::string& line){
        hud.centered(fontSmall,x+u,y+u,.30f*u,{0,0,0,.8f*color.w},line);hud.centered(fontSmall,x,y,.30f*u,color,line);
    };
    const auto draw=[&](const InfectionHookMark& mark,bool frame){
        const Vec4 color=mark.deadly?Vec4(1,.12f,.08f,ready?1.f:.55f):!ready?Vec4(.62f,.62f,.62f,.6f):
            frame?Vec4(1,.35f,.75f,.95f):mark.person?Vec4(1,.62f,.15f,.95f):Vec4(.35f,1,.85f,.95f);
        const auto edge=[&](const Vec3& a,const Vec3& b,float thick,float alpha){
            float ax,ay,bx,by;bool av,bv;projectToScreen(sceneFrame.vp,a,ax,ay,av);projectToScreen(sceneFrame.vp,b,bx,by,bv);
            if(!av||!bv)return;
            hud.line(ax,ay,bx,by,(thick+2)*u,{0,0,0,.45f*color.w*alpha});hud.line(ax,ay,bx,by,thick*u,{color.x,color.y,color.z,color.w*alpha});
        };
        // A ring as wide as the body on the spot, and a post as tall as the body: both show through walls.
        for(int i=0;i<24;++i) {
            const float a=i/24.f*2*PI,b=(i+1)/24.f*2*PI;
            edge(mark.land+Vec3(std::cos(a)*.42f,.04f,std::sin(a)*.42f),mark.land+Vec3(std::cos(b)*.42f,.04f,std::sin(b)*.42f),2.f,1);
        }
        edge(mark.land+Vec3(0,.04f,0),mark.land+Vec3(0,1.8f,0),1.5f,.8f);
        if(mark.fall>.6f)edge(mark.land+Vec3(0,1.8f,0),mark.arrival+Vec3(0,1.f,0),1.f,.45f); // the drop after the rope lets go
        const Vec3 off=mark.land-player.pos;
        const bool hidden=!lineOfSight(cameraPos(),mark.land+Vec3(0,1.f,0));
        char line[96];
        std::snprintf(line,sizeof(line),"%s%s / %.0fm",mark.deadly?"DEADLY LANDING":mark.person?"PREY":mark.cut?"STOPS SHORT":frame?"DASH LANDS":"LANDS",
            hidden?" / BEHIND WALL":"",length(off));
        std::string label=line;
        if(std::fabs(off.y)>1.f){std::snprintf(line,sizeof(line)," / %.0fm %s",std::fabs(off.y),off.y>0?"UP":"DOWN");label+=line;}
        float x,y;bool visible;projectToScreen(sceneFrame.vp,mark.land+Vec3(0,2.05f,0),x,y,visible);
        visible&=x>40*u&&x<width-40*u&&y>70*u&&y<height*.74f;
        if(visible)text(x,y-(frame?14*u:0),color,label);
        else text(width*.5f,height*.5f+(frame?52:36)*u,color,label); // off screen: say it under the crosshair
    };
    if(view.hook.valid)draw(view.hook,false);
    else if(ready&&!view.frame.valid)text(width*.5f,height*.5f+36*u,{.75f,.6f,.6f,.7f},"NOTHING TO HOOK");
    if(view.frame.valid&&(!view.hook.valid||length2(view.frame.land-view.hook.land)>.8f*.8f))draw(view.frame,true);
}
