#include "dshk.h"
#include "hud_layout.h"
#include "models_prims.h"
#include <algorithm>
#include <cmath>
using namespace mp;

void buildDshkModel(MeshBuilder& mount,MeshBuilder& gun,MeshBuilder& belt) {
    const Vec3 steel(.30f,.33f,.31f),edge(.49f,.51f,.46f),black(.09f,.10f,.095f),olive(.29f,.34f,.17f),wood(.31f,.19f,.10f),brass(.87f,.62f,.24f);
    auto cylinder=[](MeshBuilder& b,Vec3 from,Vec3 to,float radius,Vec3 col,int sides=18){cyl(b,basisZ(from,normalize(to-from)),0,length(to-from),radius,col,sides,.003f);};
    cylinder(mount,{0,.04f,0},{0,.91f,0},.055f,steel,24);
    cylinder(mount,{0,.79f,0},{0,.87f,0},.12f,edge,24);
    cylinder(mount,{0,.90f,0},{0,.96f,0},.135f,black,24);
    for(int i=0;i<3;i++) {
        const float angle=i*2*PI/3+.45f;const Vec3 foot(std::sin(angle)*.64f,.055f,std::cos(angle)*.64f);
        cylinder(mount,{0,.60f,0},foot,.035f,steel);cylinder(mount,{0,.34f,0},foot*.70f+Vec3(0,.02f,0),.019f,edge,14);
        mount.addBox(foot,{.20f,.055f,.15f},black);cylinder(mount,foot,foot+Vec3(0,.10f,0),.022f,edge,14);
    }
    // Elevation cradle and two side trunnions remain distinct from the rotating receiver.
    for(int side:{-1,1}) {
        mount.addBox({side*.12f,.91f,-.06f},{.045f,.19f,.36f},steel);
        cylinder(mount,{side*.12f,.98f,-.11f},{side*.19f,.98f,-.11f},.065f,edge,20);
    }
    // Receiver: riveted feed cover, charging handle, and the characteristic massive barrel.
    pillow(gun,Mat4::translation({0,0,-.11f}),{.18f,.20f,.69f},steel,.014f,3.5f);
    pillow(gun,Mat4::translation({0,.111f,-.15f}),{.195f,.026f,.47f},black,.005f);
    gun.addBox({0,.129f,-.27f},{.12f,.012f,.18f},edge);
    for(int side:{-1,1})for(int row=0;row<2;row++)for(int i=0;i<5;i++) {
        const Vec3 rivet(side*.095f,-.06f+row*.105f,.12f-i*.105f);
        cylinder(gun,rivet,rivet+Vec3(side*.007f,0,0),.008f,edge,10);
    }
    cylinder(gun,{0,.018f,-.45f},{0,.018f,-1.47f},.031f,steel,28);
    for(int i=0;i<20;i++)cylinder(gun,{0,.018f,-.50f-i*.030f},{0,.018f,-.512f-i*.030f},.057f,i%3?steel:black,22);
    cylinder(gun,{0,-.071f,-.38f},{0,-.071f,-1.05f},.020f,black,18);
    cylinder(gun,{0,.018f,-1.43f},{0,.018f,-1.64f},.065f,black,28);
    for(int side:{-1,1})for(int i=0;i<3;i++)gun.addBox({side*.063f,.018f,-1.48f-i*.047f},{.005f,.056f,.026f},edge);
    cylinder(gun,{0,.018f,-1.641f},{0,.018f,-1.646f},.030f,Vec3(.018f,.018f,.018f),24);
    // Paired spade grips and butterfly trigger, not a rifle stock/pistol grip.
    cylinder(gun,{-.23f,0,.27f},{.23f,0,.27f},.022f,steel,18);
    for(int side:{-1,1}) {
        cylinder(gun,{side*.20f,-.08f,.28f},{side*.20f,.08f,.28f},.026f,wood,20);
        gun.addBox({side*.042f,.035f,.265f},{.071f,.023f,.036f},edge);
    }
    cylinder(gun,{.10f,.012f,.11f},{.21f,.012f,.11f},.012f,edge,16);
    cylinder(gun,{.21f,.012f,.11f},{.21f,-.038f,.11f},.020f,black,16);
    // Open rear notch and front protective ring; no opaque fake scope lens.
    for(int side:{-1,1})gun.addBox({side*.014f,.145f,.07f},{.014f,.060f,.025f},black);
    cylinder(gun,{0,.09f,-1.22f},{0,.17f,-1.22f},.005f,edge,12);
    tube(gun,{{-.047f,.15f,-1.22f},{-.035f,.193f,-1.22f},{0,.209f,-1.22f},{.035f,.193f,-1.22f},{.047f,.15f,-1.22f}}, {.005f,.005f,.005f,.005f,.005f},black,10);
    // Side ammunition box and articulated belt: individual cases, projectiles and steel links.
    pillow(gun,Mat4::translation({-.31f,-.18f,-.10f}),{.24f,.30f,.40f},olive,.013f);
    gun.addBox({-.31f,-.023f,-.10f},{.25f,.016f,.41f},black);
    for(int i=0;i<6;i++)gun.addBox({-.433f,-.18f,-.25f+i*.06f},{.005f,.20f,.013f},olive*.7f);
    for(int i=0;i<10;i++) {
        const float u=i/9.f;const Vec3 at(-.10f-.23f*u,-.025f-.12f*std::sin(u*PI*.5f),-.12f);
        cylinder(belt,at+Vec3(0,0,.067f),at+Vec3(0,0,-.068f),.010f,brass,12);
        cyl(belt,basisZ(at+Vec3(0,0,-.068f),{0,0,-1}),0,.037f,.008f,edge,12,.005f);
        belt.addBox(at+Vec3(0,0,.025f),{.024f,.022f,.014f},black);
    }
}

