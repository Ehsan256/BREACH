#include "weapon_handling.h"
#include "models.h"
#include "game.h"
#include "arsenal_model.h"
#include "models_arsenal.h"
#include "classic_ak.h"
#include <array>
#include <cmath>

// Shared exact spring response for the eye, landing and connected gun/hand root.
// Presentation consumes the same elapsed time as gameplay, including slow frames.
void stepHandlingSpring(float& value,float& velocity,float target,float omega,float dt,float damping) {
    const float h=clampf(dt,0.f,.1f);if(h<=0||omega<=0)return;
    const float offset=value-target;
    if(damping>=.9999f) {
        const float decay=std::exp(-omega*h),b=velocity+omega*offset;
        value=target+(offset+b*h)*decay;velocity=(velocity-omega*b*h)*decay;
    } else {
        const float z=clampf(damping,.01f,.999f),frequency=omega*std::sqrt(1-z*z);
        const float b=(velocity+z*omega*offset)/frequency;
        const float decay=std::exp(-z*omega*h),c=std::cos(frequency*h),s=std::sin(frequency*h);
        value=target+decay*(offset*c+b*s);
        velocity=decay*((b*frequency-z*omega*offset)*c-(offset*frequency+z*omega*b)*s);
    }
}

namespace {
using HandSock=HandlingSocket;
using RightSock=HandlingPrimary;
using Tune=HandlingTune;
using Geo=HandlingGeometry;
const float KATANA_LEFT_Z=.062f, KATANA_RIGHT_Z=-.112f;
float lmgMagazineContactX(int w) {
    if(isExpansionWeapon(w))return w==W_EXP_LONGHORN?-.027f:w==W_EXP_CITADEL?-.067f:-.075f;
    // Outer rib/hub faces at the grasp height, including the future sixth box.
    const float contact[]={-.072f,-.063f,-.069f,-.072f,-.051f,-.094f};
    return contact[clampInt(w-W_ARSENAL_LMG_01,0,5)];
}
const RightSock& rightSock(int w) {
    if (w == W_RPG) w = 6;   // RPG-7 shares the M320 launcher handling
    static RightSock t[WEAPON_COUNT];
    static bool init = false;
    if (!init) {
        init = true;
        const Vec3 n0(-1, 0, 0);
        for (int i = 0; i < WEAPON_COUNT; i++) t[i] = {Vec3(0.002f, -0.115f, -0.505f), {normalize(Vec3(0, 0.96f, -0.28f)), n0, 0.0f, 0.0f, 1.1f, HP_PISTOL}};
        t[0].H = Vec3(0.002f, -0.115f, -0.505f);
        t[1].H = Vec3(0.002f, -0.092f, -0.182f); t[1].s.a = normalize(Vec3(0, 0.95f, -0.34f)); t[1].s.scale = 1.0f;
        t[2].H = Vec3(0.014f, -0.178f, -0.495f); t[2].s.a = normalize(Vec3(0, 0.97f, -0.25f)); t[2].s.scale = 1.25f;
        t[3].H = Vec3(0.002f, -0.098f, -0.438f); t[3].s.a = normalize(Vec3(0, 0.975f, -0.22f));
        t[4].H = Vec3(0.0f, 0.0f, KATANA_RIGHT_Z); t[4].s = {Vec3(0, 0, -1), normalize(Vec3(0.78f, 0.55f, 0.0f)), 0.0f, 0.0f, 1.1f, HP_KATANA};
        t[5].H = Vec3(0.002f, -0.110f, -0.395f);
        t[6].H = Vec3(0.002f, -0.112f, -0.380f);
        t[7].H = Vec3(0.002f, -0.082f, -0.282f); t[7].s.a = normalize(Vec3(0, 0.96f, -0.20f)); t[7].s.scale = 1.0f;
        t[8].H = Vec3(0.002f, -0.125f, -0.452f);
        t[9].H = Vec3(0.002f, -0.092f, -0.182f); t[9].s.a = normalize(Vec3(0, 0.95f, -0.34f)); t[9].s.scale = 1.1f;
        t[W_M1911]=t[W_P38]=t[1];
        t[W_GARAND]=t[W_KAR98]=t[3];
        t[W_GARAND].H=t[W_KAR98].H={.002f,-.062f,-.425f};
        t[W_THOMPSON].H={.002f,-.118f,-.49f};t[W_MP40].H={.002f,-.12f,-.47f};
        t[W_KESTREL].H={0,-.10f,-.40f};
        t[W_TRIDENT].H={0,-.105f,-.53f};
        t[W_ATLAS].H={0,-.115f,-.43f};
        t[W_FRONTIER].H={0,-.075f,-.36f};
        t[W_COACH].H={0,-.080f,-.34f};
        t[W_MARSHAL]=t[1];t[W_MARSHAL].H={0,-.105f,-.19f};
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++){t[w]=t[0];t[w].H=arsenalGeometry(arsenalWeaponSpec(w)).primaryGrip;}
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)if(isArsenalPistol(w)) {
            const int i=arsenalWeaponSpec(w)-37;const float angle[]={-.22f,-.16f,-.28f,-.22f,-.28f,-.22f},radius[]={.024f,.021f,.030f,.025f,.025f,.028f};
            t[w]=t[1];t[w].H=arsenalGeometry(arsenalWeaponSpec(w)).primaryGrip;t[w].s.a={0,std::cos(angle[i]),std::sin(angle[i])};t[w].s.radius=radius[i];
        }
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)if(isArsenalRevolver(w)) {
            t[w]=t[1];t[w].H=arsenalGeometry(arsenalWeaponSpec(w)).primaryGrip;t[w].s.a={0,1,0};t[w].s.radius=w==W_ARSENAL_RV_03?.035f:w==W_ARSENAL_RV_04?.024f:.027f;
        }
        for(int w=W_ARSENAL_SP_01;w<=W_ARSENAL_SP_04;w++){t[w].s.a={0,std::cos(-.18f),std::sin(-.18f)};t[w].s.radius=w==W_ARSENAL_SP_02?.041f:.037f;}
        t[W_ARSENAL_SR_01].s.a=normalize(Vec3(0,.887f,-.462f));
        t[W_ARSENAL_SG_05].s.a=normalize(Vec3(0,.887f,-.462f));
    }
    return t[clampInt(w, 0, WEAPON_COUNT - 1)];
}

const HandSock& leftSock(int w) {
    static HandSock t[WEAPON_COUNT];
    static bool init = false;
    if (!init) {
        init = true;
        for (int i = 0; i < WEAPON_COUNT; i++) t[i] = {Vec3(0, 0, -1), normalize(Vec3(-0.6f, 0.8f, 0.0f)), 0.0f, 0.0f, 1.1f, HP_WRAP};
        t[1] = {normalize(Vec3(0, 0.95f, -0.34f)), Vec3(1, 0, 0), 0.0f, 0.0f, 1.0f, HP_CUP};
        t[9] = t[1]; t[9].scale = 1.1f;
        t[W_M1911]=t[W_P38]=t[1];
        t[W_MARSHAL]=t[1];
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)if(isArsenalHandgun(w)){t[w]=t[1];t[w].a=rightSock(w).s.a;}
        for(int w=W_ARSENAL_SP_01;w<=W_ARSENAL_SP_03;w++){t[w]={{0,std::cos(-.10f),std::sin(-.10f)},{1,0,0},0,0,1,HP_VGRIP};t[w].radius=.033f;}
        for(int w:{W_EXP_CHAINSAW,W_EXP_MANTICORE,W_EXP_FUSEBOX}){t[w]={{0,1,0},{1,0,0},0,0,1,HP_VGRIP};t[w].radius=.026f;}
        t[W_EXP_DOORBREAKER].preset=t[W_EXP_SAWBUCK].preset=HP_PUMP;
        t[W_ARSENAL_SP_04]={{0,0,-1},{0,1,0},0,0,1,HP_WRAP};t[W_ARSENAL_SP_04].radius=.045f;
        t[5].preset = HP_PUMP;
        t[W_ARSENAL_SG_01].preset=t[W_ARSENAL_SG_02].preset=HP_PUMP;
        t[W_ARSENAL_SG_05].preset=t[W_ARSENAL_SG_06].preset=HP_PUMP;
        t[W_ARSENAL_SG_03]={Vec3(0,1,0),Vec3(1,0,0),-.18f,0,1.1f,HP_VGRIP};
        t[6] = {Vec3(0, 1, 0), Vec3(1, 0, 0), -0.35f, 0.0f, 1.1f, HP_VGRIP};
        t[7] = t[6]; t[7].scale = 1.0f;
        t[4] = {Vec3(0, 0, -1), normalize(Vec3(-0.6f, 0.8f, 0.0f)), 0.0f, 0.0f, 1.1f, HP_KATANA};
    }
    return t[clampInt(w, 0, WEAPON_COUNT - 1)];
}

