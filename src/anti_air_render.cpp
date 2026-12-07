#include "game.h"
#include "hud_layout.h"
#include "viewhand.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
void append(MeshBuilder& out,const MeshBuilder& source,const Mat4& transform) {
    const uint32_t first=(uint32_t)out.vertices.size();
    for(auto v:source.vertices){v.pos=transform.transformPoint(v.pos);v.normal=normalize(transform.transformDir(v.normal));out.vertices.push_back(v);}
    for(auto i:source.indices)out.indices.push_back(first+i);
}
// Open, thick-walled launch tube. The front is a recessed bore, not a solid cap.
void tube(MeshBuilder& b,float front,float back,float radius,float inside,Vec3 color) {
    const int sides=40;
    for(int i=0;i<sides;i++) {
        float a=2*PI*i/sides,c=2*PI*(i+1)/sides;
        Vec3 p(std::cos(a),std::sin(a),0),q(std::cos(c),std::sin(c),0),axis(0,.17f,0);
        Vec3 af=axis+p*radius+Vec3(0,0,front),bf=axis+q*radius+Vec3(0,0,front);
        Vec3 ab=axis+p*radius+Vec3(0,0,back),bb=axis+q*radius+Vec3(0,0,back);
        Vec3 ai=axis+p*inside+Vec3(0,0,front),bi=axis+q*inside+Vec3(0,0,front);
        Vec3 ac=axis+p*inside+Vec3(0,0,back),bc=axis+q*inside+Vec3(0,0,back);
        const uint32_t start=(uint32_t)b.vertices.size();
        b.vertices.push_back({af,p,{i/(float)sides,0},color});b.vertices.push_back({bf,q,{(i+1)/(float)sides,0},color});
        b.vertices.push_back({bb,q,{(i+1)/(float)sides,2},color});b.vertices.push_back({ab,p,{i/(float)sides,2},color});
        for(int n:{0,1,2,0,2,3})b.indices.push_back(start+n);
        b.addQuad(ai,ac,bc,bi,-normalize(p+q),{0,0},{1,0},{1,1},{0,1},color*.38f);
        b.addQuad(af,ai,bi,bf,{0,0,-1},{0,0},{1,0},{1,1},{0,1},color*.72f);
        b.addQuad(ab,bb,bc,ac,{0,0,1},{0,0},{1,0},{1,1},{0,1},color*.72f);
    }
}
void sightGlass(MeshBuilder& b) {
    b.addQuad({-.207f,.310f,-.535f},{-.093f,.310f,-.535f},{-.093f,.408f,-.535f},{-.207f,.408f,-.535f},
        {0,0,1},{0,0},{1,0},{1,1},{0,1},{.30f,.73f,.72f});
}
void missileMesh(MeshBuilder& b) {
    MeshBuilder body;
    body.addLathe({{0,-.63f},{.035f,-.55f},{.052f,-.42f},{.052f,.37f},{.044f,.43f}},20,{.67f,.68f,.61f});
    append(b,body,Mat4::rotationX(PI*.5f));
    for(int i=0;i<4;i++) {
        Mat4 m=Mat4::rotationZ(i*PI*.5f);
        b.addBoxMat(m*Mat4::translation({0,.083f,.27f}),{.012f,.17f,.28f},{.17f,.20f,.18f});
        b.addBoxMat(m*Mat4::translation({0,.055f,-.31f}),{.009f,.08f,.14f},{.25f,.27f,.23f});
    }
}
struct LauncherMeshes {Mesh body,glass,missile;bool ready=false;};
LauncherMeshes& meshes() {
    static LauncherMeshes m;
    if(!m.ready){MeshBuilder a,b,c;buildAntiAirLauncher(a);sightGlass(b);missileMesh(c);m.body=a.build();m.glass=b.build();m.missile=c.build();m.ready=true;}
    return m;
}
Mat4 handFrame(int side,Vec3 grip) {
    const Vec3 a=normalize(Vec3(0,.98f,-.20f)),n=side?Vec3(1,0,0):Vec3(-1,0,0);
    const Vec3 f=side?cross(a,n):cross(n,a),z=side?-n:n;
    const float scale=1.f; // keep the same hand anatomy as ordinary weapons
    Mat4 m;Vec3 p=grip-f*(HAND_BAR_Y*scale)-n*(HAND_BAR_Z*scale);
    m.m[0]=a.x*scale;m.m[1]=a.y*scale;m.m[2]=a.z*scale;
    m.m[4]=f.x*scale;m.m[5]=f.y*scale;m.m[6]=f.z*scale;
    m.m[8]=z.x*scale;m.m[9]=z.y*scale;m.m[10]=z.z*scale;
    m.m[12]=p.x;m.m[13]=p.y;m.m[14]=p.z;
    return m;
}
}

