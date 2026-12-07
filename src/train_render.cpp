#include "game.h"
#include "hud_layout.h"
#include "train_environment.h"
#include "train_mode.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
struct TrainScenery {
    Mesh track,terrain,pole,station,tunnelRib,portal,passing,signal,bridge,buffer;
    bool ready=false;
};
TrainScenery& trainScenery() {
    static TrainScenery s;
    if(s.ready)return s;
    const Vec3 steel(.30f,.33f,.34f),dark(.13f,.16f,.17f),stone(.36f,.35f,.31f);
    MeshBuilder track;
    track.addBox({0,-.43f,0},{14,.6f,40},{.29f,.28f,.25f});
    for(int n=0;n<25;n++) {
        const float z=-19.2f+n*1.6f;
        track.addBox({0,-.05f,z},{6.8f,.19f,.42f},{.24f,.20f,.16f});
        for(int side:{-1,1}) {
            track.addBox({side*2.55f,.06f,z},{.46f,.10f,.55f},dark);
            track.addBox({side*2.55f,.15f,z},{.16f,.20f,1.62f},steel);
            track.addBox({side*2.55f,.27f,z},{.27f,.08f,1.62f},{.49f,.50f,.48f});
            // Irregular ballast, not a perfectly smooth road beneath a train.
            const float v=float((n*37+side*13+91)%11)*.027f;
            track.addBoxMat(Mat4::translation({side*(4.0f+v*7),-.05f,z+.38f})*Mat4::rotationY(n*.71f),{.8f+v,.25f+v,.7f},{.34f+v*.2f,.33f+v*.2f,.29f});
        }
    }
    s.track=track.build();
    MeshBuilder terrain;
    terrain.addBox({0,-1.1f,0},{540,.6f,480},{.29f,.30f,.25f});
    // A connected 480 m escarpment tile gives a continuous horizon. Periodic
    // height samples join without seams, while several scales of relief avoid
    // repeating isolated cones or rows of identical mountain silhouettes.
    const float ridgeX[]={55,78,108,138,172,215,270};
    const float ridgeY[]={0,8,27,53,37,21,5};
    auto ridge=[&](int side,int row,int sample) {
        const float z=-240+sample*20.f,t=sample*(2*PI/24);
        const float wave=.78f+.23f*std::sin(t+side*.8f)+.18f*std::cos(t*3+row*.8f)+.09f*std::sin(t*7+side*1.9f+row);
        const float x=side*(ridgeX[row]+std::sin(t*2+row*1.7f+side)*(row==0?4.f:8.f));
        return Vec3(x,-.8f+ridgeY[row]*wave,z);
    };
    auto triangle=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 tint) {
        Vec3 normal=normalize(cross(b-a,c-a));
        if(normal.y<0){std::swap(b,c);normal=-normal;}
        terrain.addQuad(a,b,c,c,normal,{a.x*.02f,a.z*.02f},{b.x*.02f,b.z*.02f},{c.x*.02f,c.z*.02f},{c.x*.02f,c.z*.02f},tint);
    };
    for(int side:{-1,1})for(int row=0;row<6;row++)for(int n=0;n<24;n++) {
        const Vec3 a=ridge(side,row,n),b=ridge(side,row,n+1),c=ridge(side,row+1,n+1),d=ridge(side,row+1,n);
        const float shade=.89f+.07f*std::sin(n*1.8f+row*.7f+side);
        const Vec3 color=Vec3(.28f+row*.007f,.31f+row*.006f,.29f+row*.005f)*shade;
        if((n+row)%2){triangle(a,b,d,color);triangle(b,c,d,color*.97f);}
        else {triangle(a,b,c,color);triangle(a,c,d,color*.96f);}
    }
    s.terrain=terrain.build();
    MeshBuilder pole;
    for(int side:{-1,1}) {
        pole.addBox({side*14.f,6,0},{.24f,13,.24f},dark);
        pole.addBox({side*14.f,11.5f,0},{4,.19f,.2f},steel);
        pole.addBox({side*14.f,1.1f,0},{.8f,2.2f,.8f},stone);
        for(float x:{-1.1f,0.f,1.1f})pole.addCylinder({side*14.f+x,11.55f,0},.16f,.35f,8,{.43f,.43f,.38f});
        pole.addBox({side*14.f,11.9f,20},{.026f,.026f,40},dark);
    }
    s.pole=pole.build();
    MeshBuilder station;
    for(int side:{-1,1}) {
        station.addBox({side*15.f,.65f,0},{14,1.8f,24},{.42f,.41f,.36f});
        station.addBox({side*8.45f,1.61f,0},{.8f,.10f,24},{.82f,.64f,.25f});
        station.addBox({side*18.f,9.05f,0},{.3f,.32f,24},steel);
        for(float z:{-10.f,2.f}) {
            station.addBox({side*18.f,5.3f,z},{.35f,7.4f,.35f},steel);
            station.addBox({side*15.f,8.9f,z},{13.5f,.32f,.3f},steel);
            station.addBox({side*18.4f,2.2f,z+3},{3.2f,.22f,.85f},{.26f,.24f,.20f});
            station.addBox({side*19.8f,2.8f,z+3},{.15f,1.2f,.85f},{.29f,.29f,.26f});
            station.addBox({side*15.f,8.72f,z},{3,.05f,.22f},{.85f,.79f,.58f});
            station.addBox({side*18.f,6.8f,z+.25f},{4.2f,.9f,.10f},{.05f,.14f,.15f});
            station.addBox({side*18.f,6.8f,z+.18f},{3.4f,.12f,.025f},{.74f,.79f,.66f});
        }
        // Low industrial warehouses beyond the non-playable platform.
        station.addBox({side*45.f,5.2f,0},{14,11,23},{.39f,.40f,.35f});
        station.addBox({side*45.f,10.9f,0},{15,.45f,24},{.22f,.25f,.24f});
        for(float z:{-7.f,0.f,7.f})station.addBox({side*37.95f,6,z},{.06f,2.6f,3.2f},{.12f,.19f,.19f});
    }
    s.station=station.build();
    MeshBuilder rib;
    for(int side:{-1,1}) {
        rib.addBox({side*7.85f,4.9f,0},{.20f,10,.45f},{.22f,.25f,.25f});
        rib.addBox({side*7.88f,1.3f,6},{.12f,.11f,12},{.39f,.34f,.24f});
        rib.addBox({side*7.88f,8.5f,6},{.12f,.12f,12},{.26f,.28f,.28f});
        rib.addBox({side*7.7f,7.8f,0},{.12f,.27f,1.3f},{.85f,.70f,.40f});
        rib.addBox({side*7.84f,4.2f,0},{.13f,.55f,.5f},{.73f,.29f,.10f});
    }
    rib.addBox({0,9.85f,0},{15.7f,.30f,.45f},{.22f,.25f,.25f});
    s.tunnelRib=rib.build();
    MeshBuilder portal;
    portal.addBox({0,12.5f,0},{48,5,3},{.40f,.42f,.39f});
    for(int side:{-1,1}) {
        portal.addBox({side*16.f,4.5f,0},{16,11,3},{.39f,.41f,.38f});
        portal.addBox({side*8.8f,4.6f,-1.6f},{1.6f,11.3f,.5f},{.55f,.53f,.45f});
        for(int i=0;i<9;i++)portal.addBox({side*8.8f,.3f+i*1.05f,-1.87f},{1.5f,.25f,.035f},{.23f,.23f,.21f});
    }
    portal.addBox({0,10.45f,-1.6f},{17,1,.5f},{.55f,.53f,.45f});
    portal.addBox({0,12.4f,-1.58f},{7,1.1f,.14f},{.15f,.22f,.22f});
    portal.addBox({0,12.4f,-1.67f},{5.5f,.14f,.05f},{.73f,.77f,.65f});
    s.portal=portal.build();
    MeshBuilder passing;
    passing.addRoundedBox({0,3.2f,0},{6,4.1f,19.1f},.25f,{.30f,.35f,.31f},2);
    passing.addBox({0,1.12f,0},{6.5f,.35f,19.8f},dark);
    passing.addRoundedBox({0,5.3f,0},{6.3f,.6f,19.3f},.22f,{.23f,.29f,.27f},2);
    for(int side:{-1,1})for(int n=0;n<7;n++) {
        passing.addBox({side*3.035f,3.8f,-7.5f+n*2.5f},{.045f,1.2f,1.65f},{.08f,.15f,.16f});
        passing.addBox({side*3.04f,2.7f,-7.5f+n*2.5f},{.06f,.18f,2.45f},{.71f,.58f,.31f});
    }
    for(int side:{-1,1})for(float z:{-6.4f,-4.8f,4.8f,6.4f}) {
        passing.addCylinderMat(Mat4::translation({side*2.4f,.55f,z})*Mat4::rotationZ(PI*.5f),.6f,.4f,12,dark);
    }
    passing.addBox({0,1.25f,9.9f},{1.2f,.35f,.8f},steel);
    s.passing=passing.build();
    MeshBuilder signal;
    signal.addCylinder({0,-.4f,0},.12f,7,10,steel);
    signal.addBox({0,6.2f,0},{.65f,1.6f,.4f},dark);
    signal.addSphere({0,6.7f,-.22f},{.17f,.17f,.05f},{.65f,.05f,.025f},10,6);
    signal.addSphere({0,6.1f,-.22f},{.17f,.17f,.05f},{.06f,.38f,.19f},10,6);
    signal.addBox({0,3.6f,0},{.65f,.65f,.10f},{.76f,.70f,.43f});
    s.signal=signal.build();
    MeshBuilder bridge;
    for(int side:{-1,1}) {
        bridge.addBox({side*9.f,1,0},{.4f,.5f,24},dark);
        bridge.addBox({side*9.f,8,0},{.4f,.5f,24},dark);
        for(float z:{-12.f,0.f,12.f})bridge.addBox({side*9.f,4.5f,z},{.42f,7,.42f},steel);
        for(int n=0;n<2;n++)for(int dir:{-1,1})
            bridge.addBoxMat(Mat4::translation({side*9.f,4.5f,-6.f+n*12})*Mat4::rotationX(dir*.52f),{.22f,8,.22f},steel);
    }
    s.bridge=bridge.build();
    MeshBuilder buffer;
    buffer.addBox({0,2.8f,0},{12,1,.7f},{.45f,.19f,.10f});
    buffer.addBox({0,3.45f,0},{12,.25f,.8f},{.80f,.65f,.31f});
    for(int side:{-1,1}) {
        buffer.addBox({side*3.5f,1.3f,0},{.6f,3.8f,.8f},steel);
        buffer.addBoxMat(Mat4::translation({side*3.5f,.9f,-2})*Mat4::rotationX(-.68f),{.5f,.5f,5.5f},steel);
        buffer.addBox({side*3.5f,-.3f,-2},{2,.6f,7},stone);
        buffer.addBox({side*3.5f,2.4f,.6f},{1.8f,1.6f,.8f},dark);
    }
    for(int i=0;i<10;i++)buffer.addBoxMat(Mat4::translation({-5.5f+i*1.2f,2.8f,.37f})*Mat4::rotationZ(.5f),{.32f,.9f,.04f},{.85f,.69f,.31f});
    buffer.addBox({0,-.7f,-12},{40,.8f,20},{.35f,.32f,.25f});
    s.buffer=buffer.build();s.ready=true;return s;
}

