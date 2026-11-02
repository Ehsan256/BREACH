#include "weapon_presentation.h"
#include "game.h"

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
    static Texture tex[13],normal[13];static bool built[13]={};
    weapon=clampInt(weapon,0,WEAPON_COUNT-1);slot=clampInt(slot,0,2);
    Def d=table[weapon][slot];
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
    if(action&&weapon==9)d={1,.22f,.85f};
    if(!built[d.kind]){tex[d.kind]=genGunMaps(d.kind,512,&normal[d.kind]);built[d.kind]=true;}
    return {tex[d.kind].id,normal[d.kind].id,d.rough,d.metal};
}

GLuint camoTextureId(int c);
bool Game::drawHeldWeaponPart(const Mat4& model,int id,const WeaponPresentation& pose,int attach) {
    if(id<WORLD_WEAPON_ID||id>=WORLD_WEAPON_ID+WEAPON_COUNT*WORLD_WEAPON_STRIDE)return false;
    if(!vm.extrasBuilt)buildViewmodelExtras();
    const int wi=(id-WORLD_WEAPON_ID)/WORLD_WEAPON_STRIDE,slot=(id-WORLD_WEAPON_ID)%WORLD_WEAPON_STRIDE;
    GunMaterial material=gunMaterial(wi,slot==3?2:slot>=4?0:slot,slot>=4);
    GLuint camo=slot<3&&!isWorldWarWeapon(wi)?camoTextureId(pose.camo):0;
    sceneShader.setMat4("uModel",model);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1i("uUseTex",1);sceneShader.set1i("uUseNormal",material.normal?1:0);sceneShader.set1i("uUseRough",0);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,camo?camo:material.albedo);
    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,material.normal);
    sceneShader.set3f("uBaseColor",{1,1,1});sceneShader.set1f("uRoughness",material.rough);sceneShader.set1f("uSpecular",.25f+.5f*material.metal);
    if(slot<3)vmGun[wi][slot].draw();else if(slot==3)vmMag[wi].draw();else if(slot==4)vmExtra[wi].draw();else vmBastionCover.draw();
    if(slot==0) {
        if(!vm.attBuilt)buildAttachmentMeshes();
        int optic;bool suppress,grip;unpackAttach(attach,wi,optic,suppress,grip);
        auto draw=[&](const Mesh& mesh,const Vec3& offset,float rough){
            sceneShader.setMat4("uModel",model*Mat4::translation(offset));
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texMetal.id);
            sceneShader.set1i("uUseNormal",0);sceneShader.set1f("uRoughness",rough);
            sceneShader.set1f("uSpecular",.25f);mesh.draw();
        };
        if(vm.attOk[wi]&&optic!=weaponStockOptic(wi)&&(optic==OPT_REDDOT||optic==OPT_ACOG))draw(vm.attOptic[optic==OPT_REDDOT?0:1],vm.attMountP[wi],.45f);
        if(suppress)draw(vm.attSupp,vm.attMuzzleP[wi],.4f);
        if(grip)draw(vm.attGrip,vm.attGripP[wi],.65f);
    }
    return true;
}