Tune tuneFor(int w) {
    if (w == W_RPG) w = 6;   // RPG-7 shares the M320 launcher handling
    // ADS positions put the sight line on the view axis: x = 0, y = -(sight height * scale), z = eye relief - sight z * scale
    //   M4  3x ocular centre y 0.150, rear lens z -0.362        G22 top of front/rear sight y 0.0715, rear sight z -0.150
    //   M134 reflex axis y 0.225, rear window z -0.330              M24 scope axis y 0.125, ocular z -0.325
    Tune t{Vec3(0.345f, -0.33f, -0.63f), Vec3(0.0f, -0.1320f, 0.105f), 0.88f, 0.30f, -0.045f, 0.0f};
    if (w == 1) t = {Vec3(0.27f, -0.285f, -0.47f), Vec3(0.0f, -0.0715f, -0.150f), 1.0f, 0.20f, -0.02f, 0.0f};
    else if (w == 2) t = {Vec3(0.40f, -0.39f, -0.74f), Vec3(0.0f, -.225f*.99f, -.30f+.330f*.99f), .99f, 0.26f, -0.03f, 0.0f};
    else if (w == 3) t = {Vec3(0.35f, -0.33f, -0.66f), Vec3(0.0f, -0.1150f, 0.139f), 0.92f, 0.30f, -0.04f, 0.0f};
    // katana: two-handed ready stance, blade angled up and forward (about 40 deg up, tip slightly left of centre), edge down.
    // The model origin sits between the hands; pos is chosen so the pommel hand is low right and the tip clears the crosshair.
    else if (w == 4) t = {Vec3(0.25f, -0.36f, -0.46f), Vec3(0.25f, -0.36f, -0.46f), 1.0f, 0.20f, 0.12f, 0.70f};   // (Tune order: scale, rotY, rotZ, rotX)
    else if (w == 5) t = {Vec3(0.35f, -0.33f, -0.62f), Vec3(0.0f, -0.0730f, -0.054f), 0.88f, 0.30f, -0.04f, 0.0f};     // SPAS-12: post top y 0.082
    else if (w == 6) t = {Vec3(0.35f, -0.33f, -0.64f), Vec3(0.0f, -0.0790f, 0.024f), 0.90f, 0.30f, -0.04f, 0.0f};      // M320: leaf sight top y 0.088
    else if (w == 7) t = {Vec3(0.30f, -0.295f, -0.50f), Vec3(0.0f, -0.0870f, -0.070f), 1.0f, 0.24f, -0.03f, 0.0f};      // MP7: enlarged red dot axis y 0.087
    else if (w == 8) t = {Vec3(0.345f, -0.33f, -0.63f), Vec3(0.0f, -0.0810f, 0.263f), 0.88f, 0.30f, -0.045f, 0.0f};    // AK-47: post top y 0.092
    else if (w == 9) t = {Vec3(.255f, -.278f, -.50f), Vec3(0, -.0935f, -.135f), 1.0f, .16f, -.045f, .015f}; // steel hand cannon; sight axis unchanged
    else if (w == W_SPECTRE) t = {Vec3(.34f,-.33f,-.66f),Vec3(0,-.1305f,.110f),.90f,.30f,-.04f,0};
    else if (w == W_BASTION) t = {Vec3(.39f,-.36f,-.73f),Vec3(0,-.1305f,.110f),.90f,.28f,-.045f,0};
    else if (w == W_THUNDER) t = {Vec3(.36f,-.34f,-.65f),Vec3(0,-.1305f,.110f),.90f,.30f,-.04f,0};
    else if (w == W_SANDSTORM) t = {Vec3(.38f,-.35f,-.74f),Vec3(0,-.1326f,.110f),.78f,.27f,-.04f,0};
    if(isWorldWarWeapon(w)) {
        bool pistol=w==W_M1911||w==W_P38;
        const auto sight=worldWarSight(w);
        float scale=pistol?1.f:w==W_THOMPSON?.70f:.88f;
        Vec3 ads(0,-sight.height*scale,-sight.eyeRelief-sight.rearZ*scale);
        t=pistol?Tune{Vec3(.27f,-.285f,-.47f),ads,scale,.20f,-.02f,0}:
            Tune{Vec3(.34f,-.32f,-.62f),ads,scale,.27f,-.035f,0};
    }
    if(isEvolutionWeapon(w)) {
        const int i=w-W_KESTREL;
        const float scales[]={.92f,.77f,.80f,.88f,.90f,1.f};
        const float sights[]={.105f,.132f,.108f,.068f,.059f,.086f};
        const float rear[]={-.35f,-.25f,-.34f,-.55f,-.43f,-.19f};
        // Bullpup sights sit over the rear receiver; keep their peep close to
        // the eye so the forward handguard remains within a human arm's reach.
        float sc=scales[i],eye=w==W_TRIDENT||w==W_ATLAS?.12f:w==W_FRONTIER?.34f:.30f;
        t={w==W_MARSHAL?Vec3(.27f,-.285f,-.47f):Vec3(.34f,-.32f,-.63f),
            Vec3(0,-sights[i]*sc,-eye-rear[i]*sc),sc,.26f,-.035f,0};
    }
    if(isArsenalWeapon(w)) {
        const auto& g=arsenalGeometry(arsenalWeaponSpec(w));float scale=isArsenalHandgun(w)?1.f:.9f;
        bool iron=weaponStockOptic(w)==OPT_IRON;float height=iron?g.ironHeight:g.opticRail.y+g.opticAxisHeight,rear=iron?g.ironRearZ:g.opticRail.z+(arsenalWeaponSpec(w)==8?.070f:g.opticRearOffset);
        t={isArsenalHandgun(w)?Vec3(.27f,-.285f,-.47f):Vec3(.34f,-.32f,-.63f),Vec3(0,-height*scale,-.25f-rear*scale),scale,isArsenalHandgun(w)?.20f:.28f,isArsenalHandgun(w)?-.02f:-.035f,0};
    }
    // big, close framing (CoD / Battlefield style): gun pulled toward the camera and into the lower right; the ADS pose is untouched
    if (w == 4) t.hip.z += 0.05f;
    else t.hip += Vec3(-0.05f, (w == 1 || w == 9 || w==W_M1911 || w==W_P38 || w==W_MARSHAL||isArsenalHandgun(w)) ? 0.085f : 0.03f, 0.17f);
    return t;
}