void trainMaterial(Shader& shader) {
    shader.use();shader.set1i("uUseTex",0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);
    shader.set1i("uOperatorSurface",0);shader.set1i("uFaceMask",0);shader.set1f("uDetail",0);
    shader.set1f("uHeat",0);shader.set1f("uEmissive",0);
    shader.set1f("uRoughness",.86f);shader.set1f("uSpecular",.12f);shader.set3f("uBaseColor",1,1,1);
}
void trainDrawEnvironmentBoxes(Shader& shader,Mesh& cube,double clock,bool shadow) {
    std::array<AABB,5> boxes;trainEnvironmentSolids(clock,boxes);
    for(int i=0;i<int(boxes.size());i++) {
        const AABB& b=boxes[i];if(b.mx.z< -470||b.mn.z>470)continue;
        if(!shadow)shader.set3f("uBaseColor",i<3?Vec3(.33f,.36f,.35f):Vec3(.35f,.39f,.36f));
        shader.setMat4("uModel",Mat4::translation(b.center())*Mat4::scaling(b.size()));cube.draw();
    }
    if(!shadow)shader.set3f("uBaseColor",1,1,1);
}
float trainSmoothSpeed(int outcome,float age) {
    const float tau=outcome==TRAIN_CRASHED?.38f:2.8f;
    return TRAIN_SPEED*std::exp(-age/tau);
}
}