void Game::dshkDraw() {
    static Mesh mount,receiver,belt;static bool built=false;
    if(!built){MeshBuilder a,b,c;buildDshkModel(a,b,c);mount=a.build();receiver=b.build();belt=c.build();built=true;}
    sceneShader.set1i("uUseTex",0);sceneShader.set3f("uBaseColor",{1,1,1});
    auto draw=[&](const DshkState& gun){if(!gun.deployed||gun.health<=0||gun.t<=0)return;
        const Mat4 base=Mat4::translation(gun.pos)*Mat4::rotationY(gun.yaw);
        sceneShader.setMat4("uModel",base);mount.draw();
        const float yaw=gun.on&&(&gun==&dshk)?player.yaw+player.recoilYaw:gun.aimYaw;
        const float pitch=gun.on&&(&gun==&dshk)?player.pitch+player.recoilPitch:gun.pitch;
        const Mat4 swivel=Mat4::translation(gun.pos+Vec3(0,.98f,0))*Mat4::rotationY(yaw)*Mat4::rotationX(pitch)*Mat4::translation({0,0,gun.kick*.027f});
        sceneShader.setMat4("uModel",swivel);receiver.draw();
        if(gun.ammo>0){sceneShader.setMat4("uModel",swivel*Mat4::translation({0,-std::fmod(float(dshk::BELT-gun.ammo),3.f)*.003f,0}));belt.draw();}
    };
    draw(dshk);for(const auto& gun:dshkRemotes)draw(gun.second);
    sceneShader.set1i("uUseTex",1);
}
void Game::dshkDrawHud() {
    if(!dshk.deployed)return;const float ui=hud720((float)width,(float)height),cx=width*.5f;
    if(!dshk.on){if(state==ST_PLAY&&length(player.pos-dshk.anchor)<1.8f)hud.centered(fontSmall,cx,height*.71f,.48f*ui,{.95f,.84f,.55f,1},"[F] MOUNT DSHK / "+std::to_string(dshk.ammo)+" ROUNDS / "+std::to_string(int(dshk.health))+" HP");return;}
    const float w=310*ui,x=cx-w*.5f,y=height*.79f;
    hud.rect(x-12*ui,y-30*ui,w+24*ui,73*ui,{.018f,.025f,.023f,.86f});
    const Vec4 heat=dshk.overheated?Vec4(1,.27f,.12f,1):Vec4(.96f,.68f,.24f,1);
    hud.centered(fontSmall,cx,y-24*ui,.48f*ui,{.96f,.96f,.90f,1},"DSHK 38 / "+std::to_string(dshk.ammo)+" ROUNDS / "+std::to_string(int(std::ceil(dshk.t)))+"S / "+std::to_string(int(dshk.health))+" HP");
    hud.rect(x,y,w,7*ui,{.08f,.10f,.09f,1});hud.rect(x,y,w*dshk.heat,7*ui,heat);
    hud.centered(fontSmall,cx,y+12*ui,.40f*ui,heat,dshk.overheated?"OVERHEATED / RELEASE TRIGGER TO COOL":"180 DEGREE TRAVERSE / RMB STEADY AIM");
    hud.centered(fontSmall,cx,y+29*ui,.36f*ui,{.68f,.77f,.72f,1},"MOVE OR ["+keyName(g_set.key[ACT_GRENADE])+"] DISMOUNT / F RETURN");
}