const Geo& geoFor(int w) {
    if (w == W_RPG) w = 6;   // RPG-7 shares the M320 launcher handling
    static Geo g[WEAPON_COUNT];
    static bool init = false;
    if (!init) {
        init = true;
        Vec3 armD = normalize(Vec3(-0.80f, -0.60f, 0.0f));
        Vec3 slvD = normalize(Vec3(-0.28f, -0.84f, 0.46f));
        Vec3 armP = normalize(Vec3(-0.42f, -0.30f, 0.86f));
        Vec3 slvP = normalize(Vec3(-0.20f, -0.80f, 0.56f));
        for (int i = 0; i < WEAPON_COUNT; i++) {
            Geo& q = g[i];
            q.gripL = Vec3(0.0f, 0.012f, -0.80f);
            q.muzzle = Vec3(0.0f, 0.012f, -1.225f);
            q.eject = Vec3(0.042f, 0.030f, -0.47f);
            q.leftHand = true; q.pistolHand = false; q.hasMag = false; q.roundsMag = false;
            q.seat = Vec3(0, 0, 0); q.seatTilt = 0;
            q.grabP = Vec3(0, 0, 0); q.grabR = Vec3(0, 0, 0);
            q.reach = 1.0f;
            q.wristLocal = armD * (0.075f * 1.22f);
            q.sleeveLocal = slvD;
            q.cuffT = 0.060f * (1.22f / 1.22f);        // sleeve start along sleeveLocal: t * k (k = s / 1.22)
        }
        // M4A1
        g[0].hasMag = true;
        g[0].seat = Vec3(0.0f, -0.155f, -0.600f);
        g[0].grabP = Vec3(0.0f, -0.175f, -0.600f); g[0].grabR = Vec3(-1.5708f, 0, 0);
        g[0].reach = 1.05f;
        // G22
        g[1].gripL = Vec3(-0.012f, -0.158f, -0.214f);
        g[1].muzzle = Vec3(0.0f, 0.0345f, -0.472f);
        g[1].eject = Vec3(0.026f, 0.047f, -0.285f);
        g[1].pistolHand = true; g[1].hasMag = true;
        g[1].seat = Vec3(0.0f, -0.127f, -0.1723f); g[1].seatTilt = -0.34f;
        g[1].grabP = g[1].gripL + Vec3(0.0f, -0.943f, 0.333f) * 0.045f; g[1].grabR = Vec3(0, 0, 0);
        g[1].reach = 0.70f;
        g[1].wristLocal = armP * (0.075f * 0.95f);
        g[1].sleeveLocal = slvP;
        g[1].cuffT = 0.060f * (0.95f / 1.22f);
        // M134
        // The modeled horizontal support grip spans -.60 .. -.82. Grip its
        // rear half instead of forcing the receiver into the camera to reach.
        g[2].gripL = Vec3(0.0f, -0.125f, -0.615f);
        g[2].muzzle = Vec3(0.0f, 0.0f, -1.335f);
        g[2].eject = Vec3(0.05f, -0.10f, -0.50f);
        g[2].hasMag = true;
        g[2].seat = Vec3(0.0f, -0.205f, -0.43f);
        g[2].grabP = Vec3(-0.117f, -0.205f, -0.43f); g[2].grabR = Vec3(0, 0, 0);
        g[2].reach = 1.15f;
        // M24
        g[3].gripL = Vec3(0.0f, -0.034f, -0.78f);
        g[3].muzzle = Vec3(0.0f, 0.022f, -1.275f);
        g[3].eject = Vec3(0.035f, 0.024f, -0.49f);
        g[3].hasMag = true; g[3].roundsMag = true;
        g[3].grabP = Vec3(-0.075f, 0.02f, -0.55f); g[3].grabR = Vec3(0.0f, 1.5708f, 0.0f);
        g[3].reach = 1.25f;
        // katana
        g[4].gripL = Vec3(0.0f, 0.0f, KATANA_LEFT_Z);      // pommel hand, snug against the kashira
        g[4].reach = 0.95f;
        // M4 bolt catch on the left receiver; G22 slide.
        g[0].chargeP = Vec3(-0.052f, 0.018f, -0.550f);
        g[1].slideTravel = 0.036f; g[1].slideP = Vec3(-0.05f, 0.03f, -0.19f);
        // SPAS-12: left hand pumps the fore-end; shells (vmMag[5]) are loaded through the port under the receiver
        g[5].gripL = Vec3(0.0f, -0.005f, -0.735f);
        g[5].muzzle = Vec3(0.0f, 0.034f, -1.10f);
        g[5].eject = Vec3(0.0385f, 0.028f, -0.42f);
        g[5].hasMag = true; g[5].roundsMag = true;
        g[5].reach = 1.15f;
        // M320: foregrip on the break-open barrel, rounds go into the chamber just behind the hinge
        g[6].gripL = Vec3(0.0f, -0.095f, -0.72f); g[6].restR = Vec3(-1.5708f, 0, 0);
        g[6].muzzle = Vec3(0.0f, 0.006f, -0.92f);
        g[6].eject = Vec3(0.0f, 0.02f, -0.50f);
        g[6].hasMag = true; g[6].roundsMag = true;
        g[6].grabP = Vec3(0.0f, 0.03f, -0.47f); g[6].grabR = Vec3(0, 0, 0);
        g[6].reach = 1.15f;
        // MP7: vertical foregrip, mag in the grip
        g[7].gripL = Vec3(0.0f, -0.075f, -0.50f); g[7].restR = Vec3(-1.5708f, 0, 0);
        g[7].muzzle = Vec3(0.0f, 0.010f, -0.76f);
        g[7].eject = Vec3(0.031f, 0.020f, -0.30f);
        g[7].hasMag = true;
        g[7].seat = Vec3(0.0f, -0.205f, -0.292f); g[7].seatTilt = -0.20f;
        g[7].grabP = Vec3(0.0f, -0.249f, -0.283f); g[7].grabR = Vec3(-1.7708f, 0, 0);
        g[7].chargeP = Vec3(0.0f, 0.075f, -0.23f);
        g[7].reach = 0.80f;
        // AK-47
        g[8].gripL = Vec3(0.0f, 0.0f, -0.85f);
        g[8].muzzle = Vec3(0.0f, 0.012f, -1.21f);
        g[8].eject = Vec3(0.0405f, 0.020f, -0.46f);
        g[8].hasMag = true;
        g[8].seat = Vec3(0.0f, -0.165f, -0.580f);
        g[8].grabP = Vec3(0.0f, -0.185f, -0.580f); g[8].grabR = Vec3(-1.5708f, 0, 0);
        g[8].chargeP = Vec3(0.02f, 0.10f, -0.45f);
        g[8].reach = 1.10f;
        // Desert Eagle (same hand rig as the G22)
        g[9].gripL = g[1].gripL;
        g[9].muzzle = Vec3(0.0f, 0.0425f, -0.575f);
        g[9].eject = Vec3(0.030f, 0.045f, -0.30f);
        g[9].pistolHand = true; g[9].hasMag = true;
        g[9].seat = g[1].seat; g[9].seatTilt = g[1].seatTilt;
        g[9].grabP = g[1].grabP; g[9].grabR = g[1].grabR;
        g[9].reach = 0.75f;
        g[9].wristLocal = g[1].wristLocal; g[9].sleeveLocal = g[1].sleeveLocal; g[9].cuffT = g[1].cuffT;
        for (int w = W_SPECTRE; w < MODERN_WEAPON_COUNT; w++) {
            g[w] = g[0]; g[w].seat = signatureMagazineSeat(w);
            g[w].grabP = g[w].seat + Vec3(0,-.018f,0); g[w].grabR = Vec3(-1.5708f,0,0);
            g[w].chargeP = Vec3(.079f,.019f,-.54f);
            g[w].eject = Vec3(w==W_SPECTRE?.045f:.057f,.024f,-.54f);
        }
        g[W_SPECTRE].muzzle = Vec3(0,.010f,-1.393f); g[W_SPECTRE].reach = 1.20f;
        g[W_BASTION].muzzle = Vec3(0,.010f,-1.455f); g[W_BASTION].gripL = Vec3(0,-.018f,-.79f); g[W_BASTION].reach = 1.35f;
        g[W_THUNDER].muzzle = Vec3(0,.010f,-1.205f); g[W_THUNDER].gripL = Vec3(0,-.09f,-.90f); g[W_THUNDER].reach = 1.15f;
        g[W_SANDSTORM].muzzle = Vec3(0,.010f,-1.855f); g[W_SANDSTORM].gripL = Vec3(0,-.018f,-.98f); g[W_SANDSTORM].reach = 1.55f;
        for(int w=W_GARAND;w<W_GARAND+WW2_WEAPON_COUNT;w++) {
            bool pistol=w==W_M1911||w==W_P38;
            g[w]=g[pistol?1:0];
            g[w].muzzle={0,pistol?.032f:.012f,w==W_GARAND?-1.29f:w==W_KAR98?-1.34f:w==W_THOMPSON?-1.13f:w==W_MP40?-1.08f:w==W_P38?-.53f:-.466f};
            // Use the rear of each actual supporting surface so its fixed
            // sight eye relief does not require an overextended support arm.
            g[w].gripL=pistol?g[1].gripL:Vec3(0,-.025f,w==W_MP40?-.62f:w==W_GARAND?-.65f:w==W_THOMPSON?-.755f:-.83f);
            g[w].eject=pistol?g[1].eject:Vec3(.04f,.035f,-.52f);
            g[w].seat=pistol?g[1].seat:Vec3(0,-.15f,w==W_MP40?-.70f:-.67f);
            g[w].grabP=g[w].seat;
            g[w].chargeP=w==W_THOMPSON?Vec3(.060f,.010f,-.57f):w==W_GARAND?Vec3(.048f,.020f,-.48f):Vec3(-.056f,.020f,-.50f);
            g[w].slideTravel=pistol?.043f:0;
            g[w].slideP=g[1].slideP;
            if(w==W_GARAND||w==W_KAR98){
                g[w].roundsMag=true;g[w].seat={};g[w].grabP={0,.09f,-.52f};g[w].grabR={};
            }
        }
        for(int w=W_KESTREL;w<=W_MARSHAL;w++) {
            g[w]=g[w==W_MARSHAL?1:0];
            g[w].slideTravel=0;g[w].roundsMag=w>=W_FRONTIER;
            g[w].restR={};g[w].seatTilt=0;
        }
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++) {
            const auto& d=arsenalGeometry(arsenalWeaponSpec(w));g[w]=g[isArsenalHandgun(w)?1:0];
            g[w].gripL=d.supportGrip;g[w].muzzle=d.muzzle;g[w].eject=d.eject;g[w].seat=d.magazineSeat;
            g[w].grabP=d.magazineSeat+Vec3(0,-.018f,0);g[w].chargeP=d.charge;g[w].reach=isArsenalHandgun(w)?.70f:1.05f;
            if(isArsenalPistol(w)) {
                const int i=arsenalWeaponSpec(w)-37;const float travel[]={.036f,.032f,.046f,.036f,.035f,.044f};
                g[w].seatTilt=0;g[w].grabR={};g[w].grabP=d.magazineSeat+Vec3(0,i==1?-.058f:-.052f,.010f);
                g[w].slideP=d.charge;g[w].slideTravel=travel[i];
            }
            if(isArsenalRevolver(w)){g[w].seatTilt=0;g[w].grabP=d.magazineSeat+Vec3(-.105f,0,.08f);g[w].grabR={};g[w].slideTravel=0;}
            if(isSingleLoadLauncher(w)){g[w].roundsMag=true;g[w].grabP=d.magazineSeat;g[w].grabR={};g[w].reach=1.10f;}
            if(w==W_ARSENAL_SP_02)g[w].grabP=d.magazineSeat+Vec3(.067f,0,0);
            if(w==W_ARSENAL_SP_03)g[w].grabP=d.magazineSeat+Vec3(-.076f,0,0);
            if(w==W_ARSENAL_SP_04){g[w].grabP=d.magazineSeat+Vec3(-.050f,0,0);g[w].slideTravel=.006f;}
            if(isTubeFedShotgun(w)){g[w].roundsMag=true;g[w].grabP=d.magazineSeat;g[w].grabR={};}
            if(isExpansionWeapon(w)){
                g[w].slideTravel=isPumpWeapon(w)||isBoltActionWeapon(w)?0:w==W_EXP_FIREFLY?.038f:.060f;
                if(isTopFedWeapon(w)){g[w].grabP=d.magazineSeat+Vec3(-.04f,.025f,0);g[w].grabR={0,0,0};}
                if(isArsenalLmg(w))g[w].grabP=d.magazineSeat+Vec3(lmgMagazineContactX(w),0,0);
                if(w==W_EXP_LONGHORN)g[w].grabP=d.magazineSeat+Vec3(-.014f,.045f,0);
            }
        }
        // The palms grasp the rear portion of these long support surfaces.
        // Their authored centre remains the component's modeling origin.
        g[W_ARSENAL_SG_05].gripL.z+=.14f;
        g[W_ARSENAL_SR_01].gripL.z+=.10f;
        g[W_ARSENAL_SR_02].gripL.z+=.10f;
        g[W_ARSENAL_SR_03].gripL.z+=.10f;
        g[W_ARSENAL_SR_05].gripL.z+=.10f;
        g[W_ARSENAL_SR_06].gripL.z+=.18f;
        for(int w=W_ARSENAL_LMG_01;w<=W_ARSENAL_LMG_06;w++) {
            const bool drum=w==W_ARSENAL_LMG_03;
            if(!drum)g[w].gripL.z+=.15f;
            g[w].grabP=g[w].seat+Vec3(lmgMagazineContactX(w),0,0);
        }
        g[W_KESTREL].gripL={0,-.015f,-.66f};g[W_KESTREL].muzzle={0,.012f,-.94f};
        g[W_KESTREL].seat={0,-.15f,-.53f};g[W_KESTREL].chargeP={-.052f,.026f,-.46f};g[W_KESTREL].reach=.90f;
        g[W_TRIDENT].gripL={0,-.02f,-.78f};g[W_TRIDENT].muzzle={0,.012f,-1.03f};
        g[W_TRIDENT].seat={0,-.15f,-.27f};g[W_TRIDENT].chargeP={-.052f,.044f,-.60f};g[W_TRIDENT].reach=1.f;
        g[W_TRIDENT].eject={.045f,.025f,-.26f};
        g[W_ATLAS].gripL={0,-.015f,-.84f};g[W_ATLAS].muzzle={0,.012f,-1.22f};
        g[W_ATLAS].seat={0,-.155f,-.59f};g[W_ATLAS].chargeP={-.056f,.022f,-.47f};g[W_ATLAS].reach=1.15f;
        for(int w=W_KESTREL;w<=W_ATLAS;w++){g[w].grabP=g[w].seat+Vec3(0,-.02f,0);g[w].grabR={-PI*.5f,0,0};}
        g[W_FRONTIER].gripL={0,-.015f,-.78f};g[W_FRONTIER].muzzle={0,.012f,-1.23f};
        g[W_FRONTIER].eject={.04f,.025f,-.52f};g[W_FRONTIER].grabP={.038f,-.018f,-.52f};
        g[W_FRONTIER].grabR={0,-.22f,0};g[W_FRONTIER].seat={};g[W_FRONTIER].reach=1.15f;
        g[W_COACH].gripL={0,-.01f,-.78f};g[W_COACH].muzzle={0,.012f,-1.08f};
        g[W_COACH].eject={0,.012f,-.56f};g[W_COACH].seat={};
        g[W_COACH].grabP={0,.02f,-.52f};g[W_COACH].grabR={-.72f,0,0};g[W_COACH].reach=1.05f;
        g[W_MARSHAL].gripL={-.012f,-.167f,-.222f};g[W_MARSHAL].muzzle={0,.038f,-.56f};
        g[W_MARSHAL].eject={-.069f,-.028f,-.245f};g[W_MARSHAL].seat={};
        g[W_MARSHAL].grabP={-.069f,-.028f,-.245f};g[W_MARSHAL].grabR={};g[W_MARSHAL].reach=.75f;
        g[9].slideTravel = 0.055f; g[9].slideP = Vec3(-0.06f, 0.04f, -0.21f);
        g[9].chargeP = Vec3(-.034f, -.006f, -.265f); // slide stop beneath the stationary barrel
    }
    return g[clampInt(w, 0, WEAPON_COUNT - 1)];
}


} // namespace

