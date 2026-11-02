// Original period weapon and uniform meshes, using the shared articulated rig.
#include "game.h"
#include "models.h"
#include "models_prims.h"
#include "world_war.h"
#include <cmath>
using namespace mp;
namespace {
const Vec3 steel(.095f,.105f,.115f),dark(.035f,.039f,.041f),wood(.29f,.145f,.065f),white(1,1,1);
void box(MeshBuilder& b,Vec3 p,Vec3 s,Vec3 c,float bevel=.004f){pillow(b,T(p),s,c,bevel,3.7f);}
void barrel(MeshBuilder& b,float z0,float z1,float r,Vec3 c,float y=.012f){
    cyl(b,T(0,y,0),z0,z1,r,c,24,.002f,.28f);
}
void sight(MeshBuilder& b,float z,float y,bool rear,bool aperture=false){
    box(b,{0,y-.012f,z},{.053f,.014f,.029f},dark);
    for(int s:{-1,1})box(b,{s*.022f,y+.007f,z},{.006f,.034f,.022f},steel,.002f);
    if(!rear)box(b,{0,y+.009f,z},{.004f,.030f,.006f},steel,.001f);
    else if(aperture){
        std::vector<Vec3> p;for(int i=0;i<=20;i++){float a=i*2*PI/20;p.push_back({std::cos(a)*.009f,y+.012f+std::sin(a)*.009f,z});}
        tube(b,p,std::vector<float>(p.size(),.0025f),dark,8);
    }
}
void trigger(MeshBuilder& b,float z,float y){
    tube(b,{{-.014f,y,z-.045f},{-.016f,y-.045f,z-.043f},{-.016f,y-.057f,z+.020f},{-.014f,y,z+.027f}}, {.004f,.004f,.004f,.004f},steel,12);
    capsule(b,{0,y-.005f,z-.012f},{0,y-.035f,z-.005f},.003f,.003f,steel,10);
}
void stock(MeshBuilder& b,float end,float front,bool rifle){
    if(!rifle){
        extrudeAxis(b,{}, {0,0,-1},{1,0,0},{0,1,0},{Sec(end,.038f,.088f,0,-.085f),Sec(.14f,.037f,.079f,0,-.085f),Sec(.29f,.028f,.053f,0,-.067f),Sec(.40f,.022f,.026f,0,-.042f),Sec(front,.027f,.023f,0,-.03f)},24,wood,.3f,true,true);
        box(b,{0,-.085f,-end},{.080f,.177f,.012f},dark,.005f);return;
    }
    extrudeAxis(b,{}, {0,0,-1},{1,0,0},{0,1,0}, {
        Sec(end,.037f,.086f,0,-.082f),Sec(end+.03f,.039f,.087f,0,-.083f),
        Sec(.31f,.028f,.056f,0,-.054f),Sec(.42f,.021f,.029f,0,-.060f),
        Sec(.53f,.034f,.035f,0,-.027f),Sec(front-.08f,.033f,.028f,0,-.018f),
        Sec(front,.022f,.021f,0,-.013f)},24,wood,.3f,true,true);
    box(b,{0,-.082f,-end},{.080f,.177f,.012f},dark,.005f);
    if(rifle)for(float z:{-.62f,-.94f})box(b,{0,-.009f,z},{.073f,.071f,.018f},steel);
}
}

