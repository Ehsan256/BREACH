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
    const float contact[]={-.064f,-.080f,-.069f,-.064f,-.041f,-.088f};
    return contact[clampInt(w-W_ARSENAL_LMG_01,0,5)];
}
const RightSock& rightSock(int w) {
    if (w == W_RPG) w = W_M320;   // RPG-7 shares the M320 launcher handling
    static RightSock t[WEAPON_COUNT];
    static bool init = false;
    if (!init) {
        init = true;
        const Vec3 n0(-1, 0, 0);
        for (int i = 0; i < WEAPON_COUNT; i++) t[i] = {Vec3(0.002f, -0.115f, -0.505f), {normalize(Vec3(0, 0.96f, -0.28f)), n0, 0.0f, 0.0f, 1.1f, HP_PISTOL}};
        t[W_M4].H = Vec3(0.002f, -0.115f, -0.505f);
        // Shared handgun grip (originally authored for the deleted G22): the Marshal and arsenal revolvers start from it.
        RightSock pistol = t[W_M4]; pistol.H = Vec3(0.002f, -0.092f, -0.182f); pistol.s.a = normalize(Vec3(0, 0.95f, -0.34f)); pistol.s.scale = 1.0f;
        t[W_M134].H = Vec3(0.014f, -0.178f, -0.495f); t[W_M134].s.a = normalize(Vec3(0, 0.97f, -0.25f)); t[W_M134].s.scale = 1.25f;
        t[W_M24].H = Vec3(0.002f, -0.098f, -0.438f); t[W_M24].s.a = normalize(Vec3(0, 0.975f, -0.22f));
        t[W_KATANA].H = Vec3(0.0f, 0.0f, KATANA_RIGHT_Z); t[W_KATANA].s = {Vec3(0, 0, -1), normalize(Vec3(0.78f, 0.55f, 0.0f)), 0.0f, 0.0f, 1.1f, HP_KATANA};
        t[W_SPAS].H = Vec3(0.002f, -0.110f, -0.395f);
        t[W_M320].H = Vec3(0.002f, -0.112f, -0.380f);
        t[W_MP7].H = Vec3(0.002f, -0.082f, -0.282f); t[W_MP7].s.a = normalize(Vec3(0, 0.96f, -0.20f)); t[W_MP7].s.scale = 1.0f;
        t[W_AK].H = Vec3(0.002f, -0.125f, -0.452f);
        t[W_DEAGLE].H = Vec3(0.002f, -0.092f, -0.182f); t[W_DEAGLE].s.a = normalize(Vec3(0, 0.95f, -0.34f)); t[W_DEAGLE].s.scale = 1.1f;
        t[W_GARAND]=t[W_KAR98]=t[W_M24];
        t[W_GARAND].H=t[W_KAR98].H={.002f,-.062f,-.425f};
        t[W_THOMPSON].H={.002f,-.118f,-.49f};t[W_MP40].H={.002f,-.12f,-.47f};
        t[W_KESTREL].H={0,-.10f,-.40f};
        t[W_TRIDENT].H={0,-.105f,-.53f};
        t[W_ATLAS].H={0,-.115f,-.43f};
        t[W_FRONTIER].H={0,-.075f,-.36f};
        t[W_COACH].H={0,-.080f,-.34f};
        t[W_MARSHAL]=pistol;t[W_MARSHAL].H={0,-.105f,-.19f};
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)if(isArsenalWeapon(w)){t[w]=t[W_M4];t[w].H=arsenalGeometry(arsenalWeaponSpec(w)).primaryGrip;}
        t[W_FLINTKNOCK]=pistol;t[W_FLINTKNOCK].H={0,-.105f,-.19f};
        t[W_VIPER9]=pistol;
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<ARSENAL_END;w++)if(isArsenalRevolver(w)) {
            t[w]=pistol;t[w].H=arsenalGeometry(arsenalWeaponSpec(w)).primaryGrip;t[w].s.a={0,1,0};t[w].s.radius=w==W_ARSENAL_RV_03?.035f:w==W_ARSENAL_RV_04?.024f:.027f;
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
        const HandSock pistol = {normalize(Vec3(0, 0.95f, -0.34f)), Vec3(1, 0, 0), 0.0f, 0.0f, 1.0f, HP_CUP};   // shared handgun support cup
        t[W_DEAGLE] = pistol; t[W_DEAGLE].scale = 1.1f;
        t[W_MARSHAL]=pistol;
        t[W_FLINTKNOCK]=pistol;
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)if(isArsenalHandgun(w)){t[w]=pistol;t[w].a=rightSock(w).s.a;}
        for(int w=W_ARSENAL_SP_01;w<=W_ARSENAL_SP_03;w++){t[w]={{0,std::cos(-.10f),std::sin(-.10f)},{1,0,0},0,0,1,HP_VGRIP};t[w].radius=.033f;}
        for(int w:{W_EXP_CHAINSAW,W_EXP_MANTICORE,W_EXP_FUSEBOX}){t[w]={{0,1,0},{1,0,0},0,0,1,HP_VGRIP};t[w].radius=.026f;}
        t[W_SKIPJACK]={{0,1,0},{1,0,0},0,0,1,HP_VGRIP};t[W_SKIPJACK].radius=.024f;
        t[W_EXP_DOORBREAKER].preset=t[W_EXP_SAWBUCK].preset=HP_PUMP;
        t[W_ARSENAL_SP_04]={{0,0,-1},{0,1,0},0,0,1,HP_WRAP};t[W_ARSENAL_SP_04].radius=.045f;
        t[W_SPAS].preset = HP_PUMP;
        t[W_ARSENAL_SG_01].preset=t[W_ARSENAL_SG_02].preset=HP_PUMP;
        t[W_ARSENAL_SG_05].preset=t[W_ARSENAL_SG_06].preset=HP_PUMP;
        t[W_ARSENAL_SG_03]={Vec3(0,1,0),Vec3(1,0,0),-.18f,0,1.1f,HP_VGRIP};
        t[W_M320] = {Vec3(0, 1, 0), Vec3(1, 0, 0), -0.35f, 0.0f, 1.1f, HP_VGRIP};
        t[W_MP7] = t[W_M320]; t[W_MP7].scale = 1.0f;
        t[W_KATANA] = {Vec3(0, 0, -1), normalize(Vec3(-0.6f, 0.8f, 0.0f)), 0.0f, 0.0f, 1.1f, HP_KATANA};
    }
    return t[clampInt(w, 0, WEAPON_COUNT - 1)];
}