Mat4 handlingRigidInverse(const Mat4& a) {
    Mat4 r;
    for(int c=0;c<3;c++)for(int row=0;row<3;row++)r.m[c*4+row]=a.m[row*4+c];
    Vec3 t={a.m[12],a.m[13],a.m[14]};
    Vec3 p=-r.transformDir(t);r.m[12]=p.x;r.m[13]=p.y;r.m[14]=p.z;
    return r;
}

Mat4 handlingHandFrame(int side,const HandlingSocket& k,const Vec3& ring,float rootScale) {
    Vec3 a=normalize(k.a),n=k.n0-a*dot(k.n0,a);
    if(length2(n)<1.e-6f)n=std::fabs(a.y)<.8f?cross(a,Vec3(0,1,0)):cross(a,Vec3(1,0,0));
    n=normalize(n);
    auto turn=[](Vec3 v,Vec3 axis,float angle){return v*std::cos(angle)+cross(axis,v)*std::sin(angle)+axis*dot(axis,v)*(1-std::cos(angle));};
    n=turn(n,a,k.yaw);Vec3 f=side==0?cross(n,a):cross(a,n);
    a=turn(a,n,k.tilt);f=turn(f,n,k.tilt);
    // Physical glove size is invariant. Weapon model scale affects the contact
    // coordinates, never the anatomy of the soldier holding it.
    float sc=k.scale/std::max(.1f,rootScale);
    Vec3 pos=ring-f*(HAND_BAR_Y*sc)-n*(k.radius*sc),z=side==0?n:-n;
    Mat4 m;Vec3 axes[3]={a*sc,f*sc,z*sc};
    for(int i=0;i<3;i++){m.m[i*4]=axes[i].x;m.m[i*4+1]=axes[i].y;m.m[i*4+2]=axes[i].z;}
    m.m[12]=pos.x;m.m[13]=pos.y;m.m[14]=pos.z;return m;
}

