#include "death_race_level.h"
#include "death_race_game.h"
#include "death_race_rush.h"
#include <cmath>
#include <utility>

// CHRISTMAS CIRCUIT surface treatment.
//
// The road used to be one MAT_GROUND (dirt) ribbon tinted blue-grey, with
// MAT_METAL ice, tube "paint" and flat MAT_WHITE markings: MAT_WHITE has a
// blank albedo, so every marking read as untextured vertex colour. The
// circuit now reuses the same material system as the polished maps:
//   * MAT_ASPHALT for the deck (scanned PBR set when present, otherwise the
//     procedural aggregate/crack/oil generator in tex_gen.cpp), laid as
//     lateral bands so the driven lanes polish dark, the centre stays dusty
//     and the edges collect snow residue, all with continuous metre UVs and
//     low-frequency tint noise so the tile never reads as a grid;
//   * painted markings/kerbs in MAT_CONCRETE with HDR paint tints, which
//     gives the paint the concrete grain, speckle and wear instead of a
//     flat fill (UVs are kept in the graffiti-free corner of that texture);
//   * MAT_GROUND gravel runoff inside a packed-snow outer shoulder.
// Everything is static geometry built once; no new texture sets are loaded.

namespace {
Vec3 roadRight(const DeathRaceTrackPoint& p){return {-p.tangent.z,0,p.tangent.x};}
Vec3 roadPoint(float d,float side,float lift=.10f){
    const auto road=deathRaceTrackAt(d);
    return road.pos+roadRight(road)*side+Vec3(0,lift,0);
}
float yawOf(const DeathRaceTrackPoint& p){return std::atan2(-p.tangent.x,-p.tangent.z);}

// Paint tints over the concrete albedo (mean ~0.42): >1 values are the
// established HDR-tint convention (cf. street paintY 1.25).
const Vec3 paintWhite(1.60f,1.62f,1.60f),paintRed(1.48f,.50f,.44f),
           paintYellow(1.52f,1.20f,.60f),paintBlack(.20f,.21f,.23f),
           paintTeal(.30f,.95f,.88f),paintBlue(.42f,.72f,1.25f);

// One ribbon quad between lateral offsets s0<s1 on segment a->b. UVs are in
// metres/tile so texture density is constant whatever the road width does.
void ribbon(LevelKit& k,int mat,const DeathRaceTrackPoint& a,const DeathRaceTrackPoint& b,
            float s0,float s1,float lift0,float lift1,float tile,Vec3 tint,float v0,float v1){
    if(s0>s1){std::swap(s0,s1);std::swap(lift0,lift1);}
    const Vec3 ar=roadRight(a),br=roadRight(b);
    const Vec3 P00=a.pos+ar*s0+Vec3(0,lift0,0),P01=b.pos+br*s0+Vec3(0,lift0,0);
    const Vec3 P11=b.pos+br*s1+Vec3(0,lift1,0),P10=a.pos+ar*s1+Vec3(0,lift1,0);
    // Negative tile: paint UVs in the graffiti-free corner of the concrete
    // texture (kerbs), instead of lateral-metre UVs.
    const float u0=tile>0?s0/tile:.05f,u1=tile>0?s1/tile:.05f+(s1-s0)/8.f;
    k.mesh(mat).addQuad(P10,P11,P01,P00,normalize(cross(P11-P10,P01-P10)),
        {u1,v0},{u1,v1},{u0,v1},{u0,v0},tint);
}
// Painted strip: same ribbon, but UVs parked in the clean corner of the
// concrete texture (u<0.2 avoids its graffiti tag) at a fine grain scale.
void paintStrip(LevelKit& k,const DeathRaceTrackPoint& a,const DeathRaceTrackPoint& b,
                float s0,float s1,float lift,Vec3 tint,float d0,float d1){
    if(s0>s1)std::swap(s0,s1);
    const Vec3 ar=roadRight(a),br=roadRight(b);
    const Vec3 P00=a.pos+ar*s0+Vec3(0,lift,0),P01=b.pos+br*s0+Vec3(0,lift,0);
    const Vec3 P11=b.pos+br*s1+Vec3(0,lift,0),P10=a.pos+ar*s1+Vec3(0,lift,0);
    const float u0=.05f,u1=.05f+std::fabs(s1-s0)/8.f;
    k.mesh(MAT_CONCRETE).addQuad(P10,P11,P01,P00,normalize(cross(P11-P10,P01-P10)),
        {u1,d0/8},{u1,d1/8},{u0,d1/8},{u0,d0/8},tint);
}
// Free-form flat paint stroke between two road-space points (chevrons).
void paintStroke(LevelKit& k,Vec3 from,Vec3 to,float width,Vec3 tint){
    Vec3 dir=to-from;dir.y=0;const float len=length(dir);if(len<.01f)return;dir=dir/len;
    const Vec3 side(-dir.z,0,dir.x);
    const Vec3 P00=from-side*width*.5f,P01=to-side*width*.5f;
    const Vec3 P11=to+side*width*.5f,P10=from+side*width*.5f;
    k.mesh(MAT_CONCRETE).addQuad(P10,P11,P01,P00,{0,1,0},
        {.05f+width/8,0},{.05f+width/8,len/8},{.05f,len/8},{.05f,0},tint);
}
// Painted chevrons (non-colliding): apex toward `apexSide` for bend warning,
// or apex forward at the centre for the narrow-section merge.
void paintChevron(LevelKit& k,float d,float apexSide,bool forward){
    if(forward){
        const Vec3 apex=roadPoint(d+3,0,.075f);
        for(int side:{-1,1})paintStroke(k,roadPoint(d-3,side*3.5f,.075f),apex,.42f,paintRed);
    }else{
        const Vec3 apex=roadPoint(d,apexSide,.075f);
        const float tail=apexSide-7*(apexSide>0?1:-1);
        paintStroke(k,roadPoint(d-4,tail,.075f),apex,.42f,paintRed);
        paintStroke(k,apex,roadPoint(d+4,tail,.075f),.42f,paintRed);
    }
}
// Trackside chevron board: dark panel, white border, red chevrons pointing
// toward the inside of the bend (apexSide sign), on two posts.
void chevronBoard(LevelKit& k,float d,int side,int apexSign){
    const auto road=deathRaceTrackAt(d);
    const Mat4 f=Mat4::translation(road.pos+roadRight(road)*(side*(road.halfWidth+4.1f)))
                *Mat4::rotationY(yawOf(road));
    for(float x:{-.85f,.85f})
        k.boxM(MAT_METAL,f*Mat4::translation({x,.75f,0}),{.09f,1.5f,.09f},{.22f,.26f,.30f},1);
    k.boxM(MAT_CONCRETE,f*Mat4::translation({0,1.95f,0}),{2.5f,1.15f,.10f},paintBlack,8);
    k.boxM(MAT_CONCRETE,f*Mat4::translation({0,1.95f,.065f}),{2.34f,.99f,.03f},paintWhite,8);
    k.boxM(MAT_CONCRETE,f*Mat4::translation({0,1.95f,.085f}),{2.18f,.83f,.03f},paintBlack,8);
    for(int i=-1;i<=1;++i)for(int arm:{-1,1})
        k.boxM(MAT_CONCRETE,f*Mat4::translation({i*.62f,1.95f+arm*.20f,.11f})
               *Mat4::rotationZ(apexSign*arm*.72f),{.62f,.17f,.03f},paintRed,8);
}
// Painted tyre stack (visual only; placed behind the barrier line).
void tyreStack(LevelKit& k,Vec3 base,int seed){
    for(int i=0;i<3;++i){
        const int pick=(seed+i)%3;
        const int mat=pick==2?MAT_RUBBER:MAT_CONCRETE;
        const Vec3 tint=pick==0?paintRed:pick==1?paintWhite:Vec3(.10f,.105f,.11f);
        k.torus(mat,Mat4::translation(base+Vec3(0,.17f+i*.31f,0)),.30f,.155f,tint,14,7,3);
    }
}
void tyreCluster(LevelKit& k,float d,int side,int seed){
    const auto road=deathRaceTrackAt(d);
    const Vec3 c=road.pos+roadRight(road)*(side*(road.halfWidth+3.9f));
    const Vec3 along=road.tangent,across=roadRight(road)*float(side);
    tyreStack(k,c,seed);
    tyreStack(k,c+along*.95f+across*.25f,seed+1);
    tyreStack(k,c-along*.95f+across*.25f,seed+2);
    tyreStack(k,c+across*.85f,seed+3);
}
// Edge chicane: jersey barriers protruding from one shoulder. The inner
// face sits at |side| 4.3, so the +-2.6 driving lanes (and the corridor
// test) stay clear while the edge lane must lift or move over; the gap
// behind the barrier is too narrow to sneak through on the shoulder.
void chicane(LevelKit& k,float d,float side,bool crates,int clusterSide=0){
    for(float along:{-3.f,0.f,3.f}){
        const auto road=deathRaceTrackAt(d+along);
        const Vec3 base=road.pos+roadRight(road)*(side*6.1f);
        k.jersey(base,yawOf(road)+PI*.5f,3.6f);
        // Red/white paint band on the traffic face of each jersey.
        const Mat4 m=Mat4::translation(base+Vec3(0,.62f,0))*Mat4::rotationY(yawOf(road));
        k.boxM(MAT_CONCRETE,m*Mat4::translation({-side*.30f,0,0}),{.05f,.30f,3.3f},
               along==0?paintRed:paintWhite,8);
    }
    if(crates)for(float along:{-2.6f,2.6f}){
        const auto road=deathRaceTrackAt(d+along);
        k.crate(road.pos+roadRight(road)*(side*8.8f)+Vec3(0,.75f,0),1.5f,yawOf(road),true);
    }
    if(crates){
        const auto road=deathRaceTrackAt(d);
        k.crate(road.pos+roadRight(road)*(side*8.8f)+Vec3(0,2.15f,0),1.3f,yawOf(road)+.3f,false);
    }
    tyreCluster(k,d+7.5f,clusterSide?clusterSide:int(side),int(d)%7);
}
// Start/finish grandstand on the infield straight: stepped concrete tiers,
// painted seat rows, roof on posts, checker banner. Visual mass behind the
// barrier; one yawed collider block keeps the footprint honest.
void grandstand(LevelKit& k,float d,int side){
    const auto road=deathRaceTrackAt(d);
    const float yaw=yawOf(road);
    const Mat4 f=Mat4::translation(road.pos)*Mat4::rotationY(yaw);
    const float base=side*(road.halfWidth+6.2f);
    auto box=[&](int mat,Vec3 p,Vec3 s,Vec3 tint,float uv=2.4f){
        k.boxM(mat,f*Mat4::translation(p),s,tint,uv);};
    box(MAT_CONCRETE,{base+side*3.4f,.25f,0},{8.6f,.5f,36},{.55f,.58f,.62f},2.2f);
    for(int row=0;row<6;++row){
        const float x=base+side*(.8f+row*1.15f),top=.9f+row*.62f;
        box(MAT_CONCRETE,{x,top*.5f,0},{1.2f,top,34},
            Vec3(.60f,.63f,.67f)*(.92f+.05f*row),2.2f);
        // Seat strip on the front lip of each tier, alternating colours.
        box(MAT_CONCRETE,{x-side*.42f,top+.07f,0},{.42f,.14f,33.6f},
            row%2?paintBlue:paintRed,8);
        // Aisle breaks so the rows do not read as one slab.
        for(float z:{-11.f,0.f,11.f})
            box(MAT_CONCRETE,{x,top+.02f,z},{1.24f,.06f,1.1f},{.42f,.45f,.49f},2.2f);
    }
    const float back=base+side*7.6f;
    box(MAT_CONCRETE,{back,2.6f,0},{.5f,5.2f,34},{.50f,.54f,.59f},2.2f);
    for(float z:{-16.f,-5.4f,5.4f,16.f}){
        const Vec3 foot=f.transformPoint({back-side*.5f,0,z});
        k.tube(MAT_METAL,foot,foot+Vec3(0,7.6f,0),.13f,{.24f,.28f,.32f},false,8);
    }
    box(MAT_METAL,{base+side*3.6f,7.75f,0},{9.6f,.22f,36.5f},{.30f,.36f,.42f},2);
    box(MAT_CONCRETE,{base-side*.9f,7.35f,0},{.18f,.85f,36.5f},paintBlack,8);
    for(int i=0;i<36;++i)  // checker banner along the roof fascia
        box(MAT_CONCRETE,{base-side*1.02f,7.35f,-17.5f+i+.5f},{.06f,.7f,1},
            i%2?paintWhite:paintBlack,8);
    box(MAT_CONCRETE,{base-side*.4f,.85f,0},{.16f,1.1f,34},paintWhite,8);
    for(int i=0;i<17;++i)
        box(MAT_CONCRETE,{base-side*.5f,.85f,-16.f+i*2},{.06f,.8f,1.5f},
            i%2?paintRed:paintBlue,8);
    const Vec3 centre=f.transformPoint({base+side*3.4f,2.2f,0});
    k.colYawChunks(centre,{8.6f,4.4f,36},yaw,6,2);
}
}

