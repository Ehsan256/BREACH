#include "death_race_models.h"
#include "death_race_hazards.h"
#include "hud_layout.h"
#include "death_race_cockpit.h"
#include "death_race_arcade.h"
#include "death_race_rush.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

Vec3 deathRacePickupColor(int kind){return kind==DR_NITRO?Vec3(.12f,.65f,1):kind==DR_REPAIR?Vec3(.18f,1,.48f):Vec3(1,.73f,.16f);}
namespace {
void tube(MeshBuilder& b,Vec3 a,Vec3 end,float r,Vec3 color){b.addCapsule(a,end,r,10,color);}
Mesh& pickupModel(int kind){static Mesh meshes[3];static bool ready=false;if(!ready){
    for(int k=0;k<3;++k){MeshBuilder b;const Vec3 color=deathRacePickupColor(k);
        // Three unmistakable silhouettes: boost bottles, repair cross, shield.
        if(k==DR_NITRO)for(int side:{-1,1}){b.addCylinder({side*.19f,0,0},.15f,.65f,16,color);b.addRoundedBox({side*.19f,.38f,0},{.16f,.12f,.16f},.025f,{.7f,.85f,.9f});}
        else if(k==DR_REPAIR){b.addRoundedBox({0,0,0},{.22f,.86f,.22f},.04f,color);b.addRoundedBox({0,0,0},{.78f,.24f,.22f},.04f,color);}
        else{b.addRoundedBox({0,.12f,0},{.68f,.55f,.16f},.06f,color);for(int side:{-1,1})b.addCapsule({side*.31f,-.12f,0},{0,-.48f,0},.09f,8,color);}
        for(int i=0;i<16;++i){const float a=i*PI/8,aa=(i+1)*PI/8;b.addCapsule({std::cos(a)*.62f,-.52f,std::sin(a)*.62f},{std::cos(aa)*.62f,-.52f,std::sin(aa)*.62f},.025f,6,color);}
        meshes[k]=b.build();}ready=true;}return meshes[kind];}
// These are unlit course markings. Their transforms use the very same
// checkpoint and ring planes as the server's swept crossing tests.
Mesh& forkSigns(){
    static Mesh signs=[](){
        MeshBuilder b;
        const Vec3 cyan(.04f,.65f,1),mint(.12f,.95f,.45f),ink(.018f,.045f,.08f);
        for(int side:{-1,1}){
            const float x=side*3.15f;
            const Vec3 color=side<0?cyan:mint;
            b.addRoundedBox({x,4.55f,0},{4.25f,1.32f,.22f},.10f,ink);
            b.addBox({x,3.94f,.12f},{4.05f,.08f,.05f},color);
            b.addBox({x,.11f,0},{5.8f,.02f,.34f},color);
            for(int i=-1;i<=1;++i){
                if(side<0){
                    for(int d:{-1,1}){
                        tube(b,{x+i*.96f+d*.36f,4.33f,.15f},{x+i*.96f,4.95f,.15f},.09f,color);
                        tube(b,{x+d*1.31f,.13f,5.2f+i*2},{x,.13f,4.f+i*2},.08f,color);
                    }
                }else{
                    b.addBox({x+i*.96f,4.59f,.15f},{.22f,.77f,.06f},color);
                    b.addBox({x+i*.96f,4.59f,.15f},{.77f,.22f,.06f},color);
                }
            }
            if(side>0){
                b.addBox({x,.13f,5},{1.05f,.03f,5.4f},color);
                b.addBox({x,.13f,5},{3.45f,.03f,1.6f},color);
            }
        }
        return b.build();
    }();
    return signs;
}
Mesh& trackRing(){
    static Mesh ring=[](){
        MeshBuilder b;
        for(int i=0;i<48;++i){
            const Mat4 turn=Mat4::rotationZ(i*PI/24);
            b.addBoxMat(turn*Mat4::translation({2.68f,0,0}),{.13f,.36f,.16f},{1,.51f,.065f});
            if(i%6<4)b.addBoxMat(turn*Mat4::translation({2.9f,0,0}),{.09f,.39f,.08f},{1,.86f,.37f});
            if(i%6==0)b.addBoxMat(turn*Mat4::translation({2.50f,0,0}),{.24f,.065f,.065f},{1,.94f,.66f});
        }
        return b.build();
    }();
    return ring;
}
Mesh& pulseRing(){
    static Mesh ring=[](){
        MeshBuilder b;
        for(int i=0;i<36;++i)if(i%6!=5)
            b.addBoxMat(Mat4::rotationY(i*PI/18)*Mat4::translation({1,0,0}),{.025f,.07f,.178f},{1,.14f,.025f});
        return b.build();
    }();
    return ring;
}
}
void Game::deathRaceDraw(bool shadow){
    if(!deathRaceOn()||!raceRt.ready)return;Shader& shader=shadow?shadowShader:sceneShader;shader.use();
    if(!shadow){shader.set1i("uUseTex",0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);shader.set1i("uOperatorSurface",0);shader.set1i("uFaceMask",0);shader.set1f("uDetail",0);shader.set1f("uHeat",0);shader.set1f("uEmissive",0);shader.set3f("uBaseColor",1,1,1);shader.set1f("uRoughness",.48f);shader.set1f("uSpecular",.45f);}
    const int ownTeam=race.teamOf(pvpLocalId()),ownRole=race.roleOf(pvpLocalId());
    for(int t=0;t<race.carCount;t++){const auto& car=raceRt.visual[t];if(car.respawn>0)continue;auto& mesh=deathRaceModel(t);
        const bool hideCabin=!shadow&&t==ownTeam&&deathRaceViewInCabin();
        Mat4 root=deathRaceTransform(car);
        shader.setMat4("uModel",root);
        if(!shadow){shader.set1f("uRoughness",.56f);shader.set1f("uSpecular",.10f);}mesh.body.draw();
        if(!(hideCabin&&ownRole==DR_GUNNER))mesh.roof.draw();   // the driver keeps the original roofed view
        for(int part=0;part<4;++part){const float damage=1-clampf(car.zones[part]/race.config.zoneHealth,0,1);
            const Vec3 pivot=part==DR_FRONT?Vec3(0,.8f,-1):part==DR_REAR?Vec3(0,.8f,1):Vec3(part==DR_LEFT?-1.f:1.f,.7f,0);
            const Mat4 bent=root*Mat4::translation(pivot)*Mat4::rotationX(part<2?damage*(part==DR_FRONT?-.13f:.09f):0)*Mat4::rotationZ(part>=2?damage*(part==DR_LEFT?-.11f:.11f):0)*Mat4::scaling({1-damage*.04f,1-damage*.08f,1-damage*.06f})*Mat4::translation(-pivot);
            shader.setMat4("uModel",bent);if(!shadow)shader.set3f("uBaseColor",Vec3(1-damage*.32f));mesh.panels[part].draw();
            if(!shadow&&damage>.08f){shader.set3f("uBaseColor",Vec3(.5f+damage*.5f));mesh.scars[part].draw();}}
        shader.setMat4("uModel",root);if(!shadow)shader.set3f("uBaseColor",1,1,1);
        if(!shadow){shader.set1f("uRoughness",.43f);shader.set1f("uSpecular",.20f);}mesh.trim.draw();
        if(!shadow){shader.set1f("uRoughness",.96f);shader.set1f("uSpecular",0);}mesh.rubber.draw();
        mesh.headrest.draw();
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
        shader.setMat4("uModel",root*Mat4::translation({0,1.85f,1.45f})*Mat4::rotationY(gunnerYaw-car.yaw));
        if(!(hideCabin&&ownRole==DR_GUNNER))mesh.seat.draw();
        drawDeathRaceCockpit(shader,car,race.config,shadow,sceneFrame.camPos);
    }
    if(!shadow){shader.set1f("uEmissive",.7f);shader.set1f("uRoughness",.35f);shader.set1f("uSpecular",.12f);
        const int crew=race.teamOf(pvpLocalId());
        if(!race.derby){   // circuit pickups/forks/rings do not exist in the arena
        for(int i=0;i<DEATH_RACE_PICKUPS;++i){const auto& item=deathRacePickups()[i];if((crew>=0&&race.cars[crew].pickupTimers[i]>0)||length2(item.pos-sceneFrame.camPos)>150*150)continue;
            shader.setMat4("uModel",Mat4::translation(item.pos+Vec3(0,1.15f+.12f*std::sin(gameTime*3+i),0))*Mat4::rotationY(gameTime+i));pickupModel(item.kind).draw();}
        auto frame=[](const DeathRaceTrackPoint& road){
            return Mat4::translation(road.pos)*Mat4::rotationY(std::atan2(-road.tangent.x,-road.tangent.z));
        };
        shader.set1f("uEmissive",.55f);
        for(int gate=0;gate<DEATH_RACE_GATES;++gate)if(deathRaceFork(gate)){
            const auto road=deathRaceTrackAt(gate*deathRaceTrackLength()/DEATH_RACE_GATES);
            if(length2(road.pos-sceneFrame.camPos)>155*155)continue;
            shader.setMat4("uModel",frame(road));
            forkSigns().draw();
        }
        shader.set1f("uEmissive",1.1f);
        for(int ramp=0;ramp<2;++ramp){
            const auto ring=deathRaceHoop(ramp);
            if(length2(ring.pos-sceneFrame.camPos)>155*155)continue;
            shader.setMat4("uModel",frame(ring)*Mat4::rotationZ(race.time*.85f));
            trackRing().draw();
        }
        for(const auto& car:raceRt.visual)if(car.arcade.warning>0&&length2(car.pos-sceneFrame.camPos)<95*95){
            const float remaining=car.arcade.warning/raceArcade::warningTime;
            const float r=2.6f+remaining*5;
            shader.setMat4("uModel",Mat4::translation(car.pos+Vec3(0,.32f,0))*Mat4::rotationY(race.time*3)*Mat4::scaling({r,1,r}));
            pulseRing().draw();
        }
        deathRaceRushDraw();
        deathRaceHazardDraw();
        }   // end circuit-only props
        shader.set1f("uEmissive",0);shader.set3f("uBaseColor",1,1,1);deathRaceGlass();}
}
