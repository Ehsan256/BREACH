#include "weapon_presentation.h"
#include "game.h"
#include "armory_preview.h"

bool validWeaponPresentation(const WeaponPresentation& p) {
    return p.flags>=0&&p.flags<=1023&&p.camo>=0&&p.camo<=11&&p.phase>=0&&p.phase<RP_COUNT&&
        p.phaseU>=0&&p.phaseU<=1000&&p.shellCount>=0&&p.shellCount<=64&&p.actionU>=0&&p.actionU<=1000&&p.shot>=0;
}
GunMaterial gunMaterial(int weapon,int slot,bool action) {
    struct Def { int kind; float rough,metal; };
    static const Def table[WEAPON_COUNT][3]={
        {{0,.48f,.30f},{2,.78f,0},{4,.40f,.55f}},{{0,.50f,.35f},{2,.80f,0},{2,.80f,0}},
        {{5,.34f,.55f},{0,.55f,.25f},{4,.42f,.50f}},{{5,.30f,.60f},{2,.78f,0},{0,.50f,.25f}},
        {{7,.16f,.85f},{3,.85f,0},{0,.45f,.15f}},{{5,.34f,.55f},{2,.78f,0},{0,.55f,.20f}},
        {{0,.50f,.30f},{2,.78f,0},{4,.42f,.45f}},{{0,.46f,.30f},{2,.78f,0},{2,.76f,0}},
        {{5,.32f,.55f},{6,.35f,0},{0,.55f,.20f}},{{5,.24f,.85f},{3,.85f,0},{3,.80f,0}},
        {{4,.40f,.60f},{2,.78f,0},{0,.55f,.25f}},{{0,.48f,.50f},{2,.80f,0},{0,.55f,.25f}},
        {{5,.37f,.55f},{2,.78f,0},{0,.55f,.25f}},{{4,.44f,.55f},{2,.78f,0},{0,.50f,.35f}}
    };
    static Texture tex[8],normal[8];static bool built[8]={};
    weapon=clampInt(weapon,0,WEAPON_COUNT-1);slot=clampInt(slot,0,2);
    Def d=table[weapon][slot];
    if(isWorldWarWeapon(weapon))d=slot==1?Def{6,.50f,0}:Def{5,.43f,.60f};
    if(action&&weapon==9)d={1,.22f,.85f};
    if(!built[d.kind]){tex[d.kind]=genGunMaps(d.kind,512,&normal[d.kind]);built[d.kind]=true;}
    return {tex[d.kind].id,normal[d.kind].id,d.rough,d.metal};
}

bool Game::drawHeldWeaponPart(const Mat4& model,int id,const WeaponPresentation& pose,int attach) {
    if(id<WORLD_WEAPON_ID||id>=WORLD_WEAPON_ID+WEAPON_COUNT*WORLD_WEAPON_STRIDE)return false;
    const int wi=(id-WORLD_WEAPON_ID)/WORLD_WEAPON_STRIDE,slot=(id-WORLD_WEAPON_ID)%WORLD_WEAPON_STRIDE;
    int optic;bool suppress,grip;unpackAttach(attach,wi,optic,suppress,grip);
    auto config=pose.armoryConfigured&&pose.configuration.weapon==wi?pose.configuration:armory::fromLegacy(wi,optic,suppress,grip,pose.camo);
    drawArmoryWeaponPart(*this,sceneShader,model,config,slot,true);
    return true;
}