Tune tuneFor(int w) {
    if (w == W_RPG) w = W_M320;   // RPG-7 shares the M320 launcher handling
    // ADS positions put the sight line on the view axis: x = 0, y = -(sight height * scale), z = eye relief - sight z * scale
    //   M4  3x ocular centre y 0.150, rear lens z -0.362        G22 top of front/rear sight y 0.0715, rear sight z -0.150
    //   M134 reflex axis y 0.225, rear window z -0.330              M24 scope axis y 0.125, ocular z -0.325
    Tune t{Vec3(0.345f, -0.33f, -0.63f), Vec3(0.0f, -0.1320f, 0.105f), 0.88f, 0.30f, -0.045f, 0.0f};
    if (w == W_M134) t = {Vec3(0.40f, -0.39f, -0.74f), Vec3(0.0f, -.225f*.99f, -.30f+.330f*.99f), .99f, 0.26f, -0.03f, 0.0f};
    else if (w == W_M24) t = {Vec3(0.35f, -0.33f, -0.66f), Vec3(0.0f, -0.1150f, 0.139f), 0.92f, 0.30f, -0.04f, 0.0f};
    // katana: two-handed ready stance, blade angled up and forward (about 40 deg up, tip slightly left of centre), edge down.
    // The model origin sits between the hands; pos is chosen so the pommel hand is low right and the tip clears the crosshair.
    else if (w == W_KATANA) t = {Vec3(0.25f, -0.36f, -0.46f), Vec3(0.25f, -0.36f, -0.46f), 1.0f, 0.20f, 0.12f, 0.70f};   // (Tune order: scale, rotY, rotZ, rotX)
    else if (w == W_SPAS) t = {Vec3(0.35f, -0.33f, -0.62f), Vec3(0.0f, -0.0730f, -0.054f), 0.88f, 0.30f, -0.04f, 0.0f};     // SPAS-12: post top y 0.082
    else if (w == W_M320) t = {Vec3(0.35f, -0.33f, -0.64f), Vec3(0.0f, -0.1134f, -0.040f), 0.90f, 0.30f, -0.04f, 0.0f};     // M320: leaf sight top y 0.126
    else if (w == W_MP7) t = {Vec3(0.30f, -0.295f, -0.50f), Vec3(0.0f, -0.0870f, -0.070f), 1.0f, 0.24f, -0.03f, 0.0f};      // MP7: enlarged red dot axis y 0.087
    else if (w == W_AK) t = {Vec3(0.345f, -0.33f, -0.63f), Vec3(0.0f, -0.0810f, 0.263f), 0.88f, 0.30f, -0.045f, 0.0f};    // AK-47: post top y 0.092
    else if (w == W_DEAGLE) t = {Vec3(.255f, -.278f, -.50f), Vec3(0, -.0935f, -.135f), 1.0f, .16f, -.045f, .015f}; // steel hand cannon; sight axis unchanged
    else if (w == W_FLINTKNOCK) t = {Vec3(.27f, -.285f, -.47f), Vec3(0, -.072f, -.14f), 1.0f, .18f, -.035f, .01f}; // flintlock: front post top y .072, rear notch z -.16
    else if (w == W_SPECTRE) t = {Vec3(.34f,-.33f,-.66f),Vec3(0,-.1305f,.110f),.90f,.30f,-.04f,0};
    else if (w == W_BASTION) t = {Vec3(.39f,-.36f,-.73f),Vec3(0,-.1305f,.110f),.90f,.28f,-.045f,0};
    else if (w == W_THUNDER) t = {Vec3(.36f,-.34f,-.65f),Vec3(0,-.1305f,.110f),.90f,.30f,-.04f,0};
    else if (w == W_SANDSTORM) t = {Vec3(.38f,-.35f,-.74f),Vec3(0,-.1326f,.110f),.78f,.27f,-.04f,0};
    if(isWorldWarWeapon(w)) {
        const auto sight=worldWarSight(w);
        float scale=w==W_THOMPSON?.70f:.88f;
        Vec3 ads(0,-sight.height*scale,-sight.eyeRelief-sight.rearZ*scale);
        t=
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
    // heavy guns
    // One physical size for the machine guns, precision rifles and rotary guns, close to the real ones. Shrinking
    // happens around the firing grip, so the gun keeps its place in the hand; hip is the extra offset of that grip.
    {
        struct HeavyTune {int weapon;float scale;Vec3 hip;float eye,sightZ,sightY;};
        // eye: distance from the eye to the rear of the sight; sightZ/sightY only for guns without arsenal geometry.
        static const HeavyTune heavy[]={
            {W_M134,.72f,{0,0,0},.30f,-.330f,.225f},{W_M24,.80f,{0,0,0},.16f,-.325f,.125f},
            {W_BASTION,.78f,{0,0,0},.26f,-.415f,.145f},{W_SANDSTORM,.66f,{0,0,-.06f},.16f,-.345f,.170f},
            {W_KAR98,.80f,{0,0,0},0,0,0},
            {W_ARSENAL_SR_01,.78f,{0,0,0},.25f},{W_ARSENAL_SR_02,.76f,{0,0,0},.25f},{W_ARSENAL_SR_04,.78f,{0,0,0},.25f},
            {W_ARSENAL_SR_05,.78f,{0,0,0},.25f},{W_ARSENAL_SR_06,.72f,{0,0,0},.25f},{W_EXP_BLACKFIN,.80f,{0,0,0},.25f},
            {W_ARSENAL_LMG_01,.75f,{0,0,0},.27f},{W_ARSENAL_LMG_02,.72f,{0,0,0},.27f},{W_ARSENAL_LMG_03,.80f,{0,.038f,-.030f},.27f},
            {W_ARSENAL_LMG_05,.75f,{0,.026f,0},.27f},{W_ARSENAL_LMG_06,.73f,{0,0,0},.27f},
            {W_ARSENAL_SP_02,.72f,{0,0,0},.27f},{W_ARSENAL_SP_04,.76f,{0,.044f,-.030f},.27f}};
        for(const auto& row:heavy)if(row.weapon==w) {
            t.hip+=rightSock(w).H*(t.scale-row.scale)+row.hip;
            if(isArsenalWeapon(w)) {
                const auto& g=arsenalGeometry(arsenalWeaponSpec(w));
                t.ads={0,-(g.opticRail.y+g.opticAxisHeight)*row.scale,-row.eye-(g.opticRail.z+g.opticRearOffset)*row.scale};
            } else if(isWorldWarWeapon(w)) {
                const auto sight=worldWarSight(w);t.ads={0,-sight.height*row.scale,-sight.eyeRelief-sight.rearZ*row.scale};
            } else t.ads={0,-row.sightY*row.scale,-row.eye-row.sightZ*row.scale};
            t.scale=row.scale;
        }
    }
    // light guns
    // Real sizes differ: pistols and submachine guns are clearly smaller than rifles. Shrinking happens around the
    // firing grip, so the gun keeps its place in the hand; hip is the extra offset of that grip.
    {
        struct LightTune {int weapon;float scale;Vec3 hip;float eye,sightZ,sightY;};
        // eye: distance from the eye to the rear of the sight; sightZ/sightY only for guns without arsenal geometry.
        static const LightTune light[]={
            {W_M4,.80f,{0,0,0},.24f,-.362f,.150f},{W_SPAS,.80f,{0,0,0},.30f,-.280f,.100f},
            {W_AK,.74f,{.008f,-.006f,-.025f},.28f,-.620f,.092f},{W_DEAGLE,.95f,{0,0,0},.31f,-.165f,.0935f},
            {W_SPECTRE,.80f,{0,0,0},.26f,-.415f,.145f},{W_THUNDER,.78f,{0,0,0},.26f,-.415f,.145f},
            {W_GARAND,.80f,{0,0,0},0,0,0},{W_MP40,.78f,{0,0,0},0,0,0},
            {W_TRIDENT,.74f,{-.005f,.012f,.010f},.14f,-.250f,.132f},{W_ATLAS,.76f,{0,0,0},.14f,-.340f,.108f},
            {W_FRONTIER,.82f,{0,0,0},.34f,-.550f,.068f},{W_COACH,.76f,{.01f,-.012f,-.045f},.32f,-.430f,.059f},
            {W_ARSENAL_AR_02,.80f,{-.008f,.018f,.018f},.25f},{W_ARSENAL_AR_03,.80f,{-.005f,.012f,.010f},.26f},{W_ARSENAL_AR_04,.80f,{-.008f,.018f,.018f},.25f},
            {W_ARSENAL_AR_06,.80f,{-.008f,.032f,.018f},.25f},{W_ARSENAL_AR_08,.78f,{-.008f,.018f,.018f},.25f},{W_ARSENAL_AR_09,.80f,{0,0,0},.25f},
            {W_ARSENAL_SMG_03,.82f,{-.012f,.034f,.025f},.25f},{W_ARSENAL_SMG_05,.74f,{-.012f,.034f,.025f},.25f},{W_ARSENAL_SMG_06,.78f,{-.012f,.034f,.025f},.25f},
            {W_ARSENAL_SG_02,.80f,{-.005f,.012f,.010f},.26f},{W_ARSENAL_SG_03,.76f,{0,0,0},.26f},{W_ARSENAL_SG_04,.74f,{-.005f,.012f,.010f},.26f},
            {W_ARSENAL_SG_05,.78f,{-.008f,.018f,.018f},.28f},{W_ARSENAL_SG_06,.74f,{-.008f,.018f,.018f},.26f},
            {W_ARSENAL_RV_03,.94f,{-.012f,.032f,.012f},.34f},{W_EXP_WHIRLWIND,.72f,{-.012f,.034f,.025f},.26f},{W_EXP_JACKHAMMER,.76f,{0,0,0},.26f}};
        for(const auto& row:light)if(row.weapon==w) {
            t.hip+=rightSock(w).H*(t.scale-row.scale)+row.hip;
            if(isArsenalWeapon(w)) {
                const auto& g=arsenalGeometry(arsenalWeaponSpec(w));const bool iron=weaponStockOptic(w)==OPT_IRON;
                const float height=iron?g.ironHeight:g.opticRail.y+g.opticAxisHeight;
                const float rear=iron?g.ironRearZ:g.opticRail.z+(arsenalWeaponSpec(w)==8?.070f:g.opticRearOffset);
                t.ads={0,-height*row.scale,-row.eye-rear*row.scale};
            } else if(isWorldWarWeapon(w)) {
                const auto sight=worldWarSight(w);t.ads={0,-sight.height*row.scale,-sight.eyeRelief-sight.rearZ*row.scale};
            } else t.ads={0,-row.sightY*row.scale,-row.eye-row.sightZ*row.scale};
            t.scale=row.scale;
        }
    }
    // new guns and launchers
    if (w == W_EXP_FUSEBOX) {   // a small single-shot: drawn smaller and lower right, sight line kept on the view axis
        const float k = .58f / t.scale;
        t.ads.y *= k; t.ads.z = (t.ads.z + .25f) * k - .25f; t.scale = .58f;
        t.hip += Vec3(.045f, -.03f, -.05f);
    }
    if (w == W_HELION) t.hip.y += .012f;   // keeps the firing hand in view
    // big, close framing (CoD / Battlefield style): gun pulled toward the camera and into the lower right; the ADS pose is untouched
    if (w == W_KATANA) t.hip.z += 0.05f;
    else t.hip += Vec3(-0.05f, (w == W_DEAGLE || w==W_MARSHAL||w==W_FLINTKNOCK||isArsenalHandgun(w)) ? 0.085f : 0.03f, 0.17f);
    return t;
}

const Geo& geoFor(int w) {
    if (w == W_RPG) w = W_M320;   // RPG-7 shares the M320 launcher handling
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
        // Shared handgun hand rig (authored for the deleted G22): Deagle, Marshal, arsenal revolvers and the
        // WWII slide reference copy it. Captured from the default before any weapon-specific edits.
        auto pistol = g[W_M4];
        // M4A1
        g[W_M4].hasMag = true;
        g[W_M4].seat = Vec3(0.0f, -0.155f, -0.600f);
        g[W_M4].grabP = Vec3(0.0f, -0.175f, -0.600f); g[W_M4].grabR = Vec3(-1.5708f, 0, 0);
        g[W_M4].reach = 1.05f;
        // shared handgun rig
        pistol.gripL = Vec3(-0.012f, -0.158f, -0.214f);
        pistol.muzzle = Vec3(0.0f, 0.0345f, -0.472f);
        pistol.eject = Vec3(0.026f, 0.047f, -0.285f);
        pistol.pistolHand = true; pistol.hasMag = true;
        pistol.seat = Vec3(0.0f, -0.127f, -0.1723f); pistol.seatTilt = -0.34f;
        pistol.grabP = pistol.gripL + Vec3(0.0f, -0.943f, 0.333f) * 0.045f; pistol.grabR = Vec3(0, 0, 0);
        pistol.reach = 0.70f;
        pistol.wristLocal = armP * (0.075f * 0.95f);
        pistol.sleeveLocal = slvP;
        pistol.cuffT = 0.060f * (0.95f / 1.22f);
        // M134
        // The modeled horizontal support grip spans -.60 .. -.82. Grip its
        // rear half instead of forcing the receiver into the camera to reach.
        g[W_M134].gripL = Vec3(0.0f, -0.125f, -0.615f);
        g[W_M134].muzzle = Vec3(0.0f, 0.0f, -1.335f);
        g[W_M134].eject = Vec3(0.05f, -0.10f, -0.50f);
        g[W_M134].hasMag = true;
        g[W_M134].seat = Vec3(0.0f, -0.205f, -0.43f);
        g[W_M134].grabP = Vec3(-0.117f, -0.205f, -0.43f); g[W_M134].grabR = Vec3(0, 0, 0);
        g[W_M134].reach = 1.15f;
        // M24
        g[W_M24].gripL = Vec3(0.0f, -0.034f, -0.78f);
        g[W_M24].muzzle = Vec3(0.0f, 0.022f, -1.275f);
        g[W_M24].eject = Vec3(0.035f, 0.024f, -0.49f);
        g[W_M24].hasMag = true; g[W_M24].roundsMag = true;
        g[W_M24].grabP = Vec3(-0.075f, 0.02f, -0.55f); g[W_M24].grabR = Vec3(0.0f, 1.5708f, 0.0f);
        g[W_M24].reach = 1.25f;
        // katana
        g[W_KATANA].gripL = Vec3(0.0f, 0.0f, KATANA_LEFT_Z);      // pommel hand, snug against the kashira
        g[W_KATANA].reach = 0.95f;
        // M4 bolt catch on the left receiver; handgun slide.
        g[W_M4].chargeP = Vec3(-0.052f, 0.018f, -0.550f);
        pistol.slideTravel = 0.036f; pistol.slideP = Vec3(-0.05f, 0.03f, -0.19f);
        // SPAS-12: left hand pumps the fore-end; shells (vmMag[5]) are loaded through the port under the receiver
        g[W_SPAS].gripL = Vec3(0.0f, -0.005f, -0.735f);
        g[W_SPAS].muzzle = Vec3(0.0f, 0.034f, -1.10f);
        g[W_SPAS].eject = Vec3(0.0385f, 0.028f, -0.42f);
        g[W_SPAS].hasMag = true; g[W_SPAS].roundsMag = true;
        g[W_SPAS].reach = 1.15f;
        // M320: foregrip on the break-open barrel, rounds go into the chamber just behind the hinge
        g[W_M320].gripL = Vec3(0.0f, -0.095f, -0.72f); g[W_M320].restR = Vec3(-1.5708f, 0, 0);
        g[W_M320].muzzle = Vec3(0.0f, 0.006f, -0.92f);
        g[W_M320].eject = Vec3(0.0f, 0.02f, -0.50f);
        g[W_M320].hasMag = true; g[W_M320].roundsMag = true;
        g[W_M320].grabP = Vec3(0.0f, 0.03f, -0.47f); g[W_M320].grabR = Vec3(0, 0, 0);
        g[W_M320].reach = 1.15f;
        // MP7: vertical foregrip, mag in the grip
        g[W_MP7].gripL = Vec3(0.0f, -0.075f, -0.50f); g[W_MP7].restR = Vec3(-1.5708f, 0, 0);
        g[W_MP7].muzzle = Vec3(0.0f, 0.010f, -0.76f);
        g[W_MP7].eject = Vec3(0.031f, 0.020f, -0.30f);
        g[W_MP7].hasMag = true;
        g[W_MP7].seat = Vec3(0.0f, -0.205f, -0.292f); g[W_MP7].seatTilt = -0.20f;
        g[W_MP7].grabP = Vec3(0.0f, -0.249f, -0.283f); g[W_MP7].grabR = Vec3(-1.7708f, 0, 0);
        g[W_MP7].chargeP = Vec3(0.0f, 0.075f, -0.23f);
        g[W_MP7].reach = 0.80f;
        // AK-47
        g[W_AK].gripL = Vec3(0.0f, 0.0f, -0.85f);
        g[W_AK].muzzle = Vec3(0.0f, 0.012f, -1.21f);
        g[W_AK].eject = Vec3(0.0405f, 0.020f, -0.46f);
        g[W_AK].hasMag = true;
        g[W_AK].seat = Vec3(0.0f, -0.165f, -0.580f);
        g[W_AK].grabP = Vec3(0.0f, -0.185f, -0.580f); g[W_AK].grabR = Vec3(-1.5708f, 0, 0);
        g[W_AK].chargeP = Vec3(0.02f, 0.10f, -0.45f);
        g[W_AK].reach = 1.10f;
        // Desert Eagle (shared handgun hand rig)
        g[W_DEAGLE].gripL = pistol.gripL;
        g[W_DEAGLE].muzzle = Vec3(0.0f, 0.0425f, -0.575f);
        g[W_DEAGLE].eject = Vec3(0.030f, 0.045f, -0.30f);
        g[W_DEAGLE].pistolHand = true; g[W_DEAGLE].hasMag = true;
        g[W_DEAGLE].seat = pistol.seat; g[W_DEAGLE].seatTilt = pistol.seatTilt;
        g[W_DEAGLE].grabP = pistol.grabP; g[W_DEAGLE].grabR = pistol.grabR;
        g[W_DEAGLE].reach = 0.75f;
        g[W_DEAGLE].wristLocal = pistol.wristLocal; g[W_DEAGLE].sleeveLocal = pistol.sleeveLocal; g[W_DEAGLE].cuffT = pistol.cuffT;
        for (int w = W_SPECTRE; w < MODERN_WEAPON_COUNT; w++) {
            g[w] = g[W_M4]; g[w].seat = signatureMagazineSeat(w);
            g[w].grabP = g[w].seat + Vec3(0,-.018f,0); g[w].grabR = Vec3(-1.5708f,0,0);
            g[w].chargeP = Vec3(.079f,.019f,-.54f);
            g[w].eject = Vec3(w==W_SPECTRE?.045f:.057f,.024f,-.54f);
        }
        g[W_SPECTRE].muzzle = Vec3(0,.010f,-1.393f); g[W_SPECTRE].reach = 1.20f;
        g[W_BASTION].muzzle = Vec3(0,.010f,-1.455f); g[W_BASTION].gripL = Vec3(0,-.018f,-.79f); g[W_BASTION].reach = 1.35f;
        g[W_THUNDER].muzzle = Vec3(0,.010f,-1.205f); g[W_THUNDER].gripL = Vec3(0,-.09f,-.90f); g[W_THUNDER].reach = 1.15f;
        g[W_SANDSTORM].muzzle = Vec3(0,.010f,-1.855f); g[W_SANDSTORM].gripL = Vec3(0,-.018f,-.98f); g[W_SANDSTORM].reach = 1.55f;
        for(int w=W_GARAND;w<W_GARAND+WW2_WEAPON_COUNT;w++) {
            g[w]=g[W_M4];
            g[w].muzzle={0,.012f,w==W_GARAND?-1.29f:w==W_KAR98?-1.34f:w==W_THOMPSON?-1.13f:-1.08f};
            // Use the rear of each actual supporting surface so its fixed
            // sight eye relief does not require an overextended support arm.
            g[w].gripL=Vec3(0,-.025f,w==W_MP40?-.62f:w==W_GARAND?-.65f:w==W_THOMPSON?-.755f:-.83f);
            g[w].eject=Vec3(.04f,.035f,-.52f);
            g[w].seat=Vec3(0,-.15f,w==W_MP40?-.70f:-.67f);
            g[w].grabP=g[w].seat;
            g[w].chargeP=w==W_THOMPSON?Vec3(.060f,.010f,-.57f):w==W_GARAND?Vec3(.048f,.020f,-.48f):Vec3(-.056f,.020f,-.50f);
            g[w].slideTravel=0;
            g[w].slideP=pistol.slideP;
            if(w==W_GARAND||w==W_KAR98){
                g[w].roundsMag=true;g[w].seat={};g[w].grabP={0,.09f,-.52f};g[w].grabR={};
            }
        }
        for(int w=W_KESTREL;w<=W_MARSHAL;w++) {
            g[w]=w==W_MARSHAL?pistol:g[W_M4];
            g[w].slideTravel=0;g[w].roundsMag=w>=W_FRONTIER;
            g[w].restR={};g[w].seatTilt=0;
        }
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)if(isArsenalWeapon(w)) {
            const auto& d=arsenalGeometry(arsenalWeaponSpec(w));g[w]=isArsenalHandgun(w)?pistol:g[W_M4];
            g[w].gripL=d.supportGrip;g[w].muzzle=d.muzzle;g[w].eject=d.eject;g[w].seat=d.magazineSeat;
            g[w].grabP=d.magazineSeat+Vec3(0,-.018f,0);g[w].chargeP=d.charge;g[w].reach=isArsenalHandgun(w)?.70f:1.05f;
            if(isArsenalRevolver(w)){g[w].seatTilt=0;g[w].grabP=d.magazineSeat+Vec3(-.105f,0,.08f);g[w].grabR={};g[w].slideTravel=0;}
            if(isSingleLoadLauncher(w)){g[w].roundsMag=true;g[w].grabP=d.magazineSeat;g[w].grabR={};g[w].reach=1.10f;}
            if(w==W_ARSENAL_SP_02)g[w].grabP=d.magazineSeat+Vec3(.062f,0,0);
            if(w==W_ARSENAL_SP_03)g[w].grabP=d.magazineSeat+Vec3(-.076f,0,0);
            if(w==W_ARSENAL_SP_04){g[w].grabP=d.magazineSeat+Vec3(-.050f,0,0);g[w].slideTravel=.006f;}
            if(isTubeFedShotgun(w)){g[w].roundsMag=true;g[w].grabP=d.magazineSeat;g[w].grabR={};}
            if(w==W_VIPER9){g[w].seatTilt=0;g[w].grabP=d.magazineSeat+Vec3(0,-.943f,.333f)*.060f;g[w].grabR={};g[w].slideTravel=.040f;}   // the mesh carries the rake
            if(w==W_SKIPJACK)g[w].grabP=d.magazineSeat+Vec3(-.034f,-.055f,0);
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
        g[W_ARSENAL_SP_04].gripL.z+=.05f;   // still on its fore-end block; lets the gun sit further from the eye
        for(int w=W_ARSENAL_LMG_01;w<=W_ARSENAL_LMG_06;w++) {
            const bool drum=w==W_ARSENAL_LMG_03;
            g[w].gripL.z+=drum?.05f:.15f;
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
        // Flint-Knock: pistol rig, support hand under the fore-stock, powder horn to the muzzle on reload
        g[W_FLINTKNOCK]=pistol;
        g[W_FLINTKNOCK].gripL={0,-.045f,-.44f};g[W_FLINTKNOCK].muzzle={0,.038f,-.62f};
        g[W_FLINTKNOCK].eject={.035f,.045f,-.24f};g[W_FLINTKNOCK].seat={};g[W_FLINTKNOCK].seatTilt=0;
        g[W_FLINTKNOCK].hasMag=true;g[W_FLINTKNOCK].roundsMag=true;
        g[W_FLINTKNOCK].grabP={0,.075f,-.60f};g[W_FLINTKNOCK].grabR={};g[W_FLINTKNOCK].reach=.80f;
        g[W_FLINTKNOCK].chargeP={.02f,.075f,-.20f};g[W_FLINTKNOCK].slideTravel=0;
        g[W_DEAGLE].slideTravel = 0.055f; g[W_DEAGLE].slideP = Vec3(-0.06f, 0.04f, -0.21f);
        g[W_DEAGLE].chargeP = Vec3(-.034f, -.006f, -.265f); // slide stop beneath the stationary barrel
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
            {0,-.075f,-.565f},{.012f,-.137f,-.532f},{0,-.082f,-.512f},{0,0,-.112f},{0,-.076f,-.468f},
            {0,-.074f,-.451f},{0,-.055f,-.350f},{0,-.077f,-.535f},{0,-.064f,-.268f},{0,-.073f,-.558f},
            {0,-.073f,-.558f},{0,-.073f,-.558f},{0,-.073f,-.558f},{0,-.080f,-.500f},{0,-.074f,-.555f},
            {0,-.080f,-.500f},{0,-.075f,-.534f},{0,-.074f,-.451f},{0,-.065f,-.472f},{0,-.07f,-.605f},
            {0,-.075f,-.507f},{0,-.072f,-.455f},{0,-.074f,-.435f},{0,-.068f,-.268f}};
        const float curl[WEAPON_COUNT]={.76f,.80f,.71f,.88f,.73f,.76f,.70f,.77f,.79f,.75f,.80f,.77f,.73f,.66f,.75f,.67f,.72f,.76f,.73f,.75f,.78f,.67f,.68f,.76f};
        const float support[WEAPON_COUNT]={.65f,.76f,.62f,.88f,.70f,.79f,.75f,.64f,.75f,.65f,.62f,.77f,.60f,.60f,.68f,.60f,.72f,.79f,.65f,.67f,.65f,.60f,.63f,.75f};
        for(int w=0;w<WEAPON_COUNT;w++) {
            auto& p=out[w];p.primary=rightSock(w);p.support=leftSock(w);p.geometry=geoFor(w);p.tune=tuneFor(w);
            const ClassicAkGeometry* classic=w==W_AK?classicAkGeometry():nullptr;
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
            p.primaryPose=handPreset(w==W_KATANA?HP_KATANA:HP_PISTOL);p.primaryPose.middle=gripCurl;p.primaryPose.ring=gripCurl+.035f;p.primaryPose.pinky=gripCurl+.065f;
            p.triggerPose=p.primaryPose;p.triggerPose.index=.42f;
            p.supportPose=handPreset(p.support.preset);p.supportPose.index=supportCurl;p.supportPose.middle=supportCurl+.02f;p.supportPose.ring=supportCurl+.04f;p.supportPose.pinky=supportCurl+.055f;
            p.magazinePose=handPreset(HP_PINCH);p.trigger=trigger[w];
            p.magazineSocket={{0,1,0},{1,0,0},0,0,1,HP_PINCH};
            p.magazineSocket.radius=p.geometry.pistolHand?.021f:.029f;
            p.magazineContact={0,-.018f,0};
            if(isArsenalRevolver(w)){p.magazineContact={0,0,.045f};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={0,1,0};p.magazineSocket.radius=.020f;p.magazinePose=handPreset(HP_CUP);}
            if(isSingleLoadLauncher(w)){p.magazineContact={};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={0,1,0};p.magazineSocket.radius=.035f;}
            if(w==W_ARSENAL_SP_02){p.magazineContact={.062f,0,0};p.magazineSocket.n0={-1,0,0};p.magazineSocket.radius=.035f;}
            if(w==W_ARSENAL_SP_03){p.magazineContact={-.076f,0,0};p.magazineSocket.radius=.032f;p.magazinePose=handPreset(HP_CUP);}
            if(w==W_ARSENAL_SP_04){p.magazineContact={-.050f,0,0};p.magazineSocket.radius=.027f;}
            if(w==W_VIPER9){p.magazineContact=Vec3(0,-.943f,.333f)*.060f;p.magazineSocket.a={0,.943f,-.333f};p.magazineSocket.radius=.018f;}
            if(w==W_SKIPJACK){p.magazineContact={-.034f,-.055f,0};p.magazineSocket.radius=.030f;}
            if(isArsenalLmg(w)) {
                p.magazineContact={lmgMagazineContactX(w),0,0};
                p.magazineSocket.radius=w==W_ARSENAL_LMG_03?.032f:.028f;
                if(w==W_ARSENAL_LMG_03)p.magazinePose=handPreset(HP_CUP);
            }
            if(isExpansionWeapon(w)&&isTopFedWeapon(w)){p.magazineContact={-.04f,.025f,0};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={-1,0,0};p.magazineSocket.radius=.025f;}
            if(w==W_EXP_LONGHORN){p.magazineContact={-.014f,.045f,0};p.magazineSocket.n0={-.752f,.659f,0};}
            if(classic){p.trigger=classic->trigger;p.magazineContact=classic->magazineContact;p.magazineSocket.radius=.020f;}
            if(w==W_M134){p.magazineContact={-.117f,0,0};p.magazineSocket.radius=.019f;}
            if(w==W_BASTION){p.magazineContact={-.065f,-.015f,0};p.magazineSocket.radius=.024f;}
            if(w==W_M24||isTubeFedShotgun(w)||w==W_M320){p.magazineContact={};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={0,1,0};p.magazineSocket.radius=w==W_M320?.022f:.014f;}
            if(w==W_GARAND||w==W_KAR98) {
                p.magazineContact={0,0,-.015f};p.magazineSocket.radius=.020f;
                // Lift the fingertips over the loading port with the wrist
                // below the clip, rather than the sleeve above the receiver.
                p.magazineSocket.tilt=.65f;
            }
            if(w>=W_FRONTIER&&w<=W_MARSHAL){p.magazineContact={0,0,.014f};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={0,1,0};p.magazineSocket.radius=w==W_FRONTIER?.010f:w==W_COACH?.030f:.032f;}
            if(w==W_FLINTKNOCK){p.magazineContact={0,0,.014f};p.magazineSocket.a={0,0,-1};p.magazineSocket.n0={0,1,0};p.magazineSocket.radius=.020f;
                p.trigger={0,-.068f,-.27f};p.primaryPose.middle=.76f;p.primaryPose.ring=.795f;p.primaryPose.pinky=.825f;
                p.supportPose.index=.75f;p.supportPose.middle=.77f;p.supportPose.ring=.79f;p.supportPose.pinky=.805f;}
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
                if(w==W_M134||w==W_BASTION) {
                    p.magazinePose=handPreset(HP_WRAP);p.magazinePose.thumb=.44f;
                    p.magazinePose.thumbOut=.31f;p.magazinePose.index=.51f;
                    p.magazinePose.middle=.56f;p.magazinePose.ring=.61f;p.magazinePose.pinky=.65f;
                }
            } else {
                p.magazinePose=handPreset(HP_PINCH);
                p.magazinePose.thumb=.46f;p.magazinePose.thumbOut=.24f;
                p.magazinePose.index=(w==W_M320||w==W_COACH)? .50f:.59f;
                p.magazinePose.middle=(w==W_M320||w==W_COACH)? .61f:.78f;
                p.magazinePose.ring=.87f;p.magazinePose.pinky=.91f;
                if(w==W_GARAND||w==W_KAR98) {p.magazinePose.index=.39f;p.magazinePose.middle=.53f;p.magazinePose.thumbOut=.32f;}
            }
            p.foregrip={0,-.080f,p.geometry.gripL.z};
            if(classic)p.foregrip=classic->support+Vec3(0,-.075f,0);
            p.mass=(w==W_M134||w==W_BASTION)?1.35f:(w==W_M24||w==W_SANDSTORM||w==W_GARAND||w==W_KAR98)?1.12f:p.geometry.pistolHand?.64f:1.f;
            if(w==W_DEAGLE)p.mass=.98f; // substantial steel frame, supported by both hands
            if(isEvolutionWeapon(w)){const float mass[]={.76f,.94f,1.22f,1.07f,1.10f,.80f};p.mass=mass[w-W_KESTREL];}
            if(isArsenalWeapon(w)) {
                const auto& d=arsenalGeometry(arsenalWeaponSpec(w));p.mass=d.mass;p.trigger=d.primaryGrip+Vec3(0,.04f,-.06f);
                if(isArsenalRevolver(w))p.trigger={0,-.052f,d.primaryGrip.z-.086f};
                if(isArsenalHeavy(w)&&!isExpansionWeapon(w))p.trigger={0,-.075f,d.primaryGrip.z-.088f};
            }
            // Bring the hip stance into human reach. ADS remains on the exact
            // modeled sight axis; framing does not change aim or projectile rays.
            if(w!=W_KATANA) {
                // Short guns already fit human reach. Long receivers need to
                // come closer, paired with a raised ready stance so the palms
                // and reload contacts remain in the gameplay viewport.
                p.tune.hip.z+=p.geometry.pistolHand?0.f:w==W_KESTREL?.25f:w==W_MP7?.12f:w==W_M320?.31f:w==W_SANDSTORM?.55f:w==W_M134?.39f:w==W_BASTION?.30f:.40f;
                p.tune.hip.y+=p.geometry.pistolHand?.025f:w==W_MP7?.035f:.13f;
            }
            // Palm depth differs from the receiver origin (especially the
            // deep M134 handle and long belt/sniper support spans). Individual
            // ready heights keep the firing hand visible without scaling it.
            const float readyLift[WEAPON_COUNT]={0,.13f,.07f,.16f,.07f,0,0,.13f,0,.06f,.13f,.08f,.18f,0,.07f,0,0};
            p.tune.hip.y+=readyLift[w];
            if(isExpansionWeapon(w)){
                const float lift[]={0,.075f,0,0,.025f,0,0,0,0,0,0,0,.09f,.145f,0,.09f,0,.135f,.165f,.04f};
                p.tune.hip.y+=lift[w-W_EXP_HARRIER];
            }
            if(w==W_ARSENAL_SG_05)p.tune.hip.y+=.025f;
            // The firing palm must remain in frame after the shorter arm rig
            // brings long receivers back toward the chest. Raise the shared
            // weapon root, preserving both hand contacts and the sight axis.
            p.tune.hip.y+=w==W_AK||w==W_SANDSTORM?.018f:
                w==W_GARAND?.055f:w==W_KAR98?.075f:w==W_ATLAS?.085f:
                w==W_FRONTIER?.125f:w==W_COACH?.20f:0.f;
            p.support.yaw=w==W_SPAS?-.08f:w==W_AK?.05f:w==W_BASTION?-.10f:0;
            // Angle the palm along the handle or fore-end while retaining
            // the measured finger contact and the operator's fixed hand size.
            if(w==W_M134)p.support.tilt=.30f;
            else if(w==W_THOMPSON)p.support.tilt=.65f;
            else if(w==W_MP40)p.support.tilt=.35f;
            if(w==W_THUNDER){p.support=leftSock(W_M320);p.support.scale=1;p.supportPose=handPreset(HP_VGRIP);}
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
            if(w==W_M24)p.boltContact={.090f,-.050f,.022f};
            else if(w==W_KAR98)p.boltContact={.075f,-.016f,-.49f};
            else p.boltContact=p.geometry.chargeP;
            if(w==W_RPG) {
                // Keep the established launcher feed/grasp, but locate it on
                // the RPG's actual front grip and long open-ended tube. The
                // M320 ADS origin put this rear exhaust behind the camera.
                p=out[W_M320];p.geometry.gripL={0,-.09f,-.64f};
                p.geometry.muzzle={0,.04f,-1.045f};p.foregrip={0,-.09f,-.64f};
                // The front grip and rear exhaust must both fit between the
                // fixed shoulder reach and camera near plane in full ADS.
                p.tune.scale=.55f;p.tune.ads={0,-.1315f*.55f,-.011f-.17f*.55f};
            }
            // Fit the trigger finger to this weapon's actual trigger rather
            // than pulling the same generic fist on every firearm.
            if(w!=W_KATANA) {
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
    if(weapon==W_M320||weapon==W_RPG){socket.yaw-=.20f;socket.tilt+=.40f;}
    else if(weapon==W_SPAS){socket.yaw-=.20f;}
    else if(weapon==W_AK){socket.yaw-=.50f;}
    // The bullpup magazine sits behind the firing grip. Reach across its
    // front edge so the fingers follow the left forearm instead of pointing
    // away from it throughout removal and insertion.
    else if(weapon==W_TRIDENT){socket.yaw-=1.40f;}
    else if(weapon==W_ATLAS){socket.yaw-=.50f;socket.tilt+=.35f;}
    else if(weapon==W_MARSHAL){socket.yaw+=.50f;socket.tilt+=.50f;}
    // Shell tubes, top magazines and the side drum: turn the palm around its
    // contact until the fingers follow the support forearm.
    else if(weapon==W_ARSENAL_SG_01)socket.yaw-=.13f;
    else if(weapon==W_ARSENAL_SG_03){socket.yaw-=1.f;socket.tilt+=.50f;}
    else if(weapon==W_EXP_HORNET)socket.tilt+=.80f;
    else if(weapon==W_EXP_LONGHORN){socket.yaw+=.38f;socket.tilt+=.88f;}
    else if(weapon==W_ARSENAL_SP_02)socket.yaw+=2.24f;
    else if(isArsenalRevolver(weapon))socket.tilt+=.38f;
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
    if(w==W_M24)return Mat4::translation({0,.022f,-.50f+bolt*.10f})*Mat4::rotationZ(turn*1.25f);
    if(w==W_KAR98)return Mat4::translation({0,0,bolt*.10f})*Mat4::translation({0,.03f,-.49f})*Mat4::rotationZ(turn*1.25f)*Mat4::translation({0,-.03f,.49f});
    if(isArsenalBoltAction(w)){const auto& d=arsenalGeometry(arsenalWeaponSpec(w));Vec3 pivot(0,.036f,d.charge.z);
        return Mat4::translation({0,0,bolt*.10f})*Mat4::translation(pivot)*Mat4::rotationZ(turn*1.25f)*Mat4::translation(-pivot);}
    if(w==W_SPAS)return Mat4::translation({0,0,-.62f+pump*.14f});
    if(isPumpWeapon(w))return Mat4::translation({0,0,pump*.14f});
    if(w==W_M320)return Mat4::translation({0,.004f,-.52f})*Mat4::rotationX(-turn*.55f);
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
    if(p.geometry.roundsMag||weapon==W_M134||weapon==W_KATANA)return grip;
    // For a left hand, +X across the handle with a downward palm makes its
    // fingers point forward (-Z). An upward palm reversed that direction,
    // forcing the wrist back through the forearm while racking the action.
    grip.on=true;grip.socket={{1,0,0},{0,-1,0},0,0,1,HP_BOLT};grip.socket.radius=.012f;
    grip.point=p.geometry.chargeP;
    if(weapon==W_M4||weapon==W_DEAGLE||weapon==W_VIPER9) {
        // These controls are fixed receiver catches, not moving bolt handles.
        // Fingers rise to the left-side catch from below the receiver. The
        // opposite longitudinal axis put the wrist above the gun and made
        // arm-reach fitting yank the receiver inward during the short tap.
        grip.socket.a={0,0,1};grip.socket.n0={1,0,0};grip.socket.tilt=-.55f;
        grip.fingers.thumb=.24f;grip.fingers.thumbOut=.35f;
        grip.fingers.index=.36f;grip.fingers.middle=.68f;
        grip.approach=.28f;grip.grasp=.58f;grip.release=.74f;grip.away=.95f;
    } else {
        // Side handles are part of the same translated action mesh used by
        // first- and third-person rendering. The MP7 rear catch is stationary,
        // and so is the Cyclone handle: its action part is the barrel cluster.
        if(weapon!=W_MP7&&weapon!=W_ARSENAL_SP_02)grip.point.z+=slide;
        // These are grip orientations about the measured handle contact, not
        // offsets to the handle or its animation. Tilt lets the forearm enter
        // diagonally from the support side; yaw raises the fingers for high
        // receiver controls while leaving room beneath the palm for the cuff.
        grip.socket.tilt=.36f;
        if(weapon==W_MP7) {grip.socket.tilt=.34f;grip.socket.yaw=.18f;}
        else if(weapon==W_AK) {grip.socket.tilt=.26f;grip.socket.yaw=.08f;}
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
        if(weapon==W_AK&&classicAkAvailable()) {grip.approach=.34f;grip.grasp=.46f;grip.release=.68f;grip.away=.80f;}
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
