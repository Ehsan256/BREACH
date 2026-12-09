#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
Vec3 pickupColor(int kind){return kind==DR_NITRO?Vec3(.12f,.65f,1):kind==DR_REPAIR?Vec3(.18f,1,.48f):Vec3(1,.73f,.16f);}
Mesh& pickupModel(int kind){static Mesh meshes[3];static bool ready=false;if(!ready){
    for(int k=0;k<3;++k){MeshBuilder b;const Vec3 color=pickupColor(k);
        // Three unmistakable silhouettes: boost bottles, repair cross, shield.
        if(k==DR_NITRO)for(int side:{-1,1}){b.addCylinder({side*.19f,0,0},.15f,.65f,16,color);b.addRoundedBox({side*.19f,.38f,0},{.16f,.12f,.16f},.025f,{.7f,.85f,.9f});}
        else if(k==DR_REPAIR){b.addRoundedBox({0,0,0},{.22f,.86f,.22f},.04f,color);b.addRoundedBox({0,0,0},{.78f,.24f,.22f},.04f,color);}
        else{b.addRoundedBox({0,.12f,0},{.68f,.55f,.16f},.06f,color);for(int side:{-1,1})b.addCapsule({side*.31f,-.12f,0},{0,-.48f,0},.09f,8,color);}
        for(int i=0;i<16;++i){const float a=i*PI/8,aa=(i+1)*PI/8;b.addCapsule({std::cos(a)*.62f,-.52f,std::sin(a)*.62f},{std::cos(aa)*.62f,-.52f,std::sin(aa)*.62f},.025f,6,color);}
        meshes[k]=b.build();}ready=true;}return meshes[kind];}