void buildAntiAirLauncher(MeshBuilder& b) {
    const Vec3 olive(.32f,.37f,.27f),edge(.16f,.19f,.17f),black(.055f,.065f,.061f),steel(.37f,.40f,.39f),warning(.76f,.58f,.18f);
    tube(b,-.93f,.20f,.096f,.081f,olive);
    // End collars, locking bands and separate optic electronics follow the tube.
    for(float z:{-.94f,-.77f,-.13f,.16f})tube(b,z,z+.038f,.107f,.096f,edge);
    for(float z:{-.742f,-.721f})tube(b,z,z+.008f,.097f,.095f,warning);
    b.addRoundedBox({.003f,.045f,-.37f},{.115f,.08f,.30f},.012f,edge,3);
    b.addRoundedBox({0,.025f,.04f},{.135f,.11f,.26f},.022f,black,4);
    // Pistol grip, guarded trigger, support grip and textured finger grooves.
    b.addBoxMat(Mat4::translation({0,-.086f,-.38f})*Mat4::rotationX(-.20f),{.054f,.17f,.069f},black);
    b.addRoundedBox({0,-.060f,-.72f},{.055f,.20f,.072f},.012f,black,3);
    b.addBox({0,-.053f,-.463f},{.017f,.075f,.011f},steel);
    b.addBox({0,-.112f,-.447f},{.014f,.012f,.100f},edge);
    b.addBox({0,-.065f,-.496f},{.014f,.105f,.012f},edge);
    for(int i=0;i<5;i++) {
        b.addBox({.028f,-.032f-i*.026f,-.375f},{.004f,.004f,.052f},edge);
        b.addBox({-.028f,-.015f-i*.025f,-.72f},{.004f,.004f,.057f},edge);
    }
    b.addRoundedBox({-.10f,.178f,-.49f},{.09f,.13f,.26f},.012f,edge,3);
    b.addRoundedBox({-.153f,.196f,-.49f},{.025f,.095f,.20f},.008f,black,3);
    for(int i=0;i<6;i++)b.addBox({-.169f,.17f+i*.010f,-.49f},{.006f,.003f,.14f},steel*.6f);
    // The open reflex window never covers the target with an opaque scope disk.
    b.addBox({-.15f,.272f,-.535f},{.15f,.055f,.055f},edge);
    b.addRoundedBox({-.218f,.358f,-.535f},{.021f,.145f,.044f},.006f,black,3);
    b.addRoundedBox({-.082f,.358f,-.535f},{.021f,.145f,.044f},.006f,black,3);
    b.addRoundedBox({-.15f,.420f,-.535f},{.15f,.022f,.044f},.006f,black,3);
    b.addRoundedBox({-.15f,.299f,-.535f},{.15f,.020f,.044f},.006f,black,3);
    b.addCylinderMat(Mat4::translation({-.235f,.295f,-.535f})*Mat4::rotationZ(-PI*.5f),.020f,.028f,16,steel);
    b.addRoundedBox({.099f,.153f,-.32f},{.022f,.065f,.18f},.006f,edge,3);
    b.addBox({.112f,.156f,-.32f},{.003f,.036f,.13f},black);
    for(float z:{-.54f,-.28f,.11f})for(int side:{-1,1})
        b.addCylinderMat(Mat4::translation({side*.095f,.17f,z})*Mat4::rotationZ(side*PI*.5f),.007f,.005f,12,steel);
    // Sling anchors, broad restraint strap and an embossed identification plate.
    for(float z:{-.72f,.10f})b.addRoundedBox({.089f,.235f,z},{.025f,.045f,.04f},.008f,black,3);
    b.addCapsule({.105f,.23f,-.72f},{.124f,-.015f,-.23f},.008f,8,edge);
    b.addCapsule({.124f,-.015f,-.23f},{.105f,.23f,.10f},.008f,8,edge);
    b.addBox({0,.268f,-.38f},{.095f,.005f,.14f},edge);
    for(int i=0;i<4;i++)b.addBox({-.024f+i*.015f,.272f,-.38f},{.008f,.003f,.077f},steel*.8f);
}

