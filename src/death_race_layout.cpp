#include "level_kit.h"
#include "death_race_rush.h"
#include <algorithm>
#include <cmath>

namespace {
Vec3 right(const DeathRaceTrackPoint& p){return {-p.tangent.z,0,p.tangent.x};}
Mat4 frame(const DeathRaceTrackPoint& p){return Mat4::translation(p.pos)*Mat4::rotationY(std::atan2(-p.tangent.x,-p.tangent.z));}
void strip(LevelKit& k,int material,Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 tint){
    k.mesh(material).addQuad(d,c,b,a,normalize(cross(c-d,b-d)),{0,0},{0,1},{2,1},{2,0},tint);
}
const Vec3 dark(.13f,.19f,.23f),gold(1,.59f,.07f),snow(.8f,.9f,1),teal(.14f,.95f,.87f);
void turnout(LevelKit& k,const circuit::Route& r,bool out){
    // Taper the hard shoulder out to the side lane and back into the circuit.
    for(int i=0;i<18;++i){
        const auto a=deathRaceTrackAt((out?r.end:r.begin)+(out?1:-1)*i*2.4f);
        const auto b=deathRaceTrackAt((out?r.end:r.begin)+(out?1:-1)*(i+1)*2.4f);
        const Vec3 ar=right(a)*r.side,br=right(b)*r.side;
        const Vec3 A=a.pos+ar*(a.halfWidth-.16f)+Vec3(0,.051f,0);
        const Vec3 B=b.pos+br*(b.halfWidth-.16f)+Vec3(0,.051f,0);
        const Vec3 D=A+ar*lerpf(2.9f,.2f,smoothstepf(0,18,float(i)));
        const Vec3 C=B+br*lerpf(2.9f,.2f,smoothstepf(0,18,float(i+1)));
        if((r.side>0)==out)strip(k,MAT_GROUND,A,B,C,D,dark);
        else strip(k,MAT_GROUND,D,C,B,A,dark);
        k.tube(MAT_METAL,D+Vec3(0,.56f,0),C+Vec3(0,.56f,0),.12f,i%3?dark:gold,false,6);
        if(i%3==0)k.tube(MAT_WHITE,D,D+Vec3(0,.9f,0),.09f,snow,false,6);
        if(!out&&i%3==0)for(float sign:{-1.f,1.f}){
            const auto tip=a.pos+ar*(6.5f-i*.17f)+Vec3(0,.12f,0);
            k.tube(MAT_WHITE,tip,tip+ar*(sign*.84f-.35f)-a.tangent*1.65f,.075f,gold,false,5);
        }
    }
}
Vec3 mainPoint(float d,float side,float lift=.12f){
    const auto road=deathRaceTrackAt(d);
    return road.pos+right(road)*side+Vec3(0,lift,0);
}
// Earlier shortcut signage: gold lane paint from 220 m out, painted arrows
// at 200/150/100 m, a sign board at 200 m (skipped where a same-side branch
// already occupies that verge, e.g. UNDERWORKS behind ROOFTOPS), and merge
// arrows after the exit. All paint/boards are non-colliding visuals.
void shortcutSignage(LevelKit& k,const circuit::Route& r){
    auto lane=[&](float d){
        const float half=deathRaceTrackAt(d).halfWidth;
        return r.side*std::min(4.6f,half-1.3f);
    };
    for(float back=220;back>=20;back-=10){
        const float d=r.begin-back;
        k.tube(MAT_WHITE,mainPoint(d,lane(d)),mainPoint(d+5,lane(d+5)),.07f,gold,false,4,false);
    }
    for(float back:{200.f,150.f,100.f}){
        const float d=r.begin-back,at=lane(d);
        const Vec3 apex=mainPoint(d+2.5f,at+r.side*1.1f);
        k.tube(MAT_WHITE,mainPoint(d-2.5f,at-r.side*1.4f),apex,.10f,gold,false,5);
        k.tube(MAT_WHITE,mainPoint(d-2.5f,at+r.side*1.4f),apex,.10f,gold,false,5);
    }
    for(float ahead:{40.f,80.f}){
        const float d=r.end+ahead,at=lane(d);
        const Vec3 apex=mainPoint(d+2.5f,at-r.side*1.1f);
        k.tube(MAT_WHITE,mainPoint(d-2.5f,at-r.side*1.4f),apex,.10f,gold,false,5);
        k.tube(MAT_WHITE,mainPoint(d-2.5f,at+r.side*1.4f),apex,.10f,gold,false,5);
    }
    float signAt=r.begin-200;
    // Keep the board off ramp/rail embankments (TIMBER/PASS approaches).
    if(deathRaceTrackAt(signAt).pos.y>.5f)signAt-=60;
    bool occupied=false;
    for(const auto& other:circuit::routes())
        if(other.side==r.side&&signAt>=other.begin-43&&signAt<=other.end+43&&
           &other!=&r)occupied=true;
    if(occupied)return;
    const auto road=deathRaceTrackAt(signAt);
    const Mat4 f=frame(road);
    const float x=r.side*(road.halfWidth+3.6f);
    k.boxM(MAT_METAL,f*Mat4::translation({x,1.15f,0}),{.14f,2.3f,.14f},dark);
    k.boxM(MAT_WHITE,f*Mat4::translation({x,2.3f,0}),{2.4f,1.15f,.12f},gold);
    for(float offset:{-.55f,.15f})
        k.boxM(MAT_WHITE,f*Mat4::translation({x+offset,2.3f,-.09f})*Mat4::rotationZ(r.side*.65f),
               {.18f,.85f,.03f},snow);
}
void crossing(LevelKit& k,int index){
    const auto rail=circuit::train(index,0).rail;
    const Mat4 f=frame(rail);
    for(int side:{-1,1}){
        k.boxM(MAT_METAL,f*Mat4::translation({side*49.f,-.39f,0}),{81,.68f,4.1f},dark);
        for(int i=0;i<6;++i)k.boxM(MAT_CONCRETE,f*Mat4::translation({side*(24.f+12*i),-2.9f,0}),{1.35f,5.3f,3.4f},{.42f,.46f,.53f});
        k.boxM(MAT_METAL,f*Mat4::translation({0,.13f,side*1.02f}),{178,.13f,.14f},{.35f,.40f,.43f});
        const auto pole=f*Mat4::translation({side*6.5f,0,4.1f});
        k.boxM(MAT_METAL,pole*Mat4::translation({0,2.1f,0}),{.19f,4.2f,.19f},dark);
        for(int d:{-1,1})k.boxM(MAT_WHITE,pole*Mat4::translation({0,3.75f,0})*Mat4::rotationZ(.68f*d),{2.15f,.28f,.16f},snow);
        k.boxM(MAT_METAL,pole*Mat4::translation({0,2.48f,0}),{1.65f,.75f,.22f},dark);
    }
    for(int i=-55;i<=55;i++)k.boxM(MAT_WOOD,f*Mat4::translation({i*1.6f,.035f,0}),{.35f,.08f,3.2f},{.4f,.26f,.16f});
}
}

