#include "game.h"
#include "weapon_handling.h"
#include "models.h"
#include "tactical_hands.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>


namespace {
bool sleeveSurface(int side,const Mat4& wrist,const ViewArmRig& arm) {
    MeshBuilder mesh;buildPosedViewSleeve(mesh,side,wrist,&arm);
    const size_t width=mesh.vertices.size()/49;if(width<4||mesh.vertices.size()%49)return false;
    Vec3 centers[49];
    for(size_t row=0;row<49;++row) {
        for(size_t j=0;j+1<width;++j)centers[row]+=mesh.vertices[row*width+j].pos;
        centers[row]=centers[row]/float(width-1);
    }
    for(const auto& v:mesh.vertices)if(!std::isfinite(v.pos.x+v.pos.y+v.pos.z+v.normal.x+v.normal.y+v.normal.z)||std::fabs(length(v.normal)-1)>.001f)return false;
    for(size_t i=0;i+2<mesh.indices.size();i+=3) {
        const auto a=mesh.indices[i],b=mesh.indices[i+1],c=mesh.indices[i+2];
        const auto& va=mesh.vertices[a];const auto& vb=mesh.vertices[b];const auto& vc=mesh.vertices[c];
        const Vec3 n=cross(vb.pos-va.pos,vc.pos-va.pos);
        const Vec3 radial=(va.pos+vb.pos+vc.pos-centers[a/width]-centers[b/width]-centers[c/width])/3;
        if(length2(n)<1.e-14f||dot(n,radial)<=0||dot(n,va.normal+vb.normal+vc.normal)<=0)return false;
    }
    return true;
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
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    g_upgLocal=UpgLevels();g_set.autoReload=false;g_set.adsToggle=false;
    g_set.vmPreset=0;g_set.vmOffX=g_set.vmOffY=g_set.vmOffZ=0;g_set.vmFov=62;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.mute=true;g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;g.waveScaling=false;
    // Juggernaut explicitly permits the complete roster, including WWII,
    // signature and Evolution guns, while preserving finite ammunition.
    g.pvpm.active=true;g.pvpm.mode=PVP_JUGGERNAUT;g.perk=PERK_NONE;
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
    for(int skin=0;skin<5;skin++) {
    viewHandSelect(skin);g_set.skin=skin;
    MeshBuilder cuffMesh[2];float cuffLength[2]={};
    for(int side=0;side<2;++side) {
        std::vector<uint8_t> a,b;std::vector<float> weights;tacticalHandsMesh(side,cuffMesh[side],a,b,weights);
        for(const auto& v:cuffMesh[side].vertices)cuffLength[side]=std::max(cuffLength[side],-v.pos.y);
        cuffLength[side]=std::max(.025f,cuffLength[side]-.003f);
    }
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
            ready&=finite(pad)&&length(trigger.joints[1][3]-g.vm.model.transformPoint(profile.trigger))<.018f;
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
        setup(weapon);for(int frame=0;frame<30;frame++)tick();g.melee();
        bool meleeSeen=false,meleeValid=true;
        for(int frame=0;frame<100;frame++) {
            tick();const bool visible=weapon==4?g.meleeTimer>0:g.vm.handling.knifeHand.on;
            if(visible){meleeSeen=true;meleeValid&=valid(handlingSample(g.vm.handling),frame%20==0);}
        }
        named("melee raises the correct blade grip and returns without stretching the arms",meleeSeen&&meleeValid&&g.meleeTimer==0&&g.weapons[weapon].mag==def.magSize);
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
        if(def.kind!=0&&def.kind!=2)continue;

        bool reloads=true,contacts=true,ammo=true,cloth=true,cuffs=true,wrists=true;float worstWrist=1,minCuff=1,maxElbowStep=0;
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
                    if(frames%(skin==0?4:12)==0) {
                        const bool surface=sleeveSurface(side,hand,arm);
                        if(cloth&&!surface)logLine("[operatorhandstest] sleeve fold skin%d weapon%d empty%d side%d phase%d t%.4f",skin,weapon,int(empty),side,w.rl.phase,w.rl.t);
                        cloth&=surface;
                        const Vec3 hx=normalize(hand.transformDir({1,0,0})),hz=normalize(hand.transformDir({0,0,1}));
                        const Vec3 local{dot(fore,hx),alignment,dot(fore,hz)};
                        Vec3 axis=cross(Vec3(0,1,0),local);if(length2(axis)>.000001f)axis=normalize(axis);else axis={1,0,0};
                        const float angle=std::acos(alignment);
                        for(const auto& v:cuffMesh[side].vertices)if(v.pos.y<0) {
                            const float u=clampf(-v.pos.y/cuffLength[side],0,1);
                            const float rate=u>0&&u<1?-std::min(1.f,std::min(u,1-u)/.08f)/(.92f*cuffLength[side]):0;
                            const float jacobian=1+cross(axis,v.pos).y*angle*rate;
                            minCuff=std::min(minCuff,jacobian);cuffs&=jacobian>.02f;
                        }
                    }
                }
                previousPose=pose;
                if(skin==0&&weapon==8&&empty&&!wristReported&&w.rl.t>=duration*.52f) {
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
                if(pose.contacts[1]==WHC_ACTION) {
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
        if(!cloth||!cuffs||!wrists||maxElbowStep>.09f)logLine("[operatorhandstest] arm surface weapon%d skin%d worstWrist%.2f minimumCuffJacobian%.4f maxElbowStep%.4f",weapon,skin,std::acos(clampf(worstWrist,-1,1))*180/PI,minCuff,maxElbowStep);
        named("entire reload keeps wrists within anatomical range",wrists);
        named("entire reload retains outward sleeve faces and posed normals",cloth);
        named("entire reload keeps the cuff surface from folding inside out",cuffs);
        named("entire reload transports the elbow without switching IK branches in one frame",maxElbowStep<.09f);

        // Interrupt through the real sprint input policy, including the
        // post-commit case. The return blends must not undo already loaded ammo.
        bool interrupted=true;
        for(bool late:{false,true}) {
            setup(weapon);for(int frame=0;frame<30;frame++)tick();auto& w=g.weapons[weapon];
            const int capacity=weaponMagSize(w,weapon);w.mag=0;w.reserve=capacity+17;g.startReload();
            const float stop=late?reloadPhaseStart(w.rl,RP_MAG_IN)+w.rl.dur[RP_MAG_IN]+.01f:std::min(.25f,w.rl.total*.2f);
            for(int frame=0;frame<4000&&w.reloading&&w.rl.t<stop;frame++)tick();
            const int mag=w.mag,reserve=w.reserve;const Vec3 before=handlingSample(g.vm.handling).landmarks[1].wrist;
            g.player.sprinting=true;g.player.vel={0,0,-7};tick();
            interrupted&=!w.reloading&&w.mag==mag&&w.reserve==reserve;
            interrupted&=length(handlingSample(g.vm.handling).landmarks[1].wrist-before)<.08f;
            g.player.sprinting=false;g.player.vel={};for(int frame=0;frame<90;frame++)tick();
            interrupted&=valid(handlingSample(g.vm.handling),true)&&w.mag==mag&&w.reserve==reserve;
        }
        named("sprint cancels early and late reloads smoothly without creating or losing ammo",interrupted);
    }
    char extra[160];
    auto special=[&](const char* text,bool ok){std::snprintf(extra,sizeof extra,"%s: %s",operators[skin],text);check(extra,ok);};
    setup(0);for(int frame=0;frame<30;frame++)tick();
    const auto beforeSwitch=g.vm.handling.hands[0];const int oldMag=g.weapons[0].mag;
    g.weapons[9]=WeaponState();g.weapons[9].mag=7;g.weapons[9].reserve=28;g.weapons[9].armoryConfigured=true;g.weapons[9].configuration.weapon=9;
    g.switchWeapon(9);
    const bool captured=g.vm.handling.holster&&g.vm.handling.holsterWeapon==0&&length(g.vm.handling.holsterHands[0].glove.transformPoint({})-beforeSwitch.glove.transformPoint({}))<.001f;
    for(int frame=0;frame<90;frame++)tick();
    special("switch keeps outgoing hand contact then draws the new gun without changing ammunition",captured&&!g.vm.handling.holster&&g.curWeapon==9&&g.weapons[0].mag==oldMag&&g.weapons[9].mag==7&&valid(handlingSample(g.vm.handling),true));

    setup(0);for(int frame=0;frame<30;frame++)tick();g.melee();
    bool knifeSeen=false,knifeValid=true;
    for(int frame=0;frame<100;frame++) {tick();if(g.vm.handling.knifeHand.on){knifeSeen=true;knifeValid&=valid(handlingSample(g.vm.handling),frame%15==0);}}
    special("actual melee uses the selected knife hand with fixed-length arms and returns to the gun",knifeSeen&&knifeValid&&!g.vm.handling.knifeHand.on&&g.weapons[0].mag==WEAPONS[0].magSize);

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

    for(int weapon:{0,9}) {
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
            for(const Vec3& local:{Vec3(0,0,-.45f),weaponHandling(0).primary.H,weaponHandling(0).geometry.seat}) {
                const Vec3 p=g.vm.model.transformPoint(local);
                inspectionVisible&=p.z<-.025f&&std::fabs(p.x)<-p.z*halfHeight*g.width/g.height*.95f&&std::fabs(p.y)<-p.z*halfHeight*.95f;
            }
        }
    }
    check("M4 complete inspection keeps receiver, firing grip and magazine inside the viewport",inspectionVisible&&inspectionSamples>150&&g.vm.inspectT==0);
    setup(0);for(int frame=0;frame<90;frame++)tick();g.vm.inspectT=.001f;
    for(int frame=0;frame<100;frame++)tick();Vec3 inspectPrevious=g.vm.model.transformPoint({});
    g.mouseDown[1]=g.mousePressed[1]=true;float inspectStep=0;
    for(int frame=0;frame<90;frame++) {tick();const Vec3 current=g.vm.model.transformPoint({});inspectStep=std::max(inspectStep,length(current-inspectPrevious));inspectPrevious=current;}
    check("M4 aiming cancels inspection smoothly and restores its sight without spending ammunition",g.vm.inspectT==0&&g.adsT>.999f&&inspectStep<.06f&&g.weapons[0].mag==WEAPONS[0].magSize);

    // Once the player has reached ADS, optical settling should not change with
    // frame rate. Compare equal wall-clock intervals through production update.
    float fov[3]={};int i=0;
    for(int fps:{15,60,240}) {
        setup(8);g.adsT=1;g.aiming=true;g.vm.fovBase=110;g.vm.zoomFov=35;
        for(int frame=0;frame<fps;frame++)g.updateAds(1.f/fps);
        fov[i++]=g.currentFov();
    }
    check("steady ADS optical settling agrees at 15, 60 and 240 FPS",std::fabs(fov[0]-fov[1])<.0003f&&std::fabs(fov[1]-fov[2])<.0003f);
    // Hands follow the same operator ownership as world models. In particular,
    // becoming the Juggernaut must not recolor every other participant's arms.
    g_set.skin=3;g.pvpm.mode=PVP_JUGGERNAUT;g.pvpm.juggernautId=g.pvpLocalId();
    check("armored Juggernaut uses neutral tactical hands",g.viewHandSkin()==4);
    g.pvpm.juggernautId=g.pvpLocalId()+1;
    check("Juggernaut challenger retains the selected Farah hands",g.viewHandSkin()==3);
    g.pvpm.mode=PVP_WW2;check("WWII uses neutral tactical hands",g.viewHandSkin()==4);
    g.pvpm.mode=PVP_TDM;g_set.skin=-1;check("invalid operator safely selects the neutral pair",g.viewHandSkin()==4);
    g_set.skin=1;check("returning to a normal mode restores the selected Price pair",g.viewHandSkin()==1);
    if(armAudit)std::fclose(armAudit);
    g_set=settings;g_upgLocal=upgrades;viewHandSelect(g_set.skin);
    prog::g_prof=savedProfile;prog::g_profReadOnly=profileReadOnly;prog::g_profDirty=profileDirty;
    logLine("[operatorhandstest] end: %d passed, %d failed",passed,failed);
    return failed;
}