// Quaternion interpolation keeps released wrist rotations rigid, takes the
// shortest arc, and avoids the shrinking basis produced by matrix lerp.
Mat4 handlingRigidBlend(const Mat4& a,const Mat4& b,float amount) {
    float t=clampf(amount,0,1);
    struct Q { float x,y,z,w; };
    auto quaternion=[](const Mat4& m) {
        Q q{};float trace=m.m[0]+m.m[5]+m.m[10];
        if(trace>0){float s=std::sqrt(trace+1)*2;q.w=.25f*s;q.x=(m.m[6]-m.m[9])/s;q.y=(m.m[8]-m.m[2])/s;q.z=(m.m[1]-m.m[4])/s;}
        else {int i=m.m[0]>m.m[5]?0:1;if(m.m[10]>m.m[i*5])i=2;int j=(i+1)%3,k=(i+2)%3;
            float s=std::sqrt(std::max(.00001f,1+m.m[i*5]-m.m[j*5]-m.m[k*5]))*2,v[3]={};
            v[i]=s*.25f;v[j]=(m.m[j*4+i]+m.m[i*4+j])/s;v[k]=(m.m[k*4+i]+m.m[i*4+k])/s;
            q={v[0],v[1],v[2],(m.m[j*4+k]-m.m[k*4+j])/s};}
        return q;
    };
    auto rigid=[](const Mat4& m){Mat4 r=m;for(int c=0;c<3;c++){Vec3 v=normalize(m.transformDir(c==0?Vec3(1,0,0):c==1?Vec3(0,1,0):Vec3(0,0,1)));r.m[c*4]=v.x;r.m[c*4+1]=v.y;r.m[c*4+2]=v.z;}return r;};
    Q x=quaternion(rigid(a)),y=quaternion(rigid(b));
    if(x.x*y.x+x.y*y.y+x.z*y.z+x.w*y.w<0){y.x=-y.x;y.y=-y.y;y.z=-y.z;y.w=-y.w;}
    Q q={lerpf(x.x,y.x,t),lerpf(x.y,y.y,t),lerpf(x.z,y.z,t),lerpf(x.w,y.w,t)};
    float l=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);q.x/=l;q.y/=l;q.z/=l;q.w/=l;
    Mat4 m;m.m[0]=1-2*(q.y*q.y+q.z*q.z);m.m[1]=2*(q.x*q.y+q.z*q.w);m.m[2]=2*(q.x*q.z-q.y*q.w);
    m.m[4]=2*(q.x*q.y-q.z*q.w);m.m[5]=1-2*(q.x*q.x+q.z*q.z);m.m[6]=2*(q.y*q.z+q.x*q.w);
    m.m[8]=2*(q.x*q.z+q.y*q.w);m.m[9]=2*(q.y*q.z-q.x*q.w);m.m[10]=1-2*(q.x*q.x+q.y*q.y);
    float scale=lerpf(length(a.transformDir({0,1,0})),length(b.transformDir({0,1,0})),t);
    for(int c=0;c<3;c++)for(int row=0;row<3;row++)m.m[c*4+row]*=scale;
    for(int i=12;i<15;i++)m.m[i]=lerpf(a.m[i],b.m[i],t);return m;
}

Mat4 handlingFitRoot(const Mat4& root,const Mat4& right,const Mat4& left,float weight) {
    Vec3 offset;const Mat4 contacts[2]={root*right,root*left};
    for(int pass=0;pass<8;pass++)for(int side=0;side<2;side++) {
        const Vec3 shoulder=viewArmShoulder(side);
        Vec3 v=contacts[side].transformPoint({})+offset-shoulder;float d=length(v);
        if(d>VIEW_ARM_REACH)offset-=v*((d-VIEW_ARM_REACH)/d);
    }
    return Mat4::translation(offset*clampf(weight,0,1))*root;
}

