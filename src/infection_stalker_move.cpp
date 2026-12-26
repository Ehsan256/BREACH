#include "game.h"
#include <algorithm>
#include <cmath>

namespace {
Vec3 rotate(const Vec3& v,const Vec3& axis,float angle){return v*std::cos(angle)+cross(axis,v)*std::sin(angle)+axis*dot(axis,v)*(1-std::cos(angle));}
Vec3 transport(const Vec3& v,const Vec3& from,const Vec3& to){
    const Vec3 axis=cross(from,to);const float sine=length(axis),cosine=clampf(dot(from,to),-1,1);
    if(sine>.0001f)return rotate(v,axis/sine,std::atan2(sine,cosine));
    return cosine>0?v:-v;
}
Vec3 surfaceForward(const Vec3& n,float yaw){
    Vec3 f=std::fabs(n.y)<.65f?Vec3(0,1,0):Vec3(-std::sin(yaw),0,-std::cos(yaw));
    f-=n*dot(f,n);if(length2(f)<.001f){f={1,0,0};f-=n*dot(f,n);}return normalize(f);
}
}

Mat4 infectionStalkerRoot(const Vec3& feet,float yaw,const Vec3& normal){
    const Vec3 up=length2(normal)>.5f?normalize(normal):Vec3(0,1,0);
    const Vec3 forward=surfaceForward(up,yaw);
    const Vec3 right=normalize(cross(forward,up)),back=-forward;
    Mat4 basis;basis.m[0]=right.x;basis.m[1]=right.y;basis.m[2]=right.z;
    basis.m[4]=up.x;basis.m[5]=up.y;basis.m[6]=up.z;basis.m[8]=back.x;basis.m[9]=back.y;basis.m[10]=back.z;
    return Mat4::translation(feet+Vec3(0,INFECTION_STALKER_HEIGHT*.5f,0))*basis*Mat4::translation({0,-INFECTION_STALKER_HEIGHT*.5f,0});
}
void infectionStalkerBoxes(const Vec3& feet,float yaw,const Vec3& normal,AABB& body,AABB& head){
    const Mat4 root=infectionStalkerRoot(feet,yaw,normal);
    auto bounds=[&](Vec3 low,Vec3 high){AABB box{Vec3(1.e6f),Vec3(-1.e6f)};for(int i=0;i<8;++i){
        const Vec3 p=root.transformPoint({(i&1)?high.x:low.x,(i&2)?high.y:low.y,(i&4)?high.z:low.z});box.mn=minv(box.mn,p);box.mx=maxv(box.mx,p);}return box;};
    body=bounds({-.40f,.05f,-.31f},{.40f,.78f,.64f});head=bounds({-.16f,.72f,-.57f},{.16f,1.10f,-.30f});
}

