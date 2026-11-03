#include "game.h"
#include "pvp_evolution.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>

bool Game::pvpEvolutionOn() const { return pvpOn() && pvpm.mode==PVP_EVOLUTION; }
bool Game::pvpEvolutionAllowedWeapon(int weapon) const {
    if(huntOn())return huntWeaponAllowed(pvpLocalId(),weapon);
    if(worldWarOn())return worldWarCanUseWeapon(weapon,worldWarTeam());
    if(!pvpEvolutionOn())return operatorCanUseWeapon(weapon,g_set.skin);
    const auto* p=pvpm.find(pvpLocalId());
    return p && weapon==pvpEvolutionWeapon(p->evolutionStage);
}
void Game::pvpEvolutionSyncLoadout(bool force) {
    if(!pvpEvolutionOn()){evolutionStageApplied=-1;evolutionEpochApplied=0;evolutionPromoteT=0;return;}
    const auto* p=pvpm.find(pvpLocalId());if(!p)return;
    const int stage=p->evolutionStage,weapon=pvpEvolutionWeapon(stage);
    if(!force&&evolutionEpochApplied==pvpm.epoch&&evolutionStageApplied==stage){
        // Correct a stale selection without turning menu/settings changes into ammo refills.
        if(curWeapon!=weapon){curWeapon=lastWeapon=weapon;aiming=adsLatch=false;adsT=scopeFade=0;actQueue=ActionQueue();vm.poseValid=false;}
        return;
    }
    const bool promotion=evolutionEpochApplied==pvpm.epoch&&evolutionStageApplied>=0&&stage>evolutionStageApplied;
    evolutionEpochApplied=pvpm.epoch;evolutionStageApplied=stage;
    for(auto& w:weapons){w=WeaponState();w.mag=w.reserve=0;}
    curWeapon=lastWeapon=weapon;
    auto& w=weapons[weapon];w.mag=WEAPONS[weapon].magSize;
    w.reserve=std::max(WEAPONS[weapon].startReserve,WEAPONS[weapon].magSize*3);
    w.switchTimer=promotion?.42f:0;
    grenades=flashGren=smokeGren=0;grenadeType=GT_DRONE;
    cooking=false;cookT=throwTimer=meleeTimer=lungeT=lungeLeft=0;
    katanaDashT=0;katanaDashHits.clear();katanaChain=0;katanaChainT=0;
    aiming=adsLatch=false;adsT=scopeFade=0;actQueue=ActionQueue();wheelQueue=0;
    wpnMenuOpen=wpnMenuSticky=false;upg.open=false;g_upgLocal=UpgLevels();
    vm.inspectT=vm.inspectBlend=vm.inspectBlendV=vm.inspectPoseT=vm.reloadBlend=0;
    vm.poseValid=false;bloom=vmKick=vmFlash=0;recoilShot=0;sprintOutT=fireBufT=0;
    if(promotion){
        evolutionPromoteT=gameTime+2.3f;
        addFeed(stage==PVP_EVOLUTION_STAGES-1?"FINAL STAGE / KATANA KILL TO WIN":std::string("EVOLVED / ")+WEAPONS[weapon].name,{.44f,.92f,1});
        audio.play(SND_EQUIP,.65f);audio.play(SND_UI_CLICK,.5f);
    }
}
void Game::pvpEvolutionHud() {
    if(!pvpEvolutionOn()||pvpm.over)return;
    const auto* p=pvpm.find(pvpLocalId());if(!p)return;
    float ui=hudUi((float)width,(float)height),cx=width*.5f;
    const auto layout=hudLayout((float)width,(float)height);
    float y=layout[HE_STATUS].y+66*ui,w=340*ui,x=cx-w*.5f;
    const bool final=p->evolutionStage==PVP_EVOLUTION_STAGES-1;
    Vec4 accent=final?Vec4(1,.25f,.26f,1):Vec4(.35f,.88f,1,1);
    hud.rect(x,y,w,58*ui,{.015f,.025f,.035f,.82f});
    hud.rect(x,y,3*ui,58*ui,accent);
    std::string title="STAGE "+std::to_string(p->evolutionStage+1)+" / "+std::to_string(PVP_EVOLUTION_STAGES)+"  "+WEAPONS[pvpEvolutionWeapon(p->evolutionStage)].name;
    float scale=hudFit(.38f*ui,fontSmall.measure(title,.38f*ui),w-24*ui);
    hud.centered(fontSmall,cx,y+7*ui,scale,accent,title);
    std::string next=final?"KATANA KILL WINS THE MATCH":std::string("NEXT: ")+WEAPONS[pvpEvolutionWeapon(p->evolutionStage+1)].name;
    hud.centered(fontSmall,cx,y+25*ui,.29f*ui,{.83f,.88f,.9f,1},next);
    float tile=(w-24*ui)/PVP_EVOLUTION_STAGES;
    for(int i=0;i<PVP_EVOLUTION_STAGES;i++)hud.rect(x+12*ui+i*tile,y+47*ui,tile-3*ui,4*ui,i<=p->evolutionStage?accent:Vec4(.22f,.28f,.31f,.9f));
    float left=evolutionPromoteT-gameTime;
    if(left>0&&state==ST_PLAY){
        float a=clampf(left/.35f,0,1),age=2.3f-left;
        float sy=height*.38f-8*ui*std::exp(-age*7),sw=320*ui;
        hud.rect(cx-sw*.5f,sy,sw,46*ui,{.015f,.045f,.055f,.88f*a});
        hud.line(cx-sw*.5f,sy,cx+sw*.5f,sy,2*ui,{accent.x,accent.y,accent.z,a});
        hud.centered(fontBig,cx,sy+8*ui,.47f*ui,{accent.x,accent.y,accent.z,a},final?"FINAL EVOLUTION":"WEAPON EVOLVED");
    }
}