const WeaponHandlingProfile& weaponHandling(int weapon) {
    static const std::array<WeaponHandlingProfile,WEAPON_COUNT> table=[] {
        std::array<WeaponHandlingProfile,WEAPON_COUNT> out{};
        const Vec3 trigger[WEAPON_COUNT]={
            {0,-.075f,-.565f},{0,-.060f,-.260f},{.012f,-.137f,-.532f},{0,-.082f,-.512f},{0,0,-.112f},
            {0,-.076f,-.468f},{0,-.074f,-.451f},{0,-.055f,-.350f},{0,-.077f,-.535f},{0,-.064f,-.268f},
            {0,-.073f,-.558f},{0,-.073f,-.558f},{0,-.073f,-.558f},{0,-.073f,-.558f},
            {0,-.080f,-.500f},{0,-.074f,-.555f},{0,-.064f,-.267f},{0,-.080f,-.500f},{0,-.075f,-.534f},{0,-.064f,-.267f},
            {0,-.074f,-.451f},{0,-.065f,-.472f},{0,-.07f,-.605f},{0,-.075f,-.507f},{0,-.072f,-.455f},{0,-.074f,-.435f},{0,-.068f,-.268f}};
        const float curl[WEAPON_COUNT]={.76f,.73f,.80f,.71f,.88f,.73f,.76f,.70f,.77f,.79f,.75f,.80f,.77f,.73f,.66f,.75f,.73f,.67f,.72f,.73f,.76f,.73f,.75f,.78f,.67f,.68f,.76f};
        const float support[WEAPON_COUNT]={.65f,.74f,.76f,.62f,.88f,.70f,.79f,.75f,.64f,.75f,.65f,.62f,.77f,.60f,.60f,.68f,.73f,.60f,.72f,.73f,.79f,.65f,.67f,.65f,.60f,.63f,.75f};
        for(int w=0;w<WEAPON_COUNT;w++) {
            auto& p=out[w];p.primary=rightSock(w);p.support=leftSock(w);p.geometry=geoFor(w);p.tune=tuneFor(w);
            const ClassicAkGeometry* classic=w==8?classicAkGeometry():nullptr;
            if(classic) {
                // Contacts come from the imported weapon, never from the old
                // procedural receiver or the original model's baked arms.
                p.primary.H=classic->primary;p.primary.s.a=classic->primaryAxis;
                // The steep wooden grip needs wrist extension while the palm
                // stays on its measured contact. This brings the index pad
                // into the original guard without lengthening the finger.
                p.primary.s.tilt=-.32f;
                p.primary.s.radius=.019f;p.support.a=classic->supportAxis;p.support.radius=.023f;
                p.geometry.gripL=classic->support;p.geometry.muzzle=classic->muzzle;p.geometry.eject=classic->eject;
                p.geometry.seat=classic->magazineSeat;p.geometry.seatTilt=classic->magazineTilt;
                p.geometry.grabP=(Mat4::translation(classic->magazineSeat)*Mat4::rotationX(classic->magazineTilt)).transformPoint(classic->magazineContact);
                p.geometry.grabR={-PI*.5f+classic->magazineTilt,0,0};
                p.geometry.chargeP=classic->charge;p.geometry.slideTravel=classic->boltTravel;
                p.tune.ads={-classic->ironRear.x*p.tune.scale,-classic->ironRear.y*p.tune.scale,-.36f-classic->ironRear.z*p.tune.scale};
            }
            p.primary.s.scale=p.support.scale=1; // one soldier, one hand size
            float gripCurl=isArsenalWeapon(w)?.76f:curl[w],supportCurl=isArsenalWeapon(w)?.65f:support[w];
            p.primaryPose=handPreset(w==4?HP_KATANA:HP_PISTOL);p.primaryPose.middle=gripCurl;p.primaryPose.ring=gripCurl+.035f;p.primaryPose.pinky=gripCurl+.065f;
            p.triggerPose=p.primaryPose;p.triggerPose.index=.42f;
            p.supportPose=handPreset(p.support.preset);p.supportPose.index=supportCurl;p.supportPose.middle=supportCurl+.02f;p.supportPose.ring=supportCurl+.04f;p.supportPose.pinky=supportCurl+.055f;
            p.magazinePose=handPreset(HP_PINCH);p.trigger=trigger[w];
            p.magazineSocket={{0,1,0},{1,0,0},0,0,1,HP_PINCH};
            p.magazineSocket.radius=p.geometry.pistolHand?.021f:.029f;
            p.magazineContact={0,-.018f,0};
            if(isArsenalRevolver(w)){p.magazineContact={0,0,.045f};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={0,1,0};p.magazineSocket.radius=.020f;p.magazinePose=handPreset(HP_CUP);}
            if(isSingleLoadLauncher(w)){p.magazineContact={};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={0,1,0};p.magazineSocket.radius=.035f;}
            if(w==W_ARSENAL_SP_02){p.magazineContact={.067f,0,0};p.magazineSocket.n0={-1,0,0};p.magazineSocket.radius=.035f;}
            if(w==W_ARSENAL_SP_03){p.magazineContact={-.076f,0,0};p.magazineSocket.radius=.032f;p.magazinePose=handPreset(HP_CUP);}
            if(w==W_ARSENAL_SP_04){p.magazineContact={-.050f,0,0};p.magazineSocket.radius=.027f;}
            if(isArsenalPistol(w))p.magazineContact={0,arsenalWeaponSpec(w)==38?-.058f:-.052f,.010f};
            if(isArsenalLmg(w)) {
                p.magazineContact={lmgMagazineContactX(w),0,0};
                p.magazineSocket.radius=w==W_ARSENAL_LMG_03?.032f:.028f;
                if(w==W_ARSENAL_LMG_03)p.magazinePose=handPreset(HP_CUP);
            }
            if(isExpansionWeapon(w)&&isTopFedWeapon(w)){p.magazineContact={-.04f,.025f,0};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={-1,0,0};p.magazineSocket.radius=.025f;}
            if(w==W_EXP_LONGHORN){p.magazineContact={-.014f,.045f,0};p.magazineSocket.n0={-.752f,.659f,0};}
            if(classic){p.trigger=classic->trigger;p.magazineContact=classic->magazineContact;p.magazineSocket.radius=.020f;}
            if(w==2){p.magazineContact={-.117f,0,0};p.magazineSocket.radius=.019f;}
            if(w==W_BASTION){p.magazineContact={-.065f,-.015f,0};p.magazineSocket.radius=.024f;}
            if(w==3||isTubeFedShotgun(w)||w==6){p.magazineContact={};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={0,1,0};p.magazineSocket.radius=w==6?.022f:.014f;}
            if(w==W_GARAND||w==W_KAR98) {
                p.magazineContact={0,0,-.015f};p.magazineSocket.radius=.020f;
                // Lift the fingertips over the loading port with the wrist
                // below the clip, rather than the sleeve above the receiver.
                p.magazineSocket.tilt=.65f;
            }
            if(w>=W_FRONTIER&&w<=W_MARSHAL){p.magazineContact={0,0,.014f};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={0,1,0};p.magazineSocket.radius=w==W_FRONTIER?.010f:w==W_COACH?.030f:.032f;}
            // A support hand closes around the actual feed device. A long
            // rifle magazine, narrow pistol magazine, belt-box handle and
            // individual cartridge need different thumb/finger opposition.
            if(!p.geometry.roundsMag) {
                p.magazinePose=handPreset(p.geometry.pistolHand?HP_PINCH:HP_WRAP);
                p.magazinePose.thumb=p.geometry.pistolHand?.52f:.61f;
                p.magazinePose.thumbOut=p.geometry.pistolHand?.16f:.27f;
                p.magazinePose.index=p.geometry.pistolHand?.62f:.68f;
                p.magazinePose.middle=p.geometry.pistolHand?.72f:.73f;
                p.magazinePose.ring=p.geometry.pistolHand?.77f:.78f;
                p.magazinePose.pinky=p.geometry.pistolHand?.81f:.82f;
                if(w==2||w==W_BASTION) {
                    p.magazinePose=handPreset(HP_WRAP);p.magazinePose.thumb=.44f;
                    p.magazinePose.thumbOut=.31f;p.magazinePose.index=.51f;
                    p.magazinePose.middle=.56f;p.magazinePose.ring=.61f;p.magazinePose.pinky=.65f;
                }
            } else {
                p.magazinePose=handPreset(HP_PINCH);
                p.magazinePose.thumb=.46f;p.magazinePose.thumbOut=.24f;
                p.magazinePose.index=(w==6||w==W_COACH)? .50f:.59f;
                p.magazinePose.middle=(w==6||w==W_COACH)? .61f:.78f;
                p.magazinePose.ring=.87f;p.magazinePose.pinky=.91f;
                if(w==W_GARAND||w==W_KAR98) {p.magazinePose.index=.39f;p.magazinePose.middle=.53f;p.magazinePose.thumbOut=.32f;}
            }
            p.foregrip={0,-.080f,p.geometry.gripL.z};
            if(classic)p.foregrip=classic->support+Vec3(0,-.075f,0);
            p.mass=(w==2||w==W_BASTION)?1.35f:(w==3||w==W_SANDSTORM||w==W_GARAND||w==W_KAR98)?1.12f:p.geometry.pistolHand?.64f:1.f;
            if(w==9)p.mass=.98f; // substantial steel frame, supported by both hands
            if(isEvolutionWeapon(w)){const float mass[]={.76f,.94f,1.22f,1.07f,1.10f,.80f};p.mass=mass[w-W_KESTREL];}
            if(isArsenalWeapon(w)) {
                const auto& d=arsenalGeometry(arsenalWeaponSpec(w));p.mass=d.mass;p.trigger=d.primaryGrip+Vec3(0,.04f,-.06f);
                if(isArsenalPistol(w))p.trigger={0,-.062f,d.primaryGrip.z-.090f};
                if(isArsenalRevolver(w))p.trigger={0,-.052f,d.primaryGrip.z-.086f};
                if(isArsenalHeavy(w)&&!isExpansionWeapon(w))p.trigger={0,-.075f,d.primaryGrip.z-.088f};
            }
            // Bring the hip stance into human reach. ADS remains on the exact
            // modeled sight axis; framing does not change aim or projectile rays.
            if(w!=4) {
                // Short guns already fit human reach. Long receivers need to
                // come closer, paired with a raised ready stance so the palms
                // and reload contacts remain in the gameplay viewport.
                p.tune.hip.z+=p.geometry.pistolHand?0.f:w==W_KESTREL?.25f:w==7?.12f:w==6?.31f:w==W_SANDSTORM?.55f:w==2?.39f:w==W_BASTION?.30f:.40f;
                p.tune.hip.y+=p.geometry.pistolHand?.025f:w==7?.035f:.13f;
            }
            // Palm depth differs from the receiver origin (especially the
            // deep M134 handle and long belt/sniper support spans). Individual
            // ready heights keep the firing hand visible without scaling it.
            const float readyLift[WEAPON_COUNT]={0,0,.13f,.07f,.16f,.07f,0,0,.13f,0,.06f,.13f,.08f,.18f,0,.07f,0,0,0,0};
            p.tune.hip.y+=readyLift[w];
            if(isExpansionWeapon(w)){
                const float lift[]={0,.075f,0,0,.025f,0,0,0,0,0,0,0,.09f,.145f,0,.09f,0,.135f,.165f,.04f};
                p.tune.hip.y+=lift[w-W_EXP_HARRIER];
            }
            if(w==W_ARSENAL_SG_05)p.tune.hip.y+=.025f;
            // The firing palm must remain in frame after the shorter arm rig
            // brings long receivers back toward the chest. Raise the shared
            // weapon root, preserving both hand contacts and the sight axis.
            p.tune.hip.y+=w==8||w==W_SANDSTORM?.018f:
                w==W_GARAND?.055f:w==W_KAR98?.075f:w==W_ATLAS?.085f:
                w==W_FRONTIER?.125f:w==W_COACH?.20f:0.f;
            p.support.yaw=w==5?-.08f:w==8?.05f:w==W_BASTION?-.10f:0;
            // Angle the palm along the handle or fore-end while retaining
            // the measured finger contact and the operator's fixed hand size.
            if(w==2)p.support.tilt=.30f;
            else if(w==W_THOMPSON)p.support.tilt=.65f;
            else if(w==W_MP40)p.support.tilt=.35f;
            if(w==W_THUNDER){p.support=leftSock(6);p.support.scale=1;p.supportPose=handPreset(HP_VGRIP);}
            if(w==W_GARAND||w==W_KAR98||w==W_FRONTIER||w==W_COACH) {
                p.primary.s.a=normalize(Vec3(0,.48f,-.88f));p.primary.s.n0={-1,0,0};
                p.primary.s.tilt=-.08f;p.primaryPose.thumbOut=.30f;p.primaryPose.thumb=.30f;
            }
            if(w==W_GARAND||w==W_KAR98||w==W_FRONTIER||w==W_COACH||w==W_ARSENAL_SR_03) {
                // Straight wooden wrists need a low palm and an extended wrist.
                // The steep downward finger frame used by older clip rifles
                // folded the cuff back above these shallow receivers in ADS.
                p.primary.s.a=normalize(Vec3(0,.98f,.20f));p.primary.s.tilt=0;
            }
            // Close stock grips are approached diagonally from the firing
            // elbow. Keep the palm on the stock and refit the trigger below.
            if(w==W_FRONTIER||w==W_COACH)p.primary.s.yaw=.35f;
            if(w==W_KAR98)p.primary.s.yaw=.18f;
            if(w==W_GARAND)p.primary.s.yaw=.16f;
            if(w==3)p.boltContact={.090f,-.050f,.022f};
            else if(w==W_KAR98)p.boltContact={.075f,-.016f,-.49f};
            else p.boltContact=p.geometry.chargeP;
            if(w==W_RPG) {
                // Keep the established launcher feed/grasp, but locate it on
                // the RPG's actual front grip and long open-ended tube. The
                // M320 ADS origin put this rear exhaust behind the camera.
                p=out[6];p.geometry.gripL={0,-.09f,-.64f};
                p.geometry.muzzle={0,.04f,-1.045f};p.foregrip={0,-.09f,-.64f};
                // The front grip and rear exhaust must both fit between the
                // fixed shoulder reach and camera near plane in full ADS.
                p.tune.scale=.55f;p.tune.ads={0,-.1315f*.55f,-.055f-.324f*.55f};
            }
            // Fit the trigger finger to this weapon's actual trigger rather
            // than pulling the same generic fist on every firearm.
            if(w!=4) {
                Mat4 wrist=handlingHandFrame(0,p.primary.s,p.primary.H,p.tune.scale);
                Vec3 delta=p.trigger-wrist.transformPoint({}),local;
                float* values[3]={&local.x,&local.y,&local.z};
                for(int axis=0;axis<3;axis++){Vec3 basis(wrist.m[axis*4],wrist.m[axis*4+1],wrist.m[axis*4+2]);*values[axis]=dot(delta,basis)/length2(basis);}
                p.triggerPose=fitViewTrigger(p.primaryPose,local);
            }
        }
        return out;
    }();
    return table[clampInt(weapon,0,WEAPON_COUNT-1)];
}