bool Game::infectionStalkerMove(float dt,const Vec3& wish){
    if(!infectionStalkerActive(pvpLocalId())||dt<=0)return false;
    auto& s=pvpm.find(pvpLocalId())->infection.stalker;auto& c=infectionStalkerControl;
    if(s.phase==IS_RECOVERY){
        // A straight-down hit must not leave the low camera inside the human.
        // Slide a short distance off their shoulder while normal gravity and
        // player input continue; sweep each step so corners remain solid.
        if(s.hit)for(const auto& human:pvpm.pl)if(human.present&&human.connected&&human.alive&&human.team==INFECTION_SURVIVOR){
            const auto* peer=net.findById(human.id);if(!peer)continue;
            const Vec3 target(peer->x,peer->y,peer->z);Vec3 away=player.pos-target;away.y=0;
            const float distance=length(away);
            if(distance>=.82f||player.pos.y<target.y-1||player.pos.y>target.y+2.1f)continue;
            if(distance>.05f)away=away/distance;else away={std::sin(player.yaw),0,std::cos(player.yaw)};
            const float step=std::min(.82f-distance,4.f*dt);
            for(const Vec3& direction:{away,Vec3(-away.z,0,away.x),Vec3(away.z,0,-away.x)}){
                const Vec3 next=player.pos+direction*step;
                if(infectionStalkerClear(player.pos,next)){player.pos=next;break;}
            }
        }
        player.vel*=std::exp(-8.f*dt);return false;
    }
    if(c.ended==s.serial)return false;
    if(c.applied!=s.serial){c.applied=s.serial;c.step=-1;c.arrived=0;c.surfaceBasis=false;player.mantleT=player.slideT=0;meleeTimer=infectionAttackCharge=0;meleeStruck=true;}
    player.onGround=false;player.sprinting=false;player.vel={};
    const Vec3 before=player.pos;
    auto move=[&](const Vec3& target,int pane=-1){
        const Vec3 from=player.pos;const float distance=length(target-from);
        const int steps=std::max(1,int(std::ceil(distance/.06f)));
        for(int i=1;i<=steps;++i){const Vec3 next=lerp(from,target,float(i)/steps);
            if(!infectionStalkerClear(player.pos,next,pane))return false;player.pos=next;
        }return true;
    };
    if(s.phase==IS_APPROACH&&c.arrived!=s.serial){
        float budget=INFECTION_STALKER_TRAVEL*(pvpm.infectionHourOn()?INFECTION_HOUR_SPEED:1.f)*dt;const int pane=infectionStalkerPane(s);
        while(c.step<s.count&&budget>.0001f){
            const Vec3 delta=(c.step<0?s.from:s.route[c.step])-player.pos;const float distance=length(delta),step=std::min(distance,budget);
            if(!move(player.pos+normalize(delta)*step,c.step<=1?pane:-1)){infectionStalkerInput('D');break;}
            budget-=step;if(distance<=step+.002f)++c.step;else break;
        }
        if(c.step>=s.count)c.arrived=s.serial;
    } else if(s.phase==IS_SURFACE||(s.phase==IS_APPROACH&&c.arrived==s.serial)){
        Vec3 n,at;if(!infectionStalkerSupport(player.pos,c.surfaceBasis?c.surfaceNormal:s.normal,n,at)){infectionStalkerInput('D');return false;}
        player.pos=at;
        const Vec3 forward(-std::sin(player.yaw),0,-std::cos(player.yaw)),right(std::cos(player.yaw),0,-std::sin(player.yaw));
        if(!c.surfaceBasis){
            c.surfaceBasis=true;c.surfaceNormal=n;c.surfaceYaw=player.yaw;
            c.surfaceForward=surfaceForward(n,player.yaw);c.surfaceRight=normalize(cross(c.surfaceForward,n));
            if(dot(c.surfaceRight,right)<0)c.surfaceRight=-c.surfaceRight;
        }
        auto turn=[&](const Vec3& next){
            c.surfaceForward=normalize(transport(c.surfaceForward,c.surfaceNormal,next));
            c.surfaceRight=normalize(transport(c.surfaceRight,c.surfaceNormal,next));
            c.surfaceNormal=next;n=next;s.normal=next;
        };
        turn(n);
        const float handedness=dot(cross(c.surfaceForward,n),c.surfaceRight)<0?-1.f:1.f;
        const float look=std::remainder(player.yaw-c.surfaceYaw,2*PI)*handedness;c.surfaceYaw=player.yaw;
        c.surfaceForward=rotate(c.surfaceForward,n,look);c.surfaceRight=rotate(c.surfaceRight,n,look);
        const float f=dot(wish,forward),r=dot(wish,right);
        float remaining=INFECTION_STALKER_CRAWL*(pvpm.infectionHourOn()?INFECTION_HOUR_SPEED:1.f)*std::min(dt,.15f)*std::min(1.f,length(wish));
        // Distance-based substeps keep 30/60/120 fps and short hitches on the
        // same route. Carry the input basis around each turn, not world-up:
        // holding W can climb, cross the roof, then descend the far side.
        for(int i=0;i<96&&remaining>.0001f;++i){
            const Vec3 tangent=normalize(c.surfaceForward*f+c.surfaceRight*r);
            if(length2(tangent)<.1f)break;
            const float distance=std::min(.045f,remaining);float contact;Vec3 face;
            // Start just outside the supporting face. At a convex edge a
            // tangent ray on both expanded faces would otherwise hit the roof
            // at t=0 while trying to descend, repeatedly undoing the turn.
            if(infectionStalkerHullRay(player.pos+n*.003f,tangent,distance+.002f,contact,face)&&dot(face,n)<.999f){
                const Vec3 stop=player.pos+tangent*std::min(distance,contact);
                if(!infectionStalkerClear(player.pos,stop))break;
                player.pos=stop;remaining-=std::min(distance,contact);turn(face);continue;
            }
            const Vec3 next=player.pos+tangent*distance;Vec3 nn,adjusted;
            if(!infectionStalkerClear(player.pos,next))break;
            if(!infectionStalkerSupport(next,n,nn,adjusted)){infectionStalkerInput('D');break;}
            if(!infectionStalkerClear(player.pos,adjusted))break;
            player.pos=adjusted;turn(nn);remaining-=distance;
        }
    } else if(s.phase==IS_WINDUP){
        // Keep mouse look responsive throughout the warning. The owner sends
        // the selected launch aim in the action; no automatic target homing.
    } else if(s.phase==IS_POUNCE){
        const float age=std::max(0.f,pvpm.t-s.at-INFECTION_STALKER_WARN);
        const Vec3 velocity=s.velocity+Vec3(0,-20.f*age,0);
        if(!move(player.pos+velocity*dt))infectionStalkerInput('D');
    }
    player.vel=(player.pos-before)/dt;
    return true;
}