double Game::trainEnvironmentClock() const {
    // Live authority and visuals use the identical clock. The outro is cosmetic
    // only: play has ended, and deceleration cannot affect a live damage query.
    if(infectionOn()&&mapIndex==trainMapId())return pvpm.t;
    return trainOn()&&train.outcome==TRAIN_NO_RESULT&&(!net.active()||net.isHost())?train.clock:trainRt.visualClock;
}
float Game::trainSpeed() const {
    if(mapIndex!=trainMapId())return 0;
    if(!trainOn())return TRAIN_SPEED;
    if(!train.started)return 0;
    return train.finished()?trainSmoothSpeed(train.outcome,trainRt.resultAge):TRAIN_SPEED;
}
void Game::trainPresentationUpdate(float dt) {
    if(mapIndex!=trainMapId()){trainRt={};return;}
    if(!trainRt.ready){trainRt.ready=true;trainRt.visualClock=train.clock;trainRt.resultAge=0;trainRt.audioTick=0;}
    const double before=trainRt.visualClock;
    if(trainOn()) {
        if(!train.finished()) {
            if(net.active()&&!net.isHost()&&train.started) {
                // QS snapshots arrive five times a second. Extrapolate between
                // packets with gentle correction, bounded on packet loss.
                double predicted=trainRt.visualClock+dt;
                const double error=train.clock+.1-predicted;
                if(std::fabs(error)>1)predicted=train.clock;
                else predicted+=std::max(-double(dt)*.25,std::min(double(dt)*.25,error));
                trainRt.visualClock=std::min(train.clock+.25,predicted);
            } else trainRt.visualClock=train.clock;
            trainRt.resultAge=0;
        }
        else {
            trainRt.resultAge+=dt;
            const double tau=train.outcome==TRAIN_CRASHED?.38:2.8;
            trainRt.visualClock=train.clock+tau*(1-std::exp(-trainRt.resultAge/tau));
            if(train.outcome==TRAIN_CRASHED&&trainRt.resultAge<1.1f)
                player.shake=std::max(player.shake,.22f*(1-trainRt.resultAge/1.1f));
        }
    } else trainRt.visualClock+=dt;
    if(trainSpeed()>2&&state==ST_PLAY&&!gunshipActive()) {
        trainRt.audioTick+=dt*trainSpeed()/TRAIN_SPEED;
        if(trainRt.audioTick>.52f) {
            trainRt.audioTick=std::fmod(trainRt.audioTick,.52f);
            const float pan=std::sin(float(trainRt.visualClock)*3.1f)*.25f;
            audio.play(SND_STEP_METAL,.065f,pan,.64f);
            audio.play(SND_STEP_METAL,.035f,-pan,.92f);
        }
    }
    if(trainOn()&&train.finished()&&before<=train.clock&&trainRt.resultAge>0)
        audio.play(train.outcome==TRAIN_CRASHED?SND_AIR_RUMBLE:SND_SLIDE,.34f,0,.75f);
}

