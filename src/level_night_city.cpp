#include "game.h"
#include "level_kit.h"
#include "mapdef.h"
#include <cmath>

int nightCityMapId(){const auto* d=mapDefByKey("night_city");return d?d->id:-1;}
Vec3 nightCityLiftOrigin(int lift){return {lift==0?-16.5f:27.5f,0,11.8f};}
Vec3 nightCityLanding(int lift,int floor){return nightCityLiftOrigin(lift)+Vec3(0,floor*NC_FLOOR_HEIGHT,-3.35f);}
const std::array<AABB,3>& nightCityLightRooms(){
    static const std::array<AABB,3> rooms={AABB{{-21,4,3},{-15,7.3f,9}},AABB{{23,8,3},{29,11.3f,9}},AABB{{-4,8,1},{4,11.3f,7}}};return rooms;
}
int nightCityRoomAt(const Vec3& p){const auto& rooms=nightCityLightRooms();for(int i=0;i<NC_ROOMS;++i)if(rooms[i].contains(p+Vec3(0,1,0)))return i;return -1;}
bool nightCityLightContains(const Vec3& p){return nightCityRoomAt(p)>=0;}
const std::array<NightCityFlare,17>& nightCityFlares(){
    // The same emissive core and finite-radius illumination as handheld flares.
    // Small pools at stair corners and roof beacons leave the streets unlit.
    static const std::array<NightCityFlare,17> lights=[](){std::array<NightCityFlare,17> a{};int i=0;
        for(Vec3 c:{Vec3(-22,0,1),Vec3(22,0,1),Vec3(0,0,-22)}){
            const Vec3 color=c.x<0?Vec3(2.3f,.12f,3.2f):Vec3(.12f,.65f,3.3f);
            for(int f=0;f<3;++f)a[i++]={c+Vec3(-5,4.f*f+2.2f,-7.7f),color,3.6f};
            for(float x:{-1.6f,1.6f})a[i++]={c+Vec3(x,15.3f,-5),color,4.f};
        }
        a[i++]={{-11,5.7f,23},{2.3f,.12f,3.2f},3.2f};
        a[i++]={{11,5.7f,23},{.12f,.65f,3.3f},3.2f};return a;
    }();return lights;
}

