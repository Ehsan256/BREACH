#include "game.h"
#include "death_race_rush.h"
#include "death_race_hazards.h"
#include <algorithm>
#include <cmath>

namespace {
const Vec3 iron(.12f,.16f,.2f),black(.034f,.042f,.047f),brass(1,.56f,.075f),white(.8f,.91f,1);
Mat4 trackFrame(const DeathRaceTrackPoint& road){
    return Mat4::translation(road.pos)*Mat4::rotationY(std::atan2(-road.tangent.x,-road.tangent.z));
}
struct CircuitModels {
    Mesh loco,freight,lamps,signal,bar,oil,boards,cable,clasp,beacon,halo,turn;
    CircuitModels(){
        for(bool engine:{false,true}){
            MeshBuilder b;
            const Vec3 paint=engine?Vec3(.85f,.21f,.035f):Vec3(.085f,.33f,.43f);
            b.addBox({0,1.08f,0},{7.85f,.38f,3.18f},iron);
            b.addBox({0,.83f,0},{8.10f,.21f,.55f},black);
            for(int end:{-1,1}){
                b.addBox({end*2.45f,.72f,0},{2.12f,.52f,2.58f},black);
                for(int side:{-1,1})for(int axle:{-1,1}){
                    const Mat4 wheel=Mat4::translation({end*2.47f+axle*.58f,.61f,side*1.16f})*Mat4::rotationX(PI*.5f);
                    b.addCylinderMat(wheel,.46f,.28f,14,iron);
                    b.addCylinderMat(wheel,.22f,.36f,10,{.36f,.4f,.45f});
                }
            }
            if(engine){
                b.addRoundedBox({-.83f,2.47f,0},{5.76f,2.55f,2.9f},.12f,paint);
                b.addRoundedBox({2.65f,2.86f,0},{2.22f,3.35f,2.98f},.14f,paint);
                b.addBox({2.65f,4.56f,0},{2.4f,.16f,3.23f},iron);
                b.addBox({3.77f,3.72f,0},{.08f,.86f,2.65f},black);
                b.addBox({3.83f,3.72f,0},{.07f,.87f,.08f},iron);
                b.addBox({3.77f,1.37f,0},{.34f,.47f,3.30f},brass);
                for(float x:{-2.6f,-1.6f})b.addCylinder({x,3.98f,0},.28f,.65f,12,black);
                for(int side:{-1,1}){
                    b.addBox({2.64f,3.69f,side*1.50f},{1.58f,.89f,.06f},black);
                    for(int i=0;i<14;++i)b.addBox({-3.3f+i*.29f,2.85f,side*1.46f},{.13f,.95f,.08f},iron);
                    b.addBox({0,1.86f,side*1.5f},{7.36f,.21f,.09f},brass);
                }
            }else{
                b.addBox({0,2.75f,0},{7.54f,3,2.97f},paint);
                b.addRoundedBox({0,4.29f,0},{7.63f,.26f,3.11f},.09f,white);
                for(int side:{-1,1}){
                    for(int rib=-8;rib<=8;rib++)b.addBox({rib*.435f,2.76f,1.52f*side},{.08f,2.88f,.1f},iron);
                    b.addBox({0,2.65f,side*1.6f},{2.84f,2.6f,.12f},iron);
                    for(int d:{-1,1})b.addBoxMat(Mat4::translation({0,2.65f,side*1.69f})*Mat4::rotationZ(d*.7f),{3.25f,.13f,.09f},brass);
                    b.addBox({0,1.35f,side*1.59f},{7.54f,.11f,.08f},brass);
                }
            }
            (engine?loco:freight)=b.build();
        }
        MeshBuilder light,red,gate,pool,slats,line,hook,timer,rim,arrow;
        for(int side:{-1,1}){
            light.addBox({3.84f,2.75f,side*.95f},{.11f,.4f,.47f},{1,.89f,.58f});
            timer.addBox({side*.46f,0,0},{.11f,.5f,.56f},iron);
            hook.addBox({side*.18f,0,0},{.07f,.34f,.44f},brass);
            arrow.addBoxMat(Mat4::translation({0,side*.40f,0})*Mat4::rotationZ(-side*.63f),{1.48f,.24f,.12f},brass);
        }
        for(int i=0;i<10;++i)gate.addBox({.31f+i*.62f,0,0},{.62f,.19f,.15f},i%2?white:Vec3(.84f,.045f,.015f));
        for(int i=0;i<7;++i){
            const float a=i*2.4f;
            pool.addCylinder({std::sin(a)*1.14f,.007f*i,std::cos(a)*.72f},1.07f,.025f,14,{.023f,.018f,.05f});
            pool.addBoxMat(Mat4::rotationY(a)*Mat4::translation({0,.08f,1.28f}),{.55f,.012f,.048f},{.28f,.20f,.48f});
        }
        for(int j=0;j<5;++j)slats.addBox({0,.56f+j*.42f,0},{8,.32f,.11f},j%2?Vec3(.45f,.22f,.08f):Vec3(.65f,.38f,.17f));
        for(int side:{-1,1}){
            slats.addBox({side*2.7f,1.42f,.1f},{.28f,2.8f,.2f},Vec3(.29f,.13f,.05f));
            slats.addBoxMat(Mat4::translation({side*1.8f,1.42f,.26f})*Mat4::rotationZ(.54f*side),{4.4f,.22f,.13f},brass);
        }
        red.addCylinderMat(Mat4::rotationX(PI*.5f),.25f,.08f,14,white);
        line.addCylinder({0,-.5f,0},.047f,1,8,{.15f,.86f,1});
        hook.addBox({0,0,0},{.34f,.23f,.3f},iron);
        timer.addRoundedBox({0,0,0},{.94f,.48f,.53f},.06f,black);
        timer.addBox({0,-.31f,0},{1.18f,.13f,.70f},iron);
        rim.addRoundedBox({0,.23f,0},{.65f,.13f,.37f},.05f,{1,.06f,.01f});
        for(int side:{-1,1})rim.addBox({0,0,side*.27f},{.66f,.12f,.05f},{1,.14f,.015f});
        lamps=light.build();signal=red.build();bar=gate.build();oil=pool.build();boards=slats.build();
        cable=line.build();clasp=hook.build();beacon=timer.build();halo=rim.build();turn=arrow.build();
    }
};
}

