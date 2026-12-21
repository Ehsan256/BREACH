#include "game.h"
#include "pvp_evolution.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
std::string raceName(const std::string& name) {
    std::string clean;
    for(unsigned char c:name)if(c>=32&&c<127){clean.push_back((char)c);if(clean.size()==22)break;}
    return clean.empty()?"PLAYER":clean;
}
float raceTextHeight(const Font& font,const std::string& text,float scale) {
    float height=0;
    for(unsigned char c:text)if(c>=32&&c<=126)height=std::max(height,font.glyphs[c-32].h*scale);
    return height;
}
void raceRing(HUD& hud,float x,float y,float radius,float phase,float alpha,const Vec3& tint,float ui) {
    for(int i=0;i<40;i++) {
        if(i%10>6)continue;
        const float a=phase+i*2*PI/40,b=phase+(i+1)*2*PI/40;
        hud.line(x+std::cos(a)*radius,y+std::sin(a)*radius,x+std::cos(b)*radius,y+std::sin(b)*radius,2*ui,{tint.x,tint.y,tint.z,alpha});
    }
}
}

bool Game::pvpEvolutionOn() const { return pvpOn() && pvpm.mode==PVP_EVOLUTION; }
bool Game::pvpEvolutionAllowedWeapon(int weapon) const {
    if (infectionOn()) return infectionWeaponAllowed(weapon);
    if(christmasOn())return christmasWeaponAllowed(pvpLocalId(),weapon);
    if(rocketArenaOn())return weapon==RIOT_WEAPON;
    // Explicit offline screenshot fixtures inspect the exclusive roster using
    // the real update/render path; live matches still enforce assigned stages.
    if(demo&&!net.active()&&!pvpOn()&&!shotPath.empty()&&(isEvolutionWeapon(weapon)||isExpansionWeapon(weapon)))return true;
    if(juggernautOn()||deathRaceOn())return weapon>=0&&weapon<WEAPON_COUNT;
    if(huntOn())return huntWeaponAllowed(pvpLocalId(),weapon);
    if(worldWarOn())return worldWarCanUseWeapon(weapon,worldWarTeam());
    if(mutators::weaponMutatorOn(matchApplied,mutatorMode())&&!mutatorWeaponAllowed(weapon))return false;   // pistols/flint-knock mutator gate
    if(!pvpEvolutionOn())return operatorCanUseWeapon(weapon,g_set.skin);
    const auto* p=pvpm.find(pvpLocalId());
    return p && weapon==pvpm.evolutionWeapon(p->evolutionStage);
}
void Game::pvpEvolutionSyncLoadout(bool force) {
    if(!pvpEvolutionOn()){
        evolutionStageApplied=-1;evolutionEpochApplied=0;evolutionSeedApplied=0;evolutionPromoteT=0;
        evolutionPresentationEpoch=evolutionRewardSeen=0;evolutionPulseCycle=evolutionKatanaAlarmCycle=-1;evolutionVictorySeen=false;
        evolutionStagesSeen.clear();evolutionFinalistT=evolutionVictoryT=0;evolutionFinalistName.clear();return;
    }
    const auto* p=pvpm.find(pvpLocalId());if(!p)return;
    // All state comes from the authoritative match. A late join baselines the
    // existing events instead of replaying old promotions or finalist alarms.
    if(evolutionPresentationEpoch!=pvpm.epoch) {
        evolutionPresentationEpoch=pvpm.epoch;evolutionRewardSeen=p->evolution.event;
        evolutionStagesSeen.clear();evolutionFinalistT=evolutionVictoryT=0;evolutionFinalistName.clear();
        evolutionVictorySeen=pvpm.over;evolutionPulseCycle=evolutionKatanaAlarmCycle=-1;evolutionPromoteT=0;
        for(const auto& racer:pvpm.pl)if(racer.present)evolutionStagesSeen[racer.id]=racer.evolutionStage;
    }
    for(const auto& racer:pvpm.pl)if(racer.present) {
        auto seen=evolutionStagesSeen.find(racer.id);
        if(seen!=evolutionStagesSeen.end()&&seen->second<pvpm.evolutionStageCount()-1&&racer.evolutionStage==pvpm.evolutionStageCount()-1&&!pvpm.over) {
            evolutionFinalistName=racer.id==pvpLocalId()?"YOU":raceName(racer.name);
            evolutionFinalistT=gameTime+3.2f;
            audio.play(SND_KNIFE,.45f,0,.82f);audio.play(SND_POWERUP,.48f,0,.78f);
        }
        evolutionStagesSeen[racer.id]=racer.evolutionStage;
    }
    for(auto it=evolutionStagesSeen.begin();it!=evolutionStagesSeen.end();) {
        const auto* racer=pvpm.find(it->first);
        if(!racer||!racer->present)it=evolutionStagesSeen.erase(it);else ++it;
    }
    if(p->evolution.event>evolutionRewardSeen) {
        evolutionRewardSeen=p->evolution.event;
        // Reordered or delayed state can restore the race, but should not play
        // a stale reward sound over a different life or the results screen.
        if(!pvpm.over&&p->alive&&pvpm.t-p->evolution.eventAt<2.3f) {
            if(p->evolution.flags&PVP_EVO_BOUNTY)audio.play(SND_POWERUP,.52f,0,1.14f);
            else if(p->evolution.combo>1)audio.play(SND_UI,.38f,0,1.f+.06f*std::min(5,p->evolution.combo));
        }
    }
    if(pvpm.evolutionPulseActive()&&pvpm.evolutionLeader()==pvpLocalId()) {
        const int cycle=(int)(pvpm.t/PVP_EVOLUTION_PULSE_PERIOD);
        if(cycle!=evolutionPulseCycle){evolutionPulseCycle=cycle;audio.play(SND_UI_CLICK,.38f,0,.78f);}
    }
    // One nearby beacon per cadence keeps tied finalists from stacking alarms.
    // The match clock skips missed beats after a stall instead of replaying them.
    const PvpPlayer* alarm=nullptr;Vec3 alarmPos;float nearest=48.f*48.f;
    if(state==ST_PLAY&&p->alive&&p->health>0)for(const auto& racer:pvpm.pl) {
        if(!pvpEvolutionKatanaMarked(pvpm,racer))continue;
        const Vec3 pos=(racer.id==pvpLocalId()?player.pos:racer.pos)+Vec3(0,2.3f,0);
        const float distance=length2(pos-cameraPos());
        if(distance<nearest){nearest=distance;alarm=&racer;alarmPos=pos;}
    }
    if(alarm) {
        const int cycle=(int)(pvpm.t/1.2f);
        if(cycle>evolutionKatanaAlarmCycle) {
            evolutionKatanaAlarmCycle=cycle;
            audio.playAt(SND_UI,alarmPos,cameraPos(),cameraRight(),.62f,cycle%2?1.35f:1.05f);
        }
    }
    if(pvpm.over&&!evolutionVictorySeen) {
        evolutionVictorySeen=true;evolutionVictoryT=gameTime+2.4f;
        audio.play(SND_KNIFE,.62f,0,.72f);audio.play(SND_WAVE_CLEAR,.58f,0,1.08f);
    }
    const int stage=p->evolutionStage,weapon=pvpm.evolutionWeapon(stage);
    const bool sameRace=evolutionEpochApplied==pvpm.epoch&&evolutionSeedApplied==pvpm.evolutionSeed;
    if(!force&&sameRace&&evolutionStageApplied==stage){
        // Correct a stale selection without turning menu/settings changes into ammo refills.
        if(curWeapon!=weapon){curWeapon=lastWeapon=weapon;aiming=adsLatch=false;adsT=scopeFade=0;actQueue=ActionQueue();vm.poseValid=false;}
        return;
    }
    const bool promotion=sameRace&&evolutionStageApplied>=0&&stage>evolutionStageApplied&&!pvpm.over;
    const bool demotion=sameRace&&evolutionStageApplied>=0&&stage<evolutionStageApplied&&!pvpm.over;
    evolutionEpochApplied=pvpm.epoch;evolutionSeedApplied=pvpm.evolutionSeed;evolutionStageApplied=stage;
    for(auto& w:weapons){w=WeaponState();w.mag=w.reserve=0;}
    curWeapon=lastWeapon=weapon;
    auto& w=weapons[weapon];w.mag=WEAPONS[weapon].magSize;
    w.reserve=std::max(WEAPONS[weapon].startReserve,WEAPONS[weapon].magSize*3);
    w.switchTimer=promotion?.26f:0;
    grenades=flashGren=smokeGren=0;if(grenadeType!=GT_DECOY)grenadeType=GT_DRONE;
    cooking=false;cookT=throwTimer=meleeTimer=lungeT=lungeLeft=0;
    katanaDashT=0;katanaDashHits.clear();katanaChain=0;katanaChainT=0;
    aiming=adsLatch=false;adsT=scopeFade=0;actQueue=ActionQueue();wheelQueue=0;
    wpnMenuOpen=wpnMenuSticky=false;upg.open=false;g_upgLocal=UpgLevels();
    vm.inspectT=vm.inspectBlend=vm.inspectBlendV=vm.inspectPoseT=vm.reloadBlend=0;
    vm.poseValid=false;bloom=vmKick=vmFlash=0;recoilShot=0;sprintOutT=fireBufT=0;
    if(promotion){
        evolutionPromoteT=gameTime+2.3f;
        addFeed(stage==pvpm.evolutionStageCount()-1?"FINAL STAGE / KATANA KILL TO WIN":std::string("EVOLVED / ")+WEAPONS[weapon].name,{.44f,.92f,1});
        audio.play(SND_EQUIP,.65f);audio.play(SND_UI_CLICK,.5f);
    }
    if(demotion){
        // Melee and suicide demotions land on respawn; name the lost stage so
        // the weaker gun never reads as a loadout bug.
        addFeed(std::string("DEMOTED / ")+WEAPONS[weapon].name,{1,.45f,.4f});
        audio.play(SND_UI_CLICK,.5f,0,.7f);
    }
}
void Game::pvpEvolutionHud() {
    if(!pvpEvolutionOn())return;
    const auto* p=pvpm.find(pvpLocalId());if(!p)return;
    const float ui=hudUi((float)width,(float)height),cx=width*.5f;
    if(pvpm.over) {
        const float left=evolutionVictoryT-gameTime;if(left<=0)return;
        const float age=2.4f-left,alpha=clampf(left/.3f,0,1),arrival=1-std::exp(-age*8);
        const auto* winner=pvpm.find(pvpm.winnerPlayer);
        const bool won=pvpm.winnerPlayer==pvpLocalId();const Vec3 red(1,.22f,.25f);
        hud.rect(0,0,(float)width,(float)height,{.025f,.007f,.015f,.63f*alpha});
        const float cy=height*.43f,radius=(92+35*arrival)*ui;
        raceRing(hud,cx,cy,radius,age*.42f,.46f*alpha,red,ui);
        for(int side:{-1,1}) {
            const float dx=(70+150*arrival)*ui;
            hud.line(cx-side*dx,cy+side*85*ui,cx+side*dx,cy-side*85*ui,5*ui,{red.x,red.y,red.z,.58f*alpha});
            hud.line(cx-side*dx,cy+side*85*ui+6*ui,cx+side*dx,cy-side*85*ui+6*ui,ui,{1,.75f,.7f,.65f*alpha});
        }
        const std::string title=won?"YOU WIN":(winner?raceName(winner->name):"PLAYER")+" WINS";
        const std::string detail="THE KATANA SETTLES THE RACE";
        const float titleScale=hudFit(.84f*ui,fontBig.measure(title,.84f*ui),460*ui),titleY=cy-3*ui;
        const float detailY=titleY+raceTextHeight(fontBig,title,titleScale)+5*ui;
        const float panelBottom=detailY+raceTextHeight(fontSmall,detail,.31f*ui)+8*ui;
        hud.rect(cx-245*ui,cy-42*ui,490*ui,panelBottom-(cy-42*ui),{.035f,.012f,.022f,.94f*alpha});
        hud.centered(fontSmall,cx,cy-29*ui,.34f*ui,{1,.65f,.55f,alpha},"FINAL CUT / EVOLUTION COMPLETE");
        hud.centered(fontBig,cx,titleY,titleScale,{1,.91f,.86f,alpha},title);
        hud.centered(fontSmall,cx,detailY,.31f*ui,{1,.44f,.43f,alpha},detail);
        return;
    }
    const auto layout=hudLayout((float)width,(float)height);
    const float y=layout[HE_STATUS].y+66*ui,w=360*ui,x=cx-w*.5f;
    const bool final=p->evolutionStage==pvpm.evolutionStageCount()-1;
    const Vec4 accent=final?Vec4(1,.25f,.26f,1):Vec4(.35f,.88f,1,1),gold(1,.71f,.28f,1);
    const int leaderId=pvpm.evolutionLeader();const auto* leader=pvpm.find(leaderId);
    const bool pulse=pvpm.evolutionPulseActive(),comeback=!final&&pvpm.evolutionReloadScale(p->id)<1;
    const float comboLeft=std::max(0.f,p->evolution.comboUntil-pvpm.t);
    const bool combo=p->alive&&p->evolution.combo>1&&comboLeft>0;
    int best=0;for(const auto& racer:pvpm.pl)if(racer.present)best=std::max(best,racer.evolutionStage);
    hud.rect(x,y,w,80*ui,{.015f,.025f,.035f,.85f});hud.rect(x,y,3*ui,80*ui,accent);
    const int rotation=std::min(2,p->evolutionStage/pvpm.evolutionGunsPerRotation+1);
    const std::string title=(final?std::string("FINAL / "):"ROTATION "+std::to_string(rotation)+"/2  "+std::to_string(p->evolutionStage%pvpm.evolutionGunsPerRotation+1)+"/"+std::to_string(pvpm.evolutionGunsPerRotation)+"  ")+WEAPONS[pvpm.evolutionWeapon(p->evolutionStage)].name;
    const std::string next=final?"KATANA KILL WINS THE MATCH":std::string("NEXT: ")+WEAPONS[pvpm.evolutionWeapon(p->evolutionStage+1)].name;
    std::string race=best==p->evolutionStage?"AT THE FRONT":std::to_string(best-p->evolutionStage)+" STAGES TO THE FRONT";
    if(leader)race=leaderId==p->id?"YOU LEAD / WATCH YOUR BACK":"LEADER: "+raceName(leader->name)+" / +"+std::to_string(best-p->evolutionStage);
    if(pulse&&leader)race=leaderId==p->id?"BOUNTY PULSE / YOUR POSITION IS EXPOSED":"BOUNTY PULSE / LEADER MARKED ON RADAR";
    int finalists=0;for(const auto& racer:pvpm.pl)if(pvpEvolutionKatanaMarked(pvpm,racer))++finalists;
    if(pvpEvolutionKatanaMarked(pvpm,*p))race="WARNING DRONE / YOUR LOCATION IS EXPOSED";
    else if(finalists)race=finalists==1?"KATANA THREAT / FOLLOW THE RED RADAR MARK":"KATANA THREATS / FOLLOW THE RED RADAR MARKS";
    float tile=(w-24*ui)/pvpm.evolutionStageCount();
    for(int i=0;i<pvpm.evolutionStageCount();i++)hud.rect(x+12*ui+i*tile,y+69*ui,std::max(.5f*ui,tile-1.5f*ui),4*ui,i<=p->evolutionStage?accent:Vec4(.22f,.28f,.31f,.9f));
    // Evolution has no team list. Use that free side column for momentum so
    // the existing red elimination mark keeps its central banner space.
    const float extraX=layout[HE_TEAMMATES].x,extraY=layout[HE_TEAMMATES].y+16*ui,extraW=layout[HE_TEAMMATES].w;
    if(pvpm.evolutionRushScale(p->id)>1){
        const float remain=clampf(2.f-(pvpm.t-p->evolution.eventAt),0,2),a=clampf(remain/.25f,0,1);
        hud.rect(extraX,extraY+59*ui,extraW,30*ui,{.025f,.11f,.13f,.86f*a});
        hud.rect(extraX,extraY+87*ui,extraW*remain*.5f,2*ui,{.3f,.94f,1,a});
        hud.centered(fontSmall,extraX+extraW*.5f,extraY+65*ui,.31f*ui,{.5f,.96f,1,a},"PROMOTION RUSH  /  +20% SPEED");
        for(int i=0;i<8;i++){
            const float phase=std::fmod(gameTime*1.7f+i*.17f,1.f),yy=height*(.28f+i*.055f),len=(12+28*phase)*ui;
            hud.line(8*ui+len,yy,8*ui,yy+12*ui,1.5f*ui,{.35f,.9f,1,.26f*a*(1-phase)});
            hud.line(width-8*ui-len,yy,width-8*ui,yy+12*ui,1.5f*ui,{.35f,.9f,1,.26f*a*(1-phase)});
        }
    }
    if(combo||comeback) {
        hud.rect(extraX,extraY,extraW,50*ui,{.018f,.035f,.045f,.87f});
        if(combo)hud.rect(extraX,extraY+48*ui,extraW*clampf(comboLeft/PVP_EVOLUTION_COMBO_SECONDS,0,1),2*ui,accent);
        else hud.rect(extraX,extraY+48*ui,extraW,2*ui,gold);
    }
    hud.centered(fontSmall,cx,y+7*ui,hudFit(.38f*ui,fontSmall.measure(title,.38f*ui),w-24*ui),accent,title);
    hud.centered(fontSmall,cx,y+25*ui,hudFit(.29f*ui,fontSmall.measure(next,.29f*ui),w-24*ui),{.83f,.88f,.9f,1},next);
    hud.centered(fontSmall,cx,y+44*ui,hudFit(.29f*ui,fontSmall.measure(race,.29f*ui),w-24*ui),finalists?Vec4(1,.36f,.32f,1):pulse?gold:Vec4(.68f,.78f,.84f,1),race);
    if(combo||comeback) {
        const std::string line=combo?"MOMENTUM x"+std::to_string(p->evolution.combo):"COMEBACK ACTIVE";
        char detail[64];if(combo)std::snprintf(detail,sizeof detail,"CHAIN WINDOW  %.1fs",comboLeft);
        else std::snprintf(detail,sizeof detail,"RELOAD TIME -20%%");
        hud.centered(fontSmall,extraX+extraW*.5f,extraY+7*ui,.34f*ui,combo?accent:gold,line);
        hud.centered(fontSmall,extraX+extraW*.5f,extraY+27*ui,.27f*ui,{.79f,.87f,.9f,1},detail);
    }
    float left=evolutionPromoteT-gameTime;
    if(left>0&&state==ST_PLAY){
        float a=clampf(left/.35f,0,1),age=2.3f-left;
        float sy=height*.34f-8*ui*std::exp(-age*7),sw=350*ui;
        const bool bounty=p->evolution.flags&PVP_EVO_BOUNTY;
        const Vec4 flash=bounty?gold:accent;
        const int healed=(int)std::lround(p->evolution.heal);
        const std::string recovery=healed>0?"+"+std::to_string(healed)+" HEALTH / STAY IN THE FIGHT":"NEW WEAPON / KEEP MOVING";
        const std::string promotion=final?"FINAL EVOLUTION":bounty?"BOUNTY CLAIMED":"WEAPON EVOLVED";
        const float titleY=sy+7*ui,titleScale=.47f*ui;
        const float recoveryY=titleY+raceTextHeight(fontBig,promotion,titleScale)+2*ui;
        const float panelHeight=recoveryY-sy+raceTextHeight(fontSmall,recovery,.29f*ui)+6*ui;
        hud.rect(cx-sw*.5f,sy,sw,panelHeight,{.015f,.045f,.055f,.88f*a});
        hud.line(cx-sw*.5f,sy,cx+sw*.5f,sy,2*ui,{flash.x,flash.y,flash.z,a});
        hud.centered(fontBig,cx,titleY,titleScale,{flash.x,flash.y,flash.z,a},promotion);
        hud.centered(fontSmall,cx,recoveryY,.29f*ui,{.82f,.94f,.94f,a},recovery);
    }
    if(evolutionFinalistT>gameTime) {
        const float a=clampf((evolutionFinalistT-gameTime)/.35f,0,1),fy=height*.60f,fw=430*ui;
        hud.rect(cx-fw*.5f,fy,fw,53*ui,{.08f,.012f,.023f,.88f*a});
        hud.rect(cx-fw*.5f,fy,3*ui,53*ui,{1,.22f,.25f,a});
        const std::string warning=evolutionFinalistName=="YOU"?"YOUR KATANA / ONE KILL TO WIN":evolutionFinalistName+" HAS THE KATANA";
        hud.centered(fontSmall,cx,fy+8*ui,hudFit(.4f*ui,fontSmall.measure(warning,.4f*ui),fw-24*ui),{1,.58f,.51f,a},warning);
        hud.centered(fontSmall,cx,fy+31*ui,.29f*ui,{1,.88f,.84f,a},evolutionFinalistName=="YOU"?"WARNING DRONE / EVERYONE CAN TRACK YOU":"RED DRONE + RADAR MARK / KEEP YOUR DISTANCE");
    }
}
