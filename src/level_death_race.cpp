#include "level_kit.h"
#include "death_race_game.h"
#include "death_race_rush.h"
#include <cmath>

void buildCircuitBranches(LevelKit&);

namespace {
Vec3 roadRight(const DeathRaceTrackPoint& p){return {-p.tangent.z,0,p.tangent.x};}
Vec3 roadPoint(float d,float side,float lift=.10f){
    const auto road=deathRaceTrackAt(d);
    return road.pos+roadRight(road)*side+Vec3(0,lift,0);
}
// Painted chevrons (non-colliding): apex toward `apexSide` for bend warning,
// or apex forward at the centre for the narrow-section merge.
void paintChevron(LevelKit& k,float d,float apexSide,bool forward){
    const Vec3 red(.92f,.25f,.15f);
    if(forward){
        const Vec3 apex=roadPoint(d+3,0);
        for(int side:{-1,1})k.tube(MAT_WHITE,roadPoint(d-3,side*3.5f),apex,.13f,red,false,5);
    }else{
        const Vec3 apex=roadPoint(d,apexSide);
        k.tube(MAT_WHITE,roadPoint(d-4,apexSide-7*(apexSide>0?1:-1)),apex,.13f,red,false,5);
        k.tube(MAT_WHITE,apex,roadPoint(d+4,apexSide-7*(apexSide>0?1:-1)),.13f,red,false,5);
    }
}
// Edge chicane: jersey barriers protruding from one shoulder. The inner
// face sits at |side| 4.3, so the +-2.6 driving lanes (and the corridor
// test) stay clear while the edge lane must lift or move over; the gap
// behind the barrier is too narrow to sneak through on the shoulder.
void chicane(LevelKit& k,float d,float side,bool crates){
    for(float along:{-3.f,0.f,3.f}){
        const auto road=deathRaceTrackAt(d+along);
        const Vec3 base=road.pos+roadRight(road)*(side*6.1f);
        const float yaw=std::atan2(-road.tangent.x,-road.tangent.z)+PI*.5f;
        k.jersey(base,yaw,3.6f);
    }
    if(crates)for(float along:{-2.6f,2.6f}){
        const auto road=deathRaceTrackAt(d+along);
        const float yaw=std::atan2(-road.tangent.x,-road.tangent.z);
        k.crate(road.pos+roadRight(road)*(side*8.8f)+Vec3(0,.75f,0),1.5f,yaw,true);
    }
    if(crates){
        const auto road=deathRaceTrackAt(d);
        const float yaw=std::atan2(-road.tangent.x,-road.tangent.z);
        k.crate(road.pos+roadRight(road)*(side*8.8f)+Vec3(0,2.15f,0),1.3f,yaw+.3f,false);
    }
}
}

