#include "game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// A breach may cross its selected glass pane, but never skip the wall behind
// it. Trace both sides of the pane; the capsule check still tests every solid.
bool Game::infectionFrameRay(const Vec3& from,const Vec3& to,int pane) const {
    const Vec3 delta=to-from;const float distance=length(delta);
    if(distance<.001f)return false;
    const Vec3 dir=delta/distance;float hit;Vec3 normal;
    float enter,leave;
    if(pane>=0&&pane<int(colliders.size())&&rayAABB(from,dir,colliders[pane],enter,leave)&&enter<distance){
        if(enter>.025f&&rayBallistic(from,dir,enter-.02f,hit,normal))return true;
        const float resume=std::min(distance,leave+.02f);
        return resume<distance&&rayBallistic(from+dir*resume,dir,distance-resume,hit,normal);
    }
    return rayBallistic(from,dir,distance,hit,normal);
}

bool Game::infectionFrameRoute(const Vec3& eye,const Vec3& dir,InfectionGrapple& route) const {
    float best=1.e9f;bool found=false;
    auto accept=[&](InfectionGrapple candidate){
        candidate.frame=true;candidate.window=true;candidate.ledge=false;
        const Vec3 middle=(candidate.entry+candidate.exit)*.5f;
        const float denom=dot(dir,candidate.normal);if(std::fabs(denom)<.12f)return;
        const float planeAt=dot(middle-eye,candidate.normal)/denom;
        const float aimHeight=clampf(eye.y+dir.y*planeAt-middle.y,.4f,std::max(.4f,candidate.anchor.y-middle.y-.18f));
        const Vec3 lock=middle+Vec3(0,aimHeight,0);
        const float along=dot(lock-eye,dir),off=length((lock-eye)-dir*along);
        if(along<.6f||along>INFECTION_FRAME_RANGE||length(lock-eye)>INFECTION_FRAME_RANGE||off>1.25f)return;
        const float score=along+off*3.f;
        if(score>=best||!infectionGrappleWindowClear(candidate))return;
        const int pane=infectionGrappleWindowPane(candidate);
        if(infectionFrameRay(eye,lock,pane)||infectionFrameRay(eye,candidate.entry+Vec3(0,.65f,0),pane))return;
        Vec3 bounded=candidate.landing;clampToWorld(bounded);
        if(length2(bounded-candidate.landing)>.001f||trav.deepAt(bounded.x,bounded.z,bounded.y)||
           circleBlocked(bounded.x,bounded.z,bounded.y,.36f,1.25f,0))return;
        for(const auto& kill:trav.kills)if(kill.box.contains(bounded+Vec3(0,.05f,0)))return;
        best=score;route=candidate;found=true;
    };
    InfectionGrapple existing;
    if(infectionGrappleWindow(eye,dir,INFECTION_FRAME_RANGE,existing))accept(existing);

    // A header plus a clear opening and two jambs identifies doors as well as
    // windows. No map names, window colours or authored sill heights required.
    auto header=[&](Vec3 center,Vec3 normal,float thickness,float width,float ceiling){
        const float d=dot(dir,normal);
        if(std::fabs(d)<.15f)return;
        const float distance=dot(center-eye,normal)/d;
        if(distance<.6f||distance>INFECTION_FRAME_RANGE)return;
        if(d>0)normal=-normal;
        const Vec3 side=cross(normal,Vec3(0,1,0)),aim=eye+dir*distance;
        if(std::fabs(dot(aim-center,side))>width*.5f+.65f||aim.y>ceiling+.35f||aim.y<ceiling-5.5f)return;
        for(float shift:{0.f,.4f,-.4f,.8f,-.8f}){
            Vec3 middle=aim+side*shift;
            middle.y=groundHeightAt(middle.x,middle.z,.30f,ceiling-1.4f,.01f)+.12f;
            if(ceiling-middle.y<1.35f||ceiling-middle.y>5.f)continue;
            InfectionGrapple next;next.window=next.frame=true;next.normal=normal;
            next.entry=middle+normal*(thickness*.5f+.8f);
            next.exit=middle-normal*(thickness*.5f+.85f);
            next.anchor=middle+normal*(thickness*.5f+.08f);next.anchor.y=ceiling+.035f;
            next.landing=next.exit;
            next.landing.y=groundHeightAt(next.exit.x,next.exit.z,.36f,middle.y+.03f,.03f)+.03f;
            if(middle.y-next.landing.y<-.08f||middle.y-next.landing.y>4.5f)continue;
            const int pane=infectionGrappleWindowPane(next);
            if(circleBlocked(middle.x,middle.z,middle.y,.30f,1.15f,0,pane))continue;
            // Reject freestanding shelves, crates and featureless open space.
            bool jambs=true;
            for(float sign:{-1.f,1.f}){
                bool jamb=false;
                for(float offset=.4f;offset<6.5f;offset+=.3f){const Vec3 at=middle+side*(sign*offset);
                    if(circleBlocked(at.x,at.z,at.y,.1f,1.15f,0,pane)){jamb=true;break;}
                }
                jambs&=jamb;
            }
            if(jambs)accept(next);
        }
    };
    for(const auto& box:colliders){
        if(box.flags&CF_NO_PLAYER)continue;
        const Vec3 size=box.size();const int axis=size.x<size.z?0:2;
        const float thickness=(&size.x)[axis],width=axis==0?size.z:size.x;
        if(thickness<.06f||thickness>2.5f||width<.85f||box.mn.y<.8f)continue;
        Vec3 normal;(&normal.x)[axis]=1;
        header(box.center(),normal,thickness,width,box.mn.y);
    }
    // Imported/rotated mesh doorways have no individual header AABB. Sample
    // the visible frame around the crosshair, then use the same hull checks.
    if(!found){
        const Vec3 right=normalize(cross(dir,Vec3(0,1,0))),up=cross(right,dir);
        for(float radius:{0.f,.012f,.035f,.08f})for(int axis=0;axis<(radius==0?1:4);++axis){
            const Vec3 offset=axis<2?right*(axis==0?radius:-radius):up*(axis==2?radius:-radius);
            const Vec3 ray=normalize(dir+offset);float hit;Vec3 normal;
            if(!rayBallistic(eye,ray,INFECTION_FRAME_RANGE,hit,normal)||std::fabs(normal.y)>.25f)continue;
            const Vec3 contact=eye+ray*hit;normal.y=0;normal=normalize(normal);
            const float denom=dot(dir,normal);if(std::fabs(denom)<.15f)continue;
            Vec3 opening=eye+dir*(dot(contact-eye,normal)/denom);
            float ceiling;Vec3 n;
            if(!rayBallistic(opening+normal*.03f,{0,1,0},5.f,ceiling,n))continue;
            header(contact-normal*.15f,normal,.3f,6.f,opening.y+ceiling);
        }
    }
    return found;
}

