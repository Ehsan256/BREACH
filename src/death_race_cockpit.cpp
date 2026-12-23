#include "death_race_cockpit.h"
#include "death_race_circuit.h"
#include "render.h"
#include <algorithm>
#include <cmath>
#include <cstring>

DeathRaceInstruments deathRaceInstruments(const DeathRaceCar& car,const DeathRaceConfig& config){
    DeathRaceInstruments d;d.powered=car.driverAlive&&car.health>0&&car.respawn<=0;
    d.speed=std::fabs(car.speed)*3.6f;d.nitro=clampf(car.nitro/config.nitroCapacity,0,1);d.armor=clampf(car.health/config.health,0,1);
    d.gear=!d.powered||std::fabs(car.speed)<.5f?0:car.speed<0?-1:std::min(5,1+int(car.speed/8));
    const float gearSpeed=std::max(0.f,std::fabs(car.speed)-std::max(0,d.gear-1)*8.f);
    d.rpm=d.powered?clampf(850+gearSpeed*500+car.acceleratorPedal*900+(car.boosting?1000:0),850,7500):0;
    d.boost=d.powered&&car.boosting;d.braking=d.powered&&car.brakePedal>.2f;d.critical=d.armor<.3f;
    return d;
}
Mat4 deathRaceSteering(float steer){
    return Mat4::translation({-.45f,1.42f,-.73f})*Mat4::rotationX(-.24f)*Mat4::rotationZ(-clampf(steer,-1,1)*1.65f);
}
Mat4 deathRacePedal(int pedal,float amount){
    return Mat4::translation(pedal?Vec3(-.65f,.70f,-.81f):Vec3(-.27f,.68f,-.84f))*Mat4::rotationX(-.10f-clampf(amount,0,1)*.65f);
}
Vec3 deathRaceEyeLocal(int role){
    return role==DR_DRIVER?Vec3(-.45f,DEATH_RACE_DRIVER_EYE_Y,-.35f)
                          :Vec3(0,DEATH_RACE_GUNNER_EYE_Y,1.45f);
}
float deathRaceEyeOffset(int role){
    // Seat cushion heights from deathRaceSeat(); body root is 0.55 below.
    const float seatY=role==DR_DRIVER?1.10f:1.85f;
    return deathRaceEyeLocal(role).y-(seatY-.55f);
}
Vec3 deathRaceEye(const DeathRaceCar& car,int role){
    return deathRaceTransform(car).transformPoint(deathRaceEyeLocal(role));
}
DeathRaceViewState& deathRaceViewState(){static DeathRaceViewState view;return view;}
void deathRaceViewReset(){deathRaceViewState()=DeathRaceViewState();}
void deathRaceViewUpdate(bool togglePressed,bool lookBackHeld,float dt){
    auto& view=deathRaceViewState();
    if(togglePressed)view.chase=!view.chase;
    view.lookBack=lookBackHeld;
    const float target=view.chase?1.f:0.f;
    if(dt>0)view.blend+=(target-view.blend)*(1-std::exp(-dt*6.f));
    if(std::fabs(view.blend-target)<.01f)view.blend=target;
}
bool deathRaceViewInCabin(){return deathRaceViewState().blend<.85f;}
DeathRaceCamera deathRaceViewCamera(const DeathRaceCar& car,int role,float yaw,float pitch,
                                    const Vec3& fpPos,const Vec3& fpForward,
                                    const DeathRaceCameraObstacle& obstacle){
    auto& view=deathRaceViewState();
    if(view.blend<=0&&!view.lookBack)return {fpPos,fpForward};
    const float viewYaw=yaw+(view.lookBack?PI:0);
    const float viewPitch=view.lookBack?-pitch*.5f:pitch;
    const float cp=std::cos(viewPitch);
    const Vec3 forward=normalize(Vec3(-std::sin(viewYaw)*cp,std::sin(viewPitch),-std::cos(viewYaw)*cp));
    if(view.blend<=0)return {fpPos,forward}; // FP look-back: same eye, flipped view
    // Chase: behind the seat eye along the view yaw (not the car yaw, so the
    // gunner's aim stays centred), raised enough to see the whole car and
    // the road ahead of it. Yaw-only offset keeps pitch from burying the
    // camera in the road or lifting it into a top-down shot.
    const Vec3 eye=deathRaceEye(car,role);
    const Vec3 back(std::sin(viewYaw),0,std::cos(viewYaw));
    // Desired chase offset, then pull it in front of any wall behind the car
    // (chase and look-back alike: viewYaw already flipped). Fast in so the
    // camera never sits inside geometry, slow out so it does not pop.
    // Low enough to pass under the gate beams; lower still inside the covered
    // side roads, whose roofs are drawn but not solid.
    const bool covered=car.rush.route==circuit::timber||car.rush.route==circuit::tunnel;
    const Vec3 offset=covered?back*5.5f+Vec3(0,.9f,0):back*7.2f+Vec3(0,1.8f,0);
    const float full=length(offset);
    float allowed=full;
    if(obstacle){
        float hit=0;
        if(obstacle(eye,offset*(1.f/full),full,hit))
            allowed=clampf(hit-.3f,1.2f,full);
    }
    view.chaseDist+= (allowed-view.chaseDist)*(allowed<view.chaseDist?.55f:.07f);
    if(std::fabs(view.chaseDist-allowed)<.01f)view.chaseDist=allowed;
    const Vec3 chasePos=eye+offset*(view.chaseDist/full);
    const float u=smoothstepf(0,1,view.blend);
    const Vec3 pos=lerp(fpPos,chasePos,u);
    // Aim well past the car so it sits low in frame and the crosshair stays
    // close to the seated shot line (shots still originate at the FP eye).
    const Vec3 look=eye+forward*30.f;
    return {pos,normalize(lerp(fpForward,normalize(look-pos),u))};
}
namespace {
const Vec3 black(.025f,.032f,.04f),metal(.42f,.47f,.51f),ink(.65f,.84f,.88f),shellCol(.11f,.14f,.16f);
struct CockpitMeshes{Mesh shell,trim,face,marks,wheel,wheelMetal,pedal[2],needle,digit[10],neutral,reverse,led;bool ready=false;};
void tube(MeshBuilder& b,Vec3 a,Vec3 z,float r,Vec3 color){b.addCapsule(a,z,r,8,color);}
void ring(MeshBuilder& b,float radius,float width,float z,Vec3 color){
    for(int i=0;i<48;++i){float a=2*PI*i/48,beta=2*PI*(i+1)/48;tube(b,{radius*std::cos(a),radius*std::sin(a),z},{radius*std::cos(beta),radius*std::sin(beta),z},width,color);}
}
// Small geometric labels stay sharp on the physical instrument panel.
void label(MeshBuilder& b,const char* str,Vec3 at,float size,Vec3 color){
    const char* letters="KMHRPNBOSTA";
    const unsigned glyphs[]={0b101101110101101,0b101111101101101,0b101101111101101,0b110101110101101,0b110101110100100,0b101111111111101,0b110101110101110,0b111101101101111,0b111100111001111,0b111010010010010,0b010101111101101};
    for(int n=0;str[n];++n){const char* c=std::strchr(letters,str[n]);if(!c)continue;const unsigned bits=glyphs[c-letters];
        for(int y=0;y<5;++y)for(int x=0;x<3;++x)if(bits&(1u<<(14-y*3-x)))b.addBox(at+Vec3((n*4+x)*size,-y*size,0),{size*.75f,size*.75f,.001f},color);
    }
}
CockpitMeshes& cockpit(){static CockpitMeshes m;if(m.ready)return m;
    MeshBuilder shell,trim,face,marks,wheel,wm,needle,led;
    shell.addRoundedBox({0,1.28f,-1.04f},{1.83f,.32f,.23f},.06f,shellCol);
    shell.addRoundedBox({-.43f,1.49f,-1.01f},{.98f,.29f,.20f},.05f,{.14f,.17f,.19f});
    trim.addRoundedBox({-.43f,1.42f,-.879f},{.98f,.22f,.018f},.025f,metal);
    face.addRoundedBox({-.43f,1.42f,-.864f},{.95f,.20f,.018f},.02f,black);
    // Two clear analog dials sit above the wheel; raised hood keeps glare down.
    for(float x:{-.68f,-.29f}){
        trim.addCylinderMat(Mat4::translation({x,1.50f,-.858f})*Mat4::rotationX(PI*.5f),.145f,.025f,40,metal);
        face.addCylinderMat(Mat4::translation({x,1.50f,-.838f})*Mat4::rotationX(PI*.5f),.132f,.008f,40,black);
        for(int tick=0;tick<=24;++tick){const float angle=deg2rad(135-tick*270.f/24),r=.113f;
            marks.addBoxMat(Mat4::translation({x-std::sin(angle)*r,1.50f+std::cos(angle)*r,-.821f})*Mat4::rotationZ(angle),{tick%4?.003f:.005f,tick%4?.012f:.024f,.002f},tick>20?Vec3(1,.18f,.08f):ink);}
    }
    label(marks,"KMH",{-.71f,1.456f,-.820f},.004f,ink);label(marks,"RPM",{-.32f,1.456f,-.820f},.004f,ink);
    // Center console, vents, toggle guards and fasteners are real geometry.
    for(int i=0;i<6;++i)trim.addBox({.16f+i*.034f,1.40f,-.906f},{.012f,.13f,.02f},metal*.5f);
    for(int i=0;i<3;++i){trim.addCylinderMat(Mat4::translation({.43f+i*.13f,1.37f,-.89f})*Mat4::rotationX(PI*.5f),.035f,.025f,16,metal);shell.addBox({.43f+i*.13f,1.38f,-.86f},{.012f,.043f,.016f},black);}
    face.addRoundedBox({.53f,1.52f,-.91f},{.49f,.14f,.025f},.018f,black);
    label(marks,"BOOST",{.32f,1.56f,-.891f},.005f,ink);label(marks,"ARMOR",{.55f,1.56f,-.891f},.005f,ink);
    for(float x:{-.89f,.02f,.80f})trim.addCylinderMat(Mat4::translation({x,1.30f,-.895f})*Mat4::rotationX(PI*.5f),.012f,.012f,12,metal);
    // Thick stitched rim, thumb rests, three sculpted spokes and a center cap.
    ring(wheel,.245f,.027f,0,{.055f,.065f,.072f});ring(wm,.248f,.003f,.024f,{.28f,.34f,.37f});
    for(int side:{-1,1})wheel.addRoundedBox({side*.207f,.055f,.012f},{.065f,.13f,.065f},.025f,black);
    for(float angle:{-.18f,PI+.18f,PI*1.5f}){Vec3 edge(std::cos(angle)*.22f,std::sin(angle)*.22f,0);tube(wm,{0,0,-.008f},edge,.018f,metal);}
    wheel.addRoundedBox({0,0,.018f},{.17f,.12f,.055f},.035f,black);wm.addRoundedBox({0,0,.051f},{.053f,.034f,.008f},.008f,metal);
    wm.addBox({0,.244f,.029f},{.018f,.028f,.009f},{.85f,.53f,.12f});
    for(int i=0;i<32;++i){float a=i*2*PI/32;wm.addBoxMat(Mat4::translation({std::cos(a)*.241f,std::sin(a)*.241f,.027f})*Mat4::rotationZ(a),{.012f,.002f,.002f},{.34f,.38f,.40f});}
    tube(trim,{-.45f,1.32f,-1.0f},{-.45f,1.42f,-.74f},.045f,metal*.45f);
    for(int p=0;p<2;++p){MeshBuilder b;const float width=p?.19f:.105f,height=p?.16f:.26f;
        tube(b,{0,0,-.01f},{0,.13f,0},.022f,metal);b.addRoundedBox({0,.15f,.012f},{width,height,.035f},.018f,metal);
        for(int i=0;i<5;++i)b.addBox({0,.15f-height*.38f+i*height*.19f,.034f},{width*.82f,.014f,.008f},black);
        m.pedal[p]=b.build();}
    needle.addBox({0,.043f,0},{.008f,.093f,.004f},{1,.30f,.10f});needle.addSphere({0,0,.002f},{.015f,.015f,.006f},metal,12,5);
    const unsigned digits[]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    for(int n=0;n<10;++n){MeshBuilder b;for(int seg=0;seg<7;++seg)if(digits[n]&(1u<<seg)){
        const Vec3 centers[]={{0,.032f,0},{.018f,.016f,0},{.018f,-.016f,0},{0,-.032f,0},{-.018f,-.016f,0},{-.018f,.016f,0},{0,0,0}};
        b.addBox(centers[seg],seg==0||seg==3||seg==6?Vec3(.028f,.004f,.002f):Vec3(.004f,.026f,.002f),ink);}
        m.digit[n]=b.build();}
    MeshBuilder neutral,reverse;label(neutral,"N",{-.01f,.026f,0},.012f,ink);label(reverse,"R",{-.01f,.026f,0},.012f,ink);m.neutral=neutral.build();m.reverse=reverse.build();
    led.addRoundedBox({0,0,0},{.016f,.022f,.004f},.003f,{1,1,1});
    m.shell=shell.build();m.trim=trim.build();m.face=face.build();m.marks=marks.build();m.wheel=wheel.build();m.wheelMetal=wm.build();m.needle=needle.build();m.led=led.build();m.ready=true;return m;
}
}
void drawDeathRaceCockpit(Shader& shader,const DeathRaceCar& car,const DeathRaceConfig& config,bool shadow,const Vec3& eye){
    if(length2(car.pos-eye)>45*45)return;
    auto& m=cockpit();const Mat4 root=deathRaceTransform(car);const auto d=deathRaceInstruments(car,config);
    auto draw=[&](const Mesh& mesh,const Mat4& local,float rough=.7f,float spec=.12f,float glow=0,Vec3 color=Vec3(1)){
        shader.setMat4("uModel",root*local);if(!shadow){shader.set1f("uRoughness",rough);shader.set1f("uSpecular",spec);shader.set1f("uEmissive",glow);shader.set3f("uBaseColor",color);}mesh.draw();};
    const Mat4 identity=Mat4::identity();draw(m.shell,identity);draw(m.trim,identity,.36f,.35f);
    draw(m.wheel,deathRaceSteering(car.steer),.83f,.08f);draw(m.wheelMetal,deathRaceSteering(car.steer),.3f,.5f);
    for(int i=0;i<2;++i)draw(m.pedal[i],deathRacePedal(i,i?car.brakePedal:car.acceleratorPedal),.44f,.22f);
    if(!shadow){draw(m.face,identity,.8f,.04f);draw(m.marks,identity,.7f,.1f,d.powered?.55f:0);
        for(int i=0;i<2;++i){float fraction=i?d.rpm/8000:clampf(d.speed/180,0,1);draw(m.needle,Mat4::translation({i?-.29f:-.68f,1.50f,-.811f})*Mat4::rotationZ(deg2rad(135-fraction*270)),.5f,.1f,d.powered?.6f:0);}
        const int speed=std::min(199,int(d.speed+.5f));for(int i=0;i<3;++i){int value=i==0?speed/100:i==1?(speed/10)%10:speed%10;draw(m.digit[value],Mat4::translation({-.76f+i*.055f,1.335f,-.84f}),.6f,.1f,d.powered?.8f:0);}
        draw(d.gear<0?m.reverse:d.gear==0?m.neutral:m.digit[d.gear],Mat4::translation({-.26f,1.335f,-.84f}),.6f,.1f,d.powered?.8f:0);
        for(int row=0;row<2;++row)for(int i=0;i<8;++i){bool lit=d.powered&&(row?d.armor:d.nitro)>(i+.5f)/8;Vec3 color=row?(d.critical?Vec3(1,.12f,.04f):Vec3(.25f,1,.45f)):Vec3(.1f,.65f,1);
            draw(m.led,Mat4::translation({(row?.57f:.33f)+i*.024f,1.515f,-.89f}),.6f,.1f,lit?.9f:0,lit?color:Vec3(.05f));}
        draw(m.led,Mat4::translation({-.11f,1.36f,-.84f}),.6f,.1f,d.braking?1.5f:0,d.braking?Vec3(1,.15f,.03f):Vec3(.05f));
        draw(m.led,Mat4::translation({-.07f,1.36f,-.84f}),.6f,.1f,d.boost?1.5f:0,d.boost?Vec3(.1f,.65f,1):Vec3(.05f));
        shader.set3f("uBaseColor",1,1,1);shader.set1f("uEmissive",0);
    }
}