HandlingSocket handlingSupportSocket(int weapon,bool foregrip) {
    if(!foregrip)return weaponHandling(weapon).support;
    HandlingSocket s={{0,1,0},{1,0,0},-.18f,.02f,1,HP_VGRIP};s.radius=.020f;return s;
}
Vec3 handlingSupportPoint(int weapon,bool foregrip) {const auto& p=weaponHandling(weapon);return foregrip?p.foregrip:p.geometry.gripL;}
Mat4 handlingMagazineHand(int weapon,const Mat4& magazine,float rootScale) {
    const auto& p=weaponHandling(weapon);
    HandlingSocket socket=p.magazineSocket;
    // Approach wide feed devices diagonally from the support elbow. The
    // measured contact stays on the round, loader or box while the wrist
    // avoids the square-on frame that folded it back during insertion.
    if(weapon==6||weapon==W_RPG){socket.yaw-=.20f;socket.tilt+=.40f;}
    else if(weapon==5){socket.yaw-=.20f;}
    else if(weapon==8){socket.yaw-=.50f;}
    // The bullpup magazine sits behind the firing grip. Reach across its
    // front edge so the fingers follow the left forearm instead of pointing
    // away from it throughout removal and insertion.
    else if(weapon==W_TRIDENT){socket.yaw-=1.40f;}
    else if(weapon==W_ATLAS){socket.yaw-=.50f;socket.tilt+=.35f;}
    else if(weapon==W_MARSHAL){socket.yaw+=.50f;socket.tilt+=.50f;}
    return magazine*handlingHandFrame(1,socket,p.magazineContact,rootScale);
}
Mat4 handlingActionTransform(int w,float slide,float bolt,float turn,float pump) {
    if(w==W_ARSENAL_SP_02)return Mat4::translation({0,.035f,0})*Mat4::rotationZ(bolt)*Mat4::translation({0,-.035f,0});
    if(isArsenalRevolver(w)){const auto& d=arsenalGeometry(arsenalWeaponSpec(w));const Vec3 pivot(0,.007f,d.stockJoint-.010f);
        return Mat4::translation(pivot)*Mat4::rotationX(clampf(bolt,0,1)*.65f)*Mat4::translation(-pivot);}
    if(w==W_FRONTIER)return Mat4::translation({0,-.025f,-.52f})*Mat4::rotationX(clampf(turn,0,1)*1.05f)*Mat4::translation({0,.025f,.52f});
    if(w==W_COACH)return Mat4::translation({0,-.022f,-.56f})*Mat4::rotationX(-clampf(turn,0,1)*.72f)*Mat4::translation({0,.022f,.56f});
    if(w==W_MARSHAL){float open=clampf(turn,0,1);return Mat4::translation({-.035f*open,-.025f,-.295f})*Mat4::rotationZ(open*1.65f)*Mat4::translation({0,.025f,.295f})*
        Mat4::translation({0,.009f,-.295f})*Mat4::rotationZ(clampf(bolt,0,1)*PI/3)*Mat4::translation({0,-.009f,.295f});}
    if(w==3)return Mat4::translation({0,.022f,-.50f+bolt*.10f})*Mat4::rotationZ(turn*1.25f);
    if(w==W_KAR98)return Mat4::translation({0,0,bolt*.10f})*Mat4::translation({0,.03f,-.49f})*Mat4::rotationZ(turn*1.25f)*Mat4::translation({0,-.03f,.49f});
    if(isArsenalBoltAction(w)){const auto& d=arsenalGeometry(arsenalWeaponSpec(w));Vec3 pivot(0,.036f,d.charge.z);
        return Mat4::translation({0,0,bolt*.10f})*Mat4::translation(pivot)*Mat4::rotationZ(turn*1.25f)*Mat4::translation(-pivot);}
    if(w==5)return Mat4::translation({0,0,-.62f+pump*.14f});
    if(isPumpWeapon(w))return Mat4::translation({0,0,pump*.14f});
    if(w==6)return Mat4::translation({0,.004f,-.52f})*Mat4::rotationX(-turn*.55f);
    return Mat4::translation({0,0,slide});
}
Vec3 handlingBoltPoint(int weapon,float bolt,float turn) {return handlingActionTransform(weapon,0,bolt,turn,0).transformPoint(weaponHandling(weapon).boltContact);}
Mat4 handlingCylinderTransform(int w,float open,float spin) {
    const Vec3 seat=weaponHandling(w).geometry.seat,pivot(-.055f,-.045f,0);
    return Mat4::translation(seat)*Mat4::translation(pivot)*Mat4::rotationZ(clampf(open,0,1)*1.65f)*Mat4::translation(-pivot)*Mat4::rotationZ(spin);
}
float handlingSlideTravel(int w) {
    const float authored=weaponHandling(w).geometry.slideTravel;
    return authored>0?authored:w==W_KESTREL?.055f:w==W_TRIDENT?.065f:w==W_ATLAS||isArsenalWeapon(w)?.075f:.066f;
}