namespace {
const Vec3 concrete(.30f,.34f,.42f),steel(.18f,.22f,.29f),purple(1.9f,.16f,2.6f),blue(.12f,1.05f,2.6f),amber(2.2f,.9f,.18f);
void strip(LevelKit& k,Vec3 at,Vec3 size,Vec3 color){
    k.box(MAT_METAL,at,size+Vec3(.08f,.08f,.08f),steel,false);
    k.glowMb.addBox(at,size,color);
}
void digit(LevelKit& k,Vec3 at,int number,Vec3 color){
    const unsigned bits[]={0x3f,0x06,0x5b,0x4f};
    const Vec3 offset[]={{0,.7f,0},{.26f,.36f,0},{.26f,-.36f,0},{0,-.7f,0},{-.26f,-.36f,0},{-.26f,.36f,0},{0,0,0}};
    for(int i=0;i<7;++i)if(bits[number&3]&(1<<i))strip(k,at+offset[i],i==0||i==3||i==6?Vec3(.5f,.08f,.04f):Vec3(.08f,.58f,.04f),color);
}
void slab(LevelKit& k,float x0,float x1,float z0,float z1,float y){k.box(MAT_CONCRETE,{(x0+x1)*.5f,y-.12f,(z0+z1)*.5f},{x1-x0,.24f,z1-z0},concrete);}
void tower(LevelKit& k,Vec3 center,Vec3 neon,int style){
    const float x=center.x,z=center.z;
    for(int f=0;f<NC_FLOORS;++f){
        const float y=f*4.f;
        // Split the slab around the switchback stairwell on every floor.
        // The rear corridor meets its top landing; no decorative ramp or
        // floating stair shortcut is required to reach the upper levels.
        if(!f)slab(k,x-8,x+8,z-9,z+9,y);
        else {slab(k,x-8,x-6.9f,z-9,z+9,y);slab(k,x-2.5f,x+8,z-9,z+9,y);
            slab(k,x-6.9f,x-2.5f,z-9,z-6,y);slab(k,x-6.9f,x-2.5f,z-1.5f,z+9,y);}
        if(f<NC_FLOORS-1){
            k.stairs(MAT_METAL,{x-5.8f,y,z-6},2,1.8f,2,steel,false,.38f,.25f,1.4f);
            k.stairs(MAT_METAL,{x-3.6f,y+2,z-2.96f},3,1.8f,2,steel,false,.38f,.25f,1.4f);
            slab(k,x-6.7f,x-2.7f,z-2.96f,z-1.56f,y+2);
        }
        // Open floors have two exterior routes as well as the stairs. Deep
        // window sills are reachable by normal infected, not only grapplers.
        if(f<3){
            k.wall(MAT_CONCRETE,true,z-9,x-8,x+8,.28f,y,y+3.65f,concrete,{{x-1.8f,x+1.8f,y,y+2.8f}});
            k.wall(MAT_CONCRETE,true,z+9,x-8,x+8,.28f,y,y+3.65f,concrete,{{x-6.6f,x-3.6f,y,y+2.8f},{x+3.9f,x+7.1f,y,y+2.85f}});
            k.wall(MAT_CONCRETE,false,x-8,z-9,z+9,.28f,y,y+3.65f,concrete,{{z-6,z-3,y+1,y+2.8f},{z+2,z+6,y,y+2.85f}});
            k.wall(MAT_CONCRETE,false,x+8,z-9,z+9,.28f,y,y+3.65f,concrete,{{z-6,z-3,y+1,y+2.8f},{z+2,z+6,y,y+2.85f}});
            k.box(MAT_METAL,{x+.8f,y+1.15f,z+2},{4.1f,2.3f,.23f},steel);
            k.box(MAT_CONCRETE,{x+2,y+.6f,z-4.2f},{3.4f,1.2f,.65f},concrete);
            k.shelf({x+6.7f,y,z-4.5f},PI*.5f,2.2f,2.2f,.65f);
            k.crate({x+.2f,y+.47f,z+6.7f},.94f,0);
            k.fluoStrip({x-5,y+3.35f,z-7.7f},2,true,y,false,false,2.5f);
            digit(k,{x-1.7f,y+1.8f,z-8.81f},f,neon);
        }else{
            k.railing({x-8,y,z-9},{x+8,y,z-9},1.05f,steel);
            k.railing({x-8,y,z-9},{x-8,y,z+9},1.05f,steel);
            k.railing({x+8,y,z-9},{x+8,y,z+9},1.05f,steel);
            k.railing({x-8,y,z+9},{x+3.8f,y,z+9},1.05f,steel);
            k.box(MAT_METAL,{x+1,y+.75f,z+3},{3.8f,1.5f,2.2f},steel);
            k.box(MAT_METAL,{x+4,y+1.2f,z-4},{2.4f,2.4f,2.4f},steel);
            k.cyl(MAT_METAL,{x+4,y+2.4f,z-4},.75f,1.2f,{.4f,.46f,.5f},false);
        }
        strip(k,{x,y+.08f,z+9.2f},{15.8f,.07f,.08f},neon*.55f);
        strip(k,{x+8.2f,y+1.6f,z},{.09f,2.2f,.10f},neon);
        if(f==1||f==2){
            // Exterior galleries connect every upper doorway. Rail gaps line
            // up with skybridges; no walk-out doors terminate over empty air.
            slab(k,x-9.8f,x-8,z-10.8f,z+10.8f,y);slab(k,x+8,x+9.8f,z-10.8f,z+10.8f,y);
            slab(k,x-8,x+8,z-10.8f,z-9,y);
            slab(k,x-8,x+3.6f,z+9,z+10.8f,y);
            if(style==2)slab(k,x+3.6f,x+8,z+9,z+10.8f,y);
            for(float sign:{-1.f,1.f}){
                k.railing({x+sign*9.8f,y,z-10.8f},{x+sign*9.8f,y,z+1.7f},1,steel);
                k.railing({x+sign*9.8f,y,z+6.3f},{x+sign*9.8f,y,z+10.8f},1,steel);
                k.railing({x+sign*1.9f,y,z-10.8f},{x+sign*9.8f,y,z-10.8f},1,steel);
            }
            k.railing({x-9.8f,y,z+10.8f},{x+3.6f,y,z+10.8f},1,steel);
        }
    }
    // Three distinct silhouettes: cooling crown, antenna crown, stepped fins.
    for(int i=0;i<3;++i){
        const float px=x-1.6f+i*1.6f;
        if(style==0){k.cyl(MAT_METAL,{px,12,z-5},.52f,3.4f,steel,true);strip(k,{px,15.2f,z-5},{.2f,.2f,.2f},neon);}
        else if(style==1){k.tube(MAT_METAL,{px,12,z-5},{px,16+i*.7f,z-5},.08f,steel,false);strip(k,{px,16+i*.7f,z-5},{.22f,.22f,.22f},neon);}
        else {k.box(MAT_METAL,{px,13.5f+i*.35f,z-5},{.3f,3+i*.7f,3},steel);strip(k,{px,15+i*.7f,z-3.5f},{.10f,.12f,.10f},neon);}
    }
}
}