void buildWorldWarWeapon(int w,MeshBuilder* b){
    auto& m=b[VMM_METAL];auto& timber=b[VMM_TAN];auto& blk=b[VMM_BLACK];
    if(w==W_GARAND||w==W_KAR98){
        const bool kar=w==W_KAR98;
        stock(timber,.12f,kar?1.07f:1.12f,true);
        barrel(m,-(kar?1.34f:1.29f),-.46f,.014f,steel);
        box(m,{0,.016f,-.53f},{.066f,.049f,.19f},steel,.008f);
        box(blk,{0,.044f,-.52f},{.040f,.006f,.085f},dark,.001f); // open receiver
        extrudeAxis(timber,{}, {0,0,-1},{1,0,0},{0,1,0},{Sec(.64f,.031f,.022f,0,.01f),Sec(.78f,.030f,.020f,0,.01f),Sec(1.02f,.022f,.017f,0,.01f)},24,wood,.3f,true,true);
        trigger(m,-.445f,-.065f);
        if(kar){sight(m,-.73f,.055f,true);sight(m,-1.28f,.055f,false);}
        else {
            sight(m,-.44f,.064f,true,true);sight(m,-1.23f,.064f,false);
            barrel(m,-1.25f,-.82f,.009f,dark,-.023f); // gas cylinder
            box(m,{.041f,-.008f,-.68f},{.014f,.018f,.25f},steel); // operating rod
            for(int side:{-1,1})cyl(m,basisZ({side*.039f,.055f,-.45f},{1,0,0},{0,1,0}),-.006f,.006f,.015f,steel,18,.002f,.3f);
        }
        for(float z:{-.20f,-.91f})tube(m,{{-.038f,-.058f,z},{-.054f,-.070f,z},{-.054f,-.090f,z},{-.038f,-.085f,z}}, {.003f,.003f,.003f,.003f},steel,8);
    } else if(w==W_THOMPSON){
        stock(timber,.08f,.48f,false);
        box(m,{0,.01f,-.57f},{.075f,.073f,.31f},steel,.007f);
        box(timber,{0,-.012f,-.86f},{.075f,.065f,.22f},wood,.012f);
        barrel(m,-1.13f,-.71f,.016f,steel);
        box(timber,{0,-.128f,-.49f},{.055f,.18f,.075f},wood,.015f);
        trigger(m,-.56f,-.050f);
        sight(m,-.43f,.066f,true,true);sight(m,-1.09f,.066f,false);
        box(m,{.046f,.01f,-.56f},{.022f,.019f,.045f},steel);
        box(m,{0,-.055f,-.67f},{.051f,.025f,.063f},dark);
    } else if(w==W_MP40){
        barrel(m,-.73f,-.31f,.033f,steel,.012f);barrel(m,-1.08f,-.72f,.014f,steel);
        box(blk,{0,-.044f,-.49f},{.073f,.083f,.32f},Vec3(.42f,.28f,.20f),.013f);
        box(blk,{0,-.13f,-.47f},{.054f,.17f,.075f},dark,.013f);
        box(m,{0,-.070f,-.70f},{.066f,.13f,.065f},steel);
        for(int side:{-1,1}){
            tube(m,{{side*.04f,-.045f,-.32f},{side*.055f,-.075f,-.12f},{side*.055f,-.095f,.09f}}, {.008f,.007f,.007f},steel,14);
            capsule(m,{side*.055f,-.095f,.09f},{side*.05f,-.205f,.085f},.007f,.007f,steel,14);
        }
        capsule(m,{-.05f,-.205f,.085f},{.05f,-.205f,.085f},.007f,.007f,steel,14);
        sight(m,-.38f,.066f,true);sight(m,-1.04f,.066f,false);
        trigger(m,-.53f,-.055f);
        // Barrel nut and under-barrel resting hook.
        barrel(m,-.79f,-.74f,.024f,dark);
        box(blk,{0,-.010f,-.93f},{.025f,.034f,.045f},dark);
    } else {
        const bool p38=w==W_P38;
        pillow(timber,T(0,-.095f,-.182f)*RX(-.34f),{.052f,.137f,.070f},p38?Vec3(.39f,.27f,.21f):wood,.012f,3.2f);
        box(m,{0,-.012f,-.255f},{.049f,.034f,.195f},steel,.005f);
        trigger(m,-.267f,-.026f);
        if(p38)barrel(m,-.53f,-.26f,.012f,steel,.032f);
        // Grip screws, safety and hammer are separate small metal details.
        for(int s:{-1,1})for(float y:{-.055f,-.13f})ellipsoid(m,T(s*.027f,y,-.180f),{.002f,.004f,.004f},steel,10,6);
        box(m,{-.030f,.009f,-.177f},{.010f,.007f,.026f},steel,.002f);
        box(m,{0,.025f,-.13f},{.018f,.034f,.018f},steel,.002f);
    }
}

