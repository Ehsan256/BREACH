#include "train_layout.h"
#include "level_kit.h"
#include "mapdef.h"
#include <algorithm>

namespace {
const Vec3 steel(.32f,.36f,.35f), darkSteel(.12f,.145f,.15f), bareMetal(.51f,.55f,.55f);
const Vec3 olive(.27f,.32f,.245f), cream(.70f,.69f,.59f), timber(.40f,.28f,.17f);
const Vec3 yellow(.88f,.62f,.12f), red(.61f,.16f,.12f), blue(.16f,.34f,.62f);
constexpr float floorY=TrainLayout::deckY, roofY=TrainLayout::roofY;

// Details do not add invisible boxes around wheels, pipes or thin trim. Only
// structural surfaces and useful cover participate in movement and ballistics.
void rivetRun(LevelKit& k,float x,float y,float a,float b) {
    for(float z=a+.5f;z<b-.4f;z+=1.75f)
        k.box(MAT_METAL,{x,y,z},{.055f,.075f,.075f},bareMetal,false,.3f);
}

void marker(LevelKit& k,Vec3 p,bool alongX,float width,Vec3 tint) {
    k.box(MAT_WHITE,p,alongX?Vec3(width,.016f,.15f):Vec3(.15f,.016f,width),tint,false,.5f);
}

void chassis(LevelKit& k,int car) {
    const float a=TrainLayout::carMin(car),b=TrainLayout::carMax(car),c=(a+b)*.5f;
    const float len=b-a;
    // Every deck reaches its coupler midpoint. A shallow plate hides the seam
    // without introducing a crack or a collision step between moving carriages.
    k.box(MAT_METAL,{0,floorY-.22f,c},{12.f,.44f,len},steel,true,1.6f);
    k.box(MAT_METAL,{0,1.45f,c},{7.9f,.8f,len-1.2f},darkSteel,false,2.f);
    for(int s:{-1,1}) {
        k.box(MAT_METAL,{s*5.82f,floorY-.38f,c},{.30f,.55f,len-.3f},darkSteel,false,2.f);
        k.box(MAT_METAL,{s*4.8f,floorY+.008f,c},{1.5f,.012f,len-.8f},bareMetal*.57f,false,.65f);
        marker(k,{s*5.65f,floorY+.017f,c},false,len-.4f,yellow*.72f);
        for(float z:{a+4.2f,b-4.2f}) {
            k.box(MAT_METAL,{s*3.05f,.95f,z},{.52f,.45f,4.4f},darkSteel,false,1.2f);
            for(float dz:{-1.25f,1.25f}) {
                // Cylinder local Y becomes the wheel axle (world X).
                Mat4 wheel=Mat4::translation({s*3.3f,.90f,z+dz})*Mat4::rotationZ(PI*.5f);
                k.cylM(MAT_METAL,wheel,.87f,.38f,darkSteel,20,.75f,true);
                k.cylM(MAT_METAL,Mat4::translation({s*3.34f,.90f,z+dz})*Mat4::rotationZ(PI*.5f),
                    .31f,.46f,bareMetal*.65f,14,.75f,true);
                k.tube(MAT_METAL,{-3.45f,.90f,z+dz},{3.45f,.90f,z+dz},.14f,darkSteel,false,8);
            }
            for(float dz:{-.55f,0.f,.55f})
                k.cylM(MAT_METAL,Mat4::translation({s*3.1f,1.03f,z+dz}),.18f,.45f,bareMetal*.54f,8,.3f);
        }
        // Segmented outer cover preserves a broad continuous side route; the
        // player never needs to jump an obstacle to get to the next carriage.
        for(float dz:{-4.5f,4.5f}) {
            k.box(MAT_METAL,{s*5.7f,floorY+.48f,c+dz},{.58f,.96f,3.2f},steel,true,1.4f);
            k.box(MAT_WHITE,{s*5.7f,floorY+.96f,c+dz},{.61f,.035f,3.2f},yellow*.68f,false,.7f);
        }
        k.railing({s*5.94f,floorY,a+.12f},{s*5.94f,floorY,b-.12f},1.08f,darkSteel,true);
    }
    if(car>0) {
        k.box(MAT_METAL,{0,floorY+.012f,a},{11.9f,.024f,.65f},bareMetal*.7f,true,.45f);
        marker(k,{0,floorY+.029f,a-.34f},true,11.8f,yellow*.7f);
        marker(k,{0,floorY+.029f,a+.34f},true,11.8f,yellow*.7f);
        k.box(MAT_METAL,{0,1.13f,a},{1.1f,.55f,2.f},darkSteel,false,.6f);
        for(int s:{-1,1}) {
            k.tube(MAT_METAL,{s*1.7f,1.7f,a-.7f},{s*1.6f,1.12f,a},.09f,darkSteel,false,7);
            k.tube(MAT_METAL,{s*1.6f,1.12f,a},{s*1.7f,1.7f,a+.7f},.09f,darkSteel,false,7);
        }
    }
}

void sideWall(LevelKit& k,int car,int s,Vec3 paint) {
    const float a=TrainLayout::carMin(car)+.8f,b=TrainLayout::carMax(car)-.8f,c=(a+b)*.5f;
    const float door=car==0?-108.f:(car==11?104.f:c+(TrainLayout::stairCar(car)?4.f:0.f));
    std::vector<Opening> ops;
    // Keep protected home compartments opaque toward the combat area.
    if(car!=0&&car!=11) {
        for(float z:{c-6.f,c+6.f}) {
            if(std::fabs(z-door)>3.f)ops.push_back({z-1.35f,z+1.35f,floorY+1.3f,floorY+2.85f});
        }
    }
    ops.push_back({door-1.3f,door+1.3f,floorY,floorY+3.1f});
    std::sort(ops.begin(),ops.end(),[](const Opening& l,const Opening& r){return l.a<r.a;});
    k.wall(MAT_METAL,false,s*4.f,a,b,.22f,floorY,roofY-.18f,paint,ops,2.f,true,darkSteel);
    // Wainscot, exterior top rail and rivets read as a carriage shell rather
    // than an untextured corridor. Door jambs have contrasting grab handles.
    k.box(MAT_METAL,{s*4.13f,roofY-.28f,c},{.12f,.18f,b-a+.16f},darkSteel,false,1.3f);
    for(const auto& o:ops)if(o.y0>floorY+.5f)
        k.box(MAT_METAL,{s*4.15f,o.y0-.06f,(o.a+o.b)*.5f},{.22f,.11f,o.b-o.a+.12f},bareMetal,false,1.f);
    for(float dz:{-1.52f,1.52f}) {
        k.tube(MAT_METAL,{s*4.22f,floorY+.7f,door+dz},{s*4.22f,floorY+2.2f,door+dz},.038f,yellow,false,8);
        k.box(MAT_WHITE,{s*4.12f,floorY+.25f,door+dz},{.025f,.38f,.10f},yellow,false,.5f);
    }
    rivetRun(k,s*4.125f,floorY+.35f,a,b);
    rivetRun(k,s*4.125f,roofY-.55f,a,b);
    // A small row of marks identifies the carriage without a font dependency.
    for(int n=0;n<=car;n++)
        k.box(MAT_WHITE,{s*4.13f,floorY+.8f,a+1.2f+n*.14f},{.025f,.28f,.065f},cream,false,.5f);
}

void roof(LevelKit& k,int car) {
    const float a=TrainLayout::carMin(car)+.8f,b=TrainLayout::carMax(car)-.8f,c=(a+b)*.5f;
    std::vector<Vec4> holes;
    if(TrainLayout::stairCar(car)) {
        const Vec3 foot=TrainLayout::stairFoot(car);
        holes.push_back({foot.x-.94f,foot.z-.25f,foot.x+.94f,foot.z+TrainLayout::stairRun+TrainLayout::stairLanding-.04f});
        k.stairs(MAT_METAL,foot,2,TrainLayout::stairWidth,roofY-floorY,bareMetal*.75f,
            false,TrainLayout::stairTread,.28f,TrainLayout::stairLanding);
        // Rails are visual along the incline, solid only around the roof hole.
        // There is no landing-end return narrowing the 1.65 m staircase exit.
        for(int s:{-1,1}) {
            Vec3 p=foot+Vec3(s*.78f,1.f,.25f);
            k.tube(MAT_METAL,p,p+Vec3(0,4.f,TrainLayout::stairRun-.25f),.035f,yellow,false,8);
            k.railing({foot.x+s*.94f,roofY,foot.z-.25f},
                {foot.x+s*.94f,roofY,foot.z+TrainLayout::stairRun-.35f},.9f,darkSteel,true);
        }
        marker(k,{foot.x,floorY+.018f,foot.z-.55f},true,1.7f,yellow);
    }
    k.slabWithHoles(MAT_METAL,-4.13f,4.13f,a,b,roofY,.18f,holes,steel,1.5f);
    // A central bridge joins every roof, including the open freight decks.
    // It is a real collision slab; players can cross all twelve cars on foot.
    if(car<11)k.catwalk({0,roofY,b},{0,roofY,b+1.6f},TrainLayout::roofBridgeWidth,bareMetal*.65f,true,true);
    for(int s:{-1,1}) {
        k.railing({s*4.08f,roofY,a+.15f},{s*4.08f,roofY,b-.15f},.42f,darkSteel,true);
        // Separate HVAC boxes leave the central route and stair exits clear.
        const float z=c+(s==1?-5.9f:5.9f);
        if(TrainLayout::stairCar(car)&&s*TrainLayout::stairX(car)>0)continue;
        k.box(MAT_METAL,{s*2.65f,roofY+.5f,z},{1.8f,1.f,2.5f},olive*.8f,true,1.2f);
        k.ventGrille({s*2.65f,roofY+.52f,z-1.26f},3,1.4f,.6f);
        k.box(MAT_METAL,{s*2.65f,roofY+1.03f,z},{1.93f,.06f,2.6f},darkSteel,false,1.f);
    }
    // Low alternating central cover stops the roof from becoming one perfectly
    // straight sniper lane while leaving at least 2 m of walkable space beside it.
    if(car!=0&&car!=11) {
        float x=car%2?.55f:-.55f;
        k.box(MAT_METAL,{x,roofY+.50f,c+3.6f},{1.65f,1.f,.72f},steel*.9f,true,1.f);
    }
}

void shell(LevelKit& k,int car,Vec3 paint) {
    const float a=TrainLayout::carMin(car)+.8f,b=TrainLayout::carMax(car)-.8f;
    for(int s:{-1,1})sideWall(k,car,s,paint);
    for(float z:{a,b}) {
        const bool closedEnd=(car==0&&z==a)||(car==11&&z==b);
        std::vector<Opening> door;
        if(!closedEnd)door.push_back({-1.65f,1.65f,floorY,floorY+3.1f});
        k.wall(MAT_METAL,true,z,-4.12f,4.12f,.22f,floorY,roofY-.18f,
            paint*.9f,door,2.f,true,darkSteel);
        if(!closedEnd) {
            marker(k,{0,floorY+.018f,z},true,3.25f,yellow*.8f);
            // Reinforced doorway frames and ribs have the same clear envelope
            // as the collision opening, so there are no invisible jamb blockers.
            for(int s:{-1,1})k.box(MAT_METAL,{s*1.72f,floorY+1.55f,z},{.16f,3.1f,.35f},darkSteel,false,1.f);
        }
    }
    roof(k,car);
}

void passengerBench(LevelKit& k,float x,float z,bool reverse) {
    Vec3 seat(.25f,.28f,.24f);
    k.box(MAT_METAL,{x,floorY+.30f,z},{1.5f,.60f,1.15f},darkSteel,true,1.f);
    k.rbox(MAT_WOOD,Mat4::translation({x,floorY+.70f,z}),{1.55f,.24f,1.20f},.08f,seat,2,1.f);
    k.box(MAT_WOOD,{x,floorY+1.15f,z+(reverse?-.49f:.49f)},{1.55f,1.1f,.22f},seat,true,1.f);
    for(int s:{-1,1})k.tube(MAT_METAL,{x+s*.71f,floorY+.65f,z-.38f},{x+s*.71f,floorY+.65f,z+.38f},.045f,bareMetal,false,7);
}

void furnishedCar(LevelKit& k,int car) {
    const float c=TrainLayout::carCenter(car);
    const bool stairs=TrainLayout::stairCar(car);
    // Keep the full central aisle x[-1.5,1.5] and all side-door approaches free.
    if(car==2||car==5||car==8) {
        for(int s:{-1,1})for(float dz:{-5.8f,5.8f}) {
            passengerBench(k,s*2.75f,c+dz,false);
            passengerBench(k,s*2.75f,c+dz-2.f,true);
        }
        for(int s:{-1,1}) {
            k.box(MAT_WOOD,{s*2.8f,floorY+1.f,c-.8f},{1.6f,.12f,1.7f},timber,true,1.3f);
            k.box(MAT_METAL,{s*2.8f,floorY+.5f,c-.8f},{.18f,1.f,.18f},darkSteel,false,.5f);
        }
        // Offset armored compartment screens break the 200 m firing line.
        // A 1.65 m clear bypass stays beside each one, with no jump required.
        const float x=car%2?.55f:-.55f;
        k.box(MAT_METAL,{x,floorY+1.125f,c+2.8f},{1.8f,2.25f,.38f},olive,true,1.3f);
        k.box(MAT_WHITE,{x,floorY+2.26f,c+2.8f},{1.82f,.035f,.40f},yellow*.65f,false,.6f);
        k.box(MAT_METAL,{x,floorY+.12f,c+2.8f},{1.95f,.24f,.65f},darkSteel,true,1.f);
        for(int s:{-1,1}) {
            // Exterior blast shields alternate between a wall-side obstacle
            // and the existing outer parapets, making the catwalk a real flank.
            // The outside bypass is .98 m wide (player capsule is .68 m wide).
            k.box(MAT_METAL,{s*4.50f,floorY+1.08f,c+7.5f},{.82f,2.16f,.42f},steel,true,1.2f);
            k.box(MAT_WHITE,{s*4.93f,floorY+1.05f,c+7.5f},{.025f,.9f,.44f},yellow*.72f,false,.5f);
        }
    } else {
        // Stair-side storage would close the climb; all full-height cargo is
        // deliberately on the opposite side, away from the common door at c+4.
        const int side=stairs?(TrainLayout::stairX(car)>0?-1:1):(car%2?1:-1);
        for(float dz:{-5.5f,0.f}) {
            k.box(MAT_METAL,{side*2.8f,floorY+1.f,c+dz},{1.8f,2.f,2.25f},olive,true,1.3f);
            k.box(MAT_METAL,{side*2.8f,floorY+2.05f,c+dz},{1.9f,.1f,2.35f},darkSteel,false,1.f);
            for(float yy:{.45f,1.15f,1.8f})
                k.box(MAT_METAL,{side*1.88f,floorY+yy,c+dz},{.03f,.035f,1.95f},bareMetal,false,1.f);
            for(float zz:{-.75f,.75f})
                k.box(MAT_WHITE,{side*1.86f,floorY+1.6f,c+dz+zz},{.022f,.22f,.16f},yellow*.8f,false,.4f);
        }
        k.crate({-side*2.7f,floorY+.58f,c+6.9f},1.16f,0,true);
        if(car==7) {
            k.box(MAT_METAL,{side*2.8f,floorY+.5f,c+6.9f},{1.7f,1.f,2.f},steel,true,1.2f);
            k.ventGrille({side*1.94f,floorY+.56f,c+6.9f},side>0?1:0,1.4f,.64f);
        }
    }
    for(float dz:{-5.f,5.f}) {
        const float x=stairs?-signf(TrainLayout::stairX(car))*1.f:0.f;
        k.fluoStrip({x,roofY-.3f,c+dz},2.8f,false,floorY,true,true,3.f);
    }
}

void openFreight(LevelKit& k,int car) {
    const float a=TrainLayout::carMin(car),b=TrainLayout::carMax(car),c=(a+b)*.5f;
    // A high service gantry maintains the roof route. The deck's central aisle
    // underneath remains taller than a standing player and accessible end to end.
    k.catwalk({0,roofY,a-.8f},{0,roofY,b+.8f},TrainLayout::roofBridgeWidth,steel,true,true);
    for(float z:{a+1.f,b-1.f})for(int s:{-1,1}) {
        k.box(MAT_METAL,{s*2.f,(floorY+roofY)*.5f,z},{.17f,roofY-floorY,.2f},darkSteel,true,1.f);
        k.tube(MAT_METAL,{s*2.f,roofY-.2f,z},{s*3.2f,floorY+.1f,z},.055f,steel,false,8);
    }
    // Three distinct cargo arrangements, each with actual side cover and cross
    // lanes rather than a solid shipping container blocking the whole train.
    for(int s:{-1,1}) {
        float dz=(car==6?-s:s)*4.5f;
        k.box(MAT_METAL,{s*3.1f,floorY+1.15f,c+dz},{2.2f,2.3f,3.2f},car==6?olive:steel,true,1.4f);
        k.box(MAT_METAL,{s*3.1f,floorY+2.34f,c+dz},{2.28f,.08f,3.28f},darkSteel,false,1.f);
        for(float zz:{-1.1f,1.1f})k.box(MAT_METAL,{s*3.1f,floorY+1.18f,c+dz+zz},{2.24f,2.36f,.09f},bareMetal*.65f,false,.6f);
        k.crate({s*3.2f,floorY+.55f,c-dz},1.1f,0,true);
        marker(k,{s*2.02f,floorY+.02f,c+dz},false,3.6f,yellow*.8f);
    }
    // Waist-high cover on the roof gantry keeps a passable staggered channel.
    for(int s:{-1,1})
        k.box(MAT_METAL,{s*1.14f,roofY+.48f,c+s*3.6f},{.9f,.96f,1.5f},olive,true,1.f);
}

void homeCompartment(LevelKit& k,int team) {
    const bool rear=team==0;
    const Vec3 tint=rear?blue:red;
    const float partition=rear?110.f:-116.f, outward=rear?-1.f:1.f;
    k.wall(MAT_METAL,true,partition,-4.f,4.f,.32f,floorY,roofY-.18f,steel,
        {{-3.45f,-1.75f,floorY,floorY+3.f},{1.75f,3.45f,floorY,floorY+3.f}},1.5f,true,tint);
    // These baffles break the two spawn-door sightlines before they meet the
    // objective/corridor, while leaving a wide turn around either end.
    for(int s:{-1,1}) {
        k.box(MAT_METAL,{s*2.65f,floorY+1.6f,partition+outward*2.5f},{1.8f,3.2f,.32f},olive,true,1.5f);
        k.box(MAT_WHITE,{s*2.65f,floorY+.12f,partition-outward*.22f},{1.65f,.22f,.025f},tint,false,.5f);
        k.box(MAT_WHITE,{s*3.8f,floorY+1.2f,rear?122.f:-123.f},{.06f,1.9f,3.6f},tint*.78f,false,1.f);
    }
    for(float z:rear?std::initializer_list<float>{115.f,123.f}:std::initializer_list<float>{-124.f,-119.f})
        k.fluoStrip({0,roofY-.30f,z},3.f,true,floorY,true,true,3.f);
    marker(k,{0,floorY+.018f,rear?113.f:-118.f},true,6.8f,tint);
}

void controlConsole(LevelKit& k) {
    const float z=-111.4f;
    // Console sits ahead of the F interaction point. A player can stand at the
    // controls without colliding with the dashboard or the locomotive bulkhead.
    k.box(MAT_METAL,{0,floorY+.57f,z},{2.35f,1.14f,.72f},darkSteel,true,1.f);
    k.rbox(MAT_METAL,Mat4::translation({0,floorY+1.17f,z}),{2.48f,.15f,.85f},.07f,steel,2,1.f);
    for(float x:{-.76f,-.30f,.20f}) {
        Mat4 dash=Mat4::translation({x,floorY+1.30f,z-.10f})*Mat4::rotationX(-.36f);
        k.rbox(MAT_METAL,dash,{.38f,.30f,.12f},.025f,bareMetal,2,.4f);
        k.boxM(MAT_WHITE,dash*Mat4::translation({0,0,.066f}),{.28f,.21f,.012f},Vec3(.10f,.55f,.43f),.4f);
        for(float y:{-.05f,.03f})k.boxM(MAT_WHITE,dash*Mat4::translation({0,y,.075f}),{.18f,.014f,.012f},Vec3(.55f,.90f,.64f),.4f);
    }
    // Visible red brake lever and wheel make the objective read as locomotive
    // controls even before the prompt appears.
    k.tube(MAT_METAL,{.82f,floorY+1.18f,z},{.82f,floorY+1.73f,z+.16f},.055f,bareMetal,false,10);
    k.tube(MAT_METAL,{.64f,floorY+1.73f,z+.16f},{1.f,floorY+1.73f,z+.16f},.085f,red,false,10);
    Mat4 wheel=Mat4::translation({-.1f,floorY+1.55f,z+.32f})*Mat4::rotationX(PI*.5f-.25f);
    k.torus(MAT_METAL,wheel,.28f,.035f,darkSteel,20,8,.4f);
    for(int i=0;i<3;i++) {
        float a=i*PI*2.f/3.f;
        Vec3 q=wheel.transformPoint({std::cos(a)*.26f,0,std::sin(a)*.26f});
        k.tube(MAT_METAL,wheel.transformPoint({0,0,0}),q,.022f,bareMetal,false,8);
    }
    for(float x:{-.8f,0.f,.8f})marker(k,{x,floorY+.02f,-110.5f},false,.7f,yellow);
    k.fluoStrip({0,roofY-.3f,-110.f},2.8f,true,floorY,true,true,3.2f);
}

void endDetails(LevelKit& k) {
    for(int end:{0,1}) {
        const float z=end?127.35f:-127.35f,dir=end?1.f:-1.f;
        k.box(MAT_METAL,{0,1.55f,z},{10.8f,.50f,.65f},darkSteel,false,1.2f);
        k.box(MAT_METAL,{0,2.35f,z+dir*.12f},{7.8f,.35f,.25f},steel,false,1.f);
        for(int s:{-1,1}) {
            k.box(MAT_WHITE,{s*2.5f,4.8f,z+dir*.1f},{.62f,.34f,.12f},end?red:Vec3(.94f,.86f,.6f),false,.5f);
            k.box(MAT_METAL,{s*4.6f,2.8f,z},{.50f,1.2f,.42f},olive,true,1.f);
        }
        k.railing({-5.9f,floorY,z+dir*.48f},{5.9f,floorY,z+dir*.48f},1.08f,darkSteel,true);
    }
    // Locomotive radiator and exhaust remain low enough for the roof route.
    for(int s:{-1,1}) {
        k.box(MAT_METAL,{s*2.45f,roofY+.42f,-122.f},{1.7f,.84f,3.8f},darkSteel,true,1.2f);
        for(float z=-123.5f;z<-120.4f;z+=.32f)
            k.box(MAT_METAL,{s*2.45f,roofY+.86f,z},{1.52f,.035f,.08f},bareMetal*.6f,false,.6f);
    }
}
}