void buildLevelNightCity(Game& g){
    LevelKit k(g.colliders,g.lamps,g.ramps);k.rngState=0x4e434954;
    k.plane(MAT_ASPHALT,{},76,68,{.20f,.23f,.29f},5,0);
    for(float x:{-38.f,38.f})k.box(MAT_CONCRETE,{x,2,0},{.5f,4,68},concrete);
    for(float z:{-34.f,34.f})k.box(MAT_CONCRETE,{0,2,z},{76,4,.5f},concrete);
    tower(k,{-22,0,1},purple,0);tower(k,{22,0,1},blue,1);tower(k,{0,0,-22},amber,2);
    // Broad center skybridge, two independent north links and a ground loop.
    k.catwalk({-14,8,4},{14,8,4},3.8f,steel,false,false);
    for(float sign:{-1.f,1.f})for(float z:{2.14f,5.86f})k.railing({sign*12.1f,8,z},{sign*5,8,z},1,steel);
    for(float sign:{-1.f,1.f}){const float y=sign<0?4.f:8.f;
        k.catwalk({sign*22,y,-8},{sign*22,y,-18},3.2f,steel,false,false);
        k.catwalk({sign*22,y,-18},{sign*8,y,-18},3.2f,steel,false,false);
        slab(k,sign*22-1.6f,sign*22+1.6f,-19.6f,-16.4f,y);
        for(float off:{-1.56f,1.56f}){
            k.railing({sign*22+off,y,-9.9f},{sign*22+off,y,-16.3f},1,steel);
            k.railing({sign*20.3f,y,-18+off},{sign*9.9f,y,-18+off},1,steel);
        }
    }
    for(float x:{-11.f,11.f})k.box(MAT_METAL,{x,8.62f,5.25f},{2.4f,1.24f,.35f},steel);
    slab(k,-5,5,0,8,8);k.box(MAT_METAL,{0,11.5f,4},{10,.22f,8},steel);
    for(float z:{0.f,8.f})k.wall(MAT_METAL,true,z,-5,5,.2f,8,11.5f,steel,{{-4,-1,9,10.8f},{1,4,9,10.8f}});
    for(float x:{-4.8f,4.8f})for(float z:{.2f,7.8f})k.box(MAT_METAL,{x,9.7f,z},{.3f,3.4f,.3f},steel);
    for(const auto& room:nightCityLightRooms()){
        const auto c=room.center();const auto s=room.size();
        // Only the housing is static: runtime owns tubes, thresholds and light.
        for(float dx:{-1.7f,0.f,1.7f})k.fluoStrip({c.x+dx,room.mx.y-.2f,c.z},s.z*.72f,false,room.mn.y,false,false,2.4f);
        k.box(MAT_METAL,{room.mn.x+.25f,room.mn.y+.6f,room.mn.z+.8f},{.45f,1.2f,1.0f},steel);
    }
    for(int l=0;l<NC_LIFTS;++l){
        const auto c=nightCityLiftOrigin(l);const auto color=l?blue:purple;
        for(float x:{-1.8f,1.8f})for(float z:{-1.8f,1.8f})k.box(MAT_METAL,c+Vec3(x,8.65f,z),{.23f,17.3f,.23f},steel);
        // Open the rear shaft as well as the moving cab window. Jambs remain
        // solid; there is no invisible cage collider across the access route.
        for(int side=0;side<3;++side){
            const bool back=side==2;const float sign=side==0?-1.f:1.f;
            const Vec3 at=c+(back?Vec3(0,7.5f,1.75f):Vec3(sign*1.75f,7.5f,0));
            const Vec3 size=back?Vec3(3.5f,15,.12f):Vec3(.12f,15,3.5f);
            if(back){for(float sx:{-1.f,1.f}){const int id=int(g.colliders.size());k.colBox(at+Vec3(sx*1.5f,0,0),{.5f,15,.12f});g.colliders[id].flags=CF_NO_VISION|CF_NO_BULLET;}}
            else {const int id=int(g.colliders.size());k.colBox(at,size);g.colliders[id].flags=CF_NO_VISION|CF_NO_BULLET;}
            for(int i=0;i<11;++i){const float offset=-1.65f+i*.33f;if(back&&std::fabs(offset)<1.25f)continue;k.box(MAT_METAL,at+(back?Vec3(offset,0,0):Vec3(0,0,offset)),{.055f,15,.055f},steel,false);}
        }
        for(int f=0;f<NC_FLOORS;++f){
            const auto landing=nightCityLanding(l,f);
            k.box(MAT_METAL,landing+Vec3(-2,1.25f,.8f),{.34f,.65f,.22f},steel,false);
            strip(k,landing+Vec3(-2,1.3f,.65f),{.18f,.22f,.04f},color);
            digit(k,landing+Vec3(-2.5f,2.1f,1.37f),f,color);
        }
        strip(k,c+Vec3(1.9f,7.5f,0),{.08f,15,.08f},color*.6f);
        k.box(MAT_METAL,c+Vec3(0,17.5f,0),{4,.4f,4},steel);
    }
    // Street furniture forms short hide/reposition loops, never sealed boxes.
    for(float sign:{-1.f,1.f}){
        k.car({sign*7,0,20},sign*.25f,{.23f,.27f,.38f},false,1);
        k.container({sign*28,1.35f,24},0,{.22f,.27f,.34f});
        k.jersey({sign*10,0,-9},PI*.5f,4);
        k.trashBin({sign*12,0,11});k.crateStack({sign*32,0,-16},1.1f,0,2);
        k.streetLamp({sign*11,0,23},0,6,sign<0?Vec3(.48f,.20f,1):Vec3(.12f,.48f,1),false);
        for(int i=0;i<3;++i){const Vec3 at(sign*(13+i*2.7f),.02f,-14);strip(k,at,{1.7f,.035f,.12f},sign<0?purple:blue);}
    }
    // Recognizable city silhouette beyond the solid boundary, no playable
    // hideouts outside the arena. Static geometry is batched by material.
    for(int i=0;i<18;++i){const float a=i*2*PI/18;Vec3 p(std::cos(a)*57,0,std::sin(a)*52);float h=14+(i*7)%19;
        k.box(MAT_CONCRETE,p+Vec3(0,h*.5f,0),{7,h,8},{.10f,.13f,.20f},false);
        for(float y=3;y<h;y+=3)strip(k,p+Vec3(0,y,4.03f),{5.8f,.12f,.04f},i%2?blue*.25f:purple*.25f);
    }
    g.trav.addSafetyFloor(-38,-34,38,34,-3);
    k.finishGlow(g.glowMesh);k.finish(g.levelMeshes);
    // Add moving hulls after the static ballistic mesh was captured.
    g.nightCity.map=g.mapIndex;g.nightCity.firstCollider=int(g.colliders.size());
    g.colliders.resize(g.colliders.size()+NC_PARTS*NC_LIFTS);g.nightCityGeometry();
}

