// Original period uniform meshes, using the shared articulated rig.
#include "game.h"
#include "models.h"
#include "models_prims.h"
#include "world_war.h"
#include <cmath>
using namespace mp;
namespace {
const Vec3 white(1,1,1);
void box(MeshBuilder& b,Vec3 p,Vec3 s,Vec3 c,float bevel=.004f){pillow(b,T(p),s,c,bevel,3.7f);}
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
