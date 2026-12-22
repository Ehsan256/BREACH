#include "death_race_models.h"
#include <algorithm>
#include <cmath>

namespace {
void tube(MeshBuilder& b,Vec3 a,Vec3 end,float r,Vec3 color){b.addCapsule(a,end,r,10,color);}
}
RaceModel& deathRaceModel(int team){
    static RaceModel models[8];auto& m=models[team&7];if(m.ready)return m;
    MeshBuilder paint,roof,headrest,steel,dark,light,tail,wheel,rim,seat,panels[4],scars[4];
    const bool blue=(team&1)==0;
    static const Vec3 palette[8]={{.065f,.19f,.34f},{.40f,.045f,.025f},{.05f,.30f,.12f},{.38f,.26f,.03f},
                                  {.24f,.06f,.34f},{.03f,.30f,.32f},{.36f,.10f,.22f},{.16f,.16f,.18f}};
    const Vec3 color=palette[team&7];
    const Vec3 metal(.25f,.28f,.30f),black(.055f,.065f,.07f),silver(.57f,.61f,.63f),cloth(.23f,.25f,.26f);
    const Vec3 accent=blue?Vec3(.72f,.80f,.86f):Vec3(.88f,.72f,.28f);
    // Both models are authored from their separate Ravager/Warden concepts.
    // Shared physics dimensions keep handling fair; the panels, cabin, nose,
    // lights, roll structure and rear deck are different actual geometry.
    steel.addRoundedBox({0,.52f,0},{2.10f,.30f,4.8f},.08f,metal);
    for(int side:{-1,1}){
        tube(steel,{side*.78f,.55f,-2.2f},{side*.78f,.55f,2.2f},.10f,metal);
        for(float z:{-1.65f,1.65f}){
            tube(steel,{side*.67f,.64f,z},{side*1.15f,.62f,z},.09f,silver);
            tube(steel,{side*.72f,1.04f,z+.25f},{side*1.10f,.57f,z-.15f},.055f,silver);
            for(int ring=0;ring<7;ring++)steel.addCylinder({side*.85f,.62f+ring*.055f,z+.1f},.09f,.022f,12,color);
        }
        panels[side<0?DR_LEFT:DR_RIGHT].addRoundedBox({side*1.0f,1.01f,.1f},{.20f,.60f,1.8f},.06f,color);
        panels[side<0?DR_LEFT:DR_RIGHT].addBox({side*1.105f,1.18f,.1f},{.02f,.07f,1.7f},accent);
        steel.addRoundedBox({side*1.08f,.52f,.10f},{.34f,.13f,1.45f},.035f,metal);
        for(int i=0;i<9;i++)dark.addBox({side*1.09f,.60f,-.52f+i*.15f},{.32f,.02f,.045f},black);
        for(int i=0;i<7;i++)steel.addSphere({side*1.12f,1.21f,-.6f+i*.22f},{.025f,.025f,.025f},silver,8,4);
        // Mirrors and fully open side windows keep the driver readable.
        tube(steel,{side*.92f,1.73f,-.67f},{side*1.28f,1.68f,-.83f},.035f,metal);
        dark.addRoundedBox({side*1.28f,1.70f,-.83f},{.15f,.27f,.22f},.04f,black);
        steel.addBox({side*1.29f,1.70f,-.70f},{.12f,.20f,.025f},silver);
    }
    if(blue){
        panels[DR_FRONT].addRoundedBox({0,1.15f,-1.64f},{1.94f,.47f,1.37f},.09f,color);
        panels[DR_FRONT].addBox({0,1.39f,-1.64f},{.34f,.02f,1.30f},accent);
        panels[DR_FRONT].addBox({0,.98f,-2.36f},{1.96f,.70f,.14f},color*.85f);
        for(int n=0;n<9;n++)dark.addRoundedBox({-.54f+n*.135f,1.02f,-2.45f},{.065f,.40f,.055f},.02f,black);
        for(int side:{-1,1}){
            light.addCylinderMat(Mat4::translation({side*.76f,1.12f,-2.48f})*Mat4::rotationX(PI*.5f),.16f,.05f,24,{1,.88f,.62f});
            for(int n=-1;n<2;n++)tube(steel,{side*.76f-.16f,1.12f+n*.08f,-2.54f},{side*.76f+.16f,1.12f+n*.08f,-2.54f},.013f,black);
            tube(steel,{side*.93f,1.35f,-.96f},{side*.93f,2.27f,-.81f},.065f,metal);
            tube(steel,{side*.93f,1.28f,.75f},{side*.93f,2.27f,.72f},.07f,metal);
            panels[DR_REAR].addRoundedBox({side*.99f,1.1f,1.53f},{.12f,.44f,1.35f},.04f,color);
            for(float z:{-1.65f,1.65f})paint.addRoundedBox({side*1.04f,1.20f,z},{.45f,.14f,1.35f},.06f,color);
        }
        roof.addRoundedBox({0,2.29f,-.02f},{2.05f,.13f,1.7f},.05f,color);
        roof.addBox({0,2.36f,-.02f},{.34f,.02f,1.66f},accent);
        tube(steel,{0,1.45f,-.97f},{0,2.24f,-.83f},.034f,metal); // split windshield rail, no opaque glass
        steel.addRoundedBox({0,.65f,-2.62f},{2.35f,.25f,.30f},.055f,metal);
        tube(steel,{-.95f,.7f,-2.73f},{-.95f,1.48f,-2.73f},.065f,black);
        tube(steel,{.95f,.7f,-2.73f},{.95f,1.48f,-2.73f},.065f,black);
        tube(steel,{-.95f,1.48f,-2.73f},{.95f,1.48f,-2.73f},.065f,black);
    }else{
        // Low wedge nose, sloping exoskeleton and separate angular mudguards.
        panels[DR_FRONT].addBoxMat(Mat4::translation({0,1.09f,-1.70f})*Mat4::rotationX(-.16f),{1.78f,.27f,1.45f},color);
        panels[DR_FRONT].addBoxMat(Mat4::translation({0,1.245f,-1.70f})*Mat4::rotationX(-.16f),{.30f,.02f,1.40f},accent);
        steel.addBoxMat(Mat4::translation({0,.67f,-2.55f})*Mat4::rotationX(-.28f),{2.22f,.36f,.20f},metal);
        for(int side:{-1,1}){
            panels[DR_FRONT].addBoxMat(Mat4::translation({side*.79f,1.05f,-2.22f})*Mat4::rotationZ(side*.16f),{.43f,.22f,.18f},color*.7f);
            light.addBoxMat(Mat4::translation({side*.79f,1.07f,-2.33f})*Mat4::rotationZ(side*.16f),{.32f,.085f,.025f},{.72f,.9f,1});
            tube(steel,{side*.90f,1.20f,-1.07f},{side*.89f,2.23f,-.33f},.065f,black);
            tube(steel,{side*.89f,2.23f,-.33f},{side*.91f,2.23f,.61f},.065f,black);
            tube(steel,{side*.91f,2.23f,.61f},{side*.91f,.89f,1.80f},.065f,black);
            tube(steel,{side*.91f,1.36f,.64f},{side*.91f,2.23f,.61f},.038f,metal);
            for(float z:{-1.65f,1.65f})paint.addBoxMat(Mat4::translation({side*1.06f,1.19f,z})*Mat4::rotationZ(side*.10f),{.48f,.12f,1.30f},color);
        }
        tube(steel,{-.89f,2.23f,-.33f},{.89f,2.23f,-.33f},.065f,black);
        roof.addBox({0,2.27f,.22f},{1.65f,.06f,1.04f},color);
        roof.addBox({0,2.305f,.22f},{.30f,.02f,1.0f},accent);
        for(int n=0;n<6;n++)dark.addBox({-.48f+n*.19f,1.29f,-1.46f},{.07f,.025f,.48f},black);
        for(int side:{-1,1})tube(steel,{side*.45f,.64f,1.1f},{side*.70f,.70f,2.55f},.11f,metal);
    }
    // Cabin, pedals, instrument cluster and a proper steering wheel.
    dark.addRoundedBox({-.45f,1.07f,-.35f},{.57f,.17f,.57f},.07f,cloth);
    headrest.addRoundedBox({-.45f,1.36f,-.02f},{.56f,.56f,.15f},.07f,cloth);
    headrest.addRoundedBox({-.45f,1.64f,-.01f},{.36f,.18f,.15f},.06f,cloth);
    // A clear rear pane above a low headrest. The exposed rear swivel seat
    // remains beyond the glass; neither trim nor bracing crosses the aperture.
    for(int side:{-1,1})tube(steel,{side*.88f,1.40f,.75f},{side*.88f,2.22f,.75f},.04f,metal);
    for(float y:{1.40f,2.22f})tube(steel,{-.88f,y,.75f},{.88f,y,.75f},.04f,metal);
    // Open rear pedestal. The whole chair rotates with the gunner's aim.
    panels[DR_REAR].addRoundedBox({0,.96f,1.43f},{1.87f,.17f,1.88f},.06f,color*.8f);
    steel.addCylinder({0,1.02f,1.45f},.16f,.73f,20,metal);
    steel.addCylinder({0,1.68f,1.45f},.40f,.12f,24,metal);
    seat.addRoundedBox({0,-.03f,0},{.60f,.18f,.60f},.075f,cloth);
    seat.addRoundedBox({0,.35f,.34f},{.60f,.70f,.14f},.065f,cloth);
    for(int side:{-1,1}){
        tube(seat,{side*.3f,-.04f,0},{side*.3f,-.55f,-.40f},.04f,metal);
        seat.addRoundedBox({side*.22f,-.55f,-.48f},{.22f,.07f,.30f},.025f,black);
        tube(steel,{side*.97f,.99f,.90f},{side*.97f,1.48f,.90f},.035f,metal);
        tube(steel,{side*.97f,1.48f,.90f},{side*.97f,1.48f,2.22f},.035f,metal);
        tail.addBox({side*.75f,.89f,2.47f},{.27f,.12f,.04f},{.85f,.025f,.015f});
        light.addBox({side*.45f,.89f,2.475f},{.16f,.05f,.02f},{.9f,.95f,1});
    }
    dark.addBox({0,.89f,2.44f},{1.80f,.16f,.05f},black);
    tail.addBox({0,.89f,2.47f},{1.23f,.07f,.04f},{.85f,.025f,.015f});
    // Tire lathe has a crowned contact patch and individual staggered lugs.
    wheel.addLathe({{.28f,-.24f},{.51f,-.25f},{.62f,-.15f},{.64f,0},{.62f,.15f},{.51f,.25f},{.28f,.24f}},36,black);
    for(int n=0;n<32;n++)for(int side:{-1,1}){
        float a=n*2*PI/32+side*.025f;wheel.addBoxMat(Mat4::rotationY(a)*Mat4::translation({.635f,side*.12f,0})*Mat4::rotationX(side*.30f),{.055f,.19f,.105f},{.08f,.09f,.10f});
    }
    rim.addCylinder({0,-.255f,0},.29f,.51f,24,metal);
    for(int side:{-1,1})for(int n=0;n<6;n++){float a=n*PI/3;rim.addSphere({.19f*std::cos(a),side*.27f,.19f*std::sin(a)},{.025f,.018f,.025f},silver,8,4);}
    for(int part=0;part<4;++part){for(int i=0;i<8;++i){const float u=(i-3.5f)*.17f;
        const Vec3 at=part==DR_FRONT?Vec3(u,1.22f,-2.37f):part==DR_REAR?Vec3(u,1.055f,1.8f):Vec3(part==DR_LEFT?-1.106f:1.106f,1.08f,u+.1f);
        const Vec3 size=part<2?Vec3(.12f,.013f,.018f):Vec3(.012f,.025f,.17f);
        scars[part].addBoxMat(Mat4::translation(at)*Mat4::rotationZ(.2f+i*.11f),size,{.47f,.43f,.37f});}
        m.panels[part]=panels[part].build();m.scars[part]=scars[part].build();}
    m.body=paint.build();m.roof=roof.build();m.headrest=headrest.build();m.trim=steel.build();m.rubber=dark.build();m.lights=light.build();m.tail=tail.build();m.wheel=wheel.build();m.rim=rim.build();m.seat=seat.build();m.ready=true;return m;
}