void Game::trainDrawWorld() {
    if(mapIndex!=trainMapId())return;
    auto& s=trainScenery();trainMaterial(sceneShader);
    const double clock=trainEnvironmentClock(),distance=clock*TRAIN_SPEED;
    const Vec3 eye=gunshipActive()?gunshipCameraPos():cameraPos();
    const float reach=gunshipActive()||freecam?430.f:235.f;
    auto draw=[&](Mesh& mesh,Vec3 at){sceneShader.setMat4("uModel",Mat4::translation(at));mesh.draw();};
    const float trackShift=float(std::fmod(distance,40.0));
    for(int n=-12;n<=12;n++) {
        const float z=n*40.f+trackShift;
        if(std::fabs(z-eye.z)>reach+25)continue;
        draw(s.track,{0,0,z});draw(s.track,{28,0,z});
        draw(s.pole,{0,0,z});
    }
    const float landShift=float(std::fmod(distance,480.0));
    for(int n=-2;n<=2;n++)if(std::fabs(n*480.f+landShift-eye.z)<reach+250)
        draw(s.terrain,{0,0,n*480.f+landShift});
    trainDrawEnvironmentBoxes(sceneShader,cubeMesh,clock,false);
    const auto station=trainStationRange(clock),tunnel=trainTunnelRange(clock);
    for(float z=station.lo+12;z<station.hi;z+=24)
        if(std::fabs(z-eye.z)<reach+30)draw(s.station,{0,0,z});
    if(tunnel.visibleNear(eye.z,reach)) {
        for(float z=tunnel.lo+2;z<tunnel.hi;z+=12)
            if(std::fabs(z-eye.z)<reach)draw(s.tunnelRib,{0,0,z});
        for(float z:{tunnel.lo,tunnel.hi})if(std::fabs(z-eye.z)<reach+60)draw(s.portal,{0,0,z});
    }
    const float signalShift=float(std::fmod(distance,120.0));
    for(int n=-4;n<=4;n++)if(std::fabs(n*120.f+signalShift-eye.z)<reach)
        draw(s.signal,{-11,0,n*120.f+signalShift});
    const float bridgeCenter=float((trainEnvironmentPhase(clock)-108)*TRAIN_SPEED);
    for(int i=-6;i<=6;i++)if(std::fabs(bridgeCenter+i*24-eye.z)<reach)
        draw(s.bridge,{0,0,bridgeCenter+i*24});
    // The adjacent passenger consist is scenery on a separate track, outside
    // all walkable train bounds. It never carries gameplay actors or pickups.
    const float passingZ=float(std::fmod(clock*43+230,1150.0))-575.f;
    for(int n=0;n<8;n++)if(std::fabs(passingZ+n*20-eye.z)<reach)
        draw(s.passing,{28,0,passingZ+n*20});
    if(trainOn()&&train.routeArmed&&train.clock>580) {
        const float endZ=-128+float((train.clock-600)*TRAIN_SPEED);
        if(std::fabs(endZ-eye.z)<reach+30)draw(s.buffer,{0,0,endZ});
        if(train.outcome==TRAIN_CRASHED) {
            const float age=std::min(trainRt.resultAge,2.f);
            for(int n=0;n<18;n++) {
                const float angle=n*2.39996f,speed=2.4f+(n%5)*1.3f;
                Vec3 at(std::cos(angle)*speed*age,3.2f+(5+n%4)*age-3.4f*age*age,-128+std::sin(angle)*speed*age);
                at.y=std::max(.5f,at.y);
                sceneShader.set3f("uBaseColor",n%3?Vec3(.27f,.31f,.29f):Vec3(.63f,.39f,.19f));
                sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::rotationY(angle+age*3)*Mat4::rotationZ(age*4+n)*Mat4::scaling({.3f+(n%3)*.23f,.12f,.65f}));cubeMesh.draw();
            }
            sceneShader.set3f("uBaseColor",1,1,1);
        }
    }
    // Live console pressure lamps remain readable at roof/side approach angles.
    if(trainOn()) {
        const Vec3 lamp=train.routeArmed?Vec3(1,.12f,.06f):Vec3(.22f,.62f,.76f);
        sceneShader.set3f("uBaseColor",lamp);sceneShader.set1f("uEmissive",.65f);
        sceneShader.setMat4("uModel",Mat4::translation({0,3.60f,-111.35f})*Mat4::scaling({.26f,.15f,.11f}));cubeMesh.draw();
        for(int i=0;i<4;i++) {
            sceneShader.set3f("uBaseColor",train.latched>=(i+1)*.25f?Vec3(.13f,.74f,1):Vec3(.08f,.12f,.14f));
            sceneShader.setMat4("uModel",Mat4::translation({-.54f+i*.36f,3.44f,-111.31f})*Mat4::scaling({.23f,.07f,.04f}));cubeMesh.draw();
        }
    }
    sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uEmissive",0);sceneShader.set1f("uHeat",0);
}
void Game::trainDrawShadows() {
    if(mapIndex!=trainMapId())return;
    shadowShader.use();trainDrawEnvironmentBoxes(shadowShader,cubeMesh,trainEnvironmentClock(),true);
    auto& s=trainScenery();const auto tunnel=trainTunnelRange(trainEnvironmentClock());
    for(float z:{tunnel.lo,tunnel.hi})if(std::fabs(z)<350) {
        shadowShader.setMat4("uModel",Mat4::translation({0,0,z}));s.portal.draw();
    }
}

