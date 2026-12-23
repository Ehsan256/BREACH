#include "death_race_level.h"
#include "death_race_rush.h"
#include <algorithm>
#include <cmath>

// Branch-route surfaces, matching the main circuit treatment in
// level_death_race.cpp: real deck materials (asphalt/wood/concrete) with
// continuous metre UVs instead of one stretched tile per segment, painted
// markings in grainy MAT_CONCRETE paint tints instead of flat MAT_WHITE
// tubes, and per-segment tint noise so long decks do not band.

namespace {
Vec3 right(const DeathRaceTrackPoint& p){return {-p.tangent.z,0,p.tangent.x};}
Mat4 frame(const DeathRaceTrackPoint& p){return Mat4::translation(p.pos)*Mat4::rotationY(std::atan2(-p.tangent.x,-p.tangent.z));}
// A=-edge@a B=-edge@b C=+edge@b D=+edge@a (callers may swap A/D to flip).
void strip(LevelKit& k,int material,Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 tint,
           float u0,float u1,float v0,float v1){
    k.mesh(material).addQuad(d,c,b,a,normalize(cross(c-d,b-d)),
        {u1,v0},{u1,v1},{u0,v1},{u0,v0},tint);
}
const Vec3 dark(.13f,.19f,.23f),gold(1,.59f,.07f),snow(.8f,.9f,1);
const Vec3 paintWhite(1.82f,1.85f,1.88f),paintRed(1.95f,.34f,.28f),
           paintGold(1.95f,1.15f,.20f),paintTeal(.14f,1.45f,1.30f),
           paintBlack(.15f,.16f,.18f);
// Flat painted strip between lateral offsets on a branch segment.
void paintStrip(LevelKit& k,const DeathRaceTrackPoint& a,const DeathRaceTrackPoint& b,
                float s0,float s1,float lift,Vec3 tint,float d){
    if(s0>s1)std::swap(s0,s1);
    const Vec3 ar=right(a),br=right(b);
    const Vec3 P00=a.pos+ar*s0+Vec3(0,lift,0),P01=b.pos+br*s0+Vec3(0,lift,0);
    const Vec3 P11=b.pos+br*s1+Vec3(0,lift,0),P10=a.pos+ar*s1+Vec3(0,lift,0);
    const float u0=.05f,u1=.05f+(s1-s0)/8.f;
    k.mesh(MAT_CONCRETE).addQuad(P10,P11,P01,P00,normalize(cross(P11-P10,P01-P10)),
        {u1,d/8},{u1,(d+3)/8},{u0,(d+3)/8},{u0,d/8},tint);
}
void paintStroke(LevelKit& k,Vec3 from,Vec3 to,float width,Vec3 tint){
    Vec3 dir=to-from;dir.y=0;const float len=length(dir);if(len<.01f)return;dir=dir/len;
    const Vec3 side(-dir.z,0,dir.x);
    const Vec3 P00=from-side*width*.5f,P01=to-side*width*.5f;
    const Vec3 P11=to+side*width*.5f,P10=from+side*width*.5f;
    k.mesh(MAT_CONCRETE).addQuad(P10,P11,P01,P00,{0,1,0},
        {.05f+width/8,0},{.05f+width/8,len/8},{.05f,len/8},{.05f,0},tint);
}
void turnout(LevelKit& k,const circuit::Route& r,bool out){
    // Taper the hard shoulder out to the side lane and back into the circuit.
    for(int i=0;i<18;++i){
        const float d0=(out?r.end:r.begin)+(out?1:-1)*i*2.4f;
        const auto a=deathRaceTrackAt(d0);
        const auto b=deathRaceTrackAt((out?r.end:r.begin)+(out?1:-1)*(i+1)*2.4f);
        const Vec3 ar=right(a)*r.side,br=right(b)*r.side;
        const Vec3 A=a.pos+ar*(a.halfWidth-.16f)+Vec3(0,.051f,0);
        const Vec3 B=b.pos+br*(b.halfWidth-.16f)+Vec3(0,.051f,0);
        const Vec3 D=A+ar*lerpf(2.9f,.2f,smoothstepf(0,18,float(i)));
        const Vec3 C=B+br*lerpf(2.9f,.2f,smoothstepf(0,18,float(i+1)));
        // Paved apron in the same asphalt as the deck, slightly fresher.
        const Vec3 tint=Vec3(.88f,.91f,.97f)*(.94f+.10f*lvNoise3(d0*.02f,r.side,0,31));
        if((r.side>0)==out)strip(k,MAT_ASPHALT,A,B,C,D,tint,0,2.9f/3.4f,d0/3.4f,(d0+2.4f)/3.4f);
        else strip(k,MAT_ASPHALT,D,C,B,A,tint,0,2.9f/3.4f,d0/3.4f,(d0+2.4f)/3.4f);
        // Gold edge paint along the flare so the mouth reads at speed.
        paintStroke(k,D+Vec3(0,.02f,0),C+Vec3(0,.02f,0),.16f,paintGold*.9f);
        k.tube(MAT_METAL,D+Vec3(0,.56f,0),C+Vec3(0,.56f,0),.12f,i%3?dark:gold,false,6);
        if(i%3==0)k.tube(MAT_CONCRETE,D,D+Vec3(0,.9f,0),.09f,paintWhite,false,6);
        if(!out&&i%3==0)for(float sign:{-1.f,1.f}){
            const auto tip=a.pos+ar*(6.5f-i*.17f)+Vec3(0,.12f,0);
            paintStroke(k,tip,tip+ar*(sign*.84f-.35f)-a.tangent*1.65f,.20f,paintGold);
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
        paintStroke(k,mainPoint(d,lane(d),.075f),mainPoint(d+5,lane(d+5),.075f),.17f,paintGold*.92f);
    }
    for(float back:{200.f,150.f,100.f}){
        const float d=r.begin-back,at=lane(d);
        const Vec3 apex=mainPoint(d+2.5f,at+r.side*1.1f,.075f);
        paintStroke(k,mainPoint(d-2.5f,at-r.side*1.4f,.075f),apex,.24f,paintGold);
        paintStroke(k,mainPoint(d-2.5f,at+r.side*1.4f,.075f),apex,.24f,paintGold);
    }
    for(float ahead:{40.f,80.f}){
        const float d=r.end+ahead,at=lane(d);
        const Vec3 apex=mainPoint(d+2.5f,at-r.side*1.1f,.075f);
        paintStroke(k,mainPoint(d-2.5f,at-r.side*1.4f,.075f),apex,.24f,paintGold);
        paintStroke(k,mainPoint(d-2.5f,at+r.side*1.4f,.075f),apex,.24f,paintGold);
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
    k.boxM(MAT_CONCRETE,f*Mat4::translation({x,2.3f,0}),{2.55f,1.3f,.10f},paintBlack,8);
    k.boxM(MAT_CONCRETE,f*Mat4::translation({x,2.3f,.065f}),{2.4f,1.15f,.03f},paintGold,8);
    for(float offset:{-.55f,.15f})
        k.boxM(MAT_CONCRETE,f*Mat4::translation({x+offset,2.3f,.10f})*Mat4::rotationZ(r.side*.65f),
               {.18f,.85f,.03f},paintBlack,8);
}
void crossing(LevelKit& k,int index){
    const auto rail=circuit::train(index,0).rail;
    const Mat4 f=frame(rail);
    // Gravel ballast bed under the sleepers, dirt texture at metre scale.
    k.boxM(MAT_GROUND,f*Mat4::translation({0,-.04f,0}),{178,.10f,4.6f},{1.0f,.93f,.84f},2.6f);
    for(int side:{-1,1}){
        k.boxM(MAT_METAL,f*Mat4::translation({side*49.f,-.39f,0}),{81,.68f,4.1f},dark,2);
        for(int i=0;i<6;++i)k.boxM(MAT_CONCRETE,f*Mat4::translation({side*(24.f+12*i),-2.9f,0}),{1.35f,5.3f,3.4f},{.55f,.59f,.64f},2.2f);
        k.boxM(MAT_METAL,f*Mat4::translation({0,.13f,side*1.02f}),{178,.13f,.14f},{.42f,.47f,.50f},1.5f);
        const auto pole=f*Mat4::translation({side*8.4f,0,4.1f});
        k.boxM(MAT_METAL,pole*Mat4::translation({0,2.1f,0}),{.19f,4.2f,.19f},dark);
        for(int d:{-1,1})k.boxM(MAT_CONCRETE,pole*Mat4::translation({0,3.75f,0})*Mat4::rotationZ(.68f*d),{2.15f,.28f,.16f},paintWhite,8);
        k.boxM(MAT_METAL,pole*Mat4::translation({0,2.48f,0}),{1.65f,.75f,.22f},dark);
        for(int d:{-1,1})k.boxM(MAT_WHITE,pole*Mat4::translation({d*.42f,2.48f,-.14f}),
                                {.30f,.30f,.05f},Vec3(2.8f,.35f,.22f),1);
    }
    for(int i=-55;i<=55;i++)
        k.boxM(MAT_WOOD,f*Mat4::translation({i*1.6f,.035f,0}),{.35f,.08f,3.2f},
               Vec3(.85f,.72f,.58f)*(.85f+.30f*hashf(unsigned(i+55)*2654435761u)),1.6f);
}
}

void buildCircuitBranches(LevelKit& k){
    using namespace circuit;
    // Deck material/tint per route: frozen lake and ridge pass are icy or
    // snow-dusted asphalt (texture shows through the lifted tint), timber
    // is a plank deck, rooftops dark asphalt, underworks bare concrete.
    struct Deck{int mat;Vec3 tint;float tile;};
    const auto& theme=raceTheme();
    const bool canyon=circuit::active()==circuit::CANYON;
    const Deck snowDecks[routeCount]={
        {MAT_ASPHALT,{1.70f,2.30f,2.90f},3.4f},   // lake
        {MAT_WOOD,   {.98f,.84f,.68f},2.2f},      // timber
        {MAT_ASPHALT,{1.22f,1.33f,1.52f},3.4f},   // pass
        {MAT_ASPHALT,{.84f,.88f,.96f},3.4f},      // roof
        {MAT_CONCRETE,{.60f,.64f,.69f},2.4f},     // tunnel
    };
    const Deck sandDecks[routeCount]={
        {MAT_DESERT_SAND,{1.45f,1.38f,1.24f},3.0f},   // salt flat
        {MAT_WOOD,       {.90f,.66f,.44f},2.2f},      // old trestle
        {MAT_ASPHALT,    {1.20f,.84f,.58f},3.4f},     // mesa ledge
        {MAT_ASPHALT,    {.96f,.74f,.56f},3.4f},      // gorge jump
        {MAT_DESERT_SAND,{.62f,.46f,.34f},2.6f},      // mine shaft
    };
    const Deck* decks=canyon?sandDecks:snowDecks;
    const Vec3 shoulder=canyon?Vec3(1.20f,1.05f,.80f):Vec3(1.25f,1.75f,2.30f);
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
            const Deck& deck=decks[id];
            // Centre wear band + polished lanes, like the main deck: three
            // strips across, tint noise along the route.
            const float vary=.94f+.11f*lvNoise3(d*.014f,float(id)*2.3f,0,43);
            const float bands[4]={-w,-w*.38f,w*.38f,w};
            for(int i=0;i<3;++i){
                const float f=i==1?1.03f:.86f;
                const Vec3 P00=a.pos+ar*bands[i]+Vec3(0,.085f,0);
                const Vec3 P01=b.pos+br*(bands[i]/w*b.halfWidth)+Vec3(0,.085f,0);
                const Vec3 P11=b.pos+br*(bands[i+1]/w*b.halfWidth)+Vec3(0,.085f,0);
                const Vec3 P10=a.pos+ar*bands[i+1]+Vec3(0,.085f,0);
                strip(k,deck.mat,P00,P01,P11,P10,deck.tint*f*vary,
                      bands[i]/deck.tile,bands[i+1]/deck.tile,d/deck.tile,(d+3)/deck.tile);
            }
            for(int sign:{-1,1}){
                if(inset<18&&sign!=r.side)continue;
                paintStrip(k,a,b,sign*(w-.52f),sign*(w-.34f),.098f,
                           paintWhite*(.84f+.14f*lvNoise3(d*.03f,float(sign),0,11)),d);
            }
            const Mat4 f=frame(a);
            auto block=[&](int mat,Vec3 p,Vec3 size,Vec3 color,float uv=2.4f){
                k.boxM(mat,f*Mat4::translation(p),size,color,uv);};
            if(id==lake){
                strip(k,MAT_ASPHALT,A-ar*1.8f,B-br*1.8f,B,A,shoulder*vary,
                      -(w+1.8f)/3.4f,-w/3.4f,d/3.4f,(d+3)/3.4f);
                strip(k,MAT_ASPHALT,D,C,C+br*1.8f,D+ar*1.8f,shoulder*vary,
                      w/3.4f,(w+1.8f)/3.4f,d/3.4f,(d+3)/3.4f);
                if(segment%4==0)
                    paintStroke(k,A+Vec3(0,.025f,0),b.pos+Vec3(0,.12f,0),.09f,paintWhite*1.05f);
            }
            if(segment%6==0)for(int side:{-1,1})
                paintStroke(k,a.pos+ar*(side*1.35f)+Vec3(0,.10f,0),
                            b.pos+Vec3(0,.10f,0),.17f,paintTeal);
            for(int sign:{-1,1}){
                if(inset<39&&sign!=r.side)continue;
                const Vec3 from=sign<0?A:D,to=sign<0?B:C;
                k.tube(MAT_METAL,from+Vec3(0,.52f,0),to+Vec3(0,.52f,0),.11f,segment%4?dark:gold,false,6);
                if(segment%2==0)block(MAT_CONCRETE,{w*sign,.56f,0},{.16f,1.1f,.18f},
                                      (segment/2)%2?paintRed:paintWhite,8);
                if(inset<42)continue;
                if(id==timber){
                    block(MAT_WOOD,{sign*w,2.5f,0},{.36f,5,.35f},{.72f,.52f,.36f},1.6f);
                    if(segment%2==0)k.tube(MAT_WOOD,from+Vec3(0,1,0),to+Vec3(0,4.5f,0),.13f,{.62f,.42f,.26f},false,6);
                }else if(id==tunnel){
                    block(MAT_CONCRETE,{sign*(w+.4f),2.45f,0},{.8f,5,3.4f},
                          Vec3(.52f,.57f,.62f)*vary,2.2f);
                    block(MAT_CONCRETE,{sign*w,1.15f,0},{.09f,.18f,3.05f},
                          segment%4?paintGold:paintBlack,8);
                    k.tube(MAT_METAL,from+Vec3(0,3.65f,0),to+Vec3(0,3.65f,0),.22f,{.58f,.28f,.15f},false,8);
                }else if(id==pass&&segment%3==0){
                    k.ellipsoid(theme.bankMat,Mat4::translation(from+ar*sign*1.9f-Vec3(0,2,0)),{2,3.2f,3.5f},canyon?Vec3(.80f,.48f,.32f):snow,9,5,.12f,segment+91,3);
                }
            }
            if(inset>42&&(id==tunnel||id==timber)){
                block(id==tunnel?MAT_CONCRETE:MAT_WOOD,{0,4.8f,0},{2*w+1,.35f,3.35f},
                      id==timber?Vec3(.78f,.58f,.40f):Vec3(.30f,.36f,.42f),2.2f);
                if(segment%3==0){
                    block(MAT_CONCRETE,{0,4.55f,0},{3,.13f,.42f},paintTeal,8);
                    k.glowPool(a.pos+Vec3(0,.11f,0),3.6f,Vec3(.02f,.23f,.21f),10);
                }
            }
            if((id==roof||id==pass)&&(a.pos.y>0||b.pos.y>0)){
                // Build each wall up to the sloped deck itself. Horizontal
                // box tops would poke through the ramps like steps.
                const Vec3 wall=(id==roof?Vec3(.34f,.38f,.44f):Vec3(.56f,.52f,.46f))*vary;
                const Vec3 downA(0,A.y+.1f,0),downB(0,B.y+.1f,0);
                strip(k,MAT_CONCRETE,A-downA,B-downB,B,A,wall,0,1,d/2.4f,(d+3)/2.4f);
                strip(k,MAT_CONCRETE,D,C,C-downB,D-downA,wall,0,1,d/2.4f,(d+3)/2.4f);
                if(id==roof&&a.pos.y>3)for(int side:{-1,1})
                    block(MAT_CONCRETE,{side*w,-1.35f,0},{.10f,1.04f,2.3f},
                          segment%4?paintGold:paintBlack,8);
            }
        }
    }
    for(int i=0;i<circuit::def().crossings;++i)crossing(k,i);
}
