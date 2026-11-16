#include "hunt_props.h"
#include "hunt_world.h"
#include <algorithm>
#include <cmath>

namespace {
void buildPropGeometry(MeshBuilder* b){
    const Vec3 dark(.055f,.065f,.07f),steel(.22f,.25f,.27f),olive(.18f,.22f,.12f);
    for(int kind:{HD_SUPPLY,HD_MEDICAL}){
        Vec3 body=kind==HD_MEDICAL?Vec3(.48f,.50f,.44f):olive;
        b[kind].addRoundedBox({0,.22f,0},{.86f,.42f,.52f},.035f,body);
        b[kind].addBox({0,.46f,0},{.88f,.075f,.54f},body*.7f);
        for(int s:{-1,1}){b[kind].addBox({s*.27f,.25f,-.275f},{.05f,.20f,.025f},steel);b[kind].addBox({s*.27f,.25f,.275f},{.05f,.20f,.025f},steel);}
        b[kind].addBox({0,.50f,0},{.28f,.035f,.10f},dark);
        if(kind==HD_MEDICAL){b[kind].addBox({0,.25f,-.273f},{.19f,.055f,.015f},{.72f,.06f,.035f});b[kind].addBox({0,.25f,-.275f},{.055f,.19f,.017f},{.72f,.06f,.035f});}
        else for(int j=-2;j<=2;j++)b[kind].addCylinder({j*.075f,.49f,-.12f},.018f,.08f,10,{.45f,.31f,.10f});
    }
    b[HD_GENERATOR].addRoundedBox({0,.57f,0},{.8f,1.12f,.55f},.045f,steel);
    b[HD_GENERATOR].addBox({0,.88f,-.285f},{.56f,.26f,.03f},dark);
    for(int i=0;i<8;i++)b[HD_GENERATOR].addBox({0,.14f+i*.065f,-.286f},{.59f,.022f,.035f},dark);
    b[HD_GENERATOR].addBox({-.16f,.9f,-.31f},{.12f,.06f,.018f},{.13f,.25f,.18f});
    b[HD_GENERATOR].addCylinderMat(Mat4::translation({.18f,.89f,-.32f})*Mat4::rotationX(PI*.5f),.055f,.02f,16,{.65f,.15f,.04f});
    for(int s:{-1,1})b[HD_GENERATOR].addBox({s*.32f,1.18f,0},{.06f,.1f,.25f},dark);
    for(int kind:{HD_ALARM,HD_LAMP}){
        const float h=kind==HD_ALARM?1.15f:2.25f;
        b[kind].addCylinder({},.035f,h,12,steel);
        for(int j=0;j<3;j++){float a=j*PI*2/3;b[kind].addCapsule({0,.35f,0},{std::cos(a)*.32f,.03f,std::sin(a)*.32f},.023f,10,dark);}
        b[kind].addRoundedBox({0,h+.1f,0},{kind==HD_LAMP?.38f:.27f,.25f,.12f},.025f,dark);
        b[kind].addBox({0,h+.1f,-.07f},{kind==HD_LAMP?.30f:.19f,.16f,.025f},kind==HD_LAMP?Vec3(.6f,.7f,.7f):Vec3(.5f,.08f,.04f));
    }
    b[HD_POWDER].addLathe({{.20f,0},{.30f,.08f},{.32f,.72f},{.23f,.86f},{.09f,.9f}},24,{.3f,.13f,.075f});
    b[HD_POWDER].addCylinder({0,.88f,0},.055f,.08f,16,steel);
    b[HD_POWDER].addBox({0,.96f,0},{.19f,.035f,.035f},dark);
    b[HD_POWDER].addBox({0,.47f,-.324f},{.23f,.23f,.015f},{.65f,.39f,.08f});
    b[HD_PRESSURE].addRoundedBox({0,.07f,0},{.52f,.12f,.52f},.025f,dark);
    b[HD_PRESSURE].addBox({0,.14f,0},{.31f,.025f,.31f},olive);
    for(int s:{-1,1})b[HD_PRESSURE].addBox({s*.20f,.145f,0},{.025f,.025f,.38f},{.35f,.12f,.045f});
}
bool allowedKind(int kind){return kind==HD_SUPPLY||kind==HD_MEDICAL||kind==HD_GENERATOR||kind==HD_POWDER;}
struct PropLibrary {
    MeshBuilder geometry[9],indicator;Mesh mesh[9],empty,light;AABB bounds[9];bool uploaded=false;
    PropLibrary(){
        buildPropGeometry(geometry);
        indicator.addBox({0,.88f,-.32f},{.07f,.04f,.018f},{1,1,1});
        for(int kind=0;kind<9;kind++) {
            if(geometry[kind].vertices.empty())continue;
            Vec3 low=geometry[kind].vertices.front().pos,high=low;
            for(const auto& v:geometry[kind].vertices){low=minv(low,v.pos);high=maxv(high,v.pos);}
            bounds[kind]={low,high};
        }
    }
};
PropLibrary& library(){static PropLibrary props;return props;}
}