void Game::antiAirDrawHeld(const Mat4& model,int owner) {
    auto& mesh=meshes();
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);
    sceneShader.set1i("uOperatorSurface",0);sceneShader.set1f("uHeat",0);sceneShader.set1f("uEmissive",0);
    sceneShader.set1f("uRoughness",.61f);sceneShader.set1f("uSpecular",.20f);
    sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",model);mesh.body.draw();
    const int rounds=antiAirCount(owner);
    for(int i=0;i<ANTIAIR_AMMO;i++) {
        sceneShader.set3f("uBaseColor",i<rounds?Vec3(.22f,.9f,.48f):Vec3(.12f,.14f,.13f));
        sceneShader.set1f("uEmissive",i<rounds?.8f:0);
        sceneShader.setMat4("uModel",model*Mat4::translation({.115f,.156f,-.36f+i*.04f})*Mat4::scaling({.004f,.009f,.009f}));sphereMesh.draw();
    }
    // Operator arms are emitted after the weapon. Restore their thermal heat.
    sceneShader.set1f("uHeat",1);sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);
}

void Game::antiAirDrawViewmodel() {
    viewHandSelect(viewHandSkin());
    auto& mesh=meshes();
    const float equip=smoothstepf(0,1,antiAir.equipBlend),aim=smoothstepf(0,1,antiAir.aimBlend);
    const float speed=std::min(1.f,length(Vec3(player.vel.x,0,player.vel.z))/5.f);
    const float bob=std::sin(gameTime*(speed>0.1f?8.f:1.7f))*(.0015f+speed*.005f)*(1-aim*.8f);
    const float recoil=clampf(antiAir.recoil,0,1);
    Vec3 at=lerp(Vec3(.32f,-.23f,-.28f),Vec3(.15f,-.359f,-.39f),aim);
    at.y-=.65f*(1-equip);at.y+=bob;at.z+=recoil*.085f;
    Mat4 model=Mat4::translation(at)*Mat4::rotationX(-.48f*(1-equip)+recoil*.075f)*Mat4::rotationZ((1-aim)*(-.035f+bob));
    glClear(GL_DEPTH_BUFFER_BIT);
    Mat4 projection=Mat4::perspective(deg2rad(g_set.vmFov),(float)width/std::max(1,height),.02f,20);
    // Match the two-thirds framing of the ordinary first-person weapons.
    projection.m[0]/=1.5f;projection.m[5]/=1.5f;
    vmShader.use();vmShader.setMat4("uVP",projection);
    vmShader.set1i("uUseTex",0);vmShader.set1i("uUseNormal",0);vmShader.set1i("uTex",0);vmShader.set1i("uNormalMap",2);
    vmShader.set1i("uRoughMap",3);vmShader.set1i("uUseRough",0);
    vmShader.set1i("uTonemap",postEnabled&&gfxQuality>0?0:1);vmShader.set1i("uGlass",0);vmShader.set1f("uRough",.60f);vmShader.set1f("uMetal",.20f);
    vmShader.set3f("uFlashPos",model.transformPoint({0,.17f,-.94f}));vmShader.set3f("uFlashColor",1,.55f,.2f);
    vmShader.set1f("uFlashIntensity",recoil*.12f);vmShader.set1f("uLightScale",vmLightScale+flashLevel*.3f);
    vmShader.set3f("uBaseColor",1,1,1);vmShader.setMat4("uModel",model);mesh.body.draw();
    // Real articulated hands and IK sleeves use the same grip sockets as the world launcher.
    if(!g_viewHands.built)g_viewHands.build();
    static const HandPose trigger=[] {
        const Mat4 wrist=handFrame(0,{.002f,-.112f,-.38f});
        const Vec3 delta=Vec3(0,-.068f,-.463f)-wrist.transformPoint({});
        return fitViewTrigger(handPreset(HP_PISTOL),{dot(delta,wrist.transformDir({1,0,0})),dot(delta,wrist.transformDir({0,1,0})),dot(delta,wrist.transformDir({0,0,1}))});
    }();
    const GLuint roughness=viewHandRoughTex();
    glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,roughness);vmShader.set1i("uUseRough",roughness?1:0);
    for(int side:{0,1}) {
        Mat4 hand=model*handFrame(side,side?Vec3(0,-.095f,-.72f):Vec3(.002f,-.112f,-.38f));
        const HandPose fingers=side?handPreset(HP_VGRIP):handLerp(handPreset(HP_PISTOL),trigger,clampf(recoil*4,0,1));
        g_viewHands.poseArm(side,hand);g_viewHands.pose(side,fingers);
        vmShader.set1f("uMetal",0);vmShader.set1f("uRough",.85f);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,viewHandGloveTex());vmShader.set1i("uUseTex",1);
        const GLuint normal=viewHandGloveNormal();
        glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,normal);glActiveTexture(GL_TEXTURE0);
        vmShader.set1i("uUseNormal",normal?1:0);
        vmShader.setMat4("uModel",hand);g_viewHands.glove(side).draw();
        const GLuint armTexture=viewHandArmTex(),armNormal=viewHandArmNormal();
        glBindTexture(GL_TEXTURE_2D,armTexture?armTexture:texCamo.id);
        glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,armNormal);glActiveTexture(GL_TEXTURE0);vmShader.set1i("uUseNormal",armNormal?1:0);
        vmShader.setMat4("uModel",Mat4());g_viewHands.sleeve(side).draw();
    }
    vmShader.set1i("uUseTex",0);vmShader.set1i("uUseNormal",0);vmShader.set1i("uUseRough",0);
    const int rounds=antiAirCount();
    for(int i=0;i<ANTIAIR_AMMO;i++) {
        vmShader.set3f("uBaseColor",i<rounds?Vec3(.24f,.95f,.48f):Vec3(.12f,.14f,.13f));
        vmShader.setMat4("uModel",model*Mat4::translation({.115f,.156f,-.36f+i*.04f})*Mat4::scaling({.004f,.009f,.009f}));sphereMesh.draw();
    }
    GLboolean blend=glIsEnabled(GL_BLEND),cull=glIsEnabled(GL_CULL_FACE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDisable(GL_CULL_FACE);glDepthMask(GL_FALSE);
    vmShader.set3f("uBaseColor",1,1,1);vmShader.set1i("uGlass",1);vmShader.setMat4("uModel",model);mesh.glass.draw();
    vmShader.set1i("uGlass",0);glDepthMask(GL_TRUE);if(cull)glEnable(GL_CULL_FACE);if(!blend)glDisable(GL_BLEND);
}

