#include "game.h"
#include "level_kit.h"
#include "extraction.h"
#include <cmath>

void extractionMapDef(MapDef& d) {
    d.key="blackwater";d.name="BLACKWATER QUARANTINE";d.hidden=true;
    d.bounds={-46,-350,46,40};d.playerSpawn={0,0,27};
    d.light={Vec3(.035f,.055f,.067f),.010f,normalize(Vec3(-.5f,.65f,.3f)),Vec3(.24f,.31f,.36f),Vec3(.18f,.21f,.23f),1,false,6,.72f,13,1.2f};
    for(int i=0;i<9;i++)d.lanSpawns[i]=Vec3((i%3-1)*2.5f,0,27+(i/3)*2);
    for(int i=0;i<12;i++)d.ffaSpawns.push_back(Vec3(i%2?24:-24,0,-25-i*25));
    d.ffaSpawns[6]={-6,0,-175};d.ffaSpawns[8]={-6,0,-225}; // keep spawn metadata clear of side bulkheads
    d.modes=MM_EXTRACTION; // dedicated campaign, no PvP rule registration
    d.meta={"amb_blackwater","thumb_blackwater","Seven sectors. Three containment failures. One last flight.","campaign|horror|solo|coop"};
}

void Game::buildExtractionLevel() {
    LevelKit k(colliders,lamps,ramps);k.rngState=0xB1AC;
    const Vec3 concrete(.40f,.45f,.43f),rust(.38f,.29f,.22f),dark(.13f,.18f,.18f),amber(1,.52f,.17f),cyan(.21f,.68f,.65f);
    k.plane(MAT_GROUND,{0,0,-155},92,390,{.21f,.28f,.25f},5,0);
    k.plane(MAT_ASPHALT,{0,0,-153},14,370,{.33f,.36f,.36f},4,.012f);
    k.box(MAT_CONCRETE,{-45,3,-155},{2,6,390},dark);
    k.box(MAT_CONCRETE,{45,3,-155},{2,6,390},dark);
    k.box(MAT_CONCRETE,{0,3,39},{92,6,2},dark);
    k.box(MAT_CONCRETE,{0,3,-349},{92,6,2},dark);
    // Distant silhouettes remain outside the traversable perimeter.
    for(int i=0;i<24;i++) {
        float z=25-i*16.f;float side=i%2?1.f:-1.f;
        k.box(MAT_CONCRETE,{side*(49+i%4*5.f),7+i%5*2.f,z},{8,14+i%5*4.f,9},Vec3(.14f,.19f,.21f),false);
        k.pipeRun({side*43,7,z},{side*43,7,z-12},.20f,rust,2);
    }
    // The amber utility line and numbered pylons guide the whole route.
    for(int i=0;i<22;i++) {
        float z=28-i*17.f;int side=i%2?1:-1;
        k.depotLamp({side*9.f,0,z},side>0?PI:0,5.2f,i>16?cyan:amber,5);
        for(int n=0;n<3;n++) k.box(MAT_WHITE,{side*8.f,.024f,z-n*.65f},{.5f,.02f,.28f},amber*.7f,false);
    }
    for(int s=0;s<7;s++) {
        float z=EX_CHAPTERS[s].gateZ;
        k.wall(MAT_CONCRETE,true,z,-44,-9,.7f,0,5,concrete,{});
        k.wall(MAT_CONCRETE,true,z,9,44,.7f,0,5,concrete,{});
        k.box(MAT_METAL,{0,5.1f,z},{19,.45f,1},rust);
        for(int side:{-1,1}) {k.column({side*9.f,0,z},6,1.1f,dark);k.signalMast({side*10.f,0,z+2},3,true);}
        Vec3 t=EX_CHAPTERS[s].terminal;
        k.box(MAT_METAL,t+Vec3(0,.65f,0),{1.1f,1.3f,.65f},dark);
        k.box(MAT_WHITE,t+Vec3(0,1.12f,.34f),{.7f,.28f,.04f},cyan*1.5f,false);
        k.tube(MAT_METAL,t+Vec3(.45f,1,0),t+Vec3(.45f,2.5f,0),.025f,rust);
        for(int j=0;j<=s;j++)k.box(MAT_WHITE,{-.9f+j*.25f,4.9f,z+.53f},{.12f,.24f,.04f},amber*1.4f,false);
    }
    // Insertion: hastily abandoned checkpoint, open tent, emergency radio.
    k.tent({-21,0,20},0,12,15,4,{.21f,.25f,.19f});
    k.car({24,0,18},.2f,{.21f,.28f,.25f},true,5);
    k.sandbagWall({-8,0,32},{8,0,32},2);
    k.fireBarrel({-9,0,14});k.crateStack({-15,0,23},1,0,3);
    k.sign({6,0,13},0,2.4f,dark,amber);
    // Evacuated village: six enterable shells, lit interiors, barricaded beds.
    for(int side:{-1,1})for(int i=0;i<3;i++) {
        float x=side*25.f,z=-24-i*15.f;
        // Doors face the central road; side doors open an exploration loop.
        int door=side<0?3:2;
        k.houseShell(x-8,z-6,x+8,z+6,4,.35f,concrete,{{door,z-2,z+2,0,2.8f},{0,x-2,x+2,0,2.8f},{1,x-2,x+2,0,2.8f}},true);
        k.fluoStrip({x,3.65f,z},3,true,0,i!=1,false,5);
        k.desk({x+side*4,0,z-3},0,i==0);k.chair({x+side*3,0,z-1},.4f);
        k.box(MAT_WOOD,{x-side*4,.45f,z+3},{2,.9f,1},dark);
        k.awning({x-side*8,0,z},side<0?0:1,5,1.8f,3,rust);
    }
    k.car({4,0,-51},.4f,{.34f,.29f,.22f},true,2);
    k.jersey({-4,0,-26},0,4);k.dumpster({18,0,-63},0,dark);
    // Drowned outskirts: a dry service path under the pumping conduit.
    k.plane(MAT_METAL,{-25,0,-90},29,35,{.10f,.27f,.24f},5,.025f);
    k.tankV({25,0,-77},5,12,rust,true);k.tankV({31,0,-98},4,9,dark,false);
    k.pipeRun({22,7,-78},{-25,7,-78},.65f,rust,6);
    k.box(MAT_CONCRETE,{0,4.4f,-99},{18,.6f,15},concrete);
    k.box(MAT_CONCRETE,{-8.5f,2,-99},{1,4,15},concrete);
    k.box(MAT_CONCRETE,{8.5f,2,-99},{1,4,15},concrete);
    k.fluoStrip({0,4,-99},4,false,0,true,true,5);
    for(int i=0;i<7;i++){k.rock({-30+i*4.f,0,-72}, {2,1.3f,1.7f},dark,true);k.drumLying({-30+i*3.f,0,-108},.2f*i,rust);}
    // Furnace hall: generous charge lanes and solid pillars for counterplay.
    k.houseShell(-33,-161,33,-116,9,.6f,concrete,{{0,-8,8,0,5},{1,-8,8,0,5}},true);
    for(int side:{-1,1})for(int i=0;i<3;i++) {
        float z=-124-i*13.f;k.column({side*17.f,0,z},8,1.6f,dark);
        k.tankV({side*27.f,0,z},2.3f,6,rust,false);
        k.fluoStrip({side*12.f,7.5f,z},5,false,0,true,i==1,7);
    }
    k.fireBarrel({20,0,-140});k.fireBarrel({-20,0,-155});
    k.catwalk({-30,4,-119},{-30,4,-155},3,rust);k.stairs(MAT_METAL,{-28,0,-119},3,2.5f,4,rust,true);
    // Quarantine laboratory: central surgical hall, isolation rooms and a
    // covered service passage which reads as a buried concrete bunker.
    k.houseShell(-34,-219,34,-172,6,.7f,concrete,{{0,-7,7,0,3.5f},{1,-7,7,0,3.5f}},true);
    for(int side:{-1,1})for(int i=0;i<3;i++) {
        float x=side*25.f,z=-180-i*14.f;
        k.houseShell(x-7,z-5,x+7,z+5,3.8f,.25f,{.50f,.57f,.53f},{{side<0?3:2,z-1.8f,z+1.8f,0,2.8f}},false);
        k.box(MAT_METAL,{x,1,z},{3,.22f,1},concrete);k.serverRack({x+side*4,0,z-3},0);
        k.fluoStrip({x,3.5f,z},3,true,0,true,false,4);
    }
    for(int i=0;i<4;i++){k.column({i%2?-12.f:12.f,0,-180-i*9.f},5.5f,1.2f,dark);k.fluoStrip({0,5.5f,-179-i*11.f},4,true,0,true,i%2==0,6);}
    // Patient Zero's approach: ruined convoy, tangled containment growth.
    for(int i=0;i<6;i++) {
        float x=i%2?20.f:-20.f,z=-235-i*7;
        k.car({x,0,z},i*.37f,{.23f,.28f,.25f},true,i%2?4:5);
        const Mat4 growth=matTY({x,0,z},i*.37f); // Keep the growth beside the cargo as the convoy turns.
        for(int j=0;j<3;j++)k.loft(MAT_METAL,{growth.transformPoint({0,0,0}),growth.transformPoint({3,2.f+j,-2}),growth.transformPoint({4,4.f+j,-1}),growth.transformPoint({2,5.f+j,-3})},{.35f,.24f,.15f,.025f},8,Vec3(.20f,.16f,.16f));
    }
    k.arch({0,0,-232},0,15,8,1,.8f,dark);
    k.jersey({-7,0,-247},0,5);k.jersey({7,0,-266},0,5);
    // Rescue perimeter: covers facing three approaches, painted helipad and beacon.
    k.plane(MAT_CONCRETE,{0,0,-321},40,40,concrete,5,.03f);
    k.sandbagWall({-13,0,-314},{-13,0,-331},2);k.sandbagWall({13,0,-314},{13,0,-331},2);
    k.sandbagWall({-8,0,-334},{8,0,-334},2);
    k.box(MAT_WHITE,{-3,.05f,-326},{.45f,.02f,7},Vec3(.8f),false);
    k.box(MAT_WHITE,{3,.05f,-326},{.45f,.02f,7},Vec3(.8f),false);
    k.box(MAT_WHITE,{0,.05f,-326},{6,.02f,.45f},Vec3(.8f),false);
    for(int i=0;i<16;i++){float a=i*PI/8;k.box(MAT_WHITE,{std::cos(a)*9,.06f,-326+std::sin(a)*9},{.5f,.03f,.5f},cyan*2,false);}
    k.floodMast({-19,0,-338},10,0,cyan);k.floodMast({19,0,-338},10,PI,amber);
    // Intentional cache locations and story details; crates are visual, so none
    // can accidentally seal an interact radius or a doorway.
    for(auto& c:EX_CACHES) {
        k.crate(c.pos+Vec3(0,.45f,0),.9f,0,false);
        k.box(MAT_WHITE,c.pos+Vec3(0,.93f,0),{.7f,.035f,.12f},c.kind==2?cyan:amber,false);
    }
    for(int i=0;i<36;i++) {
        float side=i%2?1.f:-1.f,z=8-i*9.f,x=side*(37+i%3*2.f);
        k.rock({x,0,z},{1.2f,.6f,1.7f},dark,true);
        k.bush({x+side*2,0,z-3},1.2f,{.13f,.22f,.17f});
        if(i%3==0){k.barrel({x-side*2,0,z},2);k.pallet({x-side*3,.1f,z+2},.4f);}
    }
    k.finish(levelMeshes);k.finishGlow(glowMesh);
    extractionLoadMaterials();
}
