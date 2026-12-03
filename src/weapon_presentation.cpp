#include "weapon_presentation.h"
#include "game.h"
#include "armory_preview.h"
#include "gfx_perf.h"
#include "material_loader.h"
#include "classic_ak.h"
#include "models_arsenal.h"
#include <cstdlib>

namespace { bool preparingGunMaterials = false;MatMaps arsenalFinishes[2][10];bool finishTried[2][10]={};int weaponMaterialQuality=1; }
void setGunMaterialQuality(int quality){weaponMaterialQuality=clampInt(quality,0,3);}

void releaseArsenalMaterials(){for(auto& tier:arsenalFinishes)for(auto& maps:tier)maps.destroy();for(auto& tier:finishTried)for(bool& tried:tier)tried=false;}

bool validWeaponPresentation(const WeaponPresentation& p) {
    return p.flags>=0&&p.flags<=(WP_SPARE_SIDEARM*2-1)&&p.camo>=0&&p.camo<=11&&p.phase>=0&&p.phase<RP_COUNT&&
        p.phaseU>=0&&p.phaseU<=1000&&p.shellCount>=0&&p.shellCount<=64&&p.actionU>=0&&p.actionU<=1000&&p.shot>=0;
}
int arsenalMaterialFinish(int number,int slot) {
    if(number<1||number>ARSENAL_SPEC_COUNT||slot<0||slot>2)return -1;
    if(slot==2)return 5; // rubber
    if(number>=51){if(slot==1)return number==52||number==62||number==68?6:3;return number==52||number==62||number==68?1:number==64?2:0;}
    if(slot==1)return number==6||number==19||number==25||number==27||number==41||number==43||number==46?6:3;
    return number==2||number==5||number==6||number==8||number==19||number==25||number==27||number==39||number==41||number==43||number==46?1:0;
}
GunMaterial gunMaterial(int weapon,int slot,bool action) {
    struct Def { int kind; float rough,metal; };
    static const Def table[WEAPON_COUNT][3]={
        {{0,.48f,.30f},{2,.78f,0},{4,.40f,.55f}},{{0,.50f,.35f},{2,.80f,0},{2,.80f,0}},
        {{5,.34f,.55f},{0,.55f,.25f},{4,.42f,.50f}},{{5,.30f,.60f},{2,.78f,0},{0,.50f,.25f}},
        {{7,.16f,.85f},{3,.85f,0},{0,.45f,.15f}},{{5,.34f,.55f},{2,.78f,0},{0,.55f,.20f}},
        {{0,.50f,.30f},{2,.78f,0},{4,.42f,.45f}},{{0,.46f,.30f},{2,.78f,0},{2,.76f,0}},
        {{5,.32f,.55f},{6,.35f,0},{0,.55f,.20f}},{{1,.18f,.92f},{3,.85f,0},{3,.80f,0}},
        {{4,.40f,.60f},{2,.78f,0},{0,.55f,.25f}},{{0,.48f,.50f},{2,.80f,0},{0,.55f,.25f}},
        {{5,.37f,.55f},{2,.78f,0},{0,.55f,.25f}},{{4,.44f,.55f},{2,.78f,0},{0,.50f,.35f}}
    };
    static Texture tex[13],normal[13];static bool built[13]={};static int preparedSize=0;
    const int textureSize=graphicsVeryLow()?128:512;
    if(preparedSize!=textureSize) {
        for(int kind=0;kind<13;kind++) {
            if(tex[kind].id)glDeleteTextures(1,&tex[kind].id);
            if(normal[kind].id)glDeleteTextures(1,&normal[kind].id);
            tex[kind]=Texture();normal[kind]=Texture();built[kind]=false;
        }
        preparedSize=textureSize;
    }
    weapon=clampInt(weapon,0,WEAPON_COUNT-1);slot=clampInt(slot,0,2);
    if(action&&isArsenalWeapon(weapon)&&isPumpWeapon(weapon))slot=1;
    if(weapon==8&&classicAkAvailable()) {
        // The original atlas already contains the gun's finish and highlights.
        // A subtle material response preserves its wood and blued-steel colours.
        const bool wood=slot==1&&!action;
        return {classicAkTexture(),0,wood?.76f:.53f,wood?0.f:.28f};
    }
    Def d=table[weapon][slot];
    if(weapon==W_RPG) {
        static const Def launcher[3]={{12,.63f,.42f},{8,.70f,0},{0,.69f,.22f}};
        d=launcher[slot];
    }
    if(isWorldWarWeapon(weapon)) {
        static const Def period[WW2_WEAPON_COUNT][3]={
            {{12,.62f,.42f},{8,.66f,0},{12,.65f,.40f}}, // Garand: phosphate steel / oiled walnut
            {{12,.53f,.55f},{8,.60f,0},{5,.55f,.55f}},  // Thompson: worn steel / dark walnut
            {{12,.56f,.50f},{11,.72f,0},{5,.50f,.55f}}, // M1911: parkerized / checkered walnut
            {{5,.43f,.65f},{9,.63f,0},{5,.49f,.60f}},   // Kar98: blued steel / laminated stock
            {{5,.52f,.58f},{10,.66f,0},{5,.57f,.50f}},  // MP40: blued steel / brown phenolic furniture
            {{5,.42f,.65f},{10,.68f,0},{5,.50f,.55f}}   // P38: blued steel / ribbed phenolic grips
        };
        d=period[weapon-W_GARAND][slot];
    }
    if(isEvolutionWeapon(weapon)) {
        // Reuse the prewarmed material maps: no new texture generation during
        // the kill-to-next-weapon transition. Mesh colour carries each finish.
        static const Def evolution[6][3]={
            {{5,.43f,.61f},{2,.77f,0},{0,.54f,.32f}}, // Kestrel: blued upper / charcoal polymer
            {{12,.57f,.47f},{2,.78f,0},{2,.73f,0}},  // Trident: phosphate / olive composite
            {{4,.44f,.64f},{2,.69f,.04f},{0,.58f,.30f}}, // Atlas: steel / FDE ceramic coating
            {{5,.34f,.70f},{8,.59f,0},{0,.62f,.24f}}, // Frontier: blued steel / oiled walnut
            {{5,.32f,.72f},{8,.57f,0},{0,.66f,.20f}}, // Coach: polished blue / walnut
            {{5,.29f,.76f},{11,.61f,0},{0,.56f,.30f}} // Marshal: blue / checkered walnut
        };
        d=evolution[weapon-W_KESTREL][slot];
        // Coach's hinged assembly includes both barrels and the wooden fore-end.
        // A neutral fine-grain finish retains the vertex-defined wood/steel distinction.
        if(action&&weapon==W_COACH)d={0,.53f,.17f};
    }
    // The fixed barrel/frame and reciprocating slide share stainless steel in
    // first person, armory previews and remote-player weapon rendering.
    if(action&&weapon==9)d={1,.14f,.96f};
    if(isArsenalWeapon(weapon)) {
        if(!graphicsVeryLow()&&weaponPbrShaderReady()) {
            const int number=arsenalWeaponSpec(weapon);
            const int finish=arsenalMaterialFinish(number,slot);
            int tier=weaponMaterialQuality<=0?1:0;auto& maps=arsenalFinishes[tier][finish];
            if(!finishTried[tier][finish]){finishTried[tier][finish]=true;loadWeaponFinish(finish,weaponMaterialQuality,maps);}
            if(maps.physical)return {maps.albedo.id,maps.normal.id,slot==2?.9f:slot==1?.8f:.5f,slot==0?.6f:0,maps.rough.id,true,maps.normalRG};
        }
        // Shared finish IDs, independent of roster size. The original five-row
        // table was indexed by every new weapon during fallback prewarming.
        static const Def fallback[]={
            {12,.48f,.60f},{5,.42f,.66f},{1,.25f,.80f},{2,.80f,0},{2,.80f,0},
            {3,.90f,0},{8,.60f,0},{0,.08f,0},{4,.55f,.25f},{0,.62f,.30f}
        };
        static_assert(sizeof(fallback)/sizeof(fallback[0])==10,"Every shared finish needs a procedural fallback");
        d=fallback[arsenalMaterialFinish(arsenalWeaponSpec(weapon),slot)];
    }
    if(!built[d.kind]) {
        const bool timing=getenv("MW4_PERF")!=nullptr||benchActive();
        LARGE_INTEGER start{},end{},frequency{};
        if(timing){QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&start);}
        tex[d.kind]=genGunMaps(d.kind,textureSize,&normal[d.kind]);built[d.kind]=true;
        if(timing) {
            QueryPerformanceCounter(&end);
            logLine("gun-material: phase=%s kind=%d generated=%.2f ms",preparingGunMaterials?"loading":"runtime",d.kind,
                    1000.0*(end.QuadPart-start.QuadPart)/frequency.QuadPart);
        }
    }
    return {tex[d.kind].id,normal[d.kind].id,d.rough,d.metal};
}