void Game::trainDrawHud(const Mat4& vp) {
    if(!trainOn()||state==ST_PAUSE)return;
    const auto* me=pvpm.find(pvpLocalId());if(!me)return;
    const float ui=hud720((float)width,(float)height),cx=width*.5f;
    const Vec4 white(.90f,.93f,.89f,1),dim(.60f,.69f,.70f,1),blue(.22f,.70f,1,1),red(1,.28f,.18f,1),gold(1,.75f,.30f,1),panel(.025f,.045f,.05f,.90f);
    const float left=cx-252*ui,top=92*ui;
    hud.rect(left,top,504*ui,101*ui,panel);
    hud.rect(left,top,3*ui,101*ui,me->team==0?blue:red);
    const int seconds=int(std::ceil(train.remaining()));char line[180];
    std::snprintf(line,sizeof line,"DEAD END  %02d:%02d  /  %03.0f KM/H",seconds/60,seconds%60,trainSpeed()*3.6f);
    hud.centered(fontSmall,cx,top+8*ui,.37f*ui,seconds<60?red:white,train.started?line:"WAITING FOR BLUE AND RED PLAYERS");
    const char* location=train.clock>570?"FINAL SIDING":trainSectionName(trainSectionAt(trainEnvironmentClock()));
    const bool covered=player.pos.z>=trainTunnelRange(trainEnvironmentClock()).lo&&player.pos.z<=trainTunnelRange(trainEnvironmentClock()).hi;
    std::snprintf(line,sizeof line,"%s  /  %s",location,covered?"TUNNEL COVER / AIR STRIKES BLOCKED":"OPEN ROOFS / AIR SUPPORT AVAILABLE");
    hud.centered(fontSmall,cx,top+30*ui,.24f*ui,dim,line);
    const float bx=left+22*ui,bw=260*ui,by=top+59*ui;
    hud.rect(bx,by,bw,8*ui,{.10f,.16f,.19f,1});
    hud.rect(bx,by,bw*train.brake,8*ui,blue);
    hud.rect(bx,by+7*ui,bw*train.latched,2*ui,{.72f,.92f,1,1});
    for(int i=1;i<4;i++)hud.rect(bx+bw*i*.25f-1*ui,by-2*ui,2*ui,12*ui,panel);
    std::snprintf(line,sizeof line,"BRAKES %03.0f%% / LOCKED %03.0f%%",train.brake*100,train.latched*100);
    hud.centered(fontSmall,bx+bw*.5f,top+77*ui,.24f*ui,blue,line);
    const float rx=left+308*ui,rw=176*ui;
    hud.rect(rx,by,rw,8*ui,{.17f,.10f,.09f,1});
    hud.rect(rx,by,rw*(train.routeArmed?1:train.routeProgress),8*ui,red);
    hud.centered(fontSmall,rx+rw*.5f,top+77*ui,.24f*ui,train.routeArmed?red:gold,train.routeArmed?"DEAD-END ROUTE ARMED":"RED: ARM THE ROUTE");
    if(train.finished()) {
        const char* title=train.outcome==TRAIN_BRAKED?"EMERGENCY BRAKES ENGAGED":train.outcome==TRAIN_CRASHED?"DEAD-END COLLISION":train.outcome==TRAIN_DIVERTED?"TRAIN DIVERTED TO SAFETY":trainOutcomeName(train.outcome);
        hud.rect(cx-264*ui,height*.31f,528*ui,88*ui,panel);
        const float titleScale=std::min(.55f*ui,488*ui/std::max(1.f,fontBig.measure(title,1.f)));
        hud.centered(fontBig,cx,height*.31f+10*ui,titleScale,train.winner==0?blue:red,title);
        const char* result=train.outcome==TRAIN_BRAKED||train.outcome==TRAIN_DIVERTED?"BLUE SAVED THE TRAIN":train.outcome==TRAIN_CRASHED?"RED COMPLETED THE SABOTAGE":train.winner==0?"BLUE WINS":train.winner==1?"RED WINS":"MATCH ENDED";
        hud.centered(fontSmall,cx,height*.31f+62*ui,.28f*ui,white,result);
        return;
    }
    if(gunshipActive())return;
    const float distance=length(trainControlPosition()-player.pos);
    if(me->alive&&distance<5) {
        const bool valid=trainCanUseControl(me->id);
        const char* text=train.contested?"CONTROL CONTESTED / CLEAR THE CAB":!valid?"MOVE TO THE CONTROL LEVER":me->team==0?"HOLD F / APPLY EMERGENCY BRAKES":!train.routeArmed?"HOLD F / ARM THE DEAD-END ROUTE":"HOLD F / RELEASE UNLOCKED BRAKE PRESSURE";
        const float y=height*.68f;
        hud.rect(cx-250*ui,y,500*ui,50*ui,panel);
        hud.centered(fontSmall,cx,y+9*ui,.34f*ui,train.contested?gold:me->team==0?blue:red,text);
        hud.centered(fontSmall,cx,y+31*ui,.23f*ui,dim,me->team==0?"EVERY 25% LOCKS / KEEP YOUR TEAMMATE COVERED":"LOCKED BRAKE CHECKPOINTS CANNOT BE RESET");
        if(me->team==1&&train.resetProgress>0)hud.rect(cx-240*ui,y+47*ui,480*ui*train.resetProgress,3*ui,red);
    }
    Vec4 clip=vp*Vec4(trainControlPosition()+Vec3(0,2.8f,0),1);
    if(clip.w>.1f&&clip.z>=-clip.w&&clip.z<=clip.w) {
        const float x=(clip.x/clip.w*.5f+.5f)*width,y=(.5f-clip.y/clip.w*.5f)*height;
        if(x>65*ui&&x<width-65*ui&&y>208*ui&&y<height-190*ui) {
            const Vec4 tint=me->team==0?blue:red;const float r=8*ui;
            hud.line(x-r,y,x,y-r,2*ui,tint);hud.line(x,y-r,x+r,y,2*ui,tint);
            hud.line(x+r,y,x,y+r,2*ui,tint);hud.line(x,y+r,x-r,y,2*ui,tint);
            std::snprintf(line,sizeof line,"%s / %.0f M",me->team==0?"STOP THE TRAIN":train.routeArmed?"DEFEND THE CAB":"ARM THE ROUTE",distance);
            hud.centered(fontSmall,x,y+14*ui,.26f*ui,tint,line);
        }
    }
    if(train.clock<14&&me->alive) {
        hud.centered(fontSmall,cx,height*.78f,.30f*ui,white,me->team==0?"REACH THE LOCOMOTIVE / HOLD F TO STOP THE TRAIN":"ARM THE ROUTE AT THE LOCOMOTIVE / DEFEND UNTIL 00:00");
        hud.centered(fontSmall,cx,height*.78f+21*ui,.24f*ui,dim,"CABINS / OUTSIDE CATWALKS / ROOFTOPS  -  THREE WAYS FORWARD");
    }
}