void buildCircuitBranches(LevelKit& k){
    using namespace circuit;
    const Vec3 paints[]={Vec3(.42f,.83f,1),Vec3(.67f,.44f,.21f),Vec3(.43f,.51f,.56f),Vec3(.38f,.44f,.5f),Vec3(.2f,.26f,.32f)};
    for(int id=0;id<routeCount;++id){
        const auto& r=routes()[id];
        shortcutSignage(k,r);
        turnout(k,r,false);turnout(k,r,true);
        int segment=0;
        for(float d=r.begin;d<r.end;d+=3,++segment){
            const auto a=branch(id,d),b=branch(id,std::min(r.end,d+3));
            const float inset=std::min(d-r.begin,r.end-d);
            const float w=a.halfWidth;
            const Vec3 ar=right(a),br=right(b);
            const Vec3 A=a.pos-ar*w+Vec3(0,.085f,0),B=b.pos-br*b.halfWidth+Vec3(0,.085f,0);
            const Vec3 D=a.pos+ar*w+Vec3(0,.085f,0),C=b.pos+br*b.halfWidth+Vec3(0,.085f,0);
            strip(k,id==timber?MAT_WOOD:id==pass?MAT_GROUND:id==tunnel?MAT_CONCRETE:MAT_METAL,A,B,C,D,paints[id]);
            for(int sign:{-1,1}){
                if(inset<18&&sign!=r.side)continue;
                const Vec3 from=sign<0?A:D,to=sign<0?B:C;
                k.tube(MAT_WHITE,from+Vec3(0,.03f,0),to+Vec3(0,.03f,0),.04f,snow,false,4,false);
            }
            const Mat4 f=frame(a);
            auto block=[&](int mat,Vec3 p,Vec3 size,Vec3 color){k.boxM(mat,f*Mat4::translation(p),size,color);};
            if(id==lake){
                strip(k,MAT_METAL,A-ar*1.8f,B-br*1.8f,B,A,{.37f,.63f,.78f});
                strip(k,MAT_METAL,D,C,C+br*1.8f,D+ar*1.8f,{.37f,.63f,.78f});
                if(segment%4==0)k.tube(MAT_WHITE,A+Vec3(0,.025f,0),b.pos+Vec3(0,.12f,0),.035f,snow,false,4);
            }
            if(segment%6==0)for(int side:{-1,1})
                k.tube(MAT_WHITE,a.pos+ar*(side*1.35f)+Vec3(0,.17f,0),b.pos+Vec3(0,.17f,0),.06f,teal,false,5);
            for(int sign:{-1,1}){
                if(inset<39&&sign!=r.side)continue;
                const Vec3 from=sign<0?A:D,to=sign<0?B:C;
                k.tube(MAT_METAL,from+Vec3(0,.52f,0),to+Vec3(0,.52f,0),.11f,segment%4?dark:gold,false,6);
                if(segment%2==0)block(MAT_WHITE,{w*sign,.56f,0},{.16f,1.1f,.18f},snow);
                if(inset<42)continue;
                if(id==timber){
                    block(MAT_WOOD,{sign*w,2.5f,0},{.36f,5,.35f},{.48f,.24f,.13f});
                    if(segment%2==0)k.tube(MAT_WOOD,from+Vec3(0,1,0),to+Vec3(0,4.5f,0),.13f,{.45f,.24f,.1f},false,6);
                }else if(id==tunnel){
                    block(MAT_CONCRETE,{sign*(w+.4f),2.45f,0},{.8f,5,3.4f},{.35f,.4f,.42f});
                    block(MAT_WHITE,{sign*w,1.15f,0},{.09f,.18f,3.05f},segment%4?gold:dark);
                    k.tube(MAT_METAL,from+Vec3(0,3.65f,0),to+Vec3(0,3.65f,0),.22f,{.58f,.28f,.15f},false,8);
                }else if(id==pass&&segment%3==0){
                    k.ellipsoid(MAT_WHITE,Mat4::translation(from+ar*sign*1.9f-Vec3(0,2,0)),{2,3.2f,3.5f},snow,9,5,.12f,segment+91,3);
                }
            }
            if(inset>42&&(id==tunnel||id==timber)){
                block(id==tunnel?MAT_CONCRETE:MAT_WOOD,{0,4.8f,0},{2*w+1,.35f,3.35f},id==timber?Vec3(.52f,.35f,.17f):dark);
                if(segment%3==0){
                    block(MAT_WHITE,{0,4.55f,0},{3,.13f,.42f},teal);
                    k.glowPool(a.pos+Vec3(0,.11f,0),3.6f,Vec3(.02f,.23f,.21f),10);
                }
            }
            if((id==roof||id==pass)&&(a.pos.y>0||b.pos.y>0)){
                // Build each wall up to the sloped deck itself. Horizontal
                // box tops would poke through the ramps like steps.
                const Vec3 wall=id==roof?dark:Vec3(.4f,.37f,.31f);
                const Vec3 downA(0,A.y+.1f,0),downB(0,B.y+.1f,0);
                strip(k,MAT_CONCRETE,A-downA,B-downB,B,A,wall);
                strip(k,MAT_CONCRETE,D,C,C-downB,D-downA,wall);
                if(id==roof&&a.pos.y>3)for(int side:{-1,1})
                    block(MAT_WHITE,{side*w,-1.35f,0},{.10f,1.04f,2.3f},segment%4?Vec3(.98f,.67f,.24f):dark);
            }
        }
    }
    for(int i=0;i<2;++i)crossing(k,i);
}