void Game::infectionFrameTap(){
    auto& f=infectionFrameControl;const auto* p=pvpm.find(pvpLocalId());
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_KNIGHTMARE)return;
    if(f.tapUntil>gameTime&&f.epoch==pvpm.epoch&&f.life==p->life){
        f.tapUntil=0;
        InfectionGrapple confirmed;const Vec3 eye=player.pos+Vec3(0,1.5f,0),dir(-std::sin(player.yaw)*std::cos(player.pitch),std::sin(player.pitch),-std::cos(player.yaw)*std::cos(player.pitch));
        if(pvpm.t<p->infection.grapple.ready||!infectionFrameRoute(eye,dir,confirmed)){f.feedbackUntil=gameTime+1.f;return;}
        const int yaw=int(std::lround(std::remainder(player.yaw,2*PI)*1000)),pitch=int(std::lround(player.pitch*1000));
        if(net.isHost()){
            if(!infectionGrappleAction(p->id,pvpm.epoch,p->life,yaw,pitch,false,true))f.feedbackUntil=gameTime+1.f;
        }else{
            netPushLocal();net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" Z "+std::to_string(yaw)+" "+std::to_string(pitch)+" "+std::to_string(p->infection.grapple.serial));
        }
        infectionGrapplePredict=gameTime+.3f;f.scanAt=-10;return;
    }
    const Vec3 eye=player.pos+Vec3(0,1.5f,0),dir(-std::sin(player.yaw)*std::cos(player.pitch),std::sin(player.pitch),-std::cos(player.yaw)*std::cos(player.pitch));
    if(pvpm.t>=p->infection.grapple.ready&&infectionFrameRoute(eye,dir,f.route)){
        f.epoch=pvpm.epoch;f.life=p->life;f.locked=true;f.eye=eye;f.aim=dir;f.tapUntil=gameTime+INFECTION_FRAME_TAP;
        audio.play(SND_UI_CLICK,.25f,0,1.3f);
    }else infectionGrappleInput();
}

