#include "death_race_level.h"
#include "death_race_hazards.h"
#include "death_race_rush.h"
#include <algorithm>
#include <cmath>

// SUNSCORCH CANYON terrain: one sand floor, red rock walls and mesas, scrub,
// a mine head and the water tower that one of the traps brings down. The road
// itself comes from buildDeathRaceRoad, shared with the winter circuit.
namespace {
const Vec3 sand(1.0f,.82f,.58f),rockRed(.78f,.42f,.26f),rockPale(.92f,.62f,.40f),timber(.52f,.34f,.20f),iron(.30f,.27f,.25f);
// Scenery stays well off the road, its branch lanes (up to 22 m out) and traps.
bool clearOfRoad(Vec3 p,float radius){return !deathRaceNearTrack(p,radius+24);}
void mesa(LevelKit& k,Vec3 at,float radius,float height,int seed){
    Vec3 base=at;float r=radius,h=height*.45f;
    for(int tier=0;tier<3;++tier){
        k.ellipsoid(MAT_CONCRETE,Mat4::translation(base+Vec3(0,h*.45f,0))*Mat4::rotationY(seed*1.7f+tier),
                    {r,h*.62f,r*.86f},tier%2?rockPale:rockRed,16,9,.20f,unsigned(seed*7+tier),3.5f);
        base.y+=h*.72f;r*=.72f;h*=.72f;
    }
    k.colBox(at+Vec3(0,height*.4f,0),{radius*1.4f,height*.8f,radius*1.2f});
}
}
void buildCanyonScenery(LevelKit& k){
    k.rngState=0x5CA9u;
    for(int i=0;i<8;++i)for(int j=0;j<24;++j){
        const Vec3 c(-154.f+i*44,-.03f,-498.f+j*44);
        k.plane(MAT_DESERT_SAND,c,44,44,sand*(.92f+.14f*lvNoise3(float(i),float(j),0,17)),6,-.03f);
    }
    // Canyon walls just outside the drivable bounds.
    for(int side:{-1,1}){
        k.colBox({side*166.f,20,12},{6,42,1064});
        for(int j=0;j<30;++j){
            const float z=-505+j*36.f+k.rr(-8,8);
            k.ellipsoid(MAT_CONCRETE,Mat4::translation({side*(172+k.rr(0,9)),k.rr(4,9),z}),{k.rr(12,20),k.rr(16,30),k.rr(20,28)},
                        j%3?rockRed:rockPale,14,9,.24f,unsigned(400+j+side),4.f);
        }
    }
    for(float z:{-516.f,540.f}){
        k.colBox({0,20,z},{338,42,6});
        for(int i=0;i<12;++i)k.ellipsoid(MAT_CONCRETE,Mat4::translation({-165.f+i*30,k.rr(3,8),z+(z<0?-9:9)}),
            {k.rr(18,24),k.rr(14,28),k.rr(12,18)},i%3?rockRed:rockPale,14,9,.24f,unsigned(700+i),4.f);
    }
    // Infield and outfield mesas, then loose rock, cactus and scrub.
    int placed=0;
    for(int i=0;i<400&&placed<26;++i){
        const Vec3 at(k.rr(-150,150),0,k.rr(-490,510));
        const float radius=k.rr(7,19);
        if(!clearOfRoad(at,radius*1.3f))continue;
        mesa(k,at,radius,k.rr(12,34),i);++placed;
    }
    for(int i=0;i<900;++i){
        const Vec3 at(k.rr(-156,156),0,k.rr(-505,525));
        if(i%3==0){const float r=k.rr(.8f,2.4f);if(clearOfRoad(at,r))k.rock(at,{r,r*.7f,r},i%2?rockRed:rockPale,true);}
        else if(i%9==1){if(clearOfRoad(at,1))k.cactus(at,k.rr(2.4f,4.6f));}
        else if(i%9==2){if(clearOfRoad(at,.6f))k.dryShrub(at,k.rr(.7f,1.5f));}
    }
    // Water tower behind its trap: legs, tank and roof, clear of the road.
    {
        const auto zone=hazard::zone(1);const Vec3 right(-zone.tangent.z,0,zone.tangent.x);
        const Vec3 base=zone.pos+right*(hazard::trap(1).side*(zone.halfWidth+9));
        for(int x:{-1,1})for(int z:{-1,1})k.tube(MAT_WOOD,base+Vec3(x*2.4f,0,z*2.4f),base+Vec3(x*1.6f,8,z*1.6f),.22f,timber,true,8);
        k.cyl(MAT_WOOD,base+Vec3(0,8,0),2.8f,3.6f,timber*1.2f,false,18,2);
        k.cyl(MAT_METAL,base+Vec3(0,11.6f,0),3.05f,.45f,iron,false,18,2);
    }
    // Rock shelf loaded with boulders above the rockslide, and the powder shed.
    for(int i:{0,2}){
        const auto zone=hazard::zone(i);const Vec3 right(-zone.tangent.z,0,zone.tangent.x);
        const Vec3 base=zone.pos+right*(hazard::trap(i).side*(zone.halfWidth+11));
        if(i==0){mesa(k,base+right*(hazard::trap(i).side*4.f),7,15,91);
            for(int j=0;j<5;++j)k.rock(base+zone.tangent*(j*2.4f-4.8f),{1.3f,1.1f,1.3f},rockPale,true);}
        else{k.box(MAT_WOOD,base+Vec3(0,1.6f,0),{4,3.2f,4},timber,true,2);
            for(int j=0;j<4;++j)k.barrel(base+zone.tangent*(3.4f+j*1.1f),1,true);}
    }
    // Ore carts and lamps at both mine mouths.
    const auto& mine=circuit::routes()[circuit::tunnel];
    for(float d:{mine.begin,mine.end}){
        const auto road=deathRaceTrackAt(d);const Vec3 right(-road.tangent.z,0,road.tangent.x);
        const Vec3 base=road.pos+right*(-mine.side*(road.halfWidth+5));
        k.box(MAT_METAL,base+Vec3(0,.9f,0),{1.8f,1.2f,2.6f},iron,true,1.5f);
        k.tube(MAT_WOOD,base+Vec3(0,0,3),base+Vec3(0,5,3),.2f,timber,false,8);
        k.glowPool(base+Vec3(0,.06f,3),4.5f,{.30f,.17f,.05f},14);
    }
}
