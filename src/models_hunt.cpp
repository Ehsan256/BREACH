#include "models_hunt.h"
#include "models_prims.h"
using namespace mp;

void buildHuntHelmet(MeshBuilder* b){
    const Vec3 W(1,1,1),X(1,0,0),Y(0,1,0),Z(0,0,1);
    // Fitted ballistic shell, cheek protection and a continuous brow over the
    // imported operator head. The optics are real tubes attached to the helmet.
    ellipsoid(b[SL_HELM],T(0,.355f,.025f),{.225f,.165f,.225f},W,24,14);
    extrudeAxis(b[SL_HELM],{},Y,X,Z,{Sec(.17f,.205f,.19f,0,.02f,3.2f),Sec(.28f,.224f,.217f,0,.005f,3.0f),Sec(.34f,.22f,.22f,0,0,2.6f)},24,W,.2f,false,false);
    pillow(b[SL_METAL],T(0,.30f,-.218f),{.35f,.055f,.055f},W,.015f,3.5f);
    pillow(b[SL_GEAR],T(0,.15f,-.198f),{.24f,.19f,.065f},W,.025f,3.0f);
    for(int s:{-1,1}){
        pillow(b[SL_HELM],T(s*.202f,.14f,.01f),{.055f,.19f,.19f},W,.017f,3.8f);
        pillow(b[SL_GEAR],T(s*.228f,.22f,.04f),{.032f,.105f,.12f},W,.007f,4);
        cyl(b[SL_METAL],T(s*.071f,.255f,-.245f)*RX(PI*.5f),-.038f,.038f,.042f,W,16,.007f);
        cyl(b[SL_ACCENT],T(s*.071f,.255f,-.29f)*RX(PI*.5f),-.003f,.003f,.029f,{.78f,.13f,.045f},16,.004f);
        tube(b[SL_GEAR],{{s*.21f,.19f,.06f},{s*.16f,.075f,-.02f},{s*.075f,.055f,-.13f}},{.014f,.014f,.014f},W,8);
    }
    pillow(b[SL_HELM],T(0,.24f,.244f),{.21f,.13f,.045f},W,.01f,4);
    for(int i=-2;i<=2;i++)pillow(b[SL_METAL],T(i*.032f,.14f,-.238f),{.008f,.075f,.007f},W,.002f,4);
}
void buildHuntHarness(MeshBuilder* b){
    const Vec3 W(1,1,1);
    for(int s:{-1,1}){
        pillow(b[SL_VEST],T(s*.278f,.405f,0),{.115f,.12f,.23f},W,.025f,3.0f);
        tube(b[SL_GEAR],{{s*.18f,.09f,-.18f},{s*.20f,.25f,-.18f},{s*.17f,.41f,-.12f},{s*.15f,.44f,.14f}}, {.023f,.023f,.023f,.023f},W,10);
        for(int j=0;j<3;j++)pillow(b[SL_GEAR],T(s*.13f,.09f+j*.075f,-.25f),{.09f,.055f,.04f},W,.009f,4);
    }
    pillow(b[SL_VEST],T(0,.07f,.23f),{.26f,.21f,.10f},W,.017f,4);
    pillow(b[SL_METAL],T(.145f,.34f,-.23f),{.06f,.1f,.045f},W,.006f,4);
    cyl(b[SL_METAL],T(.145f,.435f,-.23f),-.045f,.045f,.009f,W,10);
    for(int i=-1;i<=1;i++)pillow(b[SL_ACCENT],T(i*.045f,.26f,-.248f),{.02f,.006f,.009f},{.55f,.08f,.025f},.002f,4);
}