void Game::antiAirDrawWorld() {
    if(antiAir.missiles.empty())return;
    auto& mesh=meshes();sceneShader.use();
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1f("uRoughness",.5f);sceneShader.set1f("uSpecular",.18f);
    for(const auto& missile:antiAir.missiles) {
        Vec3 dir=length2(missile.vel)>.01f?normalize(missile.vel):Vec3(0,1,0);
        if(missile.active) {
            Mat4 model=Mat4::translation(missile.pos)*Mat4::rotationY(std::atan2(-dir.x,-dir.z))*Mat4::rotationX(std::asin(clampf(dir.y,-1,1)));
            sceneShader.set1f("uHeat",.85f);sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
            sceneShader.setMat4("uModel",model);mesh.missile.draw();
            sceneShader.set1f("uEmissive",2.5f);sceneShader.set3f("uBaseColor",1,.46f,.10f);
            sceneShader.setMat4("uModel",model*Mat4::translation({0,0,.65f})*Mat4::scaling({.10f,.10f,.42f}));sphereMesh.draw();
        }
        const float fade=missile.active?1.f:clampf(1-missile.ended/.65f,0,1);
        const float trail=std::min(22.f,missile.age*length(missile.vel));
        sceneShader.set1f("uHeat",.1f);sceneShader.set1f("uEmissive",0);
        // Fixed-size exhaust ribbon: no particles are spawned per render frame.
        for(int i=0;i<12&&fade>.001f;i++) {
            float t=(i+.6f)/12.f,s=(.12f+t*.52f)*fade;
            Vec3 p=missile.pos-dir*(trail*t)+Vec3(std::sin(missile.id+i*1.3f)*t*.17f,t*.55f,std::cos(i*2.f)*t*.14f);
            float gray=.52f+t*.13f;sceneShader.set3f("uBaseColor",gray,gray*.98f,gray*.92f);
            sceneShader.setMat4("uModel",Mat4::translation(p)*Mat4::scaling({s,s*.85f,s}));sphereMesh.draw();
        }
        if(!missile.active&&missile.hit&&missile.ended<.5f) {
            float age=missile.ended,scale=(1+age*7)*(1-age*2);
            sceneShader.set1f("uHeat",1);sceneShader.set1f("uEmissive",2*(1-age*2));sceneShader.set3f("uBaseColor",1,.34f,.065f);
            sceneShader.setMat4("uModel",Mat4::translation(missile.pos)*Mat4::scaling({scale,scale,scale}));sphereMesh.draw();
        }
    }
    sceneShader.set1f("uHeat",0);sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uRoughness",.88f);sceneShader.set1f("uSpecular",.02f);
}