HandlingActionGrip handlingChargeGrip(int weapon,float slide) {
    HandlingActionGrip grip;
    const auto& p=weaponHandling(weapon);
    if(p.geometry.roundsMag||weapon==2||weapon==4)return grip;
    // For a left hand, +X across the handle with a downward palm makes its
    // fingers point forward (-Z). An upward palm reversed that direction,
    // forcing the wrist back through the forearm while racking the action.
    grip.on=true;grip.socket={{1,0,0},{0,-1,0},0,0,1,HP_BOLT};grip.socket.radius=.012f;
    grip.point=p.geometry.chargeP;
    if(weapon==0||weapon==9) {
        // These controls are fixed receiver catches, not moving bolt handles.
        // Fingers rise to the left-side catch from below the receiver. The
        // opposite longitudinal axis put the wrist above the gun and made
        // arm-reach fitting yank the receiver inward during the short tap.
        grip.socket.a={0,0,1};grip.socket.n0={1,0,0};grip.socket.tilt=-.55f;
        grip.fingers.thumb=.24f;grip.fingers.thumbOut=.35f;
        grip.fingers.index=.36f;grip.fingers.middle=.68f;
        grip.approach=.28f;grip.grasp=.58f;grip.release=.74f;grip.away=.95f;
    } else if(weapon==1||weapon==W_M1911||weapon==W_P38) {
        // Overhand rack: all fingers ride the actual slide, including its
        // additional pull past the lock position, then release before return.
        grip.point=p.geometry.slideP+Vec3(.025f,.026f,slide);
        grip.socket.n0={0,-1,0};grip.socket.radius=.018f;
        // The support elbow stays left of the body. Approach the slide from
        // that side instead of making the wrist absorb the lateral reach.
        grip.socket.tilt=.18f;grip.socket.yaw=.10f;
        grip.fingers=handPreset(HP_WRAP);grip.fingers.thumbOut=.42f;
        grip.approach=.24f;grip.grasp=.43f;grip.release=.64f;grip.away=.81f;
    } else {
        // Side handles are part of the same translated action mesh used by
        // first- and third-person rendering. The MP7 rear catch is stationary.
        if(weapon!=7)grip.point.z+=slide;
        // These are grip orientations about the measured handle contact, not
        // offsets to the handle or its animation. Tilt lets the forearm enter
        // diagonally from the support side; yaw raises the fingers for high
        // receiver controls while leaving room beneath the palm for the cuff.
        grip.socket.tilt=.36f;
        if(weapon==7) {grip.socket.tilt=.34f;grip.socket.yaw=.18f;}
        else if(weapon==8) {grip.socket.tilt=.26f;grip.socket.yaw=.08f;}
        else if(weapon==W_SPECTRE) {grip.socket.tilt=.58f;grip.socket.yaw=.14f;}
        else if(weapon==W_BASTION) {grip.socket.tilt=.60f;grip.socket.yaw=.10f;}
        else if(weapon==W_THUNDER) grip.socket.tilt=.40f;
        else if(weapon==W_SANDSTORM) {grip.socket.tilt=.32f;grip.socket.yaw=.34f;}
        else if(weapon==W_THOMPSON) {grip.socket.tilt=.52f;grip.socket.yaw=.26f;}
        else if(weapon==W_MP40) {grip.socket.tilt=.56f;grip.socket.yaw=.10f;}
        else if(weapon==W_KESTREL) {grip.socket.tilt=.32f;grip.socket.yaw=.28f;}
        else if(weapon==W_TRIDENT) {grip.socket.tilt=.28f;grip.socket.yaw=.26f;}
        else if(weapon==W_ATLAS) {grip.socket.tilt=.68f;grip.socket.yaw=.43f;}
        grip.approach=.42f;grip.grasp=.56f;grip.release=.76f;grip.away=.93f;
        if(weapon==8&&classicAkAvailable()) {grip.approach=.34f;grip.grasp=.46f;grip.release=.68f;grip.away=.80f;}
        if(weapon==W_KESTREL||weapon==W_TRIDENT||weapon==W_ATLAS) {grip.approach=.25f;grip.grasp=.38f;grip.release=.66f;grip.away=.84f;}
        if(weapon==W_BASTION) {grip.approach=.27f;grip.grasp=.45f;grip.release=.69f;grip.away=.90f;}
    }
    return grip;
}

HandlingPoseSample handlingSample(const WeaponHandlingRuntime& r) {
    HandlingPoseSample sample;
    const HandlingHand* h[2]={r.throwHand.on?&r.throwHand:r.knifeHand.on?&r.knifeHand:&r.hands[0],r.throwHandL.on?&r.throwHandL:&r.hands[1]};
    Mat4 lower;
    if(r.holster&&r.holsterAge<.12f&&r.holsterWeapon>=0) {
        float t=clampf(r.holsterAge/.12f,0,1);t=t*t*(3-2*t);
        lower=Mat4::translation({.07f*t,-.64f*t,.06f*t})*Mat4::rotationX(.20f*t);
        h[0]=&r.holsterHands[0];h[1]=&r.holsterHands[1];
    }
    for(int side=0;side<2;side++) {sample.visible[side]=h[side]->on;sample.wrist[side]=lower*h[side]->glove;sample.fingers[side]=h[side]->pose;
        sample.arms[side]=r.armsInit?r.arms[side]:solveViewArm(side,sample.wrist[side]);sample.landmarks[side]=viewHandLandmarks(side,h[side]->pose,sample.wrist[side]);sample.contacts[side]=h[side]->contact;}
    return sample;
}
