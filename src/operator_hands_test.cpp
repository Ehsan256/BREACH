#include "game.h"
#include "weapon_handling.h"
#include "models.h"
#include "tactical_hands.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <utility>


namespace {
struct SleeveAudit {
    bool surface=true,volume=true,straight=true;
    float minimumArea=1,minimumWidth=1,maximumBow=0;
};
SleeveAudit sleeveSurface(int side,const Mat4& wrist,const ViewArmRig& arm) {
    SleeveAudit audit;
    MeshBuilder mesh;buildPosedViewSleeve(mesh,side,wrist,&arm);
    const int rows=viewArmSleeveRingCount();
    const size_t width=rows>0?mesh.vertices.size()/rows:0;
    if(width<4||mesh.vertices.size()%rows){audit.surface=audit.volume=audit.straight=false;return audit;}
    std::vector<Vec3> centers(rows);
    const Vec3 fore=normalize(arm.wrist-arm.elbow),upper=normalize(arm.elbow-arm.shoulder);
    int elbowSamples=0,straightSamples=0;
    for(int row=0;row<rows;++row) {
        for(size_t j=0;j+1<width;++j)centers[row]+=mesh.vertices[row*width+j].pos;
        centers[row]=centers[row]/float(width-1);
        const float t=viewArmSleeveStation(row);
        // Outside the joint, a forearm is a straight bone inside a sleeve.
        // Measure the rendered surface center instead of reimplementing its
        // skinning or elbow interpolation.
        if(t>.075f&&std::fabs(t-arm.forearm)>.13f) {
            const Vec3 start=t<arm.forearm?arm.wrist:arm.elbow,axis=t<arm.forearm?fore:upper;
            const Vec3 offset=centers[row]-start;
            const float bow=length(offset-axis*dot(offset,axis));
            audit.maximumBow=std::max(audit.maximumBow,bow);audit.straight&=bow<.002f;++straightSamples;
        }
        if(std::fabs(t-arm.forearm)<.04f) {
            // Actual polygon area and width detect flattened elbows even when
            // all IK landmarks and bone lengths still look correct.
            Vec3 area;
            for(size_t j=0;j+1<width;++j)area+=cross(mesh.vertices[row*width+j].pos-centers[row],mesh.vertices[row*width+(j+1)%(width-1)].pos-centers[row]);
            const float sectionArea=length(area)*.5f;
            audit.minimumArea=std::min(audit.minimumArea,sectionArea);
            const Vec3 normal=normalize(area),x=normalize(mesh.vertices[row*width].pos-centers[row]),z=normalize(cross(normal,x));
            float minimumWidth=1;
            for(int sample=0;sample<12;++sample) {
                const float angle=PI*sample/12;const Vec3 axis=x*std::cos(angle)+z*std::sin(angle);
                float lo=100,hi=-100;
                for(size_t j=0;j+1<width;++j){const float p=dot(mesh.vertices[row*width+j].pos-centers[row],axis);lo=std::min(lo,p);hi=std::max(hi,p);}
                minimumWidth=std::min(minimumWidth,hi-lo);
            }
            audit.minimumWidth=std::min(audit.minimumWidth,minimumWidth);
            audit.volume&=sectionArea>.0018f&&minimumWidth>.035f;++elbowSamples;
        }
    }
    audit.volume&=elbowSamples>=3;audit.straight&=straightSamples>=8;
    for(const auto& v:mesh.vertices)if(!std::isfinite(v.pos.x+v.pos.y+v.pos.z+v.normal.x+v.normal.y+v.normal.z)||std::fabs(length(v.normal)-1)>.001f)audit.surface=false;
    for(size_t i=0;i+2<mesh.indices.size();i+=3) {
        const auto a=mesh.indices[i],b=mesh.indices[i+1],c=mesh.indices[i+2];
        const auto& va=mesh.vertices[a];const auto& vb=mesh.vertices[b];const auto& vc=mesh.vertices[c];
        const Vec3 n=cross(vb.pos-va.pos,vc.pos-va.pos);
        const Vec3 radial=(va.pos+vb.pos+vc.pos-centers[a/width]-centers[b/width]-centers[c/width])/3;
        if(length2(n)<1.e-14f||dot(n,radial)<=0||dot(n,va.normal+vb.normal+vc.normal)<=0)audit.surface=false;
    }
    return audit;
}
struct CuffAudit { bool surface=true;float volumeRatio=0,minimumAreaRatio=1; };
CuffAudit cuffSurface(int side,const HandPose& fingers,const Mat4& hand,const ViewArmRig& arm,const MeshBuilder& rest) {
    CuffAudit audit;g_viewHands.poseArm(side,hand,&arm);
    std::vector<Vertex> posed;viewHandSkinCpu(side,fingers,posed);
    if(posed.size()!=rest.vertices.size()){audit.surface=false;return audit;}
    double restVolume=0,posedVolume=0;int triangles=0;
    for(size_t i=0;i+2<rest.indices.size();i+=3) {
        const auto a=rest.indices[i],b=rest.indices[i+1],c=rest.indices[i+2];
        const Vec3 ra=rest.vertices[a].pos,rb=rest.vertices[b].pos,rc=rest.vertices[c].pos;
        if(ra.y>0&&rb.y>0&&rc.y>0)continue;
        const auto& va=posed[a];const auto& vb=posed[b];const auto& vc=posed[c];
        const Vec3 n=cross(vb.pos-va.pos,vc.pos-va.pos),rn=cross(rb-ra,rc-ra);
        const float ratio=length(n)/std::max(1.e-12f,length(rn));
        audit.minimumAreaRatio=std::min(audit.minimumAreaRatio,ratio);
        audit.surface&=ratio>.02f&&dot(n,va.normal+vb.normal+vc.normal)>0;
        // Clip the actual triangles at the authored wrist plane. Material
        // seams do not all have a vertex exactly on that plane, so selecting
        // only wholly negative-Y triangles would leave a jagged open cuff.
        const Vec3 r[]={ra,rb,rc},p[]={va.pos,vb.pos,vc.pos};Vec3 clippedRest[4],clippedPose[4];int count=0;
        for(int corner=0;corner<3;++corner) {
            const int next=(corner+1)%3;
            if(r[corner].y<=0){clippedRest[count]=r[corner];clippedPose[count++]=p[corner];}
            if((r[corner].y<=0)!=(r[next].y<=0)) {
                const float t=-r[corner].y/(r[next].y-r[corner].y);
                clippedRest[count]=lerp(r[corner],r[next],t);clippedPose[count++]=lerp(p[corner],p[next],t);
            }
        }
        // Close the cut to the wrist origin. Its cap triangles contribute zero
        // to signed volume, with the same fixed anatomical cut in both meshes.
        for(int j=1;j+1<count;++j) {
            restVolume+=dot(clippedRest[0],cross(clippedRest[j],clippedRest[j+1]))/6.;
            posedVolume+=dot(clippedPose[0],cross(clippedPose[j],clippedPose[j+1]))/6.;
        }
        ++triangles;
    }
    audit.volumeRatio=std::fabs(restVolume)>1.e-9f?float(posedVolume/restVolume):0;
    audit.surface&=triangles>20&&audit.volumeRatio>.5f&&audit.volumeRatio<1.5f;
    return audit;
}
}