// Run with the loading screen visible and the GL context current. Visit the real
// weapon definitions; gunMaterial's shared-kind cache avoids duplicate textures.
void prepareGunMaterials() {
    GLint texture=0,unpack=4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpack);
    preparingGunMaterials=true;
    for(int weapon=0;weapon<WEAPON_COUNT;weapon++) {
        for(int slot=0;slot<3;slot++)gunMaterial(weapon,slot);
        gunMaterial(weapon,0,true);
    }
    preparingGunMaterials=false;
    glBindTexture(GL_TEXTURE_2D,texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT,unpack);
}

bool Game::drawHeldWeaponPart(const Mat4& model,int id,const WeaponPresentation& pose,int attach) {
    if(id<WORLD_WEAPON_ID||id>=WORLD_WEAPON_ID+WEAPON_COUNT*WORLD_WEAPON_STRIDE)return false;
    const int wi=(id-WORLD_WEAPON_ID)/WORLD_WEAPON_STRIDE,slot=(id-WORLD_WEAPON_ID)%WORLD_WEAPON_STRIDE;
    int optic;bool suppress,grip;unpackAttach(attach,wi,optic,suppress,grip);
    auto config=pose.armoryConfigured&&pose.configuration.weapon==wi?pose.configuration:armory::fromLegacy(wi,optic,suppress,grip,pose.camo);
    drawArmoryWeaponPart(*this,sceneShader,model,config,slot,true);
    return true;
}