void buildWorldWarMagazine(MeshBuilder& b,int w){
    if(w==W_GARAND||w==W_KAR98){
        const int n=w==W_GARAND?8:5;
        box(b,{0,0,0},{n*.009f,.012f,.042f},steel,.001f);
        for(int i=0;i<n;i++){
            float x=(i-(n-1)*.5f)*.009f;
            cyl(b,T(x,.008f,0),-.025f,.020f,.004f,Vec3(.85f,.61f,.24f),10,.001f,.2f);
        }
    } else {
        bool pistol=w==W_M1911||w==W_P38;
        float h=pistol?.13f:.23f,depth=pistol?.050f:.059f;
        box(b,{0,0,0},{pistol?.030f:.032f,h,depth},dark,.004f);
        box(b,{0,-h*.5f,0},{.041f,.009f,depth+.009f},steel,.002f);
        for(int side:{-1,1})for(int i=0;i<5;i++)box(b,{side*.0165f,.07f-i*.033f,0},{.001f,.009f,depth*.6f},steel*.7f,.0002f);
    }
}
void buildWorldWarAction(MeshBuilder& b,int w){
    if(w==W_M1911||w==W_P38){
        bool p38=w==W_P38;
        box(b,{0,.034f,p38?-.262f:-.302f},{.050f,.050f,p38?.235f:.315f},steel,.007f);
        if(!p38)barrel(b,-.466f,-.43f,.013f,dark,.031f);
        box(b,{0,.058f,-.171f},{.036f,.006f,.018f},dark,.001f);
        for(int side:{-1,1})box(b,{side*.013f,.064f,-.171f},{.010f,.015f,.018f},dark,.001f);
        box(b,{0,.063f,p38?-.364f:-.446f},{.006f,.015f,.016f},steel,.002f);
        for(int side:{-1,1})for(int i=0;i<7;i++)box(b,{side*.0255f,.034f,-.177f-i*.008f},{.001f,.036f,.002f},dark,.0003f);
    } else {
        box(b,{0,.038f,-.52f},{.039f,.022f,.081f},steel,.004f);
        bool kar=w==W_KAR98;
        tube(b,{{.015f,.030f,-.49f},{kar?.069f:-.057f,.030f,-.49f},{kar?.075f:-.060f,kar?-.016f:.030f,-.49f}}, {.005f,.005f,.006f},steel,12);
        if(kar)ellipsoid(b,T(.075f,-.016f,-.49f),{.012f,.012f,.012f},steel,14,10);
    }
}