// Exercise the production input, ammunition, contact and skinning paths with
// every operator variant and every weapon. These are the actual meshes and
// authored reload tracks, not proxy hands or test-only animation fixtures.
int runOperatorHandsTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[operatorhandstest] %s %s",ok?"PASS":"FAIL",name);};
    const Settings settings=g_set;const UpgLevels upgrades=g_upgLocal;
    const auto savedProfile=prog::g_prof;const bool profileReadOnly=prog::g_profReadOnly,profileDirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    g_upgLocal=UpgLevels();g_set.autoReload=false;g_set.adsToggle=false;
    g_set.vmPreset=0;g_set.vmOffX=g_set.vmOffY=g_set.vmOffZ=0;g_set.vmFov=62;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.mute=true;g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;g.waveScaling=false;
    // The fixture permits the complete roster, including WWII, signature and
    // Evolution guns, while preserving finite ammunition.
    g.pvpm.active=true;g.pvpm.mode=PVP_TDM;g.openArsenalFixture=true;g.liveLoadout.perks={};
    g.width=1600;g.height=900;g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();
    auto setup=[&](int weapon) {
        g.curWeapon=weapon;g.weapons[weapon]=WeaponState();auto& w=g.weapons[weapon];
        w.mag=WEAPONS[weapon].magSize;w.reserve=WEAPONS[weapon].startReserve;
        w.armoryConfigured=true;w.configuration.weapon=weapon;
        g.player=PlayerState();g.player.pos={};g.player.onGround=true;g.player.health=100;
        g.vm=ViewmodelState();g.vm.dbgInit=true;g.vm.dbgReload=-1;
        g.adsT=g.scopeFade=0;g.aiming=g.adsLatch=false;g.vmKick=g.vmFlash=g.bloom=0;
        g.sprintOutT=g.fireBufT=g.recoilShot=g.recoilIdleT=0;
        g.throwTimer=g.meleeTimer=g.pvpDroneLaunchT=0;g.cooking=false;g.wpnMenuOpen=false;
        g.enemies.clear();g.droppedMags.clear();g.grenadesList.clear();g.fx.ps.clear();
        g.actQueue=ActionQueue();g.gameTime=0;g.frameTime=1.f/120;
        for(bool& key:g.keys)key=false;for(bool& key:g.pressed)key=false;
        for(int i=0;i<3;i++)g.mouseDown[i]=g.mousePressed[i]=false;
    };
    auto tick=[&](float dt=1.f/120) {
        g.frameTime=dt;g.gameTime+=dt;g.updateWeapons(dt);g.fovNow=g.currentFov();
        for(bool& key:g.pressed)key=false;for(bool& button:g.mousePressed)button=false;
    };
    auto finite=[](const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);};
    auto valid=[&](const HandlingPoseSample& p,bool skin=false) {
        bool ok=true;
        for(int side=0;side<2;side++)if(p.visible[side]) {
            const auto& arm=p.arms[side];
            ok&=finite(arm.elbow)&&finite(arm.wrist)&&arm.reachError<.025f;
            ok&=std::fabs(length(arm.elbow-arm.shoulder)-.33f)<.001f;
            ok&=std::fabs(length(arm.wrist-arm.elbow)-.31f)<.001f;
            for(int digit=0;digit<5;digit++)for(int segment=0;segment<3;segment++) {
                const auto& joints=p.landmarks[side].joints[digit];
                ok&=finite(joints[segment+1]);
                ok&=std::fabs(length(joints[segment+1]-joints[segment])-viewHandFingerLength(side,digit,segment))<.001f;
            }
            if(skin) {
                g_viewHands.poseArm(side,p.wrist[side],&p.arms[side]);
                std::vector<Vertex> vertices;viewHandSkinCpu(side,p.fingers[side],vertices);
                ok&=!vertices.empty();
                for(const auto& vertex:vertices)ok&=finite(vertex.pos)&&finite(vertex.normal)&&length(vertex.normal)>.5f;
            }
        }
        return ok;
    };
    bool sawMagazine=false,sawAction=false;
    std::FILE* armAudit=std::getenv("MW4_ARM_AUDIT")?std::fopen("operator-arm-audit.csv","w"):nullptr;
    if(armAudit) {
        std::fprintf(armAudit,"weapon,empty,phase,t,total,side,wx,wy,wz,hx,hy,hz,sx,sy,sz,ex,ey,ez,reach,alignment,trackYaw");
        for(int i=0;i<16;++i)std::fprintf(armAudit,",hand%d",i);
        for(int i=0;i<16;++i)std::fprintf(armAudit,",model%d",i);
        std::fprintf(armAudit,"\n");
    }
    const char* operators[]={"Ghost","Price","Soap","Farah","Default"};
    const char* selectedSkin=std::getenv("MW4_ARM_TEST_SKIN");
    const int firstSkin=selectedSkin?clampInt(std::atoi(selectedSkin),0,4):0;
    const int lastSkin=selectedSkin?firstSkin+1:5;
    for(int skin=firstSkin;skin<lastSkin;skin++) {
    viewHandSelect(skin);g_set.skin=skin;
    if(skin==firstSkin)for(int fps:{30,60,240}) {
        bool continuous=true,periodic=true,surface=true;float maximumSpeed=0,returnError=0;
        for(int side=0;side<2;++side) {
            // An unchanged wrist position/direction isolates pronation from
            // ordinary whole-arm movement. Cross the angular seam three times
            // so a finite-pose test cannot miss a one-frame cloth flip or an
            // unwrapped angle accumulating full turns between reloads.
            const Mat4 base=Mat4::translation({side?-.20f:.20f,-.16f,-.37f})*Mat4::rotationX(-1.1f);
            auto arm=solveViewArm(side,base);MeshBuilder first,previous;
            buildPosedViewSleeve(first,side,base,&arm);previous=first;
            for(int frame=1;frame<=fps*4;++frame) {
                const float turns=std::min(3.f,frame/float(fps));
                const Mat4 hand=base*Mat4::rotationY(2*PI*turns);
                arm=advanceViewArm(side,hand,&arm,1.f/fps);
                MeshBuilder mesh;buildPosedViewSleeve(mesh,side,hand,&arm);
                continuous&=mesh.vertices.size()==previous.vertices.size();
                if(mesh.vertices.size()==previous.vertices.size())for(size_t i=0;i<mesh.vertices.size();++i)
                    maximumSpeed=std::max(maximumSpeed,length(mesh.vertices[i].pos-previous.vertices[i].pos)*fps);
                if(frame%std::max(1,fps/4)==0)surface&=sleeveSurface(side,hand,arm).surface;
                previous=std::move(mesh);
            }
            periodic&=previous.vertices.size()==first.vertices.size();
            if(previous.vertices.size()==first.vertices.size())for(size_t i=0;i<first.vertices.size();++i)
                returnError=std::max(returnError,length(previous.vertices[i].pos-first.vertices[i].pos));
        }
        if(maximumSpeed>=1.f||returnError>=.0001f||!surface)
            logLine("[operatorhandstest] periodic sleeve %dFPS maximumVertexSpeed%.5fm/s returnError%.6fm surface%d",fps,maximumSpeed,returnError,int(surface));
        char label[180];std::snprintf(label,sizeof label,"actual sleeve surface crosses repeated wrist-roll seams smoothly at%dFPS without winding or inverted faces",fps);
        check(label,continuous&&periodic&&surface&&maximumSpeed<1.f&&returnError<.0001f);
    }
    MeshBuilder cuffMesh[2];
    for(int side=0;side<2;++side) {
        std::vector<uint8_t> a,b;std::vector<float> weights;tacticalHandsMesh(side,cuffMesh[side],a,b,weights);
    }
    bool independentWrist=true,twistVisible=true;float upperDrift=0,elbowDrift=0;
    for(int side=0;side<2;++side) {
        const Mat4 hand=Mat4::translation({side?-.20f:.20f,-.16f,-.37f})*Mat4::rotationX(-1.1f);
        const auto rig=solveViewArm(side,hand);MeshBuilder reference;buildPosedViewSleeve(reference,side,hand,&rig);
        const size_t width=reference.vertices.size()/viewArmSleeveRingCount();
        for(int gesture=0;gesture<4;++gesture) {
            const bool twist=gesture<2;
            const Mat4 posed=hand*(twist?Mat4::rotationY(gesture?1.1f:-1.1f):Mat4::rotationX(gesture==2?-.3f:.3f));
            const auto moved=solveViewArm(side,posed);MeshBuilder mesh;buildPosedViewSleeve(mesh,side,posed,&moved);
            elbowDrift=std::max(elbowDrift,length(moved.elbow-rig.elbow));
            independentWrist&=mesh.vertices.size()==reference.vertices.size();float distalMotion=0;
            if(mesh.vertices.size()!=reference.vertices.size())continue;
            for(size_t i=0;i<mesh.vertices.size();++i) {
                const float station=viewArmSleeveStation(int(i/width));
                const float change=length(mesh.vertices[i].pos-reference.vertices[i].pos);
                if(station>rig.forearm+.13f)upperDrift=std::max(upperDrift,change);
                if(station>.075f&&station<.15f)distalMotion=std::max(distalMotion,change);
            }
            if(twist)twistVisible&=distalMotion>.005f;
        }
    }
    if(upperDrift>.002f||elbowDrift>.002f)logLine("[operatorhandstest] isolated wrist skin%d upperarm drift%.6f elbow drift%.6f",skin,upperDrift,elbowDrift);
    char isolatedLabel[180];std::snprintf(isolatedLabel,sizeof isolatedLabel,"%s: wrist flex and pronation leave the elbow and upper-arm surface stable",operators[skin]);
    check(isolatedLabel,independentWrist&&twistVisible&&upperDrift<.002f&&elbowDrift<.002f);
    prog::g_prof.arsenalGadgets={{GT_FRAG,GT_FLASH,GT_SMOKE}};
    g.gadgetKit[0]=GT_FRAG;g.gadgetKit[1]=GT_FLASH;g.gadgetKit[2]=GT_SMOKE;
    for(int weapon=0;weapon<WEAPON_COUNT;weapon++) {
        char label[180];const auto& def=WEAPONS[weapon];const auto& profile=weaponHandling(weapon);
        auto named=[&](const char* text,bool ok){std::snprintf(label,sizeof label,"%s / %s: %s",operators[skin],def.name,text);check(label,ok);};
        setup(weapon);for(int frame=0;frame<90;frame++)tick();
        bool ready=g.curWeapon==weapon&&valid(handlingSample(g.vm.handling),true);
        if(def.kind!=1) {
            const auto pose=handlingSample(g.vm.handling);
            const Vec3 pad=pose.landmarks[0].joints[1][3];
            // Pulling a trigger transitions to its fitted pose during fire;
            // inspect that exact pose independently of the relaxed idle finger.
            const auto trigger=viewHandLandmarks(0,profile.triggerPose,pose.wrist[0]);
            const float triggerError=length(trigger.joints[1][3]-g.vm.model.transformPoint(profile.trigger));
            if(triggerError>=.018f)logLine("[operatorhandstest] trigger fit skin%d weapon%d error%.6fm",skin,weapon,triggerError);
            ready&=finite(pad)&&triggerError<.018f;
        }
        named("fixed anatomical fingers, reachable arms and valid skinned geometry at idle",ready);

        if(def.kind==0||def.kind==2) {
            const float duration=g.adsDuration(weapon);g.mouseDown[1]=g.mousePressed[1]=true;
            int frames=0;while(g.adsT<.99999f&&frames<240){tick();frames++;}
            const bool aimed=g.aiming&&g.curWeapon==weapon&&g.adsT>.999f&&frames/120.f>=duration-.001f&&frames/120.f<duration+1.f/120+.001f&&valid(handlingSample(g.vm.handling),true);
            if(weapon==W_GARAND||weapon==W_KAR98) {
                // Inspect the actual rendered sleeve surface, not just a
                // reachable wrist. The former steep stock grip passed arm
                // length tests while its cuff curled over the sight picture.
                MeshBuilder sleeve;buildPosedViewSleeve(sleeve,0,g.vm.handling.hands[0].glove,&g.vm.handling.arms[0]);
                bool clear=!sleeve.vertices.empty();float highest=-100;
                for(const auto& vertex:sleeve.vertices) {
                    const Vec3 p=vertex.pos;
                    if(p.z<-.025f&&std::fabs(p.x)<-p.z*1.65f) {
                        highest=std::max(highest,p.y);clear&=p.y<-.005f;
                    }
                }
                if(!clear)logLine("[operatorhandstest] stock sleeve weapon%d skin%d highest visible vertex%.5fm",weapon,skin,highest);
                named("full ADS keeps the rendered firing sleeve below the sight horizon",clear);
            }
            if(weapon==W_RPG) {
                MeshBuilder geometry[VMM_COUNT];buildWeaponModel(weapon,geometry);
                float rear=-100;for(const auto& part:geometry)for(const auto& vertex:part.vertices)
                    rear=std::max(rear,g.vm.model.transformPoint(vertex.pos).z);
                const auto pose=handlingSample(g.vm.handling);
                const Vec3 grip=pose.wrist[1].transformPoint({0,HAND_BAR_Y,-profile.support.radius});
                const bool contact=length(grip-g.vm.model.transformPoint({0,-.09f,-.64f}))<.001f;
                if(rear>=-.025f||!contact)logLine("[operatorhandstest] RPG ADS rear%.5fm grip%d",rear,int(contact));
                named("RPG rear tube clears the camera and both hands reach its real grips in ADS",rear<-.025f&&contact&&valid(pose));
            }
            g.mouseDown[1]=false;for(int frame=0;frame<90;frame++)tick();
            named("real RMB uses the unchanged ADS duration and releases cleanly",aimed&&!g.aiming&&g.adsT<.001f);
        }

        g.player.sprinting=true;g.player.vel={0,0,-7};bool running=true;
        for(int frame=0;frame<180;frame++) {
            g.player.bobPhase+=.075f;tick();running&=valid(handlingSample(g.vm.handling),frame==90);
        }
        const float carried=g.vm.sprint;
        g.player.sprinting=false;g.player.vel={};for(int frame=0;frame<180;frame++)tick();
        named("sprint keeps fingers and arms fixed and settles back into the ready pose",running&&carried>.99f&&g.vm.sprint<.001f&&valid(handlingSample(g.vm.handling)));

        // Every receiver has different lowering/equip geometry. Check the
        // shared gestures from each weapon, including the two-handed katana.
        setup(weapon);for(int frame=0;frame<30;frame++)tick();
        // Guns strike with the weapon itself: no knife hand, and the receiver has
        // to travel and come home. The katana and the rest keep their own swing.
        const bool bash=g.gunBashWeapon();const Vec3 rest=g.vm.model.transformPoint({});float travel=0;g.melee();
        bool meleeSeen=false,meleeValid=true,knife=false;
        for(int frame=0;frame<100;frame++) {
            tick();knife|=g.vm.handling.knifeHand.on;
            const bool visible=bash||weapon==W_KATANA?g.meleeTimer>0:g.vm.handling.knifeHand.on;
            if(visible){meleeSeen=true;meleeValid&=valid(handlingSample(g.vm.handling),frame%20==0);travel=std::max(travel,length(g.vm.model.transformPoint({})-rest));}
        }
        if(bash)meleeValid&=!knife&&travel>.03f&&length(g.vm.model.transformPoint({})-rest)<.01f;
        if(!meleeSeen||!meleeValid)logLine("[operatorhandstest] melee skin%d weapon%d bash%d seen%d knife%d travel%.4f home%.4f",skin,weapon,int(bash),int(meleeSeen),int(knife),travel,length(g.vm.model.transformPoint({})-rest));
        named("melee strikes with the correct grip and returns without stretching the arms",meleeSeen&&meleeValid&&g.meleeTimer==0&&g.weapons[weapon].mag==def.magSize);
        setup(weapon);for(int frame=0;frame<30;frame++)tick();g.grenadeType=GT_FRAG;g.grenades=2;g.throwGrenade();
        bool throwSeen=false,throwValid=true;
        for(int frame=0;frame<100;frame++) {
            tick();if(g.vm.handling.throwHand.on){throwSeen=true;throwValid&=valid(handlingSample(g.vm.handling),frame%20==0);}
        }
        named("grenade handoff lowers this weapon and restores both grips with one charge spent",throwSeen&&throwValid&&!g.vm.handling.throwHand.on&&g.grenades==1&&g.weapons[weapon].mag==def.magSize);
        setup(weapon);for(int frame=0;frame<30;frame++)tick();const auto outgoing=g.vm.handling.hands[0];
        const int next=(weapon+1)%WEAPON_COUNT;g.weapons[next]=WeaponState();g.weapons[next].mag=WEAPONS[next].magSize;g.weapons[next].armoryConfigured=true;g.weapons[next].configuration.weapon=next;
        g.switchWeapon(next);const bool snapshot=g.vm.handling.holster&&g.vm.handling.holsterWeapon==weapon&&length(g.vm.handling.holsterHands[0].glove.transformPoint({})-outgoing.glove.transformPoint({}))<.001f;
        for(int frame=0;frame<90;frame++)tick();
        named("holster snapshots the outgoing pair and completes the next weapon draw",snapshot&&!g.vm.handling.holster&&g.curWeapon==next&&valid(handlingSample(g.vm.handling),true));
        // Compare the real animation at equal wall-clock checkpoints. Sampling
        // whole production updates catches frame-dependent transport hidden by
        // a test that calls the arm solver with only static targets.
        std::vector<HandlingPoseSample> referenceMotion;float rateWrist=0,rateElbow=0;
        bool rateValid=true;
        for(int fps:{240,60,30}) {
            setup(weapon);std::vector<HandlingPoseSample> samples;
            auto advanceFor=[&](float seconds) {
                float elapsed=0;
                while(seconds-elapsed>1.e-6f){const float dt=std::min(1.f/fps,seconds-elapsed);tick(dt);elapsed+=dt;}
                const auto pose=handlingSample(g.vm.handling);rateValid&=valid(pose);samples.push_back(pose);
            };
            advanceFor(.75f);g.player.sprinting=true;g.player.vel={0,0,-7};advanceFor(.35f);
            g.player.sprinting=false;g.player.vel={};advanceFor(.35f);
            if(def.kind==0||def.kind==2) {
                g.mouseDown[1]=g.mousePressed[1]=true;advanceFor(.5f);
                g.mouseDown[1]=false;advanceFor(.5f);
                auto& w=g.weapons[weapon];w.mag=0;w.reserve=def.magSize*3;g.startReload();
                const float duration=w.rl.total;float previous=0;
                for(float fraction:{.25f,.52f,.86f}){advanceFor((fraction-previous)*duration);previous=fraction;}
            }
            if(referenceMotion.empty())referenceMotion=samples;
            else for(size_t i=0;i<samples.size();++i)for(int side=0;side<2;++side)if(samples[i].visible[side]&&referenceMotion[i].visible[side]) {
                rateWrist=std::max(rateWrist,length(samples[i].wrist[side].transformPoint({})-referenceMotion[i].wrist[side].transformPoint({})));
                rateElbow=std::max(rateElbow,length(samples[i].arms[side].elbow-referenceMotion[i].arms[side].elbow));
            }
        }
        if(!rateValid||rateWrist>=.015f||rateElbow>=.02f)logLine("[operatorhandstest] frame-rate skin%d weapon%d wrist difference%.5f elbow difference%.5f valid%d",skin,weapon,rateWrist,rateElbow,int(rateValid));
        named("equal-time sprint, aim and reload arms agree at 30, 60 and 240 FPS",rateValid&&rateWrist<.015f&&rateElbow<.02f);
        if(def.kind!=0&&def.kind!=2)continue;

        bool reloads=true,contacts=true,ammo=true,cloth=true,cuffs=true,wrists=true,volume=true,straight=true,body=true,twist=true;
        float worstWrist=1,minCuff=1,maxElbowStep=0,minElbowArea=1,minElbowWidth=1,maxBow=0,maxShoulder=0;
        for(bool empty:{false,true}) {
            setup(weapon);for(int frame=0;frame<30;frame++)tick();auto& w=g.weapons[weapon];
            const int capacity=weaponMagSize(w,weapon);w.mag=empty?0:capacity/2;w.reserve=capacity+17;
            const int total=w.mag+w.reserve;g.startReload();reloads&=w.reloading;
            const float duration=w.rl.total;int frames=0;bool wristReported=false;
            auto previousPose=handlingSample(g.vm.handling);
            while(w.reloading&&frames<4000) {
                tick();frames++;const auto pose=handlingSample(g.vm.handling);
                if(armAudit&&skin==0)for(int side=0;side<2;++side) {
                    const auto& a=pose.arms[side];const Vec3 y=normalize(pose.wrist[side].transformDir({0,1,0}));
                    std::fprintf(armAudit,"%d,%d,%d,%.6f,%.6f,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f",weapon,empty?1:0,w.rl.phase,w.rl.t,duration,side,a.wrist.x,a.wrist.y,a.wrist.z,y.x,y.y,y.z,a.shoulder.x,a.shoulder.y,a.shoulder.z,a.elbow.x,a.elbow.y,a.elbow.z,a.reachError,dot(normalize(a.wrist-a.elbow),y));
                    std::fprintf(armAudit,",%.6f",g.vm.handling.track[4]);
                    for(float value:pose.wrist[side].m)std::fprintf(armAudit,",%.6f",value);
                    for(float value:g.vm.model.m)std::fprintf(armAudit,",%.6f",value);
                    std::fprintf(armAudit,"\n");
                }
                reloads&=valid(pose,frames%60==0)&&g.curWeapon==weapon;
                for(int side=0;side<2;++side)if(pose.visible[side]) {
                    const auto& arm=pose.arms[side];const auto& hand=pose.wrist[side];
                    maxElbowStep=std::max(maxElbowStep,length(arm.elbow-previousPose.arms[side].elbow));
                    const Vec3 fore=normalize(arm.wrist-arm.elbow),hy=normalize(hand.transformDir({0,1,0}));
                    const float alignment=clampf(dot(fore,hy),-1,1);worstWrist=std::min(worstWrist,alignment);
                    wrists&=alignment>std::cos(70.f*PI/180);
                    const float sign=side?-1.f:1.f;
                    const float shoulderTravel=length(arm.shoulder-Vec3(sign*.23f,-.38f,.10f));
                    maxShoulder=std::max(maxShoulder,shoulderTravel);
                    // A few centimetres of clavicle travel is plausible; the
                    // old 22 cm shoulder translation concealed unreachable
                    // weapon contacts despite technically fixed bone lengths.
                    body&=shoulderTravel<=.080f&&sign*arm.elbow.x>-.04f&&arm.elbow.y<-.10f;
                    twist&=std::fabs(arm.forearmTwist)<2.10f;
                    if(frames%4==0) {
                        const auto surface=sleeveSurface(side,hand,arm);
                        if(cloth&&!surface.surface)logLine("[operatorhandstest] sleeve fold skin%d weapon%d empty%d side%d phase%d t%.4f",skin,weapon,int(empty),side,w.rl.phase,w.rl.t);
                        cloth&=surface.surface;volume&=surface.volume;straight&=surface.straight;
                        minElbowArea=std::min(minElbowArea,surface.minimumArea);minElbowWidth=std::min(minElbowWidth,surface.minimumWidth);maxBow=std::max(maxBow,surface.maximumBow);
                    }
                    if(frames%12==0||(weapon==W_AK&&w.rl.t>=duration*.52f&&w.rl.t-1.f/120<duration*.52f)) {
                        const auto cuff=cuffSurface(side,pose.fingers[side],hand,arm,cuffMesh[side]);
                        if(cuffs&&!cuff.surface)logLine("[operatorhandstest] skinned cuff skin%d weapon%d empty%d side%d phase%d t%.4f volumeRatio%.4f minimumTriangleAreaRatio%.5f",skin,weapon,int(empty),side,w.rl.phase,w.rl.t,cuff.volumeRatio,cuff.minimumAreaRatio);
                        cuffs&=cuff.surface;minCuff=std::min(minCuff,cuff.volumeRatio);
                    }
                }
                previousPose=pose;
                if(skin==0&&weapon==W_AK&&empty&&!wristReported&&w.rl.t>=duration*.52f) {
                    wristReported=true;
                    for(int side=0;side<2;side++) {
                        const auto& arm=pose.arms[side];const Vec3 handY=normalize(pose.wrist[side].transformDir({0,1,0}));
                        const Vec3 delta=arm.wrist-arm.shoulder;const float d=length(delta);const Vec3 axis=delta/std::max(.0001f,d);
                        const float along=(arm.upper*arm.upper-arm.forearm*arm.forearm+d*d)/(2*std::max(.0001f,d));
                        const float radius=std::sqrt(std::max(0.f,arm.upper*arm.upper-along*along));
                        const float alignment=dot(axis,handY),best=((d-along)*alignment+radius*std::sqrt(std::max(0.f,1-alignment*alignment)))/arm.forearm;
                        logLine("[operatorhandstest] AK wrist audit side%d t%.3f wrist(%.4f,%.4f,%.4f) handY(%.4f,%.4f,%.4f) shoulder(%.4f,%.4f,%.4f) elbow(%.4f,%.4f,%.4f) forearmDot%.4f bestPossible%.4f",side,w.rl.t,arm.wrist.x,arm.wrist.y,arm.wrist.z,handY.x,handY.y,handY.z,arm.shoulder.x,arm.shoulder.y,arm.shoulder.z,arm.elbow.x,arm.elbow.y,arm.elbow.z,dot(normalize(arm.wrist-arm.elbow),handY),best);
                        check(side==0?"AK magazine exchange keeps the firing wrist within45 degrees of its forearm":"AK magazine exchange keeps the support wrist within45 degrees of its forearm",dot(normalize(arm.wrist-arm.elbow),handY)>.707f);
                    }
                }
                if(pose.contacts[1]==WHC_MAGAZINE) {
                    sawMagazine=true;
                    const Vec3 touch=pose.wrist[1].transformPoint({0,HAND_BAR_Y,-profile.magazineSocket.radius});
                    contacts&=length(touch-g.vm.magM.transformPoint(profile.magazineContact))<.001f;
                }
                sawAction|=pose.contacts[0]==WHC_ACTION||pose.contacts[1]==WHC_ACTION;
                if(g.vm.handling.loaderOn) {   // a revolver's action contact is the speedloader in the hand
                    const Vec3 touch=pose.wrist[1].transformPoint({0,HAND_BAR_Y,-profile.magazineSocket.radius});
                    contacts&=length(touch-g.vm.handling.loader.transformPoint(profile.magazineContact))<.001f;
                } else if(pose.contacts[1]==WHC_ACTION) {
                    const auto action=handlingChargeGrip(weapon,g.vm.slideBack);
                    if(action.on) {
                        const Vec3 touch=pose.wrist[1].transformPoint({0,HAND_BAR_Y,-action.socket.radius});
                        contacts&=length(touch-g.vm.model.transformPoint(action.point))<.001f;
                    }
                }
            }
            ammo&=!w.reloading&&w.mag==capacity&&w.mag+w.reserve==total;
            ammo&=frames/120.f>=duration-.001f&&frames/120.f<duration+1.f/120+.001f;
        }
        named("empty and tactical reloads retain fixed anatomy and real magazine contacts",reloads&&contacts);
        named("full reloads conserve ammunition and retain gameplay completion times",ammo);
        if(!cloth||!cuffs||!wrists||!volume||!straight||!body||maxElbowStep>.09f)logLine("[operatorhandstest] arm surface weapon%d skin%d worstWrist%.2f minimumCuffVolumeRatio%.4f maxElbowStep%.4f elbowArea%.6f elbowWidth%.4f bow%.5f shoulderTravel%.4f",weapon,skin,std::acos(clampf(worstWrist,-1,1))*180/PI,minCuff,maxElbowStep,minElbowArea,minElbowWidth,maxBow,maxShoulder);
        named("entire reload keeps wrists within anatomical range",wrists);
        named("entire reload retains outward sleeve faces and posed normals",cloth);
        named("entire reload keeps actual skinned cuff faces outward and preserves volume",cuffs);
        named("entire reload retains elbow cross-section area and straight limb shafts",volume&&straight);
        named("entire reload keeps the shoulder attached and elbow in a plausible body plane",body);
        named("forearm pronation stays bounded instead of winding the sleeve through full turns",twist);
        named("entire reload transports the elbow without switching IK branches in one frame",maxElbowStep<.09f);

        // Enter the sprint before and after the reload commits its ammunition.
        bool continuous=true;
        for(bool late:{false,true}) {
            setup(weapon);for(int frame=0;frame<30;frame++)tick();auto& w=g.weapons[weapon];
            const int capacity=weaponMagSize(w,weapon);w.mag=0;w.reserve=capacity+17;g.startReload();
            const float stop=late?reloadPhaseStart(w.rl,RP_MAG_IN)+w.rl.dur[RP_MAG_IN]+.01f:std::min(.25f,w.rl.total*.2f);
            for(int frame=0;frame<4000&&w.reloading&&w.rl.t<stop;frame++)tick();
            const int mag=w.mag,reserve=w.reserve;const Vec3 before=handlingSample(g.vm.handling).landmarks[1].wrist;
            g.player.sprinting=true;g.player.vel={0,0,-7};tick();
            continuous&=w.reloading&&w.mag+w.reserve==mag+reserve;
            continuous&=length(handlingSample(g.vm.handling).landmarks[1].wrist-before)<.08f;
            for(int frame=0;frame<4000&&w.reloading;frame++)tick();
            for(int frame=0;frame<90;frame++)tick();
            continuous&=!w.reloading&&valid(handlingSample(g.vm.handling),true)&&w.mag==capacity&&w.reserve==17;
        }
        named("early and late sprint reloads retain smooth hands and conserve ammunition",continuous);
    }
    char extra[160];
    auto special=[&](const char* text,bool ok){std::snprintf(extra,sizeof extra,"%s: %s",operators[skin],text);check(extra,ok);};
    setup(W_M4);for(int frame=0;frame<30;frame++)tick();
    const auto beforeSwitch=g.vm.handling.hands[0];const int oldMag=g.weapons[W_M4].mag;
    g.weapons[W_DEAGLE]=WeaponState();g.weapons[W_DEAGLE].mag=7;g.weapons[W_DEAGLE].reserve=28;g.weapons[W_DEAGLE].armoryConfigured=true;g.weapons[W_DEAGLE].configuration.weapon=W_DEAGLE;
    g.switchWeapon(W_DEAGLE);
    const bool captured=g.vm.handling.holster&&g.vm.handling.holsterWeapon==W_M4&&length(g.vm.handling.holsterHands[0].glove.transformPoint({})-beforeSwitch.glove.transformPoint({}))<.001f;
    for(int frame=0;frame<90;frame++)tick();
    special("switch keeps outgoing hand contact then draws the new gun without changing ammunition",captured&&!g.vm.handling.holster&&g.curWeapon==W_DEAGLE&&g.weapons[W_M4].mag==oldMag&&g.weapons[W_DEAGLE].mag==7&&valid(handlingSample(g.vm.handling),true));

    setup(W_M4);for(int frame=0;frame<30;frame++)tick();g.melee();
    bool bashSeen=false,bashValid=g.gunBashWeapon();
    for(int frame=0;frame<100;frame++) {tick();if(g.meleeTimer>0){bashSeen=true;bashValid&=!g.vm.handling.knifeHand.on&&valid(handlingSample(g.vm.handling),frame%15==0);}}
    special("actual melee keeps both hands on the gun with fixed-length arms and returns to ready",bashSeen&&bashValid&&g.meleeTimer==0&&!g.vm.handling.knifeHand.on&&g.weapons[W_M4].mag==WEAPONS[W_M4].magSize);

    for(int type:{GT_FRAG,GT_FLASH,GT_SMOKE}) {
        setup(0);g.grenadeType=type;g.grenades=g.flashGren=g.smokeGren=2;
        for(int frame=0;frame<30;frame++)tick();g.throwGrenade();
        bool seen=false,poses=true;
        for(int frame=0;frame<100;frame++) {tick();if(g.vm.handling.throwHand.on){seen=true;poses&=valid(handlingSample(g.vm.handling),frame%15==0);}}
        special(type==GT_FRAG?"frag pin-pull and release retain paired prop/hand contacts":type==GT_FLASH?"flash throw keeps the selected pair and normal ammunition cost":"smoke throw keeps the selected pair and returns cleanly",seen&&poses&&g.grenadeCount(type)==1&&!g.vm.handling.throwHand.on);
    }

    setup(0);g.pvpm.epoch=1;g.pvpm.over=false;prog::g_prof.arsenalGadgets={{GT_DRONE,GT_FRAG,GT_SMOKE}};
    g.gadgetKit[0]=GT_DRONE;g.gadgetKit[1]=GT_FRAG;g.gadgetKit[2]=GT_SMOKE;
    auto& owner=g.pvpm.addPlayer(g.pvpLocalId(),0,"OPERATOR");
    owner.life=1;owner.alive=true;owner.health=100;owner.droneLife=1;owner.droneEvent=0;owner.droneUntil=0;owner.droneRequest=0;owner.droneCharges=PVP_DRONE_CHARGES;
    g.pvpAppliedLife=1;g.pvpDroneReset();g.pvpDroneCharges=PVP_DRONE_CHARGES;
    g.grenadeType=GT_DRONE;g.throwGrenade();bool droneSeen=false,droneValid=true;
    for(int frame=0;frame<150;frame++) {g.pvpDroneUpdate(1.f/120);tick();if(g.vm.handling.droneOn){droneSeen=true;droneValid&=valid(handlingSample(g.vm.handling),frame%15==0);}}
    special("real recon deployment carries its device on the selected support palm",g.gadgetSlot(0)==GT_DRONE&&droneSeen&&droneValid&&g.pvpDroneCharges==PVP_DRONE_CHARGES-1&&!g.vm.handling.droneOn);
    }
    check("the input-driven suite reaches both moving-magazine and charging-action contacts",sawMagazine&&sawAction);

    for(int weapon:{(int)W_M4,(int)W_DEAGLE}) {
        setup(weapon);for(int frame=0;frame<90;frame++)tick(1.f/60);
        auto& w=g.weapons[weapon];w.mag=0;w.reserve=WEAPONS[weapon].magSize*3;g.startReload();
        Vec3 previous=g.vm.model.transformPoint({});float largest=0,at=0;int phase=0;
        for(int frame=0;frame<700&&w.reloading;frame++) {
            tick(1.f/60);const Vec3 current=g.vm.model.transformPoint({});const float step=length(current-previous);
            if(step>largest){largest=step;at=w.rl.t;phase=w.rl.phase;}previous=current;
        }
        char label[150];std::snprintf(label,sizeof label,"%s: receiver remains continuous through the physical empty-reload catch tap at60FPS",WEAPONS[weapon].name);
        if(largest>=.020f)logLine("[operatorhandstest] catch transition weapon%d maximum root step%.5fm phase%d time%.3f",weapon,largest,phase,at);
        check(label,largest<.020f&&!w.reloading);
    }

    setup(0);for(int frame=0;frame<90;frame++)tick();g.vm.inspectT=.001f;
    bool inspectionVisible=true;int inspectionSamples=0;
    const float halfHeight=std::tan(g_set.vmFov*PI/360.f)*1.5f;
    for(int frame=0;frame<360;frame++) {
        tick();const float u=g.vm.inspectT/2.8f;
        if(u>.16f&&u<.84f) {
            ++inspectionSamples;
            for(const Vec3& local:{Vec3(0,0,-.45f),weaponHandling(W_M4).primary.H,weaponHandling(W_M4).geometry.seat}) {
                const Vec3 p=g.vm.model.transformPoint(local);
                const bool visible=p.z<-.025f&&std::fabs(p.x)<-p.z*halfHeight*g.width/g.height*.95f&&std::fabs(p.y)<-p.z*halfHeight*.95f;
                if(inspectionVisible&&!visible)logLine("[operatorhandstest] inspect viewport u%.3f local(%.3f,%.3f,%.3f) view(%.4f,%.4f,%.4f)",u,local.x,local.y,local.z,p.x,p.y,p.z);
                inspectionVisible&=visible;
            }
        }
    }
    check("M4 complete inspection keeps receiver, firing grip and magazine inside the viewport",inspectionVisible&&inspectionSamples>150&&g.vm.inspectT==0);
    setup(0);for(int frame=0;frame<90;frame++)tick();g.vm.inspectT=.001f;
    for(int frame=0;frame<100;frame++)tick();Vec3 inspectPrevious=g.vm.model.transformPoint({});
    g.mouseDown[1]=g.mousePressed[1]=true;float inspectStep=0;
    for(int frame=0;frame<90;frame++) {tick();const Vec3 current=g.vm.model.transformPoint({});inspectStep=std::max(inspectStep,length(current-inspectPrevious));inspectPrevious=current;}
    check("M4 aiming cancels inspection smoothly and restores its sight without spending ammunition",g.vm.inspectT==0&&g.adsT>.999f&&inspectStep<.06f&&g.weapons[W_M4].mag==WEAPONS[W_M4].magSize);

    // Once the player has reached ADS, optical settling should not change with
    // frame rate. Compare equal wall-clock intervals through production update.
    float fov[3]={};int i=0;
    for(int fps:{15,60,240}) {
        setup(W_AK);g.adsT=1;g.aiming=true;g.vm.fovBase=110;g.vm.zoomFov=35;
        for(int frame=0;frame<fps;frame++)g.updateAds(1.f/fps);
        fov[i++]=g.currentFov();
    }
    check("steady ADS optical settling agrees at 15, 60 and 240 FPS",std::fabs(fov[0]-fov[1])<.0003f&&std::fabs(fov[1]-fov[2])<.0003f);
    // Hands follow the same operator ownership as world models.
    g_set.skin=3;g.pvpm.mode=PVP_TDM;check("an ordinary mode shows the selected Farah hands",g.viewHandSkin()==3);
    g.pvpm.mode=PVP_WW2;check("WWII uses neutral tactical hands",g.viewHandSkin()==4);
    g.pvpm.mode=PVP_TDM;g_set.skin=-1;check("invalid operator safely selects the neutral pair",g.viewHandSkin()==4);
    g_set.skin=1;check("returning to a normal mode restores the selected Price pair",g.viewHandSkin()==1);
    if(armAudit)std::fclose(armAudit);
    g_set=settings;g_upgLocal=upgrades;viewHandSelect(g_set.skin);
    prog::g_prof=savedProfile;prog::g_profReadOnly=profileReadOnly;prog::g_profDirty=profileDirty;
    logLine("[operatorhandstest] end: %d passed, %d failed",passed,failed);
    return failed;
}