// Shared with CONVOY AMBUSH escort cars: the identical Ravager/Warden
// meshes, palette and material settings as deathRaceDraw, posed and
// scaled. No seat/cockpit (nobody rides the escort cars).
void drawDeathRaceCarModel(Shader& shader, const Vec3& pos, float yaw, int team,
                           float scale, float wheelSpin, float damage) {
    auto& mesh = deathRaceModel(team);
    const Mat4 root = Mat4::translation(pos) * Mat4::rotationY(yaw) *
                      Mat4::scaling(Vec3(scale, scale, scale));
    shader.setMat4("uModel", root);
    shader.set1f("uRoughness", .56f); shader.set1f("uSpecular", .10f);
    mesh.body.draw(); mesh.roof.draw();
    for (int part = 0; part < 4; ++part) {
        shader.set3f("uBaseColor", Vec3(1 - damage * .32f));
        mesh.panels[part].draw();
        if (damage > .08f) { shader.set3f("uBaseColor", Vec3(.5f + damage * .5f)); mesh.scars[part].draw(); }
    }
    shader.set3f("uBaseColor", 1, 1, 1);
    shader.set1f("uRoughness", .43f); shader.set1f("uSpecular", .20f); mesh.trim.draw();
    shader.set1f("uRoughness", .96f); shader.set1f("uSpecular", 0); mesh.rubber.draw();
    mesh.headrest.draw();
    shader.set1f("uEmissive", 1.1f); mesh.lights.draw();
    shader.set1f("uEmissive", .25f); shader.set3f("uBaseColor", Vec3(.55f)); mesh.tail.draw();
    shader.set3f("uBaseColor", 1, 1, 1); shader.set1f("uEmissive", 0);
    for (int i = 0; i < 4; ++i) {
        const Vec3 wheel = deathRaceWheel(i);
        const Mat4 at = root * Mat4::translation(wheel) * Mat4::rotationZ(PI * .5f) *
                        Mat4::rotationY(wheelSpin);
        shader.setMat4("uModel", at);
        shader.set1f("uRoughness", .98f); shader.set1f("uSpecular", 0); mesh.wheel.draw();
        shader.set1f("uRoughness", .48f); shader.set1f("uSpecular", .16f); mesh.rim.draw();
    }
    shader.setMat4("uModel", root);
}