struct RaceModel { Mesh body,trim,rubber,lights,tail,wheel,rim,seat,steering,panels[4],scars[4];bool ready=false; };
void tube(MeshBuilder& b,Vec3 a,Vec3 end,float r,Vec3 color){b.addCapsule(a,end,r,10,color);}
RaceModel& model(int team){
    static RaceModel models[2];auto& m=models[team];if(m.ready)return m;
    MeshBuilder paint,steel,dark,light,tail,wheel,rim,seat,steering,panels[4],scars[4];
    const bool blue=team==0;const Vec3 color=blue?Vec3(.065f,.19f,.34f):Vec3(.40f,.045f,.025f);
    const Vec3 metal(.25f,.28f,.30f),black(.055f,.065f,.07f),silver(.57f,.61f,.63f),cloth(.12f,.14f,.14f);
    // Both models are authored from their separate Ravager/Warden concepts.
    // Shared physics dimensions keep handling fair; the panels, cabin, nose,
    // lights, roll structure and rear deck are different actual geometry.
    steel.addRoundedBox({0,.52f,0},{2.10f,.30f,4.8f},.08f,metal);
    for(int side:{-1,1}){
        tube(steel,{side*.78f,.55f,-2.2f},{side*.78f,.55f,2.2f},.10f,metal);
        for(float z:{-1.65f,1.65f}){
            tube(steel,{side*.67f,.64f,z},{side*1.15f,.62f,z},.09f,silver);
            tube(steel,{side*.72f,1.04f,z+.25f},{side*1.10f,.57f,z-.15f},.055f,silver);
            for(int ring=0;ring<7;ring++)steel.addCylinder({side*.85f,.62f+ring*.055f,z+.1f},.09f,.022f,12,color);
        }
        panels[side<0?DR_LEFT:DR_RIGHT].addRoundedBox({side*1.0f,1.01f,.1f},{.20f,.60f,1.8f},.06f,color);
        steel.addRoundedBox({side*1.08f,.52f,.10f},{.34f,.13f,1.45f},.035f,metal);
        for(int i=0;i<9;i++)dark.addBox({side*1.09f,.60f,-.52f+i*.15f},{.32f,.02f,.045f},black);
        for(int i=0;i<7;i++)steel.addSphere({side*1.12f,1.21f,-.6f+i*.22f},{.025f,.025f,.025f},silver,8,4);
        // Mirrors and fully open side windows keep the driver readable.
        tube(steel,{side*.92f,1.73f,-.67f},{side*1.28f,1.68f,-.83f},.035f,metal);
        dark.addRoundedBox({side*1.28f,1.70f,-.83f},{.15f,.27f,.22f},.04f,black);
        steel.addBox({side*1.29f,1.70f,-.70f},{.12f,.20f,.025f},silver);
    }
    if(blue){
        panels[DR_FRONT].addRoundedBox({0,1.15f,-1.64f},{1.94f,.47f,1.37f},.09f,color);
        panels[DR_FRONT].addBox({0,.98f,-2.36f},{1.96f,.70f,.14f},color*.85f);
        for(int n=0;n<9;n++)dark.addRoundedBox({-.54f+n*.135f,1.02f,-2.45f},{.065f,.40f,.055f},.02f,black);
        for(int side:{-1,1}){
            light.addCylinderMat(Mat4::translation({side*.76f,1.12f,-2.48f})*Mat4::rotationX(PI*.5f),.16f,.05f,24,{1,.88f,.62f});
            for(int n=-1;n<2;n++)tube(steel,{side*.76f-.16f,1.12f+n*.08f,-2.54f},{side*.76f+.16f,1.12f+n*.08f,-2.54f},.013f,black);
            tube(steel,{side*.93f,1.35f,-.96f},{side*.93f,2.27f,-.81f},.065f,metal);
            tube(steel,{side*.93f,1.28f,.75f},{side*.93f,2.27f,.72f},.07f,metal);
            panels[DR_REAR].addRoundedBox({side*.99f,1.1f,1.53f},{.12f,.44f,1.35f},.04f,color);
            for(float z:{-1.65f,1.65f})paint.addRoundedBox({side*1.04f,1.20f,z},{.45f,.14f,1.35f},.06f,color);
        }
        paint.addRoundedBox({0,2.29f,-.02f},{2.05f,.13f,1.7f},.05f,color);
        tube(steel,{0,1.45f,-.97f},{0,2.24f,-.83f},.034f,metal); // split windshield rail, no opaque glass
        steel.addRoundedBox({0,.65f,-2.62f},{2.35f,.25f,.30f},.055f,metal);
        tube(steel,{-.95f,.7f,-2.73f},{-.95f,1.48f,-2.73f},.065f,black);
        tube(steel,{.95f,.7f,-2.73f},{.95f,1.48f,-2.73f},.065f,black);
        tube(steel,{-.95f,1.48f,-2.73f},{.95f,1.48f,-2.73f},.065f,black);
    }else{
        // Low wedge nose, sloping exoskeleton and separate angular mudguards.
        panels[DR_FRONT].addBoxMat(Mat4::translation({0,1.09f,-1.70f})*Mat4::rotationX(-.16f),{1.78f,.27f,1.45f},color);
        steel.addBoxMat(Mat4::translation({0,.67f,-2.55f})*Mat4::rotationX(-.28f),{2.22f,.36f,.20f},metal);
        for(int side:{-1,1}){
            panels[DR_FRONT].addBoxMat(Mat4::translation({side*.79f,1.05f,-2.22f})*Mat4::rotationZ(side*.16f),{.43f,.22f,.18f},color*.7f);
            light.addBoxMat(Mat4::translation({side*.79f,1.07f,-2.33f})*Mat4::rotationZ(side*.16f),{.32f,.085f,.025f},{.72f,.9f,1});
            tube(steel,{side*.90f,1.20f,-1.07f},{side*.89f,2.23f,-.33f},.065f,black);
            tube(steel,{side*.89f,2.23f,-.33f},{side*.91f,2.23f,.61f},.065f,black);
            tube(steel,{side*.91f,2.23f,.61f},{side*.91f,.89f,1.80f},.065f,black);
            tube(steel,{side*.91f,1.36f,.64f},{side*.91f,2.23f,.61f},.038f,metal);
            for(float z:{-1.65f,1.65f})paint.addBoxMat(Mat4::translation({side*1.06f,1.19f,z})*Mat4::rotationZ(side*.10f),{.48f,.12f,1.30f},color);
        }
        tube(steel,{-.89f,2.23f,-.33f},{.89f,2.23f,-.33f},.065f,black);
        paint.addBox({0,2.27f,.22f},{1.65f,.06f,1.04f},color);
        for(int n=0;n<6;n++)dark.addBox({-.48f+n*.19f,1.29f,-1.46f},{.07f,.025f,.48f},black);
        for(int side:{-1,1})tube(steel,{side*.45f,.64f,1.1f},{side*.70f,.70f,2.55f},.11f,metal);
    }
    // Cabin, pedals, instrument cluster and a proper steering wheel.
    dark.addRoundedBox({-.45f,1.07f,-.35f},{.57f,.17f,.57f},.07f,cloth);
    dark.addRoundedBox({-.45f,1.36f,-.02f},{.56f,.56f,.15f},.07f,cloth);
    dark.addRoundedBox({-.45f,1.64f,-.01f},{.36f,.18f,.15f},.06f,cloth);
    // A clear rear pane above a low headrest. The exposed rear swivel seat
    // remains beyond the glass; neither trim nor bracing crosses the aperture.
    for(int side:{-1,1})tube(steel,{side*.88f,1.40f,.75f},{side*.88f,2.22f,.75f},.04f,metal);
    for(float y:{1.40f,2.22f})tube(steel,{-.88f,y,.75f},{.88f,y,.75f},.04f,metal);
    dark.addRoundedBox({0,1.35f,-.96f},{1.82f,.27f,.20f},.045f,black);
    for(int i=0;i<3;i++)light.addBox({-.63f+i*.18f,1.45f,-.845f},{.11f,.065f,.014f},{.24f,.72f,.57f});
    for(int n=0;n<24;n++){float a=n*2*PI/24,b=(n+1)*2*PI/24;tube(steering,{.25f*std::cos(a),.22f*std::sin(a),0},{.25f*std::cos(b),.22f*std::sin(b),0},.028f,black);}
    tube(steering,{-.24f,0,0},{.24f,0,0},.025f,metal);
    // Open rear pedestal. The whole chair rotates with the gunner's aim.
    panels[DR_REAR].addRoundedBox({0,.96f,1.43f},{1.87f,.17f,1.88f},.06f,color*.8f);
    steel.addCylinder({0,1.02f,1.45f},.16f,.73f,20,metal);
    steel.addCylinder({0,1.68f,1.45f},.40f,.12f,24,metal);
    seat.addRoundedBox({0,-.03f,0},{.60f,.18f,.60f},.075f,cloth);
    seat.addRoundedBox({0,.35f,.34f},{.60f,.70f,.14f},.065f,cloth);
    for(int side:{-1,1}){
        tube(seat,{side*.3f,-.04f,0},{side*.3f,-.55f,-.40f},.04f,metal);
        seat.addRoundedBox({side*.22f,-.55f,-.48f},{.22f,.07f,.30f},.025f,black);
        tube(steel,{side*.97f,.99f,.90f},{side*.97f,1.48f,.90f},.035f,metal);
        tube(steel,{side*.97f,1.48f,.90f},{side*.97f,1.48f,2.22f},.035f,metal);
        tail.addBox({side*.75f,.89f,2.47f},{.27f,.12f,.04f},{.85f,.025f,.015f});
    }
    // Tire lathe has a crowned contact patch and individual staggered lugs.
    wheel.addLathe({{.28f,-.24f},{.51f,-.25f},{.62f,-.15f},{.64f,0},{.62f,.15f},{.51f,.25f},{.28f,.24f}},36,black);
    for(int n=0;n<32;n++)for(int side:{-1,1}){
        float a=n*2*PI/32+side*.025f;wheel.addBoxMat(Mat4::rotationY(a)*Mat4::translation({.635f,side*.12f,0})*Mat4::rotationX(side*.30f),{.055f,.19f,.105f},{.08f,.09f,.10f});
    }
    rim.addCylinder({0,-.255f,0},.29f,.51f,24,metal);
    for(int side:{-1,1})for(int n=0;n<6;n++){float a=n*PI/3;rim.addSphere({.19f*std::cos(a),side*.27f,.19f*std::sin(a)},{.025f,.018f,.025f},silver,8,4);}
    for(int part=0;part<4;++part){for(int i=0;i<8;++i){const float u=(i-3.5f)*.17f;
        const Vec3 at=part==DR_FRONT?Vec3(u,1.22f,-2.37f):part==DR_REAR?Vec3(u,1.055f,1.8f):Vec3(part==DR_LEFT?-1.106f:1.106f,1.08f,u+.1f);
        const Vec3 size=part<2?Vec3(.12f,.013f,.018f):Vec3(.012f,.025f,.17f);
        scars[part].addBoxMat(Mat4::translation(at)*Mat4::rotationZ(.2f+i*.11f),size,{.47f,.43f,.37f});}
        m.panels[part]=panels[part].build();m.scars[part]=scars[part].build();}
    m.body=paint.build();m.trim=steel.build();m.rubber=dark.build();m.lights=light.build();m.tail=tail.build();m.wheel=wheel.build();m.rim=rim.build();m.seat=seat.build();m.steering=steering.build();m.ready=true;return m;
}
}
void Game::deathRaceDraw(bool shadow){
    if(!deathRaceOn()||!raceRt.ready)return;Shader& shader=shadow?shadowShader:sceneShader;shader.use();
    if(!shadow){shader.set1i("uUseTex",0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);shader.set1i("uOperatorSurface",0);shader.set1i("uFaceMask",0);shader.set1f("uDetail",0);shader.set1f("uHeat",0);shader.set1f("uEmissive",0);shader.set3f("uBaseColor",1,1,1);shader.set1f("uRoughness",.48f);shader.set1f("uSpecular",.45f);}
    for(int t=0;t<2;t++){const auto& car=raceRt.visual[t];if(car.respawn>0)continue;auto& mesh=model(t);
        Mat4 root=deathRaceTransform(car);
        shader.setMat4("uModel",root);
        if(!shadow){shader.set1f("uRoughness",.56f);shader.set1f("uSpecular",.10f);}mesh.body.draw();
        for(int part=0;part<4;++part){const float damage=1-clampf(car.zones[part]/race.config.zoneHealth,0,1);
            const Vec3 pivot=part==DR_FRONT?Vec3(0,.8f,-1):part==DR_REAR?Vec3(0,.8f,1):Vec3(part==DR_LEFT?-1.f:1.f,.7f,0);
            const Mat4 bent=root*Mat4::translation(pivot)*Mat4::rotationX(part<2?damage*(part==DR_FRONT?-.13f:.09f):0)*Mat4::rotationZ(part>=2?damage*(part==DR_LEFT?-.11f:.11f):0)*Mat4::scaling({1-damage*.04f,1-damage*.08f,1-damage*.06f})*Mat4::translation(-pivot);
            shader.setMat4("uModel",bent);if(!shadow)shader.set3f("uBaseColor",Vec3(1-damage*.32f));mesh.panels[part].draw();
            if(!shadow&&damage>.08f){shader.set3f("uBaseColor",Vec3(.5f+damage*.5f));mesh.scars[part].draw();}}
        shader.setMat4("uModel",root);if(!shadow)shader.set3f("uBaseColor",1,1,1);
        if(!shadow){shader.set1f("uRoughness",.43f);shader.set1f("uSpecular",.20f);}mesh.trim.draw();
        if(!shadow){shader.set1f("uRoughness",.96f);shader.set1f("uSpecular",0);}mesh.rubber.draw();
        if(!shadow){shader.set1f("uEmissive",1.1f);mesh.lights.draw();shader.set1f("uEmissive",car.braking?3.f:.25f);shader.set3f("uBaseColor",Vec3(car.braking?1.4f:.55f));mesh.tail.draw();shader.set3f("uBaseColor",1,1,1);shader.set1f("uEmissive",0);}
        for(int i=0;i<4;++i){const bool flat=car.tires[i]<=0;Vec3 wheel=deathRaceWheel(i);wheel.y-=flat?.18f:0;
            wheel.y+=car.grounded?std::sin(car.wheels*1.4f+i)*std::min(.025f,std::fabs(car.speed)*.0012f)+clampf(car.acceleration*.001f,-.025f,.025f)*(i<2?-1.f:1.f):-.07f;
            Mat4 at=root*Mat4::translation(wheel)*Mat4::rotationY(i<2?-car.steer*.40f:0)*Mat4::rotationZ(PI*.5f)*Mat4::rotationY(car.wheels);
            shader.setMat4("uModel",at*Mat4::scaling({flat?.72f:1.f,1,flat?.72f:1.f}));
            if(!shadow){shader.set1f("uRoughness",.98f);shader.set1f("uSpecular",0);}mesh.wheel.draw();
            shader.setMat4("uModel",at);
            if(!shadow){shader.set1f("uRoughness",.48f);shader.set1f("uSpecular",.16f);}mesh.rim.draw();
        }
        float gunnerYaw=car.yaw;if(car.gunner==pvpLocalId())gunnerYaw=player.yaw;else if(const auto* peer=net.findById(car.gunner))gunnerYaw=peer->rYaw;
        if(!shadow){shader.set1f("uRoughness",.93f);shader.set1f("uSpecular",0);}
        shader.setMat4("uModel",root*Mat4::translation({0,1.85f,1.45f})*Mat4::rotationY(gunnerYaw-car.yaw));mesh.seat.draw();
        shader.setMat4("uModel",root*Mat4::translation({-.45f,1.43f,-.85f})*Mat4::rotationZ(-car.steer*.75f));mesh.steering.draw();
    }
    if(!shadow){shader.set1f("uEmissive",.7f);shader.set1f("uRoughness",.35f);shader.set1f("uSpecular",.12f);
        for(int i=0;i<DEATH_RACE_PICKUPS;++i){const auto& item=deathRacePickups()[i];if(race.pickupTimers[i]>0||length2(item.pos-sceneFrame.camPos)>150*150)continue;
            shader.setMat4("uModel",Mat4::translation(item.pos+Vec3(0,1.15f+.12f*std::sin(gameTime*3+i),0))*Mat4::rotationY(gameTime+i));pickupModel(item.kind).draw();}
        shader.set1f("uEmissive",0);shader.set3f("uBaseColor",1,1,1);deathRaceGlass();}
}
void Game::deathRaceHud(){
    if(!deathRaceOn()||state==ST_PAUSE)return;const auto* p=pvpm.find(pvpLocalId());if(!p)return;const auto* car=deathRaceVehicle(p->id,true);if(!car)return;
    const float s=std::min(width/1280.f,height/720.f),w=360*s,x=width*.5f-w*.5f,y=height-154*s;
    const Vec4 ink(.9f,.95f,1,1),gold(1,.77f,.25f,1),dim(.48f,.58f,.68f,1),team=pvpTeamColor(p->team);
    if(!wpnMenuOpen){
        const float left=18*s,top=18*s,mw=154*s,mh=166*s;
        hud.rect(left,top,mw,mh,{.025f,.045f,.06f,.90f});
        auto map=[&](Vec3 point){return Vec2(left+mw*.5f+point.x*.48f*s,top+mh*.5f+point.z*.125f*s);};
        const auto& points=deathRaceTrack();
        for(size_t i=0;i+1<points.size();++i){const auto a=map(points[i].pos),b=map(points[i+1].pos);hud.line(a.x,a.y,b.x,b.y,5*s,{.28f,.35f,.40f,1});}
        for(int t=0;t<2;++t){const auto at=map(raceRt.visual[t].pos);hud.rect(at.x-3*s,at.y-3*s,6*s,6*s,pvpTeamColor(t));}
        for(int i=0;i<DEATH_RACE_PICKUPS;++i)if(race.pickupTimers[i]<=0){const auto& item=deathRacePickups()[i];const auto at=map(item.pos);const Vec3 color=pickupColor(item.kind);hud.rect(at.x-1.5f*s,at.y-1.5f*s,3*s,3*s,{color.x,color.y,color.z,1});}
        const auto start=map(deathRaceGate(0));hud.rect(start.x-5*s,start.y-1*s,10*s,2*s,gold);
        hud.text(fontSmall,left+8*s,top+7*s,.36f*s,ink,"CHRISTMAS CIRCUIT");
        hud.text(fontSmall,left+8*s,top+mh-18*s,.34f*s,pvpTeamColor(0),"BLUE");
        hud.text(fontSmall,left+mw-40*s,top+mh-18*s,.34f*s,pvpTeamColor(1),"RED");
    }
    auto text=[&](float ox,float oy,const std::string& str,float size,Vec4 color){hud.text(fontSmall,x+ox*s,y+oy*s,size*s/24,color,str);};
    const float charge=clampf(car->nitro/race.config.nitroCapacity,0,1);
    const Vec4 nitro=charge<.15f?Vec4(1,.4f,.18f,1):car->boosting?Vec4(.25f,.82f,1,1):Vec4(.2f,.65f,.95f,1);
    hud.rect(x-12*s,y-49*s,w+24*s,33*s,{.025f,.045f,.06f,.9f});
    hud.rect(x,y-27*s,w,6*s,{.10f,.15f,.2f,1});hud.rect(x,y-27*s,w*charge,6*s,nitro);
    if(charge>.99f||car->boosting){const float pulse=.15f+.18f*(.5f+.5f*std::sin(gameTime*(car->boosting?12:4)));hud.rect(x,y-30*s,w*charge,12*s,{nitro.x,nitro.y,nitro.z,pulse});}
    else if(car->speed>4&&charge>.02f){const float streak=std::fmod(gameTime*.35f,charge);hud.rect(x+w*streak,y-27*s,std::min(14*s,w*(charge-streak)),6*s,{.7f,.92f,1,.7f});}
    text(0,-45,std::string(car->boosting?"NITRO ACTIVE":car->drifting?"DRIFT / CHARGING":charge>.99f?"NITRO FULL":"NITRO")+"  "+std::to_string(int(charge*100))+"%  / SHIFT",11,nitro);
    if(raceRt.noticeTime>0)hud.centered(fontSmall,width*.5f,height*.34f,.55f*s,nitro,raceRt.notice);
    hud.rect(x-12*s,y-10*s,w+24*s,124*s,{.025f,.045f,.06f,.90f});hud.rect(x-12*s,y-10*s,4*s,124*s,team);
    char line[180];const char* role=race.solo(p->team)?"SOLO / DRIVER + GUNNER":race.roleOf(p->id)==DR_DRIVER?"DRIVER":"REAR GUNNER";
    snprintf(line,sizeof line,"%s  /  %s",p->team==0?"WARDEN":"RAVAGER",role);text(0,0,line,12,team);
    snprintf(line,sizeof line,"%03.0f KM/H     LAP %d / %d     GATE %02d / %d",std::fabs(car->speed)*3.6f,std::min(race.config.laps,car->passed/DEATH_RACE_GATES+1),race.config.laps,car->passed%DEATH_RACE_GATES,DEATH_RACE_GATES);text(0,21,line,12,ink);
    hud.rect(x,y+43*s,w,7*s,{.13f,.16f,.19f,1});hud.rect(x,y+43*s,w*clampf(car->health/race.config.health,0,1),7*s,car->health<race.config.health*.3f?Vec4(1,.22f,.13f,1):team);
    snprintf(line,sizeof line,"ARMOR %04.0f / %.0f",car->health,race.config.health);text(0,54,line,11,ink);
    auto name=[&](int id){const auto* q=pvpm.find(id);return q?q->name:std::string("SOLO");};
    text(0,73,"DRIVE: "+name(car->driver)+"   GUN: "+name(car->gunner),10,dim);
    text(0,94,"SHIFT NITRO  SPACE DRIFT / BRAKE  F SWAP  BACKSPACE RECOVER",9,dim);
    if(!wpnMenuOpen){const float dx=x-100*s,dy=y+10*s;hud.rect(dx-13*s,dy-20*s,84*s,120*s,{.025f,.045f,.06f,.9f});
        auto condition=[](float hp,float maximum){const float u=clampf(hp/maximum,0,1);return u>.65f?Vec4(.3f,.85f,.66f,1):u>.2f?Vec4(1,.7f,.25f,1):Vec4(1,.23f,.16f,1);};
        hud.text(fontSmall,dx-5*s,dy-14*s,.32f*s,ink,"CONDITION");hud.rect(dx+8*s,dy+8*s,28*s,57*s,{.15f,.22f,.26f,1});
        hud.rect(dx+9*s,dy+8*s,26*s,8*s,condition(car->zones[DR_FRONT],race.config.zoneHealth));hud.rect(dx+9*s,dy+57*s,26*s,8*s,condition(car->zones[DR_REAR],race.config.zoneHealth));
        hud.rect(dx+8*s,dy+22*s,5*s,29*s,condition(car->zones[DR_LEFT],race.config.zoneHealth));hud.rect(dx+31*s,dy+22*s,5*s,29*s,condition(car->zones[DR_RIGHT],race.config.zoneHealth));
        for(int i=0;i<4;++i)hud.rect(dx+(i%2?39.f:-4.f)*s,dy+(i<2?13.f:49.f)*s,9*s,14*s,condition(car->tires[i],race.config.tireHealth));
        const std::string label=car->shield>0?"SHIELD "+std::to_string(int(std::ceil(car->shield)))+"s":car->health<race.config.health*.3f?"CRITICAL":"TIRES / HULL";
        hud.text(fontSmall,dx-7*s,dy+78*s,.30f*s,car->shield>0?nitro:ink,label);
    }
    const char* status=race.phase==DR_WAITING?"WAITING FOR BOTH TEAMS":car->respawn>0?"VEHICLE DESTROYED / RECOVERING":car->rollover>0?"ROLLOVER / RECOVERING":!car->driverAlive?"DRIVER DOWN / VEHICLE DISABLED":car->swap>0?"SWAPPING SEATS":car->recover>0?"RECOVERING TO CHECKPOINT":race.phase==DR_COUNTDOWN?"START YOUR ENGINES":"";
    if(*status){snprintf(line,sizeof line,"%s%s",status,car->protect>0?" / SHIELDED":"");std::string message=line;if(car->respawn>0)message+=" / "+std::to_string(int(std::ceil(car->respawn)))+" S";hud.text(fontSmall,width*.5f-fontSmall.measure(message,16*s/24)*.5f,height*.28f,16*s/24,gold,message);}
    if(race.phase==DR_COUNTDOWN){snprintf(line,sizeof line,"%d",int(std::ceil(race.countdown)));hud.text(fontBig,width*.5f-fontBig.measure(line,s)*.5f,height*.34f,s,gold,line);}
    // Full-course strip: progress comes from validated checkpoints, never just
    // the nearest road segment. Two independent rows remain readable on ties.
    for(int t=0;t<2;t++){const float yy=125*s+t*22*s,bar=280*s,xx=width*.5f-bar*.5f;hud.rect(xx,yy,bar,7*s,{.08f,.12f,.16f,.9f});float u=clampf(deathRaceProgress(race.cars[t])/(deathRaceTrackLength()*race.config.laps),0,1);hud.rect(xx,yy,std::max(4*s,bar*u),7*s,pvpTeamColor(t));
        snprintf(line,sizeof line,"%s  %02d/%02d",t?"RED":"BLUE",race.cars[t].passed,race.config.laps*DEATH_RACE_GATES);hud.text(fontSmall,xx-100*s,yy-3*s,.40f*s,pvpTeamColor(t),line);}
    const float difference=deathRaceProgress(race.cars[p->team])-deathRaceProgress(race.cars[1-p->team]);
    const int seconds=int(std::ceil(race.left));snprintf(line,sizeof line,"%02d:%02d  /  %s",seconds/60,seconds%60,std::fabs(difference)<1?"LEVEL":difference>0?"LEADING":"CHASING");hud.text(fontSmall,width*.5f-fontSmall.measure(line,12*s/24)*.5f,174*s,12*s/24,ink,line);
}