void Game::infectionStalkerHud(){
    const auto* me=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!me||!infectionStalker(me->id)||pvpm.over)return;
    const auto& s=me->infection.stalker;const auto& c=infectionStalkerControl;
    const float u=std::min(width/1280.f,height/720.f),cx=width*.5f,cy=height*.5f;
    const Vec4 pale(.76f,.92f,.80f,.9f);const std::string key=keyName(g_set.key[ACT_GRENADE]);
    if(c.locked&&(s.phase==IS_GROUND||s.phase==IS_SURFACE)){
        const Vec3 point=c.preview.frame?(c.preview.route[0]+c.preview.route[1])*.5f+Vec3(0,.65f,0):c.preview.route[0]+Vec3(0,.6f,0);
        float x,y;bool visible;projectToScreen(sceneFrame.vp,point,x,y,visible);
        if(visible){for(int sign:{-1,1}){hud.line(x+sign*15*u,y-8*u,x+sign*15*u,y+8*u,2*u,pale);hud.line(x+sign*15*u,y-8*u,x+sign*8*u,y-8*u,2*u,pale);}
            hud.centered(fontSmall,x,y+22*u,.29f*u,pale,key+(c.preview.frame?" / ENTER & SURFACE RUN":" / SURFACE GRIP"));}
    }
    const float recharge=std::max(0.f,s.ready-pvpm.t);
    std::string label=s.phase==IS_SURFACE?"WASD / SURFACE RUN     LMB / POUNCE     "+keyName(g_set.key[ACT_KNIFE])+" / CLAW     SPACE / DROP":s.phase==IS_APPROACH?"TRAVELLING / SURFACE ROUTE":s.phase==IS_WINDUP?"POUNCE / INHALE":s.phase==IS_POUNCE?"POUNCE":s.phase==IS_RECOVERY?"RECOVERING":key+" / ANY SOLID SURFACE OR OPEN FRAME";
    if(recharge>0){char text[48];std::snprintf(text,sizeof(text),"   POUNCE %.1fs",recharge);label+=text;}
    hud.centered(fontSmall,cx,height*.71f,.31f*u,pale,label);
    if(gameTime<c.feedbackUntil)hud.centered(fontSmall,cx,height*.66f,.32f*u,{1,.55f,.4f,1},
        c.waiting?"WAITING FOR HOST":s.result==IS_RECHARGING?"POUNCE RECHARGING":s.result==IS_UNAVAILABLE?"ABILITY UNAVAILABLE":"NO CLEAR ROUTE / AIM AT AN OPEN FRAME OR SURFACE");
    // Eight wide directional sectors only. No enemy coordinates, silhouette,
    // floor, distance label or marker is exposed by this passive sense.
    const float pulse=std::fmod(gameTime,2.f);if(pulse>.55f)return;
    bool heard=false;bool sectors[8]{};
    for(const auto& p:pvpm.pl)if(p.present&&p.connected&&p.alive&&p.team==INFECTION_SURVIVOR&&p.infection.camping){
        const Vec3 delta=p.pos-player.pos;if(length2(delta)>225.f)continue;
        const float angle=std::remainder(std::atan2(-delta.x,-delta.z)-player.yaw,2*PI);
        const int sector=(int(std::lround(angle/(PI*.25f)))+8)%8;sectors[sector]=true;heard=true;
    }
    for(int sector=0;sector<8;++sector)if(sectors[sector]){
        const float angle=sector*PI*.25f;const float radius=(96+18*pulse)*u;
        const Vec4 color(.65f,.9f,.71f,(1-pulse/.55f)*.65f);
        for(int i=-4;i<4;++i){const float a=angle+i*.065f,b=a+.065f;
            hud.line(cx-std::sin(a)*radius,cy-std::cos(a)*radius,cx-std::sin(b)*radius,cy-std::cos(b)*radius,3*u,color);}
    }
    if(heard){hud.centered(fontSmall,cx,height*.76f,.27f*u,{.7f,.88f,.76f,.7f},"HEARTBEAT / SOMEONE IS LINGERING");
        if(gameTime>=infectionStalkerControl.heartbeatAt){infectionStalkerControl.heartbeatAt=gameTime+1.8f;audio.play(SND_STALKER_HEART,.22f);}}
}