void buildWorldWarHead(MeshBuilder* b,int team){
    // Real mapped anatomical head, no mask or modern headset.
    loadOperatorHead(b[SL_SKIN],2);
    auto& h=b[SL_HELM];const bool axis=team==1;
    extrudeAxis(h,{}, {0,1,0},{1,0,0},{0,0,1},{
        Sec(axis?.216f:.247f,.169f,axis?.195f:.179f,0,.017f),
        Sec(.279f,.173f,.191f,0,.011f),Sec(.335f,.163f,.181f,0,.007f),
        Sec(.401f,.135f,.150f,0,.009f),Sec(.442f,.086f,.102f,0,.009f),
        Sec(.461f,.018f,.024f,0,.009f)},40,white,.28f,true,true);
    // M1 brim vs the Stahlhelm's extended nape and flared sides.
    extrudeAxis(h,{}, {0,1,0},{1,0,0},{0,0,1},{Sec(.248f,.180f,axis?.211f:.195f,0,.014f),Sec(.260f,.179f,.196f,0,.010f)},40,white*.82f,.28f,true,true);
    for(auto& v:h.vertices) {
        // The front brim clears the eyes; the Axis nape retains its lower flare.
        float front=clampf((-v.pos.z-.015f)/.12f,0,1);
        v.pos.y+=front*std::max(0.f,.31f-v.pos.y)*.85f;
        v.pos.x*=.92f;v.pos.z*=.92f;
    }
    for(int s:{-1,1})tube(b[SL_GEAR],{{s*.151f,.265f,.016f},{s*.135f,.081f,-.008f},{s*.068f,.046f,-.111f}}, {.006f,.006f,.006f},white,12);
}
void buildWorldWarBody(MeshBuilder* b,int part){
    auto& c=b[part==0||part==4||part==5?SL_UNI2:SL_UNI];auto& web=b[SL_GEAR];
    if(part>=2&&part<=5){loadOperatorUniformLimb(c,part);return;}
    if(part==1){
        extrudeAxis(c,{}, {0,1,0},{1,0,0},{0,0,1},{Sec(-.03f,.167f,.108f),Sec(.05f,.174f,.118f),Sec(.20f,.195f,.12f),Sec(.34f,.244f,.119f),Sec(.40f,.250f,.113f),Sec(.425f,.225f,.099f),Sec(.45f,.125f,.076f),Sec(.47f,.071f,.060f)},32,white,.3f,true,true);
        capsule(b[SL_SKIN],{0,.435f,0},{0,.530f,-.006f},.052f,.048f,white,24);
        for(int s:{-1,1}){
            box(c,{s*.095f,.30f,-.122f},{.115f,.10f,.019f},white*.9f,.006f);
            box(c,{s*.095f,.352f,-.126f},{.112f,.025f,.021f},white*.75f,.003f);
            tube(web,{{s*.11f,.06f,-.145f},{s*.14f,.36f,-.134f},{s*.16f,.425f,0},{s*.07f,.12f,.139f}}, {.014f,.014f,.014f,.014f},white,12);
            for(int i=0;i<3;i++)box(web,{s*(.065f+i*.045f),.068f,-.146f},{.039f,.092f,.039f},white,.006f);
            box(c,{s*.08f,.435f,-.067f},{.083f,.042f,.015f},white*.78f,.004f);
        }
        for(int i=0;i<5;i++)ellipsoid(b[SL_METAL],T(0,.10f+i*.055f,-.125f),{.005f,.005f,.002f},white,10,6);
        box(web,{0,-.005f,0},{.354f,.043f,.246f},white,.006f);
        box(b[SL_METAL],{0,-.005f,-.129f},{.047f,.036f,.009f},white,.003f);
        box(web,{-.14f,.01f,.143f},{.16f,.15f,.065f},white,.016f); // canvas haversack
        ellipsoid(web,T(.13f,.035f,.144f),{.064f,.085f,.034f},white,20,14); // canteen
    }else if(part==0){
        extrudeAxis(c,{}, {0,1,0},{1,0,0},{0,0,1},{Sec(-.14f,.13f,.096f),Sec(-.06f,.169f,.109f),Sec(.04f,.171f,.110f)},28,white,.3f,true,true);
    }else if(part==6){
        pillow(b[SL_BOOT],T(0,.040f,-.054f),{.117f,.115f,.245f},white,.035f,3);
        box(b[SL_BOOT],{0,-.012f,-.054f},{.119f,.025f,.247f},white*.55f,.008f);
        for(int i=0;i<5;i++)capsule(web,{-.034f,.102f,-.10f+i*.014f},{.034f,.102f,-.10f+i*.014f},.002f,.002f,white*.5f,8);
    }
}
void worldWarLook(EnemyLook& l,int team){
    const bool axis=team==1;
    l.col[SL_SKIN]={.28f,.14f,.075f};
    l.col[SL_UNI]=axis?Vec3(.105f,.135f,.115f):Vec3(.20f,.18f,.095f);
    l.col[SL_UNI2]=axis?Vec3(.08f,.105f,.09f):Vec3(.11f,.135f,.065f);
    l.col[SL_HELM]=axis?Vec3(.05f,.065f,.055f):Vec3(.075f,.10f,.045f);
    l.col[SL_GEAR]=axis?Vec3(.085f,.05f,.028f):Vec3(.25f,.21f,.12f);
    l.col[SL_VEST]=l.col[SL_GEAR];l.col[SL_BOOT]={.11f,.075f,.045f};l.col[SL_GLOVE]={.17f,.12f,.08f};
    l.col[SL_METAL]={.27f,.27f,.24f};l.col[SL_GUN]=white;l.col[SL_ACCENT]=white;l.pack=0;
}