int trainMapId() {
    // Environment rays call this for every map. Cache only a successful lookup;
    // registry construction can ask for an id before this definition is added.
    static int id=-1;
    if(id<0)if(const MapDef* d=mapDefByKey("the_train"))id=d->id;
    return id;
}

void trainDefine(MapDef& d) {
    d.key="the_train";d.name="THE TRAIN";d.build=buildTrainLevel;
    d.bounds={TrainLayout::minX,TrainLayout::minZ,TrainLayout::maxX,TrainLayout::maxZ};
    d.light={{.48f,.54f,.57f},.0027f,normalize(Vec3(-.35f,.73f,-.42f)),
             {1.06f,.94f,.75f},{.34f,.39f,.42f},0,false,8,1.f,9.f,1.10f};
    d.meta={"amb_dock_water_gulls_cranes","thumb_the_train",
        "A moving twelve-car fortress: covered aisles, side catwalks, roof routes and exposed freight decks.",
        "large|train|moving|rooftops|three-lane"};
    d.modes=MM_PRACTICE|MM_DEATHMATCH|MM_TDM|MM_FFA;
    d.teamA.clear();d.teamB.clear();d.ffaSpawns.clear();d.domPoints.clear();
    for(int team=0;team<2;team++)for(float z:team?std::initializer_list<float>{-123.5f,-120.f}:
        std::initializer_list<float>{117.f,122.f})for(float x:{-2.5f,-.85f,.85f,2.5f})
        (team?d.teamB:d.teamA).push_back({x,floorY,z});
    d.playerSpawn=d.teamA[1];
    for(int i=0;i<9;i++)d.lanSpawns[i]=(i%2?d.teamB:d.teamA)[i/2];
    // Every FFA point is on a full deck or roof, away from furniture/stair holes.
    for(int car=1;car<=10;car++) {
        const float c=TrainLayout::carCenter(car);
        d.ffaSpawns.push_back({car%2?-.65f:.65f,floorY,c+7.9f});
        if(!TrainLayout::openCar(car))d.ffaSpawns.push_back({0,roofY,c-2.f});
    }
    d.ffaSpawns.push_back({0,roofY,-125.f});d.ffaSpawns.push_back({0,roofY,123.f});
    PvpRules r;r.modeMask=(1u<<PVP_TRAIN)|(1u<<PVP_TDM)|(1u<<PVP_FFA)|(1u<<PVP_INFECTION);
    r.trainAuthored=true;r.dangerRadius=8.f;r.losRange=90.f;r.protectTime=2.f;r.respawnDelay=2.f;
    r.scoreLimit[PVP_TRAIN]=1;r.timeLimit[PVP_TRAIN]=600.f;
    for(const auto& p:d.teamA)r.team[0].push_back({p,0});
    for(const auto& p:d.teamB)r.team[1].push_back({p,PI});
    for(const auto& p:d.ffaSpawns){r.ffa.push_back({p,p.z>0?0.f:PI});r.fallback.push_back(r.ffa.back());}
    pvpRegisterRules(d.id,r);
}

void buildTrainLevel(Game& g) {
    LevelKit k(g.colliders,g.lamps,g.ramps);k.rngState=0x54524149u;
    for(int car=0;car<TrainLayout::carCount;car++) {
        chassis(k,car);
        if(TrainLayout::openCar(car))openFreight(k,car);
        else {
            shell(k,car,car==0?olive:(car==11?steel:((car==2||car==5||car==8)?cream:olive)));
            if(car!=0&&car!=11)furnishedCar(k,car);
        }
    }
    homeCompartment(k,0);homeCompartment(k,1);controlConsole(k);endDetails(k);
    // There is deliberately no terrain collider or safe walking area beside
    // the train. Falling below the chassis kills before the engine's y=0 plane.
    g.trav.addSafetyFloor(TrainLayout::minX,TrainLayout::minZ,TrainLayout::maxX,TrainLayout::maxZ,TrainLayout::fallY);
    k.finish(g.levelMeshes);
    k.finishGlow(g.glowMesh);
    logLine("[the-train] 12 cars / 256m, 3 deck routes + continuous roofs, %d stairs, %d colliders",
        (int)g_stairRecs.size(),(int)g.colliders.size());
}