void Game::antiAirDrawHud(const Mat4& vp) {
    if(!antiAirHandsBusy()&&antiAir.equipBlend<.03f)return;
    const float W=(float)width,H=(float)height,cx=W*.5f,cy=H*.5f,ui=hud720(W,H);
    const Vec4 ink(.82f,.92f,.85f,.95f),dim(.57f,.66f,.61f,.9f),amber(1,.72f,.22f,.98f),green(.36f,1,.60f,.98f),red(1,.28f,.20f,.98f);
    const int me=gunshipLocalId();auto unit=antiAir.units.find(me);const AntiAirUnit* u=unit==antiAir.units.end()?nullptr:&unit->second;
    auto text=[&](float x,float y,float size,Vec4 color,const std::string& s){hud.centered(fontSmall,x,y,size*ui,color,s);};
    auto arc=[&](float x,float y,float radius,float start,float amount,Vec4 color,float thickness) {
        for(int i=0;i<48;i++){float a=start+amount*i/48,b=start+amount*(i+1)/48;hud.line(x+std::cos(a)*radius,y+std::sin(a)*radius,x+std::cos(b)*radius,y+std::sin(b)*radius,thickness*ui,color);}
    };
    auto bracket=[&](Vec2 p,float r,Vec4 color){for(int sx:{-1,1})for(int sy:{-1,1}){hud.line(p.x+sx*r,p.y+sy*r,p.x+sx*(r-8*ui),p.y+sy*r,1.5f*ui,color);hud.line(p.x+sx*r,p.y+sy*r,p.x+sx*r,p.y+sy*(r-8*ui),1.5f*ui,color);}};
    Vec3 eye,forward;antiAirActor(me,eye,forward);
    const GunshipFlight* selected=nullptr;
    for(const auto& entry:gunship.flights) {
        const auto& f=entry.second;if(!f.active||f.destroyed)continue;
        const Vec3 pos=gunshipPlanePosition(f);Vec3 delta=pos-eye;float distance=length(delta),hit;Vec3 normal;
        Vec4 clip=vp*Vec4(pos,1);if(clip.w<=0||clip.z>clip.w||clip.z< -clip.w||distance>ANTIAIR_RANGE)continue;
        if(distance>.1f&&airRay(eye,delta/distance,std::max(0.f,distance-3.f),hit,normal))continue;
        Vec2 p{(clip.x/clip.w*.5f+.5f)*W,(.5f-clip.y/clip.w*.5f)*H};
        if(p.x<35*ui||p.x>W-35*ui||p.y<55*ui||p.y>H-125*ui)continue;
        const bool locked=u&&u->target==f.owner&&u->targetFlight==f.id;
        const float progress=locked?clampf(u->lock/ANTIAIR_LOCK_TIME,0,1):0;
        const Vec3 paint=gunshipColor(f.colorSlot);Vec4 color(paint.x,paint.y,paint.z,.94f);
        const auto* local=pvpm.find(me);const int myTeam=pvpOn()?(local?local->team:net.myTeam()):net.myTeam();
        const bool friendly=f.owner==me||(net.active()&&net.coop())||(pvpOn()&&pvpm.teamMode()&&myTeam>=0&&myTeam==f.team);
        const float radius=(locked?lerpf(33.f,24.f,progress):29.f)*ui;
        bracket(p,radius,locked?(progress>=1?green:amber):color);
        if(locked){selected=&f;arc(p.x,p.y,radius+6*ui,-PI*.5f,2*PI*progress,progress>=1?green:amber,2);}
        std::string name=f.name.substr(0,22);if(name.empty())name="C130";
        text(p.x,p.y-radius-20*ui,.27f,color,(f.owner==me?"YOUR AIRCRAFT / ":friendly?"FRIENDLY / ":"")+name);
        char info[80];snprintf(info,sizeof info,"%.0fm  /  AIRFRAME %d%%",distance,(int)std::ceil(clampf(f.health,0,GUNSHIP_HEALTH)/GUNSHIP_HEALTH*100));
        text(p.x,p.y+radius+10*ui,.23f,dim,info);
    }
    const float progress=u?clampf(u->lock/ANTIAIR_LOCK_TIME,0,1):0;
    const bool ready=u&&selected&&progress>=1&&u->cooldown<=0&&u->ammo>0&&!antiAir.pending;
    const Vec4 reticle=ready?green:u&&u->aiming?amber:dim;
    for(int s:{-1,1}){hud.line(cx+s*11*ui,cy,cx+s*20*ui,cy,ui,reticle);hud.line(cx,cy+s*11*ui,cx,cy+s*20*ui,ui,reticle);}
    hud.rect(cx-ui,cy-ui,2*ui,2*ui,reticle);
    if(u&&u->aiming&&!selected)arc(cx,cy,43*ui,gameTime*.9f,.45f*PI,{amber.x,amber.y,amber.z,.65f},1.3f);
    const float y=H-136*ui;
    hud.rect(cx-214*ui,y-8*ui,428*ui,76*ui,{.012f,.022f,.019f,.78f});
    std::string status=antiAir.equipPending?"LINKING LAUNCHER":!u||!u->ammo?"MISSILES EXPENDED":antiAir.pending?"LAUNCH REQUESTED":u->cooldown>0?"CYCLING LAUNCHER":ready?"LOCK CONFIRMED / FIRE":selected?"ACQUIRING AIRCRAFT":u->aiming?"SEEKING / CLEAR LINE OF SIGHT REQUIRED":"HOLD RMB TO ACQUIRE AIRCRAFT";
    text(cx,y,.31f,ready?green:u&&!u->ammo?red:ink,status);
    if(u&&u->cooldown>0){hud.rect(cx-85*ui,y+24*ui,170*ui,2*ui,{.22f,.28f,.24f,.85f});hud.rect(cx-85*ui,y+24*ui,170*ui*(1-clampf(u->cooldown/ANTIAIR_COOLDOWN,0,1)),2*ui,amber);}
    else if(selected){hud.rect(cx-85*ui,y+24*ui,170*ui,2*ui,{.22f,.28f,.24f,.85f});hud.rect(cx-85*ui,y+24*ui,170*ui*progress,2*ui,reticle);}
    for(int i=0;i<ANTIAIR_AMMO;i++) {
        const float x=cx-25*ui+i*25*ui;const Vec4 c=u&&i<u->ammo?green:Vec4(.25f,.31f,.28f,.8f);
        hud.rect(x-2*ui,y+38*ui,4*ui,13*ui,c);hud.line(x-2*ui,y+38*ui,x,y+34*ui,ui,c);hud.line(x,y+34*ui,x+2*ui,y+38*ui,ui,c);
        hud.line(x-5*ui,y+52*ui,x-2*ui,y+46*ui,ui,c);hud.line(x+5*ui,y+52*ui,x+2*ui,y+46*ui,ui,c);
    }
    text(cx,y+78*ui,.25f,dim,"RMB HOLD / LOCK    LMB / FIRE    ["+keyName(g_set.key[ACT_GRENADE])+"] / LOWER");
    const float healthX=28*ui,healthY=H-98*ui;
    const float health=clampf(player.health/100.f,0,1);
    const Vec4 healthColor=health<.35f?red:green;
    hud.rect(healthX,healthY,206*ui,60*ui,{.012f,.022f,.019f,.84f});
    char info[64];snprintf(info,sizeof info,"OPERATOR  /  %03d HP",(int)std::ceil(std::max(0.f,player.health)));
    hud.text(fontSmall,healthX+12*ui,healthY+10*ui,.30f*ui,healthColor,info);
    hud.rect(healthX+12*ui,healthY+33*ui,182*ui,5*ui,{.18f,.23f,.20f,.9f});
    hud.rect(healthX+12*ui,healthY+33*ui,182*ui*health,5*ui,healthColor);
    hud.text(fontSmall,healthX+12*ui,healthY+44*ui,.21f*ui,dim,"ANTI-AIR / SHOULDER LAUNCHER");
}
