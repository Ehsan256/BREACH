#include "game.h"
#include "hud_layout.h"
#include "pvp_visibility.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// The sensor is the real world pass. This overlay contains navigation and
// friendly identification only; hostile silhouettes come from depth-tested
// character geometry, so a roof still hides its occupants.
void Game::gunshipDrawHud(const Mat4& vp) {
    const GunshipFlight* flight=gunshipLocalFlight();
    if(!flight||!gunshipActive())return;
    const float W=(float)width,H=(float)height,cx=W*.5f,cy=H*.5f;
    const float ui=std::min(W/1280.f,H/720.f),m=24*ui;
    const float top=28*ui,bottom=H-105*ui;
    const Vec4 ink(.76f,.91f,.92f,.94f),dim(.47f,.65f,.70f,.80f),green(.24f,1,.55f,.98f),red(1,.28f,.18f,.98f);
    const Vec4 panel(.012f,.024f,.031f,.86f),line(.45f,.65f,.71f,.30f);
    auto label=[&](float x,float y,float size,Vec4 color,const std::string& value){hud.text(fontSmall,x,y,size*ui,color,value);};
    auto center=[&](float x,float y,float size,Vec4 color,const std::string& value){hud.centered(fontSmall,x,y,size*ui,color,value);};
    auto bracket=[&](float x,float y,float r,float edge,Vec4 color) {
        for(int sx:{-1,1})for(int sy:{-1,1}) {
            hud.line(x+sx*r,y+sy*r,x+sx*(r-edge),y+sy*r,1.4f*ui,color);
            hud.line(x+sx*r,y+sy*r,x+sx*r,y+sy*(r-edge),1.4f*ui,color);
        }
    };
    auto project=[&](const Vec3& at,Vec2& out) {
        const Vec4 q=vp*Vec4(at,1);
        if(q.w<=.1f||q.z< -q.w||q.z>q.w)return false;
        out={(q.x/q.w*.5f+.5f)*W,(.5f-q.y/q.w*.5f)*H};
        return out.x>m&&out.x<W-m&&out.y>85*ui&&out.y<bottom-15*ui;
    };
    const Vec3 camera=gunshipCameraPos();
    auto visible=[&](const Vec3& at) {
        Vec3 d=at-camera;float dist=length(d),hit=0;Vec3 n;
        return dist>.1f&&(!airRay(camera,d/dist,std::max(0.f,dist-.15f),hit,n));
    };

    // Restrained scan lines and corner rails retain a clear view of movement.
    for(float y=86*ui;y<bottom-12*ui;y+=6*ui)hud.rect(m,y,W-2*m,.55f*ui,{.04f,.12f,.16f,.09f});
    const float rail=25*ui;
    for(int side:{0,1}) {
        const float x=side?W-m:m,dir=side?-1.f:1.f;
        hud.line(x,86*ui,x+dir*rail,86*ui,1.4f*ui,ink);
        hud.line(x,86*ui,x,112*ui,1.4f*ui,ink);
        hud.line(x,bottom-12*ui,x+dir*rail,bottom-12*ui,1.4f*ui,ink);
        hud.line(x,bottom-12*ui,x,bottom-38*ui,1.4f*ui,ink);
    }
    hud.rect(m,top,W-2*m,45*ui,panel);
    const Vec3 paint=gunshipColor(flight->colorSlot);
    const Vec4 ownerColor(paint,1);
    hud.rect(m,top,3*ui,45*ui,ownerColor);
    label(m+14*ui,top+7*ui,.43f,ink,"C130 / GUNSHIP CONTROL");
    label(m+14*ui,top+27*ui,.28f,dim,"RED-HOT IR   /   LIVE SENSOR");
    char text[160];
    const float remain=std::max(0.f,GUNSHIP_DURATION-flight->age);
    snprintf(text,sizeof text,"ON STATION  %02d:%02d",(int)remain/60,(int)remain%60);
    label(W-m-204*ui,top+7*ui,.37f,remain<15?red:ink,text);
    snprintf(text,sizeof text,"ALT %.0fm    OPT %.1fx",camera.y-flight->center.y,std::tan(deg2rad(56.f)*.5f)/std::tan(deg2rad(std::max(1.f,gunshipFov()))*.5f));
    label(W-m-204*ui,top+27*ui,.29f,dim,text);

    // Aircraft integrity is separate from the vulnerable operator's health.
    // Owner paint connects this sensor to the plane seen by ground players.
    const float airframe=clampf(flight->health/GUNSHIP_HEALTH,0,1),statusY=89*ui;
    const Vec4 condition=airframe<=.4f?red:airframe<.75f?Vec4(1,.72f,.24f,1):green;
    hud.rect(m+10*ui,statusY,222*ui,61*ui,panel);
    hud.rect(m+10*ui,statusY,3*ui,61*ui,ownerColor);
    snprintf(text,sizeof text,"AIRFRAME %03d%% / ID %02d",(int)std::ceil(airframe*100),flight->colorSlot+1);
    label(m+22*ui,statusY+9*ui,.29f,condition,text);
    hud.rect(m+22*ui,statusY+29*ui,195*ui,5*ui,{.12f,.18f,.19f,.95f});
    hud.rect(m+22*ui,statusY+29*ui,195*ui*airframe,5*ui,condition);
    label(m+22*ui,statusY+43*ui,.23f,dim,airframe<.75f?"DAMAGE / SHOOTDOWN ENDS AIR SUPPORT":"FLIGHT CONTROL / ONLINE");
    if(flight->lockCount>0||flight->incoming>0) {
        const bool incoming=flight->incoming>0;
        const float pulse=.75f+.25f*std::sin(gameTime*(incoming?11.f:5.f));
        const Vec4 warning=incoming?Vec4(1,.25f,.13f,pulse):Vec4(1,.73f,.23f,pulse);
        hud.rect(cx-185*ui,92*ui,370*ui,51*ui,{.09f,.025f,.018f,.88f});
        hud.rect(cx-185*ui,92*ui,370*ui,2*ui,warning);
        center(cx,101*ui,.43f,warning,incoming?"MISSILE INCOMING":"RADAR LOCK / AIRCRAFT TARGETED");
        snprintf(text,sizeof text,incoming?"%d INBOUND / SHOOTDOWN DISABLES YOUR C130":"%d LAUNCHER TRACKING / RETURN FIRE OR EXIT",incoming?flight->incoming:flight->lockCount);
        center(cx,126*ui,.24f,ink,text);
    }
    if(flight->damageFlash>.001f) {
        const float flash=clampf(flight->damageFlash,0,.7f);
        hud.rect(m,79*ui,W-m*2,3*ui,{1,.3f,.12f,flash});
        hud.rect(m,82*ui,3*ui,bottom-94*ui,{1,.3f,.12f,flash});
        hud.rect(W-m-3*ui,82*ui,3*ui,bottom-94*ui,{1,.3f,.12f,flash});
    }

    // Heading tape follows the gimbal rather than the motionless operator.
    const Vec3 fwd=gunshipCameraForward();
    float heading=std::fmod(rad2deg(std::atan2(fwd.x,-fwd.z))+360.f,360.f);
    for(int i=-5;i<=5;i++) {
        const float degree=std::floor(heading/10.f)*10.f+i*10.f;
        const float x=cx+(degree-heading)*3.6f*ui;
        if(std::fabs(x-cx)>168*ui)continue;
        hud.line(x,top+15*ui,x,top+(i%3?20:23)*ui,ui,dim);
        int mark=((int)degree%360+360)%360;
        snprintf(text,sizeof text,"%03d",mark);
        center(x,top+27*ui,.23f,dim,text);
    }
    hud.line(cx,top+2*ui,cx,top+12*ui,2*ui,green);

    // Friendly IFF is green, but the sensor and the blast treat every body as
    // physically present. Indicators are omitted when buildings occlude them.
    int friendliesInZone=0;
    HudRect friendlyLabels[32];int friendlyLabelCount=0;
    const HudRect aimReadout{cx-190*ui,cy+30*ui,380*ui,75*ui};
    Vec3 target;const bool validTarget=gunshipTarget(target);
    auto friendMark=[&](int id,const Vec3& feet,bool self) {
        Vec3 at=feet+Vec3(0,gunshipOperator(id)?1.0f:1.6f,0);
        Vec2 p;if(!project(at,p)||!visible(at))return;
        float r=7*ui;
        hud.line(p.x,p.y-r,p.x+r,p.y,1.4f*ui,green);hud.line(p.x+r,p.y,p.x,p.y+r,1.4f*ui,green);
        hud.line(p.x,p.y+r,p.x-r,p.y,1.4f*ui,green);hud.line(p.x-r,p.y,p.x,p.y-r,1.4f*ui,green);
        // Wide-area sensing keeps only compact diamonds. In optical zoom,
        // label only when the text clears fire-control readouts and other IFF.
        const char* name=self?"OPERATOR":"FRIENDLY";
        const float nameW=fontSmall.measure(name,.23f*ui);
        const HudRect textBox{p.x-nameW*.5f-3*ui,p.y+9*ui,nameW+6*ui,14*ui};
        bool clear=gunship.zoom>.35f&&!hudOverlap(textBox,aimReadout)&&textBox.x>m&&textBox.r()<W-m&&textBox.b()<bottom-15*ui;
        for(int i=0;i<friendlyLabelCount&&clear;i++)clear=!hudOverlap(textBox,friendlyLabels[i]);
        if(clear&&friendlyLabelCount<32){friendlyLabels[friendlyLabelCount++]=textBox;center(p.x,p.y+11*ui,.23f,green,name);}
        if(validTarget&&length(Vec3(feet.x-target.x,0,feet.z-target.z))<AIR_RADIUS)friendliesInZone++;
    };
    const int me=gunshipLocalId();
    friendMark(me,player.pos,true);
    if(pvpOn()) {
        const auto* local=pvpm.find(me);
        for(const auto& c:pvpRadarContacts(pvpm,net.players(),me,local?local->team:net.myTeam(),net.active(),net.ffa()))
            if(c.friendly)friendMark(c.id,c.pos,false);
    } else if(net.active()&&net.coop()) {
        for(const auto& p:net.players())if(!p.local&&p.id!=me&&p.alive&&p.health>0)
            friendMark(p.id,p.motion.accepted>0?Vec3(p.rx,p.ry,p.rz):Vec3(p.x,p.y,p.z),false);
    }

    // The dashed ring is the actual ten-metre strike footprint, projected on
    // each visible roof/terrain surface rather than a misleading screen circle.
    const bool linked=gunship.link>=GUNSHIP_LINK_TIME;
    const bool ready=validTarget&&linked&&flight->cooldown<=0&&!gunship.exitPending&&!gunship.pending;
    Vec4 aim=ready?(friendliesInZone?red:ink):dim;
    if(validTarget) {
        // Each vertex is sampled once: bounded work even on the campaign maps.
        Vec2 points[32];bool seen[32]{};
        for(int i=0;i<32;i++) {
            float a=2*PI*i/32;Vec3 p=target+Vec3(std::cos(a)*AIR_RADIUS,0,std::sin(a)*AIR_RADIUS);
            Vec3 above(p.x,std::max(camera.y,target.y+40.f),p.z),n;float hit;
            if(airRay(above,{0,-1,0},300,hit,n))p.y=above.y-hit+.16f;
            else p.y+=.16f;
            seen[i]=project(p,points[i])&&visible(p);
        }
        for(int i=0;i<32;i++)if(i%4!=3&&seen[i]&&seen[(i+1)%32]) {
            const Vec2 p=points[i],q=points[(i+1)%32];
            hud.line(p.x,p.y,q.x,q.y,1.1f*ui,{aim.x,aim.y,aim.z,.45f});
        }
    }
    const float spread=(24+8*clampf(flight->cooldown,0,1))*ui;
    bracket(cx,cy,spread,9*ui,aim);
    hud.line(cx-9*ui,cy,cx-3*ui,cy,ui,aim);hud.line(cx+3*ui,cy,cx+9*ui,cy,ui,aim);
    hud.line(cx,cy-9*ui,cx,cy-3*ui,ui,aim);hud.line(cx,cy+3*ui,cx,cy+9*ui,ui,aim);
    hud.rect(cx-ui,cy-ui,2*ui,2*ui,aim);
    center(cx,cy+42*ui,.31f,aim,!validTarget?"NO GROUND SOLUTION":!linked?"LINKING SENSOR":gunship.pending?"AWAITING FIRE AUTHORIZATION":flight->cooldown>0?"RECHARGING FIRE CONTROL":friendliesInZone?"FRIENDLY IN BLAST AREA":"FIRE SOLUTION READY");
    if(validTarget) {
        snprintf(text,sizeof text,"GRID %+.0f / %+.0f    RANGE %.0fm",target.x,target.z,length(target-camera));
        center(cx,cy+60*ui,.25f,dim,text);
    }

    // Strike markers and countdowns remain visible through this camera.
    airDrawHud(vp);
    for(const auto& strike:air.strikes)if(strike.owner==me&&strike.age<AIR_WARNING+AIR_BARRAGE) {
        Vec2 p;if(!project(strike.pos+Vec3(0,.3f,0),p))continue;
        bracket(p.x,p.y,12*ui,5*ui,red);
    }
    if(hfx.hmT>0) {
        const float fade=clampf(hfx.hmT/std::max(.01f,hfx.hmDur),0,1);
        for(int x:{-1,1})for(int y:{-1,1})hud.line(cx+x*11*ui,cy+y*11*ui,cx+x*20*ui,cy+y*20*ui,2*ui,{1,hfx.hmKill?.16f:.8f,.12f,fade});
    }
    if(!hfx.killFeed.empty()) {
        const auto& k=hfx.killFeed.front();
        if(k.byYou&&k.t>0)center(cx,cy+84*ui,.35f,red,"CONFIRMED / "+k.victim);
    }

    hud.rect(m,bottom,W-2*m,77*ui,panel);
    hud.line(m,bottom,W-m,bottom,ui,line);
    label(m+12*ui,bottom+9*ui,.30f,dim,"GROUND OPERATOR / VULNERABLE");
    const Vec4 health=player.health<35?red:green;
    const float hp=clampf(player.health/100.f,0,1);
    hud.rect(m+12*ui,bottom+34*ui,168*ui,5*ui,{.15f,.22f,.23f,.8f});
    hud.rect(m+12*ui,bottom+34*ui,168*ui*hp,5*ui,health);
    snprintf(text,sizeof text,"HP %03d  /  NO BODY PROTECTION",(int)std::ceil(std::max(0.f,player.health)));
    label(m+12*ui,bottom+47*ui,.27f,health,text);

    center(cx,bottom+9*ui,.37f,red,"FRIENDLY FIRE ACTIVE");
    center(cx,bottom+30*ui,.27f,dim,"RED SMOKE / 4 SEC WARNING / 10m BLAST");
    center(cx,bottom+51*ui,.27f,ink,"LMB FIRE   RMB / WHEEL ZOOM   ["+keyName(g_set.key[ACT_GRENADE_TYPE])+"] EXIT");
    const float ammoX=W-m-212*ui;
    label(ammoX,bottom+9*ui,.30f,dim,"STRIKES / RESERVE SORTIES");
    for(int i=0;i<GUNSHIP_STRIKES;i++) {
        float x=ammoX+i*65*ui;bool loaded=i<flight->shots;
        hud.rect(x,bottom+32*ui,54*ui,25*ui,loaded?Vec4(.24f,.08f,.05f,.8f):Vec4(.05f,.075f,.08f,.8f));
        hud.rect(x,bottom+32*ui,2*ui,25*ui,loaded?red:dim);
        snprintf(text,sizeof text,"%02d",i+1);
        center(x+27*ui,bottom+36*ui,.34f,loaded?ink:dim,text);
    }
    snprintf(text,sizeof text,"%d",grenadeCount(GT_GUNSHIP));
    center(ammoX+163*ui,bottom+34*ui,.40f,ink,text);
    center(ammoX+163*ui,bottom+51*ui,.23f,dim,"IN RESERVE");

    // The operator can be shot during control. Make the hit unmistakable even
    // though the sensor itself is nowhere near the source of incoming fire.
    if(player.damageFlash>.001f||player.health<25) {
        const float pulse=clampf(player.damageFlash*2.5f+(player.health<25?.20f+.12f*std::sin(gameTime*7):0),0,.75f);
        hud.rect(0,0,W,8*ui,{1,.04f,.01f,pulse});hud.rect(0,H-8*ui,W,8*ui,{1,.04f,.01f,pulse});
        hud.rect(0,0,8*ui,H,{1,.04f,.01f,pulse});hud.rect(W-8*ui,0,8*ui,H,{1,.04f,.01f,pulse});
        center(cx,(flight->lockCount>0||flight->incoming>0?165.f:105.f)*ui,.43f,{1,.25f,.14f,std::max(.6f,pulse)},"OPERATOR UNDER FIRE / EXIT TO DEFEND YOURSELF");
    }

    const float linking=1.f-smoothstepf(.15f,GUNSHIP_LINK_TIME,gunship.link);
    if(linking>0) {
        hud.rect(0,0,W,H,{.008f,.018f,.025f,linking*.94f});
        const float progress=clampf(gunship.link/GUNSHIP_LINK_TIME,0,1);
        const float sweep=std::fmod(gunship.link*H*2,H);
        hud.rect(0,sweep,W,2*ui,{.2f,.8f,.6f,linking*.4f});
        center(cx,cy-36*ui,.65f,{.78f,.94f,.91f,linking},"C130 / ESTABLISHING UPLINK");
        center(cx,cy+10*ui,.32f,{.47f,.73f,.72f,linking},"SENSOR SYNC   /   CONTROL HANDSHAKE");
        hud.rect(cx-150*ui,cy+42*ui,300*ui,3*ui,{.15f,.25f,.28f,linking});
        hud.rect(cx-150*ui,cy+42*ui,300*ui*progress,3*ui,{.25f,.95f,.62f,linking});
    }
}