const RaceTheme& raceTheme(){
    static const RaceTheme snow{{.74f,.77f,.82f},{.82f,.87f,.95f},{.88f,.98f,1.08f},
        MAT_GROUND,MAT_WHITE,MAT_WHITE,{1.02f,.94f,.82f},{.80f,.87f,.97f},{.79f,.87f,.94f}};
    static const RaceTheme sand{{.86f,.78f,.66f},{1.05f,.86f,.62f},{1.30f,1.24f,1.12f},
        MAT_DESERT_SAND,MAT_DESERT_SAND,MAT_DESERT_SAND,{.95f,.78f,.58f},{1.08f,.92f,.68f},{1.05f,.86f,.60f}};
    return circuit::active()==circuit::CANYON?sand:snow;
}
int deathRaceMapId(){const auto* map=mapDefByKey("death_race");return map?map->id:-1;}
int deathRaceCanyonMapId(){const auto* map=mapDefByKey("death_race_canyon");return map?map->id:-1;}
bool isDeathRaceMap(int map){return map>=0&&(map==deathRaceMapId()||map==deathRaceCanyonMapId());}
void buildDeathRaceLayout(LevelKit& k){
    circuit::activate(circuit::CHRISTMAS);
    buildChristmasSnowLayout(k,true,true);
    buildDeathRaceRoad(k);
}
void buildDeathRaceRoad(LevelKit& k){
    const auto& theme=raceTheme();
    const float length=deathRaceTrackLength();
    // Trackside furniture was placed by distance on the winter lap; keep the
    // same lap fractions on any other circuit.
    float lapScale=1;{circuit::Scope winter(circuit::CHRISTMAS);const float base=deathRaceTrackLength();lapScale=length/base;}
    // Asphalt circuit cut through the snow valley. Segment length and deck
    // heights are unchanged from the snow-road version, so suspension,
    // shoulder drag and gate logic see exactly the same geometry.
    const float seg=2.5f,tile=5.0f; // existing maps: asphalt tile 4-7m (dock 5)
    for(float d=0;d<length;d+=seg){
        const int si=int(d/seg+.5f);
        auto a=deathRaceTrackAt(d),b=deathRaceTrackAt(std::min(length-.001f,d+seg));
        if(d+seg>=length)b=deathRaceTrackAt(0);
        const Vec3 ar=roadRight(a),br=roadRight(b);
        const float hw=a.halfWidth,hwB=b.halfWidth;
        // Ice blend sampled either side so the frozen sections feather in
        // instead of switching material on one segment boundary.
        float ice=0;
        for(float at:{d-5.f,d+seg*.5f,d+seg+5.f})
            ice+=deathRaceSurface(deathRaceTrackAt(at).pos)==1?1.f:0.f;
        ice/=3.f;
        // Tar-patch repairs: whole-width darker blocks on a coarse hash.
        const float patch=hashf(unsigned(int(d/17.5f))*2654435761u)<.16f?.76f:1.f;
        const float wear=.94f+.11f*lvNoise3(d*.011f,3.7f,0,41);
        // Lateral bands: dusty centre, polished tyre lanes at +-2.6, dirty
        // outer aprons with snow residue at the very edge.
        const float bounds[]={-hw,-7.2f,-5.6f,-4.05f,-3.15f,-2.05f,-1.15f,
                              1.15f,2.05f,3.15f,4.05f,5.6f,7.2f,hw};
        for(int i=0;i+1<int(sizeof(bounds)/sizeof(bounds[0]));++i){
            const float s0=bounds[i],s1=bounds[i+1];
            if(s1<=-hw||s0>=hw||s1-s0<.05f)continue;
            const float c=std::fabs((s0+s1)*.5f);
            float f=c<1.15f?1.0f:c<2.05f?.96f:c<3.15f?.87f:c<4.05f?.96f:c<5.6f?.93f:.90f;
            f*=wear*patch*(.96f+.07f*lvNoise3(d*.02f,float(i)*1.37f,0,97));
            Vec3 tint=theme.road*f; // dock asphalt tint .78/.80/.84
            if(c>4.05f)tint=lerp(tint,theme.dusting*f,.30f); // snow or sand dusting
            // Frozen asphalt: same aggregate/crack texture, lifted blue.
            tint=lerp(tint,theme.slick*f,ice);
            // Band edges follow each end's own half width.
            const float e0a=s0<=-hw+.01f?-hw:s0,e1a=s1>=hw-.01f?hw:s1;
            const float e0b=s0<=-hw+.01f?-hwB:s0,e1b=s1>=hw-.01f?hwB:s1;
            const Vec3 P00=a.pos+ar*e0a+Vec3(0,.055f,0),P01=b.pos+br*e0b+Vec3(0,.055f,0);
            const Vec3 P11=b.pos+br*e1b+Vec3(0,.055f,0),P10=a.pos+ar*e1a+Vec3(0,.055f,0);
            const Vec2 uv10{e1a/tile,d/tile},uv11{e1b/tile,(d+seg)/tile},uv01{e0b/tile,(d+seg)/tile},uv00{e0a/tile,d/tile};
            const Vec3 n0=cross(P11-P10,P01-P10),n1=cross(P01-P10,P00-P10);
            auto& road=k.mesh(MAT_ASPHALT);
            if(n0.y>0&&n1.y>0){road.addQuad(P10,P11,P01,P00,normalize(n0),uv10,uv11,uv01,uv00,tint);continue;}
            // The inside of a hairpin folds over itself: keep only the half that
            // still faces up, lit by its own normal. Neighbours cover the rest.
            const auto half=[&](const Vec3& a,const Vec3& b,const Vec3& c,Vec3 n,const Vec2& ua,const Vec2& ub,const Vec2& uc){
                if(n.y<=0)return;
                n=normalize(n);const unsigned base=(unsigned)road.vertices.size();
                road.vertices.push_back({a,n,ua,tint});road.vertices.push_back({b,n,ub,tint});road.vertices.push_back({c,n,uc,tint});
                road.indices.insert(road.indices.end(),{base,base+1,base+2});
            };
            half(P10,P11,P01,n0,uv10,uv11,uv01);half(P10,P01,P00,n1,uv10,uv01,uv00);
        }
        // Skid marks through the bends: dark wheel tracks whose strength
        // follows the actual curvature of the centreline.
        const Vec3 t0=deathRaceTrackAt(d-6).tangent,t1=deathRaceTrackAt(d+seg+6).tangent;
        const float curve=std::fabs(std::atan2(t0.x*t1.z-t0.z*t1.x,t0.x*t1.x+t0.z*t1.z));
        if(curve>.030f&&ice<.5f){
            const float dark=clampf(.78f-curve*2.6f,.42f,.72f);
            for(float s:{-3.7f,-1.5f,1.5f,3.7f})
                if(std::fabs(s)+.2f<hw)
                    paintStrip(k,a,b,s-.16f,s+.16f,.068f,
                               Vec3(.16f,.165f,.18f)*(dark/.6f),d,d+seg);
        }
        // Centre dashes (worn yellow-white) and solid edge lines.
        if(si%2==0&&d>8&&d<length-8)
            paintStrip(k,a,b,-.075f,.075f,.068f,
                       paintYellow*(.78f+.20f*hashf(unsigned(si)*40503u)),d,d+seg);
        for(int side:{-1,1}){
            const bool open=circuit::opening(d,side);
            if(!open){
                const float scuff=hashf(unsigned(si*2+(side>0)) *2246822519u)<.10f?.55f:1.f;
                paintStrip(k,a,b,side*(hw-.58f),side*(hw-.43f),.068f,
                           paintWhite*scuff*(.86f+.12f*lvNoise3(d*.03f,float(side),0,7)),d,d+seg);
                // Red/white kerb: sloped painted band plus outer skirt.
                const Vec3 kerb=(int(d/1.25f)%2?paintRed:paintWhite)*
                                (.88f+.10f*hashf(unsigned(si*3+(side>0))*3266489917u));
                ribbon(k,MAT_CONCRETE,a,b,side*hw,side*(hw+.87f),.075f,.045f,-8,
                       kerb,.05f+d/8,.05f+(d+seg)/8);
                ribbon(k,MAT_CONCRETE,a,b,side*(hw+.87f),side*(hw+.90f),.045f,.012f,-8,
                       kerb*.72f,.05f+d/8,.05f+(d+seg)/8);
            }
            // Runoff: gravel trap inside, packed snow outside, with dirt
            // patches churned through the snow on a coarse hash.
            const float g0=open?hw:hw+.90f;
            const float gVar=.90f+.18f*lvNoise3(d*.017f,float(side)*2.9f,0,53);
            ribbon(k,theme.runoffMat,a,b,side*g0,side*(hw+1.78f),.040f,.038f,2.6f,
                   theme.runoff*gVar,d/2.6f,(d+seg)/2.6f);
            const bool churned=hashf(unsigned(int(d/12.5f)*2+(side>0))*668265263u)<.22f;
            const Vec3 snowTint=churned?Vec3(.62f,.60f,.58f)
                :theme.outer*(.92f+.13f*lvNoise3(d*.013f,float(side)*4.1f,0,61));
            ribbon(k,churned?theme.runoffMat:theme.outerMat,a,b,side*(hw+1.78f),side*(hw+2.6f),
                   .038f,.034f,2.7f,snowTint,d/2.7f,(d+seg)/2.7f);
            // Cat's-eye reflectors on the edge line, alternating sides.
            if(!open&&si%8==(side>0?0:4)){
                const Mat4 m=Mat4::translation(a.pos+ar*(side*(hw-.51f))+Vec3(0,.085f,0))
                            *Mat4::rotationY(yawOf(a));
                k.boxM(MAT_CONCRETE,m,{.13f,.035f,.20f},Vec3(1.7f,.95f,.38f),8);
            }
        }
        // Oil/rubber stains: flattened dark blobs in the driving lanes.
        if(si%37==13){
            const float s=(si/37)%2?2.6f:-2.6f;
            k.ellipsoid(MAT_ASPHALT,
                Mat4::translation(a.pos+ar*s+Vec3(0,.045f,0))*Mat4::rotationY(yawOf(a)),
                {1.05f,.035f,2.3f},Vec3(.42f,.43f,.46f),12,5,.16f,unsigned(si),2);
        }
        if(a.pos.y>0||b.pos.y>0){
            // Elevated deck sides: concrete retaining walls with panel
            // variation and a red/white warning stripe under the kerb.
            for(int side:{-1,1}){
                const Vec3 topA=a.pos+ar*(side*(hw+2.6f))+Vec3(0,.04f,0);
                const Vec3 topB=b.pos+br*(side*(hwB+2.6f))+Vec3(0,.04f,0);
                const Vec3 botA=topA-Vec3(0,topA.y+.1f,0),botB=topB-Vec3(0,topB.y+.1f,0);
                const Vec3 wall=Vec3(.58f,.62f,.67f)*(.90f+.16f*lvNoise3(d*.02f,float(side),0,71));
                auto& sides=k.mesh(MAT_CONCRETE);
                if(side>0)sides.addQuad(botA,botB,topB,topA,ar,
                    {d/2.4f,topA.y/2.4f},{(d+seg)/2.4f,topB.y/2.4f},{(d+seg)/2.4f,0},{d/2.4f,0},wall);
                else sides.addQuad(topA,topB,botB,botA,-ar,
                    {d/2.4f,0},{(d+seg)/2.4f,0},{(d+seg)/2.4f,topB.y/2.4f},{d/2.4f,topA.y/2.4f},wall);
            }
        }
        if(ice>.4f&&si%4==0)for(int side:{-1,1})
            paintStroke(k,a.pos+ar*(side*2.f)+Vec3(0,.075f,0),
                        b.pos+ar*(side*3.f)+Vec3(0,.075f,0),.07f,paintWhite*1.05f);
        if(si%2==0)for(int side:{-1,1}){const Vec3 bank=a.pos+ar*(side*(hw-.8f));if(deathRaceSurface(bank)==2)
            k.ellipsoid(theme.bankMat,Mat4::translation(bank+Vec3(0,.06f,0))*Mat4::rotationY(yawOf(a)),{1.9f,.32f,2.7f},theme.bank,12,6,.07f,si,3);}
        // Barrier wall: weathered concrete blocks, snow cap, alternating
        // red/white traffic stripe, rubber scuff band at car height.
        if(si%2==0)for(int side:{-1,1}){
            if(circuit::opening(d,side))continue;
            const Vec3 at=a.pos+ar*(side*(hw+2.75f));
            const Mat4 m=Mat4::translation(at+Vec3(0,.60f,0))*Mat4::rotationY(yawOf(a));
            const float v=.90f+.16f*lvNoise3(d*.015f,float(side)*3.3f,0,83);
            k.boxM(MAT_CONCRETE,m,{.40f,1.2f,4.9f},Vec3(.62f,.66f,.71f)*v,2.2f);
            k.boxM(MAT_CONCRETE,m*Mat4::translation({0,.61f,0}),{.48f,.10f,4.92f},paintWhite*.92f,4);
            k.boxM(MAT_CONCRETE,m*Mat4::translation({-side*.215f,.22f,0}),{.025f,.18f,2.4f},
                   (si/2)%2?paintRed:paintWhite,8);
            k.boxM(MAT_RUBBER,m*Mat4::translation({-side*.21f,-.34f,0}),{.02f,.26f,4.7f},
                   {.10f,.105f,.11f},2);
            if(si%4==0)
                k.boxM(MAT_METAL,m*Mat4::translation({0,.08f,2.48f}),{.20f,1.36f,.20f},
                       {.26f,.30f,.34f},1);
        }
    }
    buildCircuitBranches(k);
    // Slalom edge chicanes on the straights (alternating sides, always
    // opposite or clear of the branch merge on that stretch), painted
    // chevrons before both bends and the narrow section, and the main-road
    // boost pads. Placements avoid gates/forks/ramps/rail crossings.
    const float z=lapScale;
    if(circuit::active()==circuit::CANYON){
        // The canyon S-bends: barriers only on its straight stretches, on the
        // side away from any side road, so the racing line never meets one.
        for(float d:{275.f,445.f,780.f,1205.f,1340.f,1690.f,1910.f})chicane(k,d,1,int(d)%2==0);
    }else{
        chicane(k,300,1,true);chicane(k,660,1,true);chicane(k,850,-1,false,1);
        chicane(k,980,-1,true);chicane(k,1450,1,true);chicane(k,1580,-1,false,1);
        chicane(k,2050,1,true);
    }
    for(float d:{length-230,length-180,length-130,935.f*z,985.f*z,1035.f*z})paintChevron(k,d,3.6f,false);
    for(float d:{398.f,428.f,458.f})paintChevron(k,d*z,0,true);
    chevronBoard(k,length-165,-1,1);chevronBoard(k,length-115,-1,1);
    chevronBoard(k,975*z,-1,1);chevronBoard(k,1025*z,-1,1);
    for(const auto& pad:circuit::boostPads()){
        const auto road=deathRaceTrackAt(pad.distance);
        const Mat4 m=Mat4::translation(road.pos)*Mat4::rotationY(yawOf(road));
        k.boxM(MAT_CONCRETE,m*Mat4::translation({pad.side,.09f,0}),{3.4f,.06f,8},paintTeal*.55f,8);
        k.boxM(MAT_CONCRETE,m*Mat4::translation({pad.side,.125f,0}),{3.0f,.015f,7.6f},paintBlack,8);
        const Vec3 apex=roadPoint(pad.distance+3,pad.side,.145f);
        for(int side:{-1,1})
            paintStroke(k,roadPoint(pad.distance-3,pad.side+side*1.2f,.145f),apex,.30f,paintYellow);
        for(int side:{-1,1})
            paintStroke(k,roadPoint(pad.distance-4,pad.side+side*1.65f,.145f),
                        roadPoint(pad.distance+4,pad.side+side*1.65f,.145f),.16f,paintTeal);
    }
    // Direction signs: dark boards with a white border and painted arrows.
    for(float u:{.237f,.602f}){const auto road=deathRaceTrackAt(length*u);
        for(int side:{-1,1}){const Mat4 sign=Mat4::translation(road.pos+roadRight(road)*(side*(road.halfWidth+3.1f))+Vec3(0,2.5f,0))*Mat4::rotationY(yawOf(road));
            k.boxM(MAT_METAL,sign*Mat4::translation({0,-1.25f,0}),{.07f,2.5f,.07f},{.25f,.3f,.34f});
            k.boxM(MAT_CONCRETE,sign,{1.4f,.85f,.1f},paintBlue,8);
            k.boxM(MAT_CONCRETE,sign*Mat4::translation({0,0,.06f}),{1.24f,.69f,.03f},paintWhite,8);
            k.boxM(MAT_CONCRETE,sign*Mat4::translation({0,0,.08f}),{1.10f,.55f,.03f},paintBlue,8);
            for(int i=-1;i<=1;++i)k.boxM(MAT_CONCRETE,sign*Mat4::translation({i*.3f,0,.11f})*Mat4::rotationZ(.3f),{.07f,.42f,.02f},paintWhite,8);
        }}
    // Floodlight masts at the start and three spread points (existing
    // lamp/glow system; yaw faces the panel across the track).
    for(auto [d,side]:{std::pair{60.f,-1},{length*.30f,1},{length*.52f,-1},{length*.80f,1}}){
        const auto road=deathRaceTrackAt(d);
        const Vec3 base=road.pos+roadRight(road)*(side*(road.halfWidth+4.4f));
        const Vec3 toward=roadRight(road)*float(-side);
        k.floodMast(base,9.5f,std::atan2(toward.x,toward.z),{.85f,.92f,1.05f});
    }
    grandstand(k,26,1);
    tyreCluster(k,-14,1,3);tyreCluster(k,-14,-1,5);
    for(int gate=0;gate<DEATH_RACE_GATES;gate++){
        const auto p=deathRaceTrackAt(length*gate/DEATH_RACE_GATES);const Vec3 right=roadRight(p);
        const float width=p.halfWidth+3.1f;
        for(int side:{-1,1}){
            // A post never stands in a side road: push it beyond the far kerb.
            const float at=length*gate/DEATH_RACE_GATES;float out=width;
            for(int i=0;i<circuit::routeCount;++i){const auto& lane=circuit::routes()[i];
                if(lane.side!=side||at<lane.begin||at>lane.end)continue;
                const float centre=lerpf(6.4f,lane.offset,circuit::spread(i,at));
                if(std::fabs(out-centre)<lane.halfWidth+.6f)out=centre+lane.halfWidth+.9f;}
            const Vec3 foot=p.pos+right*(side*out);
            if(out>width)k.tube(MAT_METAL,p.pos+right*(side*width)+Vec3(0,6,0),foot+Vec3(0,6,0),.13f,{.25f,.29f,.34f},false,10);
            k.tube(MAT_METAL,foot,foot+Vec3(0,6,0),.18f,{.20f,.24f,.27f},false,10);
            k.box(MAT_CONCRETE,foot+Vec3(0,.3f,0),{1,.6f,1},{.55f,.59f,.64f},false,2.2f);
            k.cyl(MAT_WHITE,foot+Vec3(0,5.7f,0),.24f,.36f,gate==0?Vec3(1.9f,.62f,.42f):Vec3(.50f,1.15f,1.55f),false,12);
            // Painted post base band in the gate colour.
            k.cyl(MAT_CONCRETE,foot+Vec3(0,.62f,0),.21f,.5f,gate==0?paintRed:paintBlue,false,10,8);
        }
        k.tube(MAT_METAL,p.pos-right*width+Vec3(0,6,0),p.pos+right*width+Vec3(0,6,0),.13f,{.25f,.29f,.34f},false,10);
        const Mat4 m=Mat4::translation(p.pos+Vec3(0,5.45f,0))*Mat4::rotationY(yawOf(p));
        k.boxM(MAT_METAL,m,{7,.85f,.15f},{.10f,.15f,.20f},2);
        for(int i=0;i<14;i++)for(int row=0;row<2;row++)for(float face:{-.09f,.09f})
            k.boxM(MAT_CONCRETE,m*Mat4::translation({-3.25f+i*.5f,.20f-row*.40f,face}),
                   {.5f,.40f,.035f},(i+row)%2?paintWhite:paintBlack,8);
        if(gate==0){
            // Checker start/finish band, white line, and painted grid slots
            // staggered behind it (two columns, four rows).
            const auto q=deathRaceTrackAt(0);
            for(int row=0;row<2;row++)for(int i=0;i<16;i++){
                const float s0=-q.halfWidth+i*(2*q.halfWidth/16),s1=-q.halfWidth+(i+1)*(2*q.halfWidth/16);
                const auto a0=deathRaceTrackAt(row*.75f),b0=deathRaceTrackAt((row+1)*.75f);
                paintStrip(k,a0,b0,s0,s1,.072f,(i+row)%2?paintWhite:paintBlack,row*.75f,(row+1)*.75f);
            }
            paintStrip(k,deathRaceTrackAt(-.55f),deathRaceTrackAt(0),-q.halfWidth,q.halfWidth,
                       .070f,paintWhite,0,.55f);
            for(int row=0;row<4;row++)for(int col=0;col<2;col++){
                const float back=7.f+row*8.f+(col?4.f:0.f),c=col?2.6f:-2.6f;
                const auto a0=deathRaceTrackAt(-back-2.6f),b0=deathRaceTrackAt(-back+2.6f);
                paintStrip(k,a0,b0,c-1.25f,c-1.08f,.068f,paintWhite*.9f,0,5.2f);
                paintStrip(k,a0,b0,c+1.08f,c+1.25f,.068f,paintWhite*.9f,0,5.2f);
                paintStrip(k,deathRaceTrackAt(-back+2.45f),deathRaceTrackAt(-back+2.62f),
                           c-1.25f,c+1.25f,.068f,paintWhite*.9f,0,.2f);
            }
        }
    }
}
void buildDeathRaceLevel(Game& g){   // both circuits; the map picks which
    LevelKit k(g.colliders,g.lamps,g.ramps);
    if(g.mapIndex==deathRaceCanyonMapId()){circuit::activate(circuit::CANYON);buildCanyonScenery(k);buildDeathRaceRoad(k);}
    else buildDeathRaceLayout(k);
    k.finish(g.levelMeshes);k.finishGlow(g.glowMesh);
}
namespace {
void defineRaceRules(MapDef& d){
    DeathRaceState race;race.reset(1);PvpRules r;r.deathRaceAuthored=true;r.modeMask=1u<<PVP_DEATH_RACE;r.respawnDelay=2;r.protectTime=1.5f;r.timeLimit[PVP_DEATH_RACE]=r.scoreLimit[PVP_DEATH_RACE]=0;
    for(int t=0;t<2;t++)for(int role=0;role<2;role++){
        const Vec3 pos=deathRaceSeat(race.cars[t],role)-Vec3(0,.55f,0);r.team[t].push_back({pos,race.cars[t].yaw});r.ffa.push_back(r.team[t].back());(t?d.teamB:d.teamA).push_back(pos);d.ffaSpawns.push_back(pos);
    }
    r.fallback=r.ffa;d.playerSpawn=r.ffa.front().pos;for(int i=0;i<9;i++)d.lanSpawns[i]=r.ffa[i%4].pos;pvpRegisterRules(d.id,r);
}
}
void deathRaceDefine(MapDef& d){
    circuit::Scope scope(circuit::CHRISTMAS);
    d.key="death_race";d.name="CHRISTMAS CIRCUIT";d.build=buildDeathRaceLevel;d.bounds={-148,-580,148,575};d.modes=MM_TDM|MM_PRACTICE;
    d.light={{.16f,.22f,.32f},.0012f,normalize(Vec3(-.35f,.79f,-.42f)),{.72f,.81f,.98f},{.34f,.40f,.49f},.7f,false,6,1.f,19,1.2f};
    d.meta={"amb_highrise_wind_height","thumb_christmas","Two combat cars race the snowbound Frostlight valley. Forest bends, village overlooks, ramps and a lit finish line.","race|snow|team|vehicle"};
    defineRaceRules(d);
}
void deathRaceCanyonDefine(MapDef& d){
    circuit::Scope scope(circuit::CANYON);
    d.key="death_race_canyon";d.name="SUNSCORCH CANYON";d.build=buildDeathRaceLevel;d.bounds={-170,-520,170,545};d.modes=MM_TDM|MM_PRACTICE;
    d.light={{.72f,.56f,.40f},.0022f,normalize(Vec3(-.48f,.66f,.34f)),{1.34f,1.16f,.90f},{.34f,.30f,.27f},0.f,false,0,1.f,9,1.f};
    d.meta={"amb_desert_wind_sand","thumb_desert","Mesa switchbacks, a gorge jump and mine shortcuts. A living sandstorm roams the lap and shootable traps wait beside the road.","race|desert|team|vehicle"};
    defineRaceRules(d);
}