int deathRaceMapId(){const auto* map=mapDefByKey("death_race");return map?map->id:-1;}
void buildDeathRaceLayout(LevelKit& k){
    buildChristmasSnowLayout(k,true,true);
    const float length=deathRaceTrackLength();
    // This is the existing valley, with a continuous snow-packed road cut
    // through its outer forest, not a second Christmas campaign simulation.
    for(float d=0;d<length;d+=2.5f){
        auto a=deathRaceTrackAt(d),b=deathRaceTrackAt(std::min(length-.001f,d+2.5f));
        if(d+2.5f>=length)b=deathRaceTrackAt(0);
        Vec3 ar(-a.tangent.z,0,a.tangent.x),br(-b.tangent.z,0,b.tangent.x);
        Vec3 A=a.pos-ar*a.halfWidth+Vec3(0,.055f,0),B=b.pos-br*b.halfWidth+Vec3(0,.055f,0),C=b.pos+br*b.halfWidth+Vec3(0,.055f,0),D=a.pos+ar*a.halfWidth+Vec3(0,.055f,0);
        const bool ice=deathRaceSurface(a.pos)==1;
        k.mesh(ice?MAT_METAL:MAT_GROUND).addQuad(D,C,B,A,normalize(cross(C-D,B-D)),{0,d/4},{0,(d+2.5f)/4},{4,(d+2.5f)/4},{4,d/4},ice?Vec3(.49f,.73f,.83f):Vec3(.38f,.47f,.56f));
        // Packed-snow soft shoulder (2.5 m drivable, with drag) and white
        // edge lines, so the road boundary reads at speed in flat light.
        for(int side:{-1,1}){
            const Vec3 innerA=a.pos+ar*(side*a.halfWidth)+Vec3(0,.04f,0);
            const Vec3 innerB=b.pos+br*(side*b.halfWidth)+Vec3(0,.04f,0);
            const Vec3 outerA=a.pos+ar*(side*(a.halfWidth+2.6f))+Vec3(0,.04f,0);
            const Vec3 outerB=b.pos+br*(side*(b.halfWidth+2.6f))+Vec3(0,.04f,0);
            auto& shoulder=k.mesh(MAT_GROUND);
            if(side>0)shoulder.addQuad(outerA,outerB,innerB,innerA,{0,1,0},{0,d/4},{1,(d+2.5f)/4},{2,(d+2.5f)/4},{2,d/4},{.55f,.62f,.70f});
            else shoulder.addQuad(innerA,innerB,outerB,outerA,{0,1,0},{0,d/4},{1,(d+2.5f)/4},{2,(d+2.5f)/4},{2,d/4},{.55f,.62f,.70f});
            if(!circuit::opening(d,side))
                k.tube(MAT_WHITE,a.pos+ar*(side*(a.halfWidth-.35f))+Vec3(0,.085f,0),
                       b.pos+br*(side*(b.halfWidth-.35f))+Vec3(0,.085f,0),.045f,{.92f,.96f,1},false,4,false);
        }
        if(a.pos.y>0||b.pos.y>0){
            const Vec3 downA(0,A.y+.1f,0),downB(0,B.y+.1f,0),wall(.39f,.43f,.46f);
            const Vec3 edgeA=a.pos-ar*(a.halfWidth+2.6f)+Vec3(0,.04f,0),edgeB=b.pos-br*(b.halfWidth+2.6f)+Vec3(0,.04f,0);
            const Vec3 edgeC=b.pos+br*(b.halfWidth+2.6f)+Vec3(0,.04f,0),edgeD=a.pos+ar*(a.halfWidth+2.6f)+Vec3(0,.04f,0);
            auto& sides=k.mesh(MAT_CONCRETE);
            sides.addQuad(edgeA,edgeB,edgeB-downB,edgeA-downA,-ar,{0,0},{1,0},{1,B.y*.4f},{0,A.y*.4f},wall);
            sides.addQuad(edgeD-downA,edgeC-downB,edgeC,edgeD,ar,{0,D.y*.4f},{1,C.y*.4f},{1,0},{0,0},wall);
        }
        if(ice&&int(d/2.5f)%4==0)for(int side:{-1,1})k.tube(MAT_WHITE,a.pos+ar*(side*2.f)+Vec3(0,.08f,0),b.pos+ar*(side*3.f)+Vec3(0,.08f,0),.023f,{.68f,.89f,1},false,4);
        if(int(d/2.5f)%2==0)for(int side:{-1,1}){const Vec3 bank=a.pos+ar*(side*(a.halfWidth-.8f));if(deathRaceSurface(bank)==2)
            k.ellipsoid(MAT_WHITE,Mat4::translation(bank+Vec3(0,.06f,0))*Mat4::rotationY(std::atan2(-a.tangent.x,-a.tangent.z)),{1.9f,.32f,2.7f},{.79f,.87f,.94f},12,6,.07f,int(d),3);}
        if(int(d/2.5f)%3==0)k.tube(MAT_WHITE,a.pos+Vec3(0,.07f,0),b.pos+Vec3(0,.07f,0),.035f,{.95f,.79f,.32f},false,4);
        if(int(d/2.5f)%2==0)for(int side:{-1,1}){
            if(circuit::opening(d,side))continue;
            const Vec3 at=a.pos+ar*(side*(a.halfWidth+2.75f));
            const Mat4 m=Mat4::translation(at+Vec3(0,.60f,0))*Mat4::rotationY(std::atan2(-a.tangent.x,-a.tangent.z));
            k.boxM(MAT_CONCRETE,m,{.40f,1.2f,4.9f},{.48f,.53f,.57f},1.5f);
            k.boxM(MAT_WHITE,m*Mat4::translation({0,.61f,0}),{.48f,.10f,4.92f},{.88f,.92f,.98f},2);
            k.boxM(MAT_WHITE,m*Mat4::translation({-side*.215f,.22f,0}),{.025f,.18f,2.4f},side<0?Vec3(.92f,.18f,.13f):Vec3(.20f,.60f,.98f),1);
        }
    }
    buildCircuitBranches(k);
    // Slalom edge chicanes on the straights (alternating sides, always
    // opposite or clear of the branch merge on that stretch), painted
    // chevrons before both bends and the narrow section, and the main-road
    // boost pads. Placements avoid gates/forks/ramps/rail crossings.
    chicane(k,300,1,true);chicane(k,660,1,true);chicane(k,850,-1,false);
    chicane(k,980,-1,true);chicane(k,1450,1,true);chicane(k,1580,-1,false);
    chicane(k,2050,1,true);
    for(float d:{length-230,length-180,length-130,935.f,985.f,1035.f})paintChevron(k,d,3.6f,false);
    for(float d:{398.f,428.f,458.f})paintChevron(k,d,0,true);
    for(const auto& pad:circuit::boostPads()){
        const auto road=deathRaceTrackAt(pad.distance);
        const Mat4 m=Mat4::translation(road.pos)*Mat4::rotationY(std::atan2(-road.tangent.x,-road.tangent.z));
        k.boxM(MAT_METAL,m*Mat4::translation({pad.side,.09f,0}),{3.4f,.06f,8},{.10f,.80f,.75f},1);
        const Vec3 apex=roadPoint(pad.distance+3,pad.side,.16f);
        for(int side:{-1,1})
            k.tube(MAT_WHITE,roadPoint(pad.distance-3,pad.side+side*1.2f,.16f),apex,.09f,{1,.75f,.20f},false,5);
    }
    for(float u:{.237f,.602f}){const auto road=deathRaceTrackAt(length*u);const Vec3 right(-road.tangent.z,0,road.tangent.x);
        for(int side:{-1,1}){const Mat4 sign=Mat4::translation(road.pos+right*(side*(road.halfWidth+3.1f))+Vec3(0,2.5f,0))*Mat4::rotationY(std::atan2(-road.tangent.x,-road.tangent.z));
            k.boxM(MAT_METAL,sign*Mat4::translation({0,-1.25f,0}),{.07f,2.5f,.07f},{.25f,.3f,.34f});
            k.boxM(MAT_WHITE,sign,{1.4f,.85f,.1f},{.15f,.65f,.85f});
            for(int i=-1;i<=1;++i)k.boxM(MAT_WHITE,sign*Mat4::translation({i*.3f,0,-.07f})*Mat4::rotationZ(.3f),{.07f,.58f,.02f},{.9f,.96f,1});
        }}
    for(int gate=0;gate<DEATH_RACE_GATES;gate++){
        const auto p=deathRaceTrackAt(length*gate/DEATH_RACE_GATES);const Vec3 right(-p.tangent.z,0,p.tangent.x);
        const float width=p.halfWidth+3.1f;
        for(int side:{-1,1}){
            const Vec3 foot=p.pos+right*(side*width);
            k.tube(MAT_METAL,foot,foot+Vec3(0,6,0),.18f,{.20f,.24f,.27f},false,10);
            k.box(MAT_CONCRETE,foot+Vec3(0,.3f,0),{1,.6f,1},{.34f,.38f,.43f},false);
            k.cyl(MAT_WHITE,foot+Vec3(0,5.7f,0),.24f,.36f,gate==0?Vec3(1,.30f,.16f):Vec3(.2f,.85f,1),false,12);
        }
        k.tube(MAT_METAL,p.pos-right*width+Vec3(0,6,0),p.pos+right*width+Vec3(0,6,0),.13f,{.25f,.29f,.34f},false,10);
        const Mat4 m=Mat4::translation(p.pos+Vec3(0,5.45f,0))*Mat4::rotationY(std::atan2(-p.tangent.x,-p.tangent.z));
        k.boxM(MAT_METAL,m,{7,.85f,.15f},{.06f,.12f,.16f},2);
        for(int i=0;i<14;i++)k.boxM(MAT_WHITE,m*Mat4::translation({-3.25f+i*.5f,.15f,-.09f}),{.5f,.42f,.035f},i%2?Vec3(.9f,.94f,.98f):Vec3(.07f,.10f,.13f),1);
        if(gate==0)for(int i=0;i<24;i++)k.boxM(MAT_WHITE,Mat4::translation(p.pos+right*(-p.halfWidth+(i+.5f)*p.halfWidth/12)+Vec3(0,.08f,0))*Mat4::rotationY(std::atan2(-p.tangent.x,-p.tangent.z)),{p.halfWidth/12,.02f,1.4f},i%2?Vec3(.9f,.94f,.98f):Vec3(.06f,.08f,.1f),1);
    }
}
void buildDeathRaceLevel(Game& g){LevelKit k(g.colliders,g.lamps,g.ramps);buildDeathRaceLayout(k);k.finish(g.levelMeshes);k.finishGlow(g.glowMesh);}
void deathRaceDefine(MapDef& d){
    d.key="death_race";d.name="CHRISTMAS CIRCUIT";d.build=buildDeathRaceLevel;d.bounds={-148,-580,148,575};d.modes=MM_TDM|MM_PRACTICE;
    d.light={{.16f,.22f,.32f},.0012f,normalize(Vec3(-.35f,.79f,-.42f)),{.72f,.81f,.98f},{.34f,.40f,.49f},.7f,false,6,1.f,19,1.2f};
    d.meta={"amb_highrise_wind_height","thumb_christmas","Two combat cars race the snowbound Frostlight valley. Forest bends, village overlooks, ramps and a lit finish line.","race|snow|team|vehicle"};
    DeathRaceState race;race.reset(1);PvpRules r;r.deathRaceAuthored=true;r.modeMask=1u<<PVP_DEATH_RACE;r.respawnDelay=2;r.protectTime=1.5f;r.timeLimit[PVP_DEATH_RACE]=r.scoreLimit[PVP_DEATH_RACE]=0;
    for(int t=0;t<2;t++)for(int role=0;role<2;role++){
        const Vec3 pos=deathRaceSeat(race.cars[t],role)-Vec3(0,.55f,0);r.team[t].push_back({pos,race.cars[t].yaw});r.ffa.push_back(r.team[t].back());(t?d.teamB:d.teamA).push_back(pos);d.ffaSpawns.push_back(pos);
    }
    r.fallback=r.ffa;d.playerSpawn=r.ffa.front().pos;for(int i=0;i<9;i++)d.lanSpawns[i]=r.ffa[i%4].pos;pvpRegisterRules(d.id,r);
}