void nightCityDefine(MapDef& d){
    d.key="night_city";d.name="NIGHT CITY";d.build=buildLevelNightCity;d.bounds={-38,-34,38,34};d.modes=MM_TDM|MM_PRACTICE;
    d.light={{0,0,0},.038f,normalize(Vec3(-.4f,.8f,.3f)),{0,0,0},{.0002f,.0003f,.0006f},1,true,8,1,4,.6f};
    d.meta={"amb_highrise_wind_height","thumb_night_city","Three dark towers, flare-lit routes, breachable lifts and cycling light rooms. Infection only.","infection|night|vertical|lifts"};
    d.ffaSpawns={{-24,0,6},{24,0,6},{0,0,-27},{-33,0,19},{33,0,19},{0,0,24},{-19,4,0},{19,4,-3},{3,4,-25},{-19,8,5},{19,8,5},{3,8,-25},{-24,12,5},{26,12,6},{4,12,-22},{-11,0,-22}};
    d.playerSpawn=d.ffaSpawns[0];PvpRules r;r.modeMask=1u<<PVP_INFECTION;r.protectTime=2;r.respawnDelay=2;r.dangerRadius=9;r.losRange=32;
    for(size_t i=0;i<d.ffaSpawns.size();++i){const auto p=d.ffaSpawns[i];r.ffa.push_back({p,p.x<0?-PI*.5f:PI*.5f});(i%2?d.teamB:d.teamA).push_back(p);r.team[i%2].push_back(r.ffa.back());}
    for(int i=0;i<9;++i)d.lanSpawns[i]=d.ffaSpawns[i];r.fallback=r.ffa;pvpRegisterRules(d.id,r);
}