// Opt-in private-desktop fixture. Uses actual level/rendering and objective
// state but is never entered by a normal match or multiplayer session.
void trainNativeProbe(Game& g,float) {
    const char* requested=std::getenv("MW4_TRAIN_PROBE");
    if(!requested||!*requested||!g.demo||g.shotPath.empty()||g.mapIndex!=trainMapId()||g.frameNo<2)return;
    static Game* owner=nullptr;static std::string mode;static bool initialized=false,logged=false;
    if(owner&&owner!=&g)return;
    if(!initialized) {
        mode=requested;
        if(mode!="overview"&&mode!="rear"&&mode!="interior"&&mode!="roof"&&mode!="controls"&&mode!="station"&&mode!="tunnel"&&mode!="passing"&&mode!="braking"&&mode!="crash"&&mode!="walk"&&mode!="stopped")return;
        owner=&g;initialized=true;g.demoStatic=true;g.clearGameplayInput();g.hostilesEnabled=false;g.pvpBotCount=0;
        if(!g.trainOn()&&!g.pvpStart(PVP_TRAIN)){logLine("[train-probe] FAILED to start Train");return;}
        std::vector<int> remove;for(const auto& p:g.pvpm.pl)if(p.id!=g.pvpLocalId())remove.push_back(p.id);
        for(int id:remove)g.pvpm.removePlayer(id);
        g.enemies.clear();g.player.health=100;g.player.armor=100;g.state=ST_PLAY;g.deployFade=0;
        // Generic --demo setup spawns three ground-level targets. On the
        // elevated train they can hit the safety floor before this fixture
        // starts; discard their feedback so captures show only this scenario.
        const int debugMask=g.hfx.dbg;g.hfx=HudFx();g.hfx.dbg=debugMask;g.hitmarker=0;g.dmgInds.clear();g.bannerTimer=0;g.waveClear=false;
        g.player.damageFlash=0;
        if(auto* me=g.pvpm.find(g.pvpLocalId())){me->team=0;me->health=100;me->armor=100;me->protectUntil=0;me->alive=true;}
        g.train.reset(g.pvpm.epoch);g.train.started=true;g.train.routeArmed=true;g.train.routeProgress=1;
        if(mode=="walk") {
            g.player.pos={0,TrainLayout::deckY,117};g.player.vel={};g.player.onGround=true;
            g.player.yaw=0;g.player.pitch=0;g.freecam=false;g.pvpm.setPos(g.pvpLocalId(),g.player.pos);
        }
        logLine("[train-probe] initialized mode=%s map=%d native train geometry",mode.c_str(),g.mapIndex);
    }
    if(mode=="walk") {
        // Feed the normal game action state. Win32 input injection and desktop
        // focus are never used; updatePlayer performs the movement/collision.
        g.keys[g_set.key[ACT_FORWARD]]=true;
        g.mouseDX=g.mouseDY=0;g.player.yaw=0;g.player.pitch=0;
        if(!logged&&g.frameNo>=g.shotFrame-1) {
            logged=true;
            const float moved=117-g.player.pos.z;
            const bool valid=g.player.health>0&&g.player.onGround&&moved>5&&moved<22&&
                std::fabs(g.player.pos.x)<.5f&&std::fabs(g.player.pos.y-TrainLayout::deckY)<.15f;
            logLine("[train-probe] mode=walk capture=%d frame=%d forward=%.3f feet=%.3f/%.3f/%.3f grounded=%d health=%.1f",valid?1:0,g.frameNo,moved,g.player.pos.x,g.player.pos.y,g.player.pos.z,g.player.onGround?1:0,g.player.health);
        }
        return;
    }
    Vec3 feet(0,2.2f,117),eye(57,46,154),target(0,2,-24);bool floating=true;
    double time=4;
    if(mode=="rear"){feet={0,2.2f,117};eye=feet+Vec3(0,1.7f,0);target={0,3.8f,90};floating=false;}
    else if(mode=="interior"){feet={1.7f,2.2f,89};eye=feet+Vec3(0,1.7f,0);target={-.8f,3.6f,73};floating=false;}
    else if(mode=="roof"){feet={1.8f,6.2f,83};eye=feet+Vec3(0,1.7f,0);target={0,6.5f,-90};floating=false;}
    else if(mode=="controls"||mode=="braking"||mode=="stopped"){feet=trainControlPosition()+Vec3(0,0,1.3f);eye=feet+Vec3(0,1.7f,0);target={0,3.35f,-111.4f};floating=false;time=157;}
    else if(mode=="station"){feet={0,6.2f,65};eye={15,15,100};target={0,3,-30};time=27;}
    else if(mode=="tunnel"){feet={0,6.2f,70};eye=feet+Vec3(0,1.7f,0);target={0,6.6f,-90};floating=false;time=70;}
    else if(mode=="passing"){eye={-24,17,76};target={13,3,-25};time=9;}
    else if(mode=="crash"){feet={0,6.2f,-95};eye={-21,19,-154};target={0,4,-110};time=600;}
    g.train.clock=time;g.trainRt.visualClock=time;g.trainRt.ready=true;
    if(mode=="braking"){g.train.brake=.68f;g.train.latched=.5f;g.train.operatorId=g.pvpLocalId();}
    if(mode=="crash"){g.train.finish(1,TRAIN_CRASHED);g.trainRt.resultAge=.5f;}
    if(mode=="stopped"){g.train.brake=g.train.latched=1;g.train.finish(0,TRAIN_BRAKED);g.trainRt.resultAge=.5f;}
    g.player.pos=feet;g.player.vel={};g.player.onGround=true;g.state=ST_PLAY;
    g.freecam=floating;g.freecamPos=eye;const Vec3 view=normalize(target-eye);
    g.player.yaw=g.freecamYaw=std::atan2(-view.x,-view.z);g.player.pitch=g.freecamPitch=std::asin(clampf(view.y,-1.f,1.f));
    g.pvpm.setPos(g.pvpLocalId(),feet);
    if(!logged&&g.frameNo>=g.shotFrame-1) {
        logged=true;std::array<AABB,5> boxes;const int solidCount=trainEnvironmentSolids(g.trainEnvironmentClock(),boxes);
        const bool valid=g.trainOn()&&solidCount==5&&(!g.train.finished()||g.train.winner==(mode=="stopped"?0:1));
        logLine("[train-probe] mode=%s capture=%d frame=%d clock=%.2f speed=%.2f brake=%.2f latched=%.2f tunnel=%.1f..%.1f",mode.c_str(),valid?1:0,g.frameNo,g.train.clock,g.trainSpeed(),g.train.brake,g.train.latched,boxes[0].mn.z,boxes[0].mx.z);
    }
}