void Game::deathRaceRushDraw(){
    using namespace circuit;
    static CircuitModels m;
    const auto eye=sceneFrame.camPos;
    const float now=race.time+(net.active()&&!net.isHost()?std::min(.08f,raceRt.age):0.f);
    auto draw=[&](Mesh& mesh,const Mat4& transform,Vec3 tint=Vec3(1),float glow=0){
        sceneShader.setMat4("uModel",transform);sceneShader.set3f("uBaseColor",tint);
        sceneShader.set1f("uEmissive",glow);mesh.draw();
    };
    const int own=race.teamOf(pvpLocalId());
    const auto& car=race.cars[own>=0?own:0];
    for(int i=0;i<routeCount;++i){
        const auto& r=routes()[i];const auto start=branch(i,r.begin);
        if(i==timber&&car.rush.finalLap)continue;   // collapsed: no arrows into it
        if(length2(start.pos-eye)<135*135){
            for(int j=0;j<3;++j){
                const auto marker=branch(i,r.begin-j*6);
                draw(m.turn,trackFrame(marker)*Mat4::translation({r.side*2.55f,1.8f,0})*Mat4::rotationY(r.side>0?0:PI),
                     Vec3(1),.72f+.37f*std::sin(now*7+j*2));
            }
        }
        // Earlier shortcut signage: floating arrows in the branch lane from
        // 180 m out, so the commit decision is not made at the mouth.
        if(own>=0&&car.rush.route<0)for(float back:{180.f,120.f,60.f}){
            const auto marker=deathRaceTrackAt(r.begin-back);
            if(length2(marker.pos-eye)>160*160)continue;
            draw(m.turn,trackFrame(marker)*Mat4::translation({r.side*4.6f,1.7f,0})*Mat4::rotationY(r.side>0?0:PI),
                 Vec3(1),.55f+.30f*std::sin(now*5+back*.05f));
        }
    }
    for(int j=0;j<3;++j)if(!(car.rush.planks&(1<<j))){
        const auto point=branch(timber,routes()[timber].begin+68+j*58);
        if(length2(point.pos-eye)<120*120)draw(m.boards,trackFrame(point));
    }
    for(int j=0;j<circuit::def().crossings;++j){
        const auto tr=circuit::train(j,now);const auto f=trackFrame(tr.rail);
        if(length2(tr.rail.pos-eye)>215*215)continue;
        const bool warning=tr.approach||tr.blocked;
        for(int side:{-1,1}){
            for(int lamp:{-1,1}){
                const bool lit=warning&&((int(now*4)%2==1)==(lamp>0));
                draw(m.signal,f*Mat4::translation({side*8.4f+lamp*.4f,2.48f,4.26f}),
                     lit?Vec3(1,.04f,.015f):!warning?Vec3(.1f,.68f,.32f):Vec3(.20f,.04f,.02f),lit?2.4f:.32f);
            }
            const float lift=tr.blocked?0:tr.approach?smoothstepf(0,1.8f,tr.until):
                smoothstepf(0,1.1f,(j?27.f:23.f)-tr.until-(trainLength+24)/circuit::trainSpeed);
            draw(m.bar,f*Mat4::translation({side*8.4f,.93f,4.25f})*Mat4::rotationY(side<0?0:PI)*Mat4::rotationZ(lift*1.49f)*Mat4::scaling({1.3f,1,1}));
        }
        for(int carIndex=0;carIndex<9;++carIndex){
            const float x=tr.nose-4-8*carIndex;
            if(std::fabs(x)>87)continue;
            const auto xf=f*Mat4::translation({x,.12f+.023f*std::sin(now*16+carIndex),0});
            draw(carIndex?m.freight:m.loco,xf,carIndex%3==2?Vec3(.64f,.77f,.8f):Vec3(1));
            if(!carIndex)draw(m.lamps,xf,Vec3(1),2);
        }
    }
    for(int t=0;t<race.carCount;++t){
        const auto& c=raceRt.visual[t];const auto& r=c.rush;
        for(const auto& slick:r.slicks)if(slick.life>0&&length2(eye-slick.pos)<105*105){
            float side=0;
            const auto road=deathRaceProject(slick.pos,&side);
            const float size=.72f+.28f*std::min(1.f,slick.life);
            float slope=deathRaceRoadHeight(road.distance+1)-deathRaceRoadHeight(road.distance-1);
            // Read the road beneath the slick, even after its owner has merged.
            for(int i=0;i<routeCount;++i){
                const auto& lane=routes()[i];
                if(road.distance>=lane.begin&&road.distance<lane.end&&side*lane.side>road.halfWidth){
                    slope=routeHeight(i,road.distance+1)-routeHeight(i,road.distance-1);
                    break;
                }
            }
            draw(m.oil,Mat4::translation(slick.pos+Vec3(0,.16f,0))*Mat4::rotationY(std::atan2(-road.tangent.x,-road.tangent.z))*
                 Mat4::rotationX(std::atan(slope*.5f))*Mat4::scaling({size,1,size}));
        }
        if(c.respawn>0||length2(eye-c.pos)>155*155)continue;
        const Mat4 root=deathRaceTransform(c);
        if(race.potato.carrier==t){
            const auto mount=root*Mat4::translation(deathRacePotatoLocal());
            draw(m.beacon,mount);
            draw(m.halo,mount,Vec3(1),1.7f+1.25f*std::sin(6*now+race.potato.fuse*race.potato.fuse));
        }
        if(r.hook>0){
            const int hooked=circuit::hookRival(race,t);
            const auto target=deathRaceTransform(raceRt.visual[hooked>=0?hooked:race.rivalOf(t)]);
            const Vec3 start=root.transformPoint({-.93f,1.45f,-2.34f}),end=target.transformPoint({-.92f,1.12f,2.36f});
            const float sag=clampf(length(end-start)*.011f,0,.62f);
            Vec3 last=start;
            for(int k=1;k<=6;++k){
                const float u=k/6.f;
                const Vec3 next=lerp(start,end,u)-Vec3(0,4*sag*u*(1-u),0);
                const auto delta=next-last;
                const float len=length(delta);
                if(len>.001f)draw(m.cable,Mat4::translation((last+next)*.5f)*Mat4::rotationY(std::atan2(delta.x,delta.z))*
                    Mat4::rotationX(std::acos(clampf(delta.y/len,-1,1)))*Mat4::scaling({1,len,1}),Vec3(1),.72f);
                last=next;
            }
            draw(m.clasp,target*Mat4::translation({-.92f,1.12f,2.36f}));
        }
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
}

// Red triggers on their posts, then whatever each trap drops on the road.
void Game::deathRaceHazardDraw(){
    static Mesh post,target,boulder,pool,stick,flame;static bool ready=false;
    if(!ready){
        MeshBuilder a,b,c,d;
        a.addCylinder({0,-3.2f,0},.14f,3.2f,10,{.22f,.17f,.12f});post=a.build();
        b.addCylinder({0,-.75f,0},.85f,1.5f,16,{.85f,.07f,.04f});
        for(float y:{-.55f,.55f})b.addCylinder({0,y,0},.9f,.16f,16,{.95f,.85f,.55f});target=b.build();
        c.addSphere({0,0,0},{1.1f,.85f,1},{.46f,.27f,.17f},8,5);boulder=c.build();
        d.addCylinder({0,0,0},1,.04f,18,{.20f,.42f,.62f});pool=d.build();
        MeshBuilder e,g;
        for(int k=-1;k<=1;++k){e.addCylinder({k*.22f,0,0},.1f,.75f,10,{.80f,.07f,.04f});e.addCylinder({k*.22f,.75f,0},.02f,.22f,6,{.12f,.1f,.08f});}
        e.addBox({0,.38f,0},{.7f,.1f,.26f},{.16f,.13f,.1f});stick=e.build();
        g.addSphere({0,0,0},{.5f,1,.5f},{1,.55f,.1f},8,6);flame=g.build();ready=true;
    }
    const Vec3 eye=sceneFrame.camPos;
    auto draw=[&](Mesh& mesh,const Mat4& at,float glow,Vec3 tint=Vec3(1)){
        sceneShader.setMat4("uModel",at);sceneShader.set1f("uEmissive",glow);sceneShader.set3f("uBaseColor",tint);mesh.draw();};
    // Last-lap collapse: rock across the road and over the trestle mouth.
    if(hazard::collapsed(race)){
        std::array<Vec3,hazard::DEBRIS_MAX> rocks;const int n=hazard::debris(race,rocks);
        for(int j=std::max(0,n-9);j<n;++j)if(length2(rocks[j]-eye)<170*170)
            draw(boulder,Mat4::translation(rocks[j])*Mat4::rotationY(j*1.7f)*Mat4::scaling({.7f,.75f,.7f}),0);
    }
    if(hazard::enabled(race))for(int i=0;i<DeathRaceState::TRAPS;++i){
        const Vec3 at=hazard::trigger(i);
        if(length2(at-eye)<170*170){
            const bool armed=hazard::armed(race,i);
            draw(post,Mat4::translation(at),0);
            draw(target,Mat4::translation(at),armed?.8f+.6f*std::sin(race.time*6):0,armed?Vec3(1):Vec3(.3f));
        }
        const auto zone=hazard::zone(i);
        if(race.trapAt[i]<0||length2(zone.pos-eye)>170*170)continue;
        const float age=race.time-race.trapAt[i];const Vec3 right(-zone.tangent.z,0,zone.tangent.x);
        const auto kind=hazard::trap(i).kind;
        const float fall=std::max(0.f,1-age/hazard::warnSeconds);
        if(kind==hazard::ROCKSLIDE)for(int k=0;k<hazard::BOULDERS;++k)
            draw(boulder,Mat4::translation(hazard::boulder(i,k)+Vec3(0,fall*(9+k%4),0))*Mat4::rotationY(k*1.3f)*Mat4::scaling({.7f,.7f,.7f}),0);
        else if(kind==hazard::DYNAMITE)for(int k=-1;k<=1;++k){
            const Vec3 ground=zone.pos+zone.tangent*(k*6.f)+right*(k*zone.halfWidth*.45f);
            if(fall>0){   // lit bundles lying in the road
                draw(stick,Mat4::translation(ground+Vec3(0,.1f,0)),.15f);
                draw(flame,Mat4::translation(ground+Vec3(0,1.15f,0))*Mat4::scaling({.16f,.14f+.06f*std::sin(race.time*40+k),.16f}),3);
            }else{
                draw(pool,Mat4::translation(ground+Vec3(0,.12f,0))*Mat4::scaling({2.2f,1,2.2f}),0,Vec3(.15f,.1f,.06f));
                const float burn=std::max(0.f,1-(age-hazard::warnSeconds)/2);
                if(burn>0)for(int n=0;n<5;++n)draw(flame,Mat4::translation(ground+Vec3(std::sin(n*2.4f)*.9f,.5f,std::cos(n*2.4f)*.9f))*
                    Mat4::scaling({burn,burn*(1.2f+.5f*std::sin(race.time*25+n)),burn}),2);
            }
        }
        else for(int j=0;j<14;j+=2){
            const float along=(j-6.5f)*2,side=std::sin(j*2.3f)*(zone.halfWidth-1);
            if(fall==0)draw(pool,Mat4::translation(zone.pos+zone.tangent*along+right*side+Vec3(0,.13f,0))*Mat4::scaling({2.6f,1,2.6f}),.25f);
        }
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
}