void Game::infectionFrameUpdate(){
    auto& f=infectionFrameControl;const auto* p=pvpm.find(pvpLocalId());
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_KNIGHTMARE||pvpm.over||
       state!=ST_PLAY||msUi.open||wpnMenuOpen||showScores||actPressed(ACT_JUMP)||pvpm.infection.phase!=INFECTION_ACTIVE){f={};return;}
    if(f.epoch!=pvpm.epoch||f.life!=p->life){f={};f.epoch=pvpm.epoch;f.life=p->life;}
    if(f.tapUntil>0&&gameTime>=f.tapUntil){f.tapUntil=0;infectionGrappleInput();}
    if(infectionGrappleActive(p->id)){f.locked=false;return;}
    if(gameTime<f.scanAt)return;
    f.scanAt=gameTime+.12f;f.eye=player.pos+Vec3(0,1.5f,0);
    f.aim={-std::sin(player.yaw)*std::cos(player.pitch),std::sin(player.pitch),-std::cos(player.yaw)*std::cos(player.pitch)};
    f.locked=infectionFrameRoute(f.eye,f.aim,f.route);
}

void Game::infectionFrameHud(){
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_KNIGHTMARE||pvpm.over)return;
    const auto& f=infectionFrameControl;const float u=std::min(width/1280.f,height/720.f);
    if(infectionGrappleActive(p->id)&&p->infection.grapple.frame){
        const float pulse=.5f+.5f*std::sin(gameTime*18);
        for(int sign:{-1,1})for(int i=0;i<3;++i){const float x=width*.5f+sign*(100+i*25)*u;
            hud.line(x,height*.5f-12*u,x-sign*16*u,height*.5f,2*u,{.9f,.12f,.16f,(.15f+.1f*pulse)*g_set.fxScale});}
        return;
    }
    if(gameTime<f.feedbackUntil){hud.centered(fontSmall,width*.5f,height*.62f,.32f*u,{1,.4f,.3f,1},"FRAME BLOCKED / AIM AT A CLEAR OPENING");return;}
    if(!f.locked)return;
    const Vec3 mid=(f.route.entry+f.route.exit)*.5f+Vec3(0,.65f,0);
    float x,y;bool visible;projectToScreen(sceneFrame.vp,mid,x,y,visible);if(!visible)return;
    const bool ready=pvpm.t>=p->infection.grapple.ready;const Vec4 color=ready?Vec4(1,.17f,.25f,.9f):Vec4(.6f,.5f,.5f,.7f);
    const float radius=(f.tapUntil>gameTime?15.f:21.f)*u;
    for(int sx:{-1,1})for(int sy:{-1,1}){
        hud.line(x+sx*radius,y+sy*radius,x+sx*(radius-8*u),y+sy*radius,2*u,color);
        hud.line(x+sx*radius,y+sy*radius,x+sx*radius,y+sy*(radius-8*u),2*u,color);
    }
    char distance[32];std::snprintf(distance,sizeof(distance)," / %.0fm",length(mid-player.pos));
    const std::string key=keyName(g_set.key[ACT_GRENADE]);
    hud.centered(fontSmall,x,y+radius+9*u,.28f*u,color,(ready?(f.tapUntil>gameTime?"TAP "+key+" AGAIN":"DOUBLE "+key+" / FRAME BREACH"):"FRAME / RECHARGING")+distance);
}
