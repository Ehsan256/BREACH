#include "models_juggernaut.h"
#include "models_prims.h"
using namespace mp;

void buildJuggernautHelmet(MeshBuilder* b) {
    const Vec3 W(1,1,1),X(1,0,0),Y(0,1,0),Z(0,0,1);
    // Continuous ballistic shell around the existing anatomical head, with a
    // recessed amber visor and overlapping cheek and respirator protection.
    extrudeAxis(b[SL_HELM],{},Y,X,Z,{
        Sec(.075f,.185f,.19f,0,.025f,3.5f),Sec(.18f,.229f,.232f,0,.008f,3.2f),
        Sec(.32f,.238f,.236f,0,.01f,3.0f),Sec(.42f,.19f,.20f,0,.025f,2.7f),
        Sec(.475f,.09f,.115f,0,.032f,2.3f)},20,W,.22f,true,true);
    pillow(b[SL_METAL],T(0,.294f,-.235f),{.386f,.132f,.042f},W,.020f,3.8f);
    pillow(b[SL_ACCENT],T(0,.298f,-.260f),{.318f,.073f,.018f},{.33f,.15f,.035f},.014f,3.5f);
    pillow(b[SL_ACCENT],T(0,.315f,-.271f),{.27f,.008f,.006f},{.9f,.50f,.10f},.003f,4);
    pillow(b[SL_GEAR],T(0,.137f,-.239f),{.215f,.125f,.074f},W,.018f,3.7f);
    for(int i=-2;i<=2;i++)pillow(b[SL_METAL],T(i*.032f,.14f,-.281f),{.012f,.066f,.009f},W,.003f,4);
    for(int s:{-1,1}) {
        pillow(b[SL_HELM],T(s*.216f,.145f,-.055f)*RZ(s*.13f),{.063f,.19f,.205f},W,.018f,3.7f);
        pillow(b[SL_GEAR],T(s*.247f,.255f,.035f),{.028f,.095f,.135f},W,.008f,4);
        for(float z:{-.02f,.085f})cyl(b[SL_METAL],T(s*.266f,.255f,z)*RZ(PI*.5f),-.003f,.003f,.012f,W,8,.001f);
        pillow(b[SL_ACCENT],T(s*.17f,.405f,-.09f)*RZ(-s*.23f),{.023f,.012f,.115f},{.9f,.45f,.07f},.003f,4);
    }
}

void buildJuggernautHarness(MeshBuilder* b) {
    const Vec3 W(1,1,1);
    // Several fitted ceramic plates articulate with the existing torso bone.
    // Deliberately no enlarged body/collision scale or separate rigid limbs.
    pillow(b[SL_VEST],T(0,.275f,-.182f),{.43f,.33f,.115f},W,.035f,3.5f);
    for(int i=0;i<3;i++) {
        const float y=.12f+i*.105f;
        pillow(b[SL_HELM],T(0,y,-.257f)*RX(-.05f),{.38f-i*.018f,.087f,.045f},W,.012f,3.9f);
        for(int s:{-1,1})pillow(b[SL_METAL],T(s*(.16f-i*.009f),y,-.285f),{.014f,.017f,.009f},W,.003f,4);
    }
    pillow(b[SL_VEST],T(0,.025f,-.183f)*RX(.12f),{.28f,.14f,.095f},W,.019f,3.5f);
    // Raised collar protects the neck while leaving the animated arms clear.
    for(int s:{-1,1}) {
        pillow(b[SL_VEST],T(s*.267f,.404f,.002f)*RZ(-s*.18f),{.14f,.12f,.25f},W,.025f,3.4f);
        pillow(b[SL_HELM],T(s*.121f,.448f,.028f)*RZ(-s*.14f),{.055f,.11f,.21f},W,.014f,3.4f);
        pillow(b[SL_GEAR],T(s*.253f,.16f,.06f),{.095f,.21f,.16f},W,.018f,3.7f);
        tube(b[SL_GEAR],{{s*.21f,.055f,-.17f},{s*.22f,.27f,-.14f},{s*.18f,.42f,-.075f},{s*.17f,.42f,.16f}}, {.016f,.016f,.016f,.016f},W,8);
        pillow(b[SL_ACCENT],T(s*.277f,.472f,-.04f)*RZ(-s*.18f),{.08f,.010f,.035f},{.95f,.48f,.075f},.003f,4);
    }
    // Rear power housing gives the target an unmistakable silhouette from
    // behind. The lit vent is geometry, not a billboard or a face texture.
    pillow(b[SL_VEST],T(0,.24f,.235f),{.325f,.34f,.13f},W,.022f,3.8f);
    pillow(b[SL_METAL],T(0,.25f,.312f),{.21f,.215f,.035f},W,.010f,4);
    for(int i=0;i<5;i++)pillow(b[SL_ACCENT],T(0,.17f+i*.036f,.335f),{.13f,.014f,.014f},{1.05f,.16f,.025f},.004f,4);
    for(int s:{-1,1})tube(b[SL_GEAR],{{s*.085f,.11f,.27f},{s*.20f,.04f,.24f},{s*.24f,.065f,.10f}}, {.021f,.021f,.021f},W,8);
    pillow(b[SL_ACCENT],T(0,.355f,-.289f),{.086f,.027f,.011f},{.95f,.5f,.08f},.005f,4);
}

void buildJuggernautDamage(MeshBuilder* b) {
    // Stable, prebuilt gouges appear only once armor is badly damaged.
    // The mesh rides the same torso transform, avoiding per-frame mesh work.
    for(int i=0;i<6;i++) {
        const float x=-.125f+(i%3)*.105f,y=.11f+(i/3)*.14f;
        pillow(b[SL_GEAR],T(x,y,-.290f)*RZ(.35f+i*.11f),{.012f,.055f,.007f},{.20f,.18f,.15f},.002f,4);
        pillow(b[SL_METAL],T(x+.006f,y,-.294f)*RZ(.35f+i*.11f),{.004f,.041f,.003f},{.75f,.70f,.62f},.001f,4);
    }
}