std::vector<int> huntPropKinds(int map){
    std::vector<int> kinds;
    for(const auto& fixture:huntFixtures(map))if(allowedKind(fixture.kind)&&
       std::find(kinds.begin(),kinds.end(),fixture.kind)==kinds.end())kinds.push_back(fixture.kind);
    return kinds;
}
bool huntPropValid(int map,int kind){
    if(!allowedKind(kind))return false;
    for(const auto& fixture:huntFixtures(map))if(fixture.kind==kind)return true;
    return false;
}
const char* huntPropName(int kind){
    switch(kind){case HD_SUPPLY:return "AMMUNITION CASE";case HD_MEDICAL:return "MEDICAL CASE";
        case HD_GENERATOR:return "POWER GENERATOR";case HD_POWDER:return "PRESSURE CYLINDER";default:return "HUMAN";}
}
float huntPropHeight(int kind){return allowedKind(kind)?library().bounds[kind].mx.y:1.8f;}
AABB huntPropBounds(int kind,const Vec3& pos,float yaw){
    if(!allowedKind(kind))return {pos,pos};
    const auto& bounds=library().bounds[kind];const Mat4 rotation=Mat4::rotationY(yaw);
    Vec3 low(1e9f),high(-1e9f);
    for(int corner=0;corner<8;corner++) {
        Vec3 point(corner&1?bounds.mx.x:bounds.mn.x,corner&2?bounds.mx.y:bounds.mn.y,corner&4?bounds.mx.z:bounds.mn.z);
        point=pos+rotation.transformPoint(point);low=minv(low,point);high=maxv(high,point);
    }
    return {low,high};
}
bool huntPlayerDisguised(const HuntState& state,int id){
    const auto* p=state.find(id);
    return p&&p->connected&&p->admitted&&p->status==HUNT_ALIVE&&!state.hunter(id)&&
        state.started&&state.phase<HUNT_FINISHED&&allowedKind(p->prop);
}
Mesh& huntFixtureMesh(int kind){
    auto& props=library();if(kind<0||kind>=9)return props.empty;
    if(!props.uploaded&&glGenVertexArrays) {
        for(int i=0;i<9;i++)if(!props.geometry[i].indices.empty())props.mesh[i]=props.geometry[i].build();
        props.light=props.indicator.build();
        props.uploaded=true;
    }
    return props.mesh[kind];
}
void huntDrawGeneratorLight(Shader& shader,const Mat4& pose,bool powered){
    huntFixtureMesh(HD_GENERATOR);
    shader.setMat4("uModel",pose);shader.set1f("uEmissive",powered?1.f:0.f);
    shader.set3f("uBaseColor",powered?Vec3(.3f,.65f,.68f):Vec3(.03f,.025f,.02f));
    library().light.draw();shader.set1f("uEmissive",0);shader.set3f("uBaseColor",1,1,1);
}
void huntDrawProp(Shader& shader,const HuntPlayer& player,const Vec3& pos,float clock,bool shadow){
    if(!allowedKind(player.prop))return;
    const float age=clampf(clock-player.propChangedAt,0,.3f);
    const float settle=1.f-.055f*std::sin(PI*age/.3f);
    // The accepted actor root stays fixed; a brief compression settles the new
    // object onto its feet. No humanoid, weapon or identifying marker remains.
    const Mat4 pose=Mat4::translation(pos)*Mat4::rotationY(player.propYaw)*Mat4::scaling({1,settle,1});
    shader.setMat4("uModel",pose);
    if(!shadow){
        shader.set1i("uUseTex",0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);shader.set1i("uOperatorSurface",0);
        shader.set3f("uBaseColor",1,1,1);shader.set1f("uHeat",0);shader.set1f("uEmissive",0);
        shader.set1f("uRoughness",.72f);shader.set1f("uSpecular",.15f);
    }
    huntFixtureMesh(player.prop).draw();
    if(player.prop==HD_GENERATOR&&!shadow)huntDrawGeneratorLight(shader,pose,true);
}
void huntDrawFixtureShadows(Shader& shader,int map,const HuntWorld& world){
    const auto& fixtures=huntFixtures(map);if(fixtures.size()!=world.items.size())return;
    for(size_t i=0;i<fixtures.size();i++) {
        if(world.items[i].used||world.items[i].broken)continue;
        const auto& fixture=fixtures[i];if(fixture.kind==HD_DOOR||fixture.kind==HD_GLASS)continue;
        shader.setMat4("uModel",Mat4::translation(fixture.pos)*Mat4::rotationY(fixture.yaw));
        huntFixtureMesh(fixture.kind).draw();
    }
}
