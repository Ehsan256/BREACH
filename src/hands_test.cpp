#include "game.h"
#include "weapon_handling.h"
#include "models.h"
#include "models_evolution.h"
#include <cmath>
#include <cstdio>
#include <vector>

void logLine(const char*,...);
void buildM134Glass(MeshBuilder&);
// Diagnostic readback shares the production sleeve builder and skinning.

int runHandsTests(Game& g) {
    int passed=0,failed=0;
    auto check=[&](const char* text,bool ok){(ok?passed:failed)++;logLine("[hands-test] %s %s",ok?"PASS":"FAIL",text);};
    const Settings settings=g_set;const auto upgrades=g_upgLocal;
    g.net.leave();g.pvpStop();g.gameMode=MODE_SURVIVAL;g.state=ST_PLAY;g.mute=true;
    g.enemies.clear();g.colliders.clear();g.ramps.clear();g.ballisticWorld.clear();g.buildCollisionGrid();
    g.droppedMags.clear();g_upgLocal=UpgLevels();
    for(bool& key:g.keys)key=false;for(bool& key:g.pressed)key=false;
    for(int i=0;i<3;i++)g.mouseDown[i]=g.mousePressed[i]=false;
    g_set.vmPreset=0;g_set.vmOffX=g_set.vmOffY=g_set.vmOffZ=0;
    auto setup=[&](int weapon) {
        g.vm=ViewmodelState();g.vm.dbgInit=true;g.vm.dbgReload=-1;g.curWeapon=weapon;
        g.player=PlayerState();g.player.pos={};g.player.onGround=true;
        g.weapons[weapon]=WeaponState();auto& w=g.weapons[weapon];
        w.mag=WEAPONS[weapon].magSize;w.reserve=WEAPONS[weapon].startReserve;
        w.armoryConfigured=true;w.configuration.weapon=weapon;
        g.adsT=0;g.aiming=false;g.scopeFade=0;g.throwTimer=g.meleeTimer=0;g.pvpDroneLaunchT=0;g.cooking=false;
        g.vmKick=0;g.vmFlash=0;g.gameTime=0;g.frameTime=1.f/120;
    };
    auto tick=[&](float dt=1.f/120){g.gameTime+=dt;g.frameTime=dt;g.updateViewmodel(dt);};
    auto finite=[](const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);};
    auto validPose=[&](const HandlingPoseSample& p) {
        bool ok=true;
        for(int side=0;side<2;side++)if(p.visible[side]) {
            const auto& a=p.arms[side];ok&=finite(a.shoulder)&&finite(a.elbow)&&finite(a.wrist);
            ok&=std::fabs(length(a.elbow-a.shoulder)-.33f)<.001f&&std::fabs(length(a.wrist-a.elbow)-.31f)<.001f;
            ok&=a.protraction<=.2201f;
            ok&=std::fabs(length(p.wrist[side].transformDir({0,1,0}))-1)<.001f;
            for(const auto& digit:p.landmarks[side].joints)for(const auto& point:digit)ok&=finite(point);
            ok&=std::fabs(length(p.landmarks[side].joints[1][1]-p.landmarks[side].joints[1][0])-.042f)<.001f;
        }
        return ok;
    };

    bool distinct=false;
    for(int w=0;w<WEAPON_COUNT;w++) {
        const auto& profile=weaponHandling(w);setup(w);
        bool anatomy=true,reachable=true,grips=true;
        for(float fov:{50.f,62.f,90.f})for(float aspect:{4.f/3,16.f/9,21.f/9})for(int aim=0;aim<2;aim++) {
            g_set.vmFov=fov;g.width=(int)(900*aspect);g.height=900;g.adsT=(float)aim;g.aiming=aim!=0;
            for(int n=0;n<30;n++)tick();
            auto pose=handlingSample(g.vm.handling);anatomy&=validPose(pose);
            for(int side=0;side<2;side++) {
                if(pose.arms[side].reachError>=.025f)logLine("[hands-test] reach %s side %d aim %d FOV %.0f aspect %.3f: %.4f m",WEAPONS[w].name,side,aim,fov,aspect,pose.arms[side].reachError);
                reachable&=pose.arms[side].reachError<.025f;
            }
            const Vec3 contact=pose.wrist[0].transformPoint({0,HAND_BAR_Y,profile.primary.s.radius});
            grips&=length(contact-g.vm.model.transformPoint(profile.primary.H))<.001f;
        }
        char name[140];std::snprintf(name,sizeof name,"%s: fixed anatomy across ADS, 3 FOVs and 3 aspect ratios",WEAPONS[w].name);check(name,anatomy);
        std::snprintf(name,sizeof name,"%s: both actual wrists remain within bounded arm reach",WEAPONS[w].name);check(name,reachable);
        std::snprintf(name,sizeof name,"%s: primary glove contact stays attached through ADS",WEAPONS[w].name);check(name,grips);
        setup(w);g_set.vmFov=62;g.width=1600;g.height=900;for(int n=0;n<30;n++)tick();
        auto framed=handlingSample(g.vm.handling);bool visibleReady=true;
        for(int side=0;side<2;side++)if(framed.visible[side]) {
            Vec3 palm=framed.wrist[side].transformPoint({0,.05f,0});
            float depth=-palm.z,ny=palm.y/(1.5f*std::max(.001f,depth)*std::tan(deg2rad(31.f)));
            float nx=palm.x/(1.5f*std::max(.001f,depth)*std::tan(deg2rad(31.f))*(16.f/9));
            bool inFrame=depth>.12f&&ny> -1.12f&&ny<.5f&&std::fabs(nx)<1.12f;
            if(!inFrame)logLine("[hands-test] ready framing %s side %d: depth %.3f, normalized %.3f %.3f",WEAPONS[w].name,side,depth,nx,ny);
            visibleReady&=inFrame;
        }
        std::snprintf(name,sizeof name,"%s: ready palms remain in gameplay camera framing",WEAPONS[w].name);if(!isHiddenWeapon(w))check(name,visibleReady);
        if(w!=W_KATANA) {
            Mat4 wrist=handlingHandFrame(0,profile.primary.s,profile.primary.H,profile.tune.scale);
            const auto fingers=viewHandLandmarks(0,profile.triggerPose,wrist);
            const float triggerGap=length(fingers.joints[1][3]-profile.trigger)*profile.tune.scale;
            std::snprintf(name,sizeof name,"%s: actual index pad reaches its modeled trigger",WEAPONS[w].name);
            if(triggerGap>.018f)logLine("[hands-test] trigger gap %s: %.4f m",WEAPONS[w].name,triggerGap);
            check(name,triggerGap<.018f);
            if(w>W_M4)distinct|=std::fabs(profile.triggerPose.indexMcp-weaponHandling(W_M4).triggerPose.indexMcp)>.03f||std::fabs(profile.triggerPose.indexPip-weaponHandling(W_M4).triggerPose.indexPip)>.03f;
        }
        setup(w);bool motion=true;
        for(int state=0;state<8;state++)for(int n=0;n<30;n++) {
            g.player.vel=state==1?Vec3(2,0,-3):state==2?Vec3(0,0,-7):Vec3();g.player.sprinting=state==2;
            g.player.crouched=state==3;g.player.onGround=state!=5;g.player.landDip=state==6?.12f:0;
            g.player.recoilPitch=state==4?.06f:0;g.player.shake=state==7?.5f:0;g.player.bobPhase+=.045f;
            if(state==4&&n%6==0&&w!=W_KATANA)g.vmFire(WEAPONS[w].recoil);
            g.weapons[w].cooldown=state==4?.015f:0;tick();motion&=validPose(handlingSample(g.vm.handling));
        }
        std::snprintf(name,sizeof name,"%s: movement, sprint, crouch, firing, jump, landing and hurt poses remain finite",WEAPONS[w].name);check(name,motion);
    }
    check("trigger finger configurations differ with actual weapon geometry",distinct);

    // Exercise the production world-space conversion used by muzzle flashes,
    // casings and projectiles. It must follow the smaller first-person framing
    // through camera rotation and zoom, while preserving forward depth.
    bool projection=true,directions=true;
    for(int w=0;w<WEAPON_COUNT;w++)for(float vmFov:{50.f,62.f,90.f})for(float worldFov:{35.f,75.f,100.f}) {
        setup(w);g_set.vmFov=vmFov;g.fovNow=worldFov;g.player.yaw=.83f;g.player.pitch=-.27f;
        g.width=1920;g.height=810;
        g.adsT=worldFov==35.f?1.f:0.f;
        const bool hip=g.adsT==0;
        const bool largest=w==W_SANDSTORM||w==W_RPG||w==W_ARSENAL_SP_01;
        const bool bulky=w==W_M134||w==W_M24||w==W_M320||w==W_BASTION||isArsenalLmg(w)||isArsenalPrecision(w);
        const float scale=hip?(largest?.81f:bulky?.90f:1.f):1.f;
        const float offsetX=hip?(largest?.072f:bulky?.047f:0.f):0.f;
        const float offsetY=hip?(largest?-.28f:bulky?-.15f:0.f):0.f;
        tick();
        const Vec3 f=g.cameraForward(),s=normalize(cross(f,{0,1,0})),u=cross(s,f);
        const Vec3 point=g.vm.model.transformPoint(weaponHandling(w).primary.H);
        const Vec3 world=g.vmToWorld(point)-g.cameraPos();
        const float z=dot(world,f),worldTan=std::tan(deg2rad(worldFov)*.5f),vmTan=std::tan(deg2rad(vmFov)*.5f);
        projection&=std::fabs(z+point.z)<.00001f&&z>.02f;
        const float aspect=float(g.width)/g.height;
        projection&=std::fabs(dot(world,s)/(z*worldTan*aspect)-(point.x/(-point.z*vmTan*aspect)*scale/1.5f+offsetX))<.0001f;
        projection&=std::fabs(dot(world,u)/(z*worldTan)-(point.y/(-point.z*vmTan)*scale/1.5f+offsetY))<.0001f;
        const Vec3 dir(.13f,.22f,-.8f),converted=g.vmDirToWorld(dir);
        directions&=length(converted-(g.vmToWorld(point+dir)-g.vmToWorld(point)))<.00001f;
    }
    check("all weapons: world muzzle positions match hip and ADS framing across viewmodel FOV, world zoom and camera rotation",projection);
    check("muzzle and ejection directions use the same framing as positions",directions);

    // Ray-test the actual opaque M134 mesh from the ADS eye through the centre
    // and useful interior of its new sight. The old handle blocked this path.
    {
        MeshBuilder model[VMM_COUNT];buildWeaponModel(W_M134,model);MeshBuilder glass;buildM134Glass(glass);
        const auto& tune=weaponHandling(W_M134).tune;
        const Vec3 eye=-tune.ads/tune.scale;
        bool clear=true,centred=true;
        for(float x:{-.022f,0.f,.022f})for(float y:{-.018f,0.f,.018f}) {
            const Vec3 ray=normalize(Vec3(x,.225f+y,-.334f)-eye);
            for(const auto& mesh:model)for(size_t i=0;i+2<mesh.indices.size();i+=3) {
                const Vec3 a=mesh.vertices[mesh.indices[i]].pos,b=mesh.vertices[mesh.indices[i+1]].pos,c=mesh.vertices[mesh.indices[i+2]].pos;
                const Vec3 e1=b-a,e2=c-a,p=cross(ray,e2);const float det=dot(e1,p);if(std::fabs(det)<1.e-9f)continue;
                const Vec3 offset=eye-a;const float inv=1/det,u=dot(offset,p)*inv;if(u<0||u>1)continue;
                const Vec3 q=cross(offset,e1);const float v=dot(ray,q)*inv;if(v<0||u+v>1)continue;
                const float t=dot(e2,q)*inv;if(t>0&&t<2)clear=false;
            }
        }
        for(const auto& v:glass.vertices)centred&=std::fabs(v.pos.z+.334f)<.00001f&&v.normal.z>.99f;
        const Vec3 centre=tune.ads+Vec3(0,.225f,-.334f)*tune.scale;
        centred&=std::fabs(centre.x)<.0001f&&std::fabs(centre.y)<.0001f&&centre.z<-.29f&&centre.z>-.32f;
        check("M134 opaque receiver, carry handle and reflex hood leave nine ADS sight rays unobstructed",clear);
        check("M134 uses one separate transparent lens centred on the aiming axis at usable eye relief",centred&&glass.vertices.size()==9&&glass.indices.size()==24);
        bool presets=true;
        for(int preset=0;preset<VMPRESET_COUNT;preset++) {
            setup(W_M134);g_set.vmPreset=preset;g.adsT=1;g.aiming=true;g.updateViewmodel(0);
            const Vec3 rear=g.vm.model.transformPoint({0,.225f,-.330f});
            presets&=std::fabs(rear.x)+std::fabs(rear.y)<.00001f&&std::fabs(rear.z+.30f)<.00001f;
        }
        g_set.vmPreset=0;
        check("M134 actual ADS pose keeps the reflex centred with consistent eye relief in every framing preset",presets);
    }

    // Inspect the actual generated scope, not a substitute ring. A generic
    // outward-facing loft previously inverted the inner wall of its annulus.
    {
        MeshBuilder model[VMM_COUNT];buildSignatureWeapon(W_SANDSTORM,model);
        const auto& mesh=model[VMM_METAL];int innerCount=0,outerCount=0,rimCount=0;
        bool normals=true,winding=true,boreClear=true;
        auto radius=[](const Vertex& v){return std::sqrt(v.pos.x*v.pos.x+(v.pos.y-.170f)*(v.pos.y-.170f));};
        for(const auto& v:mesh.vertices) {
            float r=radius(v);
            bool centralTube=v.pos.z>=-.78001f&&v.pos.z<=-.34999f&&(std::fabs(r-.023f)<.00001f||std::fabs(r-.027f)<.00001f);
            if(!centralTube)continue;
            Vec3 radial=normalize(Vec3(v.pos.x,v.pos.y-.170f,0));
            if(std::fabs(v.normal.z)>.95f){rimCount++;continue;}
            if(std::fabs(r-.023f)<.00001f){innerCount++;normals&=dot(v.normal,radial)<-.99f;}
            else {outerCount++;normals&=dot(v.normal,radial)>.99f;}
        }
        const Vec3 origin(0,.170f,-.30f),direction(0,0,-1);
        for(size_t i=0;i+2<mesh.indices.size();i+=3) {
            const Vertex &a=mesh.vertices[mesh.indices[i]],&b=mesh.vertices[mesh.indices[i+1]],&c=mesh.vertices[mesh.indices[i+2]];
            Vec3 e1=b.pos-a.pos,e2=c.pos-a.pos,geometric=cross(e1,e2);
            if(length2(geometric)>1.e-14f)winding&=dot(geometric,a.normal+b.normal+c.normal)>=-1.e-8f;
            Vec3 p=cross(direction,e2);float det=dot(e1,p);if(std::fabs(det)<1.e-8f)continue;
            float inv=1/det;Vec3 s=origin-a.pos;float u=dot(s,p)*inv;if(u<0||u>1)continue;
            Vec3 q=cross(s,e1);float v=dot(direction,q)*inv;if(v<0||u+v>1)continue;
            float distance=dot(e2,q)*inv;if(distance>0&&distance<.71f)boreClear=false;
        }
        check("Sandstorm scope has inward bore normals, outward exterior normals and separate flat rims",normals&&innerCount>=96&&outerCount>=96&&rimCount>=96);
        check("generated Sandstorm opaque triangles have consistent face winding",winding);
        check("generated Sandstorm scope retains a genuinely open optical bore",boreClear);
    }

    bool skin=true,deforms=false;
    for(int side=0;side<2;side++) {
        std::vector<Vertex> open,closed;viewHandSkinCpu(side,handPreset(HP_OPEN),open);viewHandSkinCpu(side,handPreset(HP_TRIGGER),closed);
        skin&=open.size()>1000&&open.size()==closed.size();
        for(size_t i=0;i<closed.size();i++) {skin&=finite(closed[i].pos)&&finite(closed[i].normal)&&std::fabs(length(closed[i].normal)-1)<.01f;deforms|=length2(closed[i].pos-open[i].pos)>.001f;}
    }
    check("the production glove skin has finite normalized vertices for both hands",skin);
    check("finger posing deforms the actual glove mesh, not just test markers",deforms);

    bool gripAttachments=true,magContacts=true,cancelContinuous=true,ammo=true,reloads=true;
    for(int w=0;w<WEAPON_COUNT;w++) {
        if(armory::compatible(w,armory::UNDERBARREL,armory::FOREGRIP)) {
            setup(w);tick();const auto before=handlingSample(g.vm.handling);Vec3 stock=before.landmarks[1].wrist;
            g.weapons[w].configuration.attachments[armory::UNDERBARREL]=armory::FOREGRIP;tick();
            auto sample=handlingSample(g.vm.handling);auto socket=handlingSupportSocket(w,true);
            Vec3 point=sample.wrist[1].transformPoint({0,HAND_BAR_Y,-socket.radius});
            const float gap=length(point-g.vm.model.transformPoint(handlingSupportPoint(w,true)));
            const float angle=dot(before.wrist[1].transformDir({0,1,0}),sample.wrist[1].transformDir({0,1,0}));
            const bool correct=gap<.001f&&length(stock-sample.landmarks[1].wrist)>.001f&&angle<.999f;
            if(!correct)logLine("[hands-test] attachment %s gap %.4f m, movement %.4f m, axis cosine %.4f",WEAPONS[w].name,gap,length(stock-sample.landmarks[1].wrist),angle);
            gripAttachments&=correct;
        }
        if(WEAPONS[w].kind!=0&&WEAPONS[w].kind!=2)continue;
        for(int empty=0;empty<2;empty++) {
            setup(w);auto& state=g.weapons[w];state.mag=empty?0:std::max(0,weaponMagSize(state,w)/2);state.reserve=weaponMagSize(state,w)+17;
            int total=state.mag+state.reserve;int begin=reloadStart(state,w);reloads&=begin!=0;
            for(int step=0;step<2400&&state.reloading;step++) {
                reloadAdvance(state,w,1.f/120);tick();auto sample=handlingSample(g.vm.handling);reloads&=validPose(sample);
                if(sample.contacts[1]==WHC_MAGAZINE) {
                    const auto& profile=weaponHandling(w);
                    Vec3 point=sample.wrist[1].transformPoint({0,HAND_BAR_Y,-profile.magazineSocket.radius});
                    magContacts&=length(point-g.vm.magM.transformPoint(profile.magazineContact))<.001f;
                }
            }
            ammo&=state.mag+state.reserve==total&&!state.reloading;
        }
        setup(w);auto& state=g.weapons[w];state.mag=0;state.reserve=weaponMagSize(state,w)+5;reloadStart(state,w);
        for(int n=0;n<60;n++){reloadAdvance(state,w,1.f/120);tick();}
        Vec3 last=handlingSample(g.vm.handling).landmarks[1].wrist;int total=state.mag+state.reserve;reloadCancel(state);tick();
        cancelContinuous&=length(handlingSample(g.vm.handling).landmarks[1].wrist-last)<.08f;
        for(int n=0;n<40;n++)tick();ammo&=state.mag+state.reserve==total;
    }
    check("foregrip attachments move and rotate the actual support hand",gripAttachments);
    check("all magazine and cartridge contacts remain rigid in the visible glove frame",magContacts);
    check("every reload family produces finite fixed-anatomy poses",reloads);
    check("reload cancellation returns the visible support hand without teleporting",cancelContinuous);
    check("empty, tactical and cancelled reloads preserve ammunition accounting",ammo);

    bool bolts=true;
    for(int w:{(int)W_M24,(int)W_KAR98})for(float back:{0.f,.5f,1.f})for(float turn:{0.f,.5f,1.f}) {
        Mat4 part=handlingActionTransform(w,0,back,turn,0);
        Vec3 modeled=part.transformPoint(w==W_M24?Vec3(.090f,-.050f,.022f):Vec3(.075f,-.016f,-.49f));
        bolts&=length(modeled-handlingBoltPoint(w,back,turn))<.0001f;
    }
    check("M24 and Kar98 hand targets follow their distinct rendered bolt knobs",bolts);
    // Test the production mechanical assemblies, not separate debug markers.
    // Every firearm has a clear optical lane just above its front blade.
    for(int weapon=W_KESTREL;weapon<=W_MARSHAL;weapon++) {
        MeshBuilder model[VMM_COUNT];buildEvolutionComplete(weapon,model);
        const auto& profile=weaponHandling(weapon);const auto& tune=profile.tune;
        const float height[]={.105f,.132f,.108f,.068f,.059f,.086f};
        Vec3 eye=-tune.ads/tune.scale;eye.y+=.003f;bool clear=true;
        for(const auto& mesh:model)for(size_t i=0;i+2<mesh.indices.size();i+=3) {
            const Vec3 a=mesh.vertices[mesh.indices[i]].pos,b=mesh.vertices[mesh.indices[i+1]].pos,c=mesh.vertices[mesh.indices[i+2]].pos;
            const Vec3 dir(0,0,-1),e1=b-a,e2=c-a,p=cross(dir,e2);float det=dot(e1,p);
            if(std::fabs(det)<1.e-9f)continue;const Vec3 from=eye-a;float inv=1/det,u=dot(from,p)*inv;if(u<0||u>1)continue;
            const Vec3 q=cross(from,e1);float v=dot(dir,q)*inv;if(v<0||u+v>1)continue;
            float distance=dot(e2,q)*inv;if(distance>0&&distance<2)clear=false;
        }
        char label[160];std::snprintf(label,sizeof label,"%s: modeled iron sights have clear aiming lane and centered ADS axis",WEAPONS[weapon].name);
        check(label,clear&&std::fabs(tune.ads.y+height[weapon-W_KESTREL]*tune.scale)<.0001f);
    }
    bool leverContacts=true,remoteActions=true;
    setup(W_FRONTIER);
    for(float progress:{.12f,.3f,.42f,.62f,.8f}) {
        g.weapons[W_FRONTIER].cooldown=(1-progress)*60.f/WEAPONS[W_FRONTIER].rpm;tick();
        const auto& p=weaponHandling(W_FRONTIER);const auto sample=handlingSample(g.vm.handling);
        Vec3 contact=sample.wrist[0].transformPoint({0,HAND_BAR_Y,p.primary.s.radius});
        Vec3 expected=g.vm.model.transformPoint(handlingActionTransform(W_FRONTIER,0,0,g.vm.boltRot,0).transformPoint(p.primary.H));
        leverContacts&=length(contact-expected)<.001f&&validPose(sample);
        WeaponPresentation state;state.flags=WP_FIRE;state.actionU=(int)(progress*1000);
        WorldWeaponPose remote=worldWeaponPose(W_FRONTIER,state);
        Vec3 remoteContact=handlingRigidInverse(remote.gun).transformPoint(remote.right);
        remoteActions&=length(remoteContact-handlingActionTransform(W_FRONTIER,0,0,g.vm.boltRot,0).transformPoint(p.primary.H))<.001f;
    }
    check("Frontier firing glove rides the lever through the complete cycle",leverContacts);
    check("remote Frontier lever and firing hand use the replicated action clock",remoteActions);
    check("Frontier lever opens down and forward away from its receiver",handlingActionTransform(W_FRONTIER,0,0,1,0).transformPoint({0,-.12f,-.40f}).y<-.17f);
    const Vec3 closedCoach=weaponHandling(W_COACH).geometry.muzzle;
    const Vec3 openCoach=handlingActionTransform(W_COACH,0,0,1,0).transformPoint(closedCoach);
    check("Coach opens its actual barrel assembly downwards around the breech hinge",openCoach.y<closedCoach.y-.25f&&openCoach.z>closedCoach.z+.10f);
    const Vec3 cylinder(0,.009f,-.295f);
    const Vec3 swung=handlingActionTransform(W_MARSHAL,0,0,1,0).transformPoint(cylinder);
    check("Marshal cylinder clears the frame to the left for its speedloader",swung.x<-.06f&&std::fabs(swung.z-cylinder.z)<.001f);
    bool burstBolt=true;
    for(int remaining:{2,1,0}) {
        setup(W_TRIDENT);auto& w=g.weapons[W_TRIDENT];w.burstLeft=remaining;
        const float cooldown=remaining?60.f/WEAPONS[W_TRIDENT].rpm:.18f;
        w.cooldown=cooldown-.020f;tick();burstBolt&=g.vm.slideBack>.045f;
        if(!remaining){w.cooldown=cooldown-.090f;tick();burstBolt&=std::fabs(g.vm.slideBack)<.001f;}
    }
    check("Trident bolt cycles immediately on all three rounds and settles during burst recovery",burstBolt);
    for(int weapon:{(int)W_FRONTIER,(int)W_COACH}) {
        setup(weapon);g.adsT=1;g.aiming=true;for(int n=0;n<30;n++)tick();
        bool clear=true;const auto sample=handlingSample(g.vm.handling);
        for(int side=0;side<2;side++) {
            MeshBuilder sleeve;buildPosedViewSleeve(sleeve,side,sample.wrist[side],&sample.arms[side]);
            for(float offset:{-.004f,0.f,.004f})for(size_t i=0;i+2<sleeve.indices.size();i+=3) {
                const Vec3 a=sleeve.vertices[sleeve.indices[i]].pos,b=sleeve.vertices[sleeve.indices[i+1]].pos,c=sleeve.vertices[sleeve.indices[i+2]].pos;
                const Vec3 origin(offset,0,0),dir(0,0,-1),e1=b-a,e2=c-a,p=cross(dir,e2);float det=dot(e1,p);
                if(std::fabs(det)<1.e-9f)continue;const Vec3 from=origin-a;float inv=1/det,u=dot(from,p)*inv;if(u<0||u>1)continue;
                const Vec3 q=cross(from,e1);float v=dot(dir,q)*inv;if(v<0||u+v>1)continue;
                float distance=dot(e2,q)*inv;if(distance>0&&distance<2)clear=false;
            }
        }
        char label[150];std::snprintf(label,sizeof label,"%s: actual skinned sleeves leave the ADS aiming lane clear",WEAPONS[weapon].name);check(label,clear);
    }
    setup(W_M4);for(int n=0;n<30;n++)tick();Mat4 old=g.vm.model;g.switchWeapon(W_DEAGLE);
    check("switch preserves the outgoing gun and hand pose before incoming draw",g.vm.handling.holster&&g.vm.handling.holsterWeapon==W_M4&&length(g.vm.handling.holsterGun.transformPoint({})-old.transformPoint({}))<.001f&&g.curWeapon==W_DEAGLE);
    for(int n=0;n<60;n++){g.weapons[W_DEAGLE].switchTimer=std::max(0.f,g.weapons[W_DEAGLE].switchTimer-1.f/120);tick();}
    check("holster finishes inside existing switch timing",!g.vm.handling.holster&&g.weapons[W_DEAGLE].switchTimer==0);

    // Exercise the shipping update path over the same timed transitions at
    // common frame rates. Switching is checked in its visible outgoing pose;
    // the incoming pose is hidden while the old weapon leaves the viewport.
    for(int weapon:{(int)W_M4,(int)W_DEAGLE,(int)W_M24,(int)W_BASTION}) {
        bool bounded=true,finiteMotion=true,conserved=true;float largest=0,largestReach=0;
        for(int fps:{30,60,144}) {
            setup(weapon);g_set.vmFov=62;g.width=1600;g.height=900;
            auto& first=g.weapons[weapon];first.mag=std::max(0,weaponMagSize(first,weapon)/2);
            const int total=first.mag+first.reserve;const float dt=1.f/fps;
            bool started=false,cancelled=false,switched=false;HandlingPoseSample previous{};bool havePrevious=false;
            int previousWeapon=weapon;
            for(int frame=0;frame<(int)(1.5f*fps);frame++) {
                const float time=frame*dt;
                g.player.vel=time<.25f?Vec3(1.5f,0,-3):time<.5f?Vec3(0,0,-7):Vec3();
                g.player.sprinting=time>=.25f&&time<.5f;g.player.bobPhase+=length(g.player.vel)*dt*1.45f;
                g.aiming=time>=.5f&&time<.75f;g.adsT+=(g.aiming?1.f-g.adsT:-g.adsT)*(1-std::exp(-dt*15));
                if(time>=.75f&&!started){started=true;g.startReload();}
                if(time>=.95f&&!cancelled){cancelled=true;g.cancelReload();}
                if(time>=1.15f&&!switched){switched=true;g.switchWeapon(weapon==W_DEAGLE?W_M4:W_DEAGLE);}
                auto& active=g.weapons[g.curWeapon];
                if(active.reloading)reloadAdvance(active,g.curWeapon,dt);
                active.switchTimer=std::max(0.f,active.switchTimer-dt);tick(dt);
                auto pose=handlingSample(g.vm.handling);finiteMotion&=validPose(pose);
                bool inSwitch=active.switchTimer>0||g.vm.handling.holster;
                for(int side=0;side<2;side++)if(pose.visible[side]) {
                    if(!inSwitch){largestReach=std::max(largestReach,pose.arms[side].reachError);bounded&=pose.arms[side].reachError<.035f;}
                    if(havePrevious&&previousWeapon==g.curWeapon&&!inSwitch) {
                        float jump=length(pose.landmarks[side].wrist-previous.landmarks[side].wrist);
                        largest=std::max(largest,jump);bounded&=jump<.22f;
                    }
                }
                previous=pose;havePrevious=true;previousWeapon=g.curWeapon;
            }
            conserved&=first.mag+first.reserve==total&&!first.reloading;
        }
        char label[180];std::snprintf(label,sizeof label,"%s: 30/60/144 FPS walk, sprint, ADS, reload-cancel and switch keep finite poses and bounded wrist steps",WEAPONS[weapon].name);
        if(!bounded)logLine("[hands-test] dynamic %s maximum wrist step %.4f m, reach error %.4f m",WEAPONS[weapon].name,largest,largestReach);
        check(label,bounded&&finiteMotion&&conserved);
    }
    setup(W_M4);g.vm.handling.context.device=1;for(int n=0;n<90;n++)tick();
    check("contextual device pose releases support contact without changing ammunition",g.vm.handling.hands[1].contact==WHC_DEVICE&&g.weapons[W_M4].mag==WEAPONS[W_M4].magSize);
    setup(W_M4);tick();Vec3 supportBefore=handlingSample(g.vm.handling).landmarks[1].wrist;
    g.vm.handling.context.aid=1;tick();bool aidSmooth=length(handlingSample(g.vm.handling).landmarks[1].wrist-supportBefore)<.04f;
    for(int n=0;n<90;n++)tick();aidSmooth&=g.vm.handling.hands[1].contact==WHC_DEVICE;
    supportBefore=handlingSample(g.vm.handling).landmarks[1].wrist;g.vm.handling.context.aid=0;tick();
    aidSmooth&=length(handlingSample(g.vm.handling).landmarks[1].wrist-supportBefore)<.04f;
    check("aid and revive poses ease into and out of released support-hand contact",aidSmooth);
    g.vm=ViewmodelState();check("new life resets finger, bolt, contact and gadget presentation together",!g.vm.handling.fingersInit&&g.vm.handling.weapon==-1&&!g.vm.handling.holster&&g.vm.handling.trigger==0);
    // ---- handling graph: every state x weapon class, continuously, so each change is an interrupt ----
    check("every handling pose file loads without unknown keys",hg::reload());
    {
        hg::Decay d;d.start(1,0,.2f);bool smooth=std::fabs(d.at(0)-1)<1.e-5f&&d.at(.2f)==0&&std::fabs(d.at(.19999f))<.001f;
        float last=1;for(int i=1;i<=20;i++){const float v=d.at(i*.01f);smooth&=v<=last+1.e-4f&&v>-.001f;last=v;}
        d.start(-.5f,2.f,.3f);smooth&=std::fabs(d.at(0)+.5f)<1.e-5f&&std::fabs((d.at(.001f)-d.at(0))/.001f-2.f)<.2f&&d.at(.3f)==0;
        check("inertialization starts at the old pose and velocity and settles without overshoot",smooth);
    }
    if(hg::enabled()) {
        static const char* names[]={"idle","walk","sprint","tactical sprint","slide","air","land","mantle","high mantle","vault","ladder","swim","crouch","crouch walk","down"};
        static const hg::State expected[]={hg::IDLE,hg::IDLE,hg::SPRINT,hg::TAC_SPRINT,hg::SLIDE,hg::AIR,hg::LAND,hg::MANTLE,hg::MANTLE,hg::MANTLE,hg::LADDER,hg::SWIM,hg::CROUCH,hg::CROUCH_WALK,hg::DOWN};
        auto pose=[&](int s) {
            g.player.vel={};g.player.sprinting=g.player.crouched=false;g.player.motion.tacActive=false;g.player.slideT=g.player.mantleT=0;
            g.player.onGround=true;g.player.loco=LocoState();g.trav.onLadder=-1;
            if(s==1)g.player.vel={0,0,-4};
            if(s==2||s==3){g.player.vel={0,0,-7};g.player.sprinting=true;g.player.motion.tacActive=s==3;}
            if(s==4){g.player.slideT=.5f;g.player.vel={0,0,-7};}
            if(s==5)g.player.onGround=false;
            if(s==6){g.player.loco.state=Loco::Land;g.player.loco.stateT=.09f;}
            if(s>=7&&s<=9){g.player.mantleDur=.8f;g.player.mantleT=.4f;g.player.motion.mantleKind=s-7;g.player.motion.mantleTop=s==8?1.9f:1.f;g.player.mantleFrom={};g.player.mantleTo={0,1,-1};}
            if(s==10){g.trav.onLadder=0;g.player.onGround=false;}
            if(s==11)g.player.loco.state=Loco::Swim;
            if(s==12||s==13){g.player.crouched=true;g.player.vel=s==13?Vec3(0,0,-2):Vec3();}
            if(s==14)g.player.loco.state=Loco::Down;
        };
        g_set.vmFov=62;g.width=1600;g.height=900;
        for(int w:{(int)W_DEAGLE,(int)W_MP7,(int)W_SPAS,(int)W_M4,(int)W_ARSENAL_AR_08,(int)W_M134,(int)W_M24,(int)W_RPG,(int)W_KATANA}) {
            setup(w);for(int n=0;n<30;n++)tick(1.f/60);
            const auto& profile=weaponHandling(w);
            bool finitePose=true,gripHeld=true,reach=true,states=true,support=true,continuous=true;
            auto previous=handlingSample(g.vm.handling);float worst=0,worstReach=0;
            for(int s=0;s<15;s++) {
                pose(s);
                for(int n=0;n<45;n++) {
                    g.player.bobPhase+=length(g.player.vel)/60.f*1.45f;tick(1.f/60);
                    const auto now=handlingSample(g.vm.handling);finitePose&=validPose(now)&&finite(g.vm.model.transformPoint({}));
                    const Vec3 contact=now.wrist[0].transformPoint({0,HAND_BAR_Y,profile.primary.s.radius});
                    gripHeld&=length(contact-g.vm.model.transformPoint(profile.primary.H))<.001f;
                    for(int side=0;side<2;side++)if(now.visible[side]&&previous.visible[side]) {
                        const float jump=length(now.landmarks[side].wrist-previous.landmarks[side].wrist);
                        if(jump>worst)worst=jump;continuous&=jump<.18f;
                    }
                    previous=now;
                }
                const auto settled=handlingSample(g.vm.handling);
                for(int side=0;side<2;side++)if(settled.visible[side]){worstReach=std::max(worstReach,settled.arms[side].reachError);reach&=settled.arms[side].reachError<.035f;}
                if(g.vm.handling.graph.state!=expected[s]){states=false;logLine("[hands-test] %s: %s selected state %d",WEAPONS[w].name,names[s],(int)g.vm.handling.graph.state);}
                const float release=g.vm.handling.graph.out[hg::RELEASE];
                if(settled.visible[1])support&=release>.5f?g.vm.handling.hands[1].contact==WHC_FREE:g.vm.handling.hands[1].contact==WHC_WEAPON;
                if(s>=7&&s<=10&&settled.visible[1])support&=g.vm.handling.hands[1].contact==WHC_FREE;
            }
            char label[200];
            std::snprintf(label,sizeof label,"%s: every movement state keeps fixed hands, the firing grip and a finite pose",WEAPONS[w].name);check(label,finitePose&&gripHeld&&states);
            std::snprintf(label,sizeof label,"%s: arms stay in reach and the support hand releases only where authored",WEAPONS[w].name);
            if(!reach||!support)logLine("[hands-test] %s: reach error %.4f m, support %d",WEAPONS[w].name,worstReach,(int)support);
            check(label,reach&&support);
            std::snprintf(label,sizeof label,"%s: interrupting any state never teleports a wrist",WEAPONS[w].name);
            if(!continuous)logLine("[hands-test] %s: largest wrist step %.4f m",WEAPONS[w].name,worst);
            check(label,continuous);
            g.trav.onLadder=-1;
        }
        // Fire and ADS take the gun out of a carry pose; full ADS is the authored sight line from any state.
        setup(W_M4);for(int n=0;n<60;n++)tick(1.f/60);g.adsT=1;g.aiming=true;for(int n=0;n<60;n++)tick(1.f/60);
        const Vec3 sight=g.vm.model.transformPoint({}),muzzle=g.vm.model.transformPoint({0,0,-1});
        g.adsT=0;g.aiming=false;pose(3);for(int n=0;n<60;n++)tick(1.f/60);
        const bool carried=g.vm.handling.graph.state==hg::TAC_SPRINT&&g.vm.model.transformDir({0,0,-1}).y>.3f;
        g.mouseDown[0]=true;tick(1.f/60);const bool ready=g.vm.handling.graph.state==hg::READY;
        for(int n=0;n<30;n++)tick(1.f/60);const bool levelled=g.vm.model.transformDir({0,0,-1}).y<.25f;g.mouseDown[0]=false;
        check("tactical sprint flips the muzzle up and firing brings it back inside the sprint-out",carried&&ready&&levelled);
        pose(3);g.adsT=1;g.aiming=true;for(int n=0;n<60;n++)tick(1.f/60);g.player.vel={};
        for(int n=0;n<120;n++)tick(1.f/60);
        check("aiming out of a carry pose returns to the same sight line",length(g.vm.model.transformPoint({})-sight)<.004f&&length(g.vm.model.transformPoint({0,0,-1})-muzzle)<.006f);
        // Gun bash: shipped on for every gun class, so quick melee strikes with the weapon.
        hg::Graph graph;hg::Facts facts;facts.bash=true;bool bashed=true;float reach=0;
        for(int n=0;n<=30;n++){facts.actionU=n/30.f;const auto out=hg::step(graph,hg::poses(W_M134),facts,1.f/60);bashed&=finite(out.pose.pos)&&graph.state==hg::BASH;reach=std::max(reach,-out.pose.pos.z);}
        check("the gun bash pose winds up and drives forward",bashed&&reach>.08f);
        check("quick melee is a gun bash for guns",hg::poses(W_AK).gunBash>0&&hg::poses(W_DEAGLE).gunBash>0&&hg::poses(W_KATANA).gunBash<=0);
    }
    g_set=settings;g_upgLocal=upgrades;
    logLine("[hands-test] %d passed, %d failed",passed,failed);return failed;
}
