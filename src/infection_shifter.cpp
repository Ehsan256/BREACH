#include "game.h"
#include "armory_net.h"
#include "hud_layout.h"
#include "infection_shifter_view.h"
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
bool live(const PvpPlayer* p){return p&&p->present&&p->connected&&p->alive&&p->health>0;}
bool named(const std::string& name){return !name.empty()&&name!="PLAYER";}
}

InfectionShapeIllusion infectionShapeIllusion(const PvpMatch& match,int viewer) {
    InfectionShapeIllusion view;
    const auto* observer=match.find(viewer);
    if(!match.active||match.mode!=PVP_INFECTION||match.over||match.infection.phase!=INFECTION_ACTIVE||
       !live(observer)||observer->team!=INFECTION_SURVIVOR||match.infectionCount(INFECTION_SURVIVOR)!=1)return view;
    for(const auto& p:match.pl){
        const auto& s=p.infection.shape;
        if(!live(&p)||p.team!=INFECTION_INFECTED||p.infection.kind!=INFECTION_SHAPE_SHIFTER||
           !s.human||s.serial<=0||s.life!=p.life||s.target==viewer||s.name.empty())continue;
        const auto* identity=match.find(s.target);
        if(identity&&identity->team!=INFECTION_INFECTED)continue;
        // Several mimics still fabricate only one additional survivor. Keep a
        // stable choice on all peers; removing it lets another active mimic win.
        if(view&&(s.at>view.at||(s.at==view.at&&p.id>view.actor)))continue;
        view.actor=p.id;view.at=s.at;view.name=s.name;
        view.row=identity&&identity->present&&identity->connected?identity->id:p.id;
        // Reconnecting slots stay in the roster temporarily. Hide that stale
        // row when borrowing the caster's slot so the copied name occurs once.
        view.hiddenRow=identity&&!identity->connected?identity->id:0;
    }
    return view;
}

bool Game::infectionShapeHuman(int id) const {
    const auto* p=infectionOn()?pvpm.find(id):nullptr;
    return live(p)&&p->team==INFECTION_INFECTED&&p->infection.kind==INFECTION_SHAPE_SHIFTER&&
        p->infection.shape.serial>0&&p->infection.shape.life==p->life&&p->infection.shape.human;
}
bool Game::infectionShapePacified(int id) const {
    const auto* p=infectionOn()?pvpm.find(id):nullptr;
    if(!live(p)||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_SHAPE_SHIFTER)return false;
    const auto& s=p->infection.shape;
    return infectionShapeHuman(id)||(s.serial>0&&s.life==p->life&&pvpm.t<s.at+INFECTION_SHAPE_TRANSITION)||
        (id==pvpLocalId()&&infectionShapeControl.waiting&&gameTime-infectionShapeControl.sentAt<1.2f);
}
bool Game::infectionShapeDeceives(int observer,int id) const {
    const auto* viewer=infectionOn()?pvpm.find(observer):nullptr;
    return viewer&&viewer->team==INFECTION_SURVIVOR&&infectionShapeHuman(id);
}
std::string Game::infectionShapeName(int id) const {
    const auto* p=pvpm.find(id);if(!p)return {};
    const auto& s=p->infection.shape;
    if(named(s.name))return s.name;
    // An identity snapshot may precede the target's named roster packet. Use
    // only the captured source, never an unrelated player's identity.
    const auto* target=pvpm.find(s.target);
    if(target&&target->present&&target->connected&&target->life==s.targetLife){
        const auto* peer=net.findById(s.target);
        if(peer&&named(peer->name))return peer->name.substr(0,23);
        if(named(target->name))return target->name.substr(0,23);
    }
    return s.name;
}
bool Game::infectionShapeAction(int id,int epoch,int life,int request) {
    if(!net.isHost()||!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||epoch!=pvpm.epoch||request<1||request>1000000)return false;
    auto* p=pvpm.find(id);
    if(!live(p)||p->life!=life||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_SHAPE_SHIFTER)return false;
    auto& s=p->infection.shape;
    if(request<=s.request)return false;
    s.request=request;
    auto finish=[&](int result){s.result=result;infectionBroadcastState();return result==ISH_CHANGED;};
    if(s.serial>0&&pvpm.t<s.at+INFECTION_SHAPE_TRANSITION)return finish(ISH_BUSY);
    if(!s.human){
        const int survivors=pvpm.infectionCount(INFECTION_SURVIVOR);
        if(survivors==0)return finish(ISH_NO_HUMAN);
        const bool lastSurvivor=survivors==1;
        const PvpPlayer* target=nullptr;float closest=1e30f;
        for(const auto& candidate:pvpm.pl)if(candidate.present&&candidate.connected&&candidate.life>0&&net.findById(candidate.id)){
            if(lastSurvivor){
                if(candidate.team!=INFECTION_INFECTED||candidate.id==id)continue;
            }else if(!live(&candidate)||candidate.team!=INFECTION_SURVIVOR)continue;
            const float distance=length2(candidate.pos-p->pos);
            // A living infected's original operator is preferred; a respawning
            // teammate is also a valid identity. The sole human is never copied.
            if(!target||(live(&candidate)&&!live(target))||(live(&candidate)==live(target)&&
               (distance<closest||(distance==closest&&candidate.id<target->id)))){target=&candidate;closest=distance;}
        }
        if(lastSurvivor&&!target)target=p; // 1v1: use the mimic's own human identity.
        if(!target)return finish(ISH_NO_HUMAN);
        const auto* source=net.findById(target->id);if(!source)return finish(ISH_NO_HUMAN);
        const auto& human=*source;
        const int weapon=clampInt(human.weapon,0,WEAPON_COUNT-1);
        int optic=0;bool suppress=false,grip=false;unpackAttach(human.attach,weapon,optic,suppress,grip);
        s.weapon=human.armoryConfigured&&human.armoryConfig.weapon==weapon?human.armoryConfig:
            armory::fromLegacy(weapon,optic,suppress,grip,human.presentation.camo);
        armory::normalize(s.weapon);
        s.target=target->id;s.targetLife=target->life;s.skin=clampInt(human.skin,0,SKIN_COUNT-1);
        s.name=(named(human.name)?human.name:!target->name.empty()?target->name:human.name).substr(0,23);s.loadout=human.loadout;
        armory::Loadout kit;if(!netLoadoutDecode(s.loadout,kit))s.loadout.clear();
    }
    s.human=!s.human;s.life=life;s.at=pvpm.t;++s.serial;
    p->infection.nextStrike=std::max(p->infection.nextStrike,pvpm.t+INFECTION_SHAPE_TRANSITION);
    return finish(ISH_CHANGED);
}
void Game::infectionShapeInput() {
    const auto* p=pvpm.find(pvpLocalId());
    if(!live(p)||!infectionCanFight()||p->infection.kind!=INFECTION_SHAPE_SHIFTER||state!=ST_PLAY||wpnMenuOpen||showScores||msUi.open)return;
    auto& f=infectionShapeControl;
    if(f.epoch!=pvpm.epoch||f.life!=p->life){infectionShapeRestoreWeapon();f={};f.epoch=pvpm.epoch;f.life=p->life;}
    if(f.waiting&&gameTime-f.sentAt<1.2f)return;
    if(gameTime-f.sentAt<INFECTION_SHAPE_TRANSITION)return;
    f.request=std::max(f.request,p->infection.shape.request)+1;f.waiting=true;f.sentAt=gameTime;f.feedbackUntil=gameTime+1.4f;
    meleeTimer=infectionAttackCharge=throwTimer=vmFlash=0;infectionLunge=false;aiming=adsLatch=false;
    if(net.isHost())infectionShapeAction(p->id,pvpm.epoch,p->life,f.request);
    else net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" D "+std::to_string(f.request)+" 0 0");
}
void Game::infectionShapeRestoreWeapon() {
    auto& f=infectionShapeControl;
    if(f.savedWeapon>=0&&f.savedWeapon<WEAPON_COUNT){
        auto& w=weapons[f.savedWeapon];w.configuration=f.savedConfig;w.armoryConfigured=f.savedConfigured;
    }
    f.savedWeapon=-1;
}
void Game::infectionShapeUpdate() {
    auto& f=infectionShapeControl;
    if(!infectionOn()){infectionShapeRestoreWeapon();f={};return;}
    if(net.isHost())for(auto& p:pvpm.pl){
        auto& s=p.infection.shape;
        if(s.serial&&(!live(&p)||p.team!=INFECTION_INFECTED||p.infection.kind!=INFECTION_SHAPE_SHIFTER||s.life!=p.life)){
            s={};pvpSyncT=0;
        }
        else if(s.serial&&!named(s.name)){
            const auto name=infectionShapeName(p.id);
            if(named(name)){s.name=name;pvpSyncT=0;}
        }
    }
    const auto* p=pvpm.find(pvpLocalId());
    if(!p||f.epoch!=pvpm.epoch||f.life!=p->life){infectionShapeRestoreWeapon();f={};f.epoch=pvpm.epoch;f.life=p?p->life:0;}
    if(!live(p)||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_SHAPE_SHIFTER){infectionShapeRestoreWeapon();f.waiting=false;return;}
    const auto& s=p->infection.shape;
    if(f.waiting&&(s.request>=f.request||gameTime-f.sentAt>=1.2f))f.waiting=false;
    if(s.serial!=f.applied&&s.life==p->life){
        infectionShapeRestoreWeapon();
        f.applied=s.serial;
        curWeapon=lastWeapon=s.human?s.weapon.weapon:W_M4;
        if(s.human){
            auto& w=weapons[curWeapon];f.savedWeapon=curWeapon;f.savedConfig=w.configuration;f.savedConfigured=w.armoryConfigured;
            w.configuration=s.weapon;w.armoryConfigured=true;
        }
        auto& w=weapons[curWeapon];w.mag=w.reserve=0;w.reloading=false;w.cooldown=w.switchTimer=0;
        meleeTimer=infectionAttackCharge=throwTimer=vmFlash=0;infectionLunge=false;aiming=adsLatch=false;
        adsT=scopeFade=0;actQueue=ActionQueue();vm.poseValid=false;vm.inspectT=0;
        audio.play(SND_ENERGY,.32f,0,s.human?.72f:.52f);
    }
    if(infectionShapePacified(p->id)){
        meleeTimer=infectionAttackCharge=throwTimer=vmFlash=0;infectionLunge=false;
    }
}
void Game::infectionShapeHud() {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!live(p)||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_SHAPE_SHIFTER||pvpm.over)return;
    const auto& s=p->infection.shape;const auto& f=infectionShapeControl;
    std::string label;
    if(f.waiting)label="RESHAPING...";
    else if(s.serial&&pvpm.t<s.at+INFECTION_SHAPE_TRANSITION)label="REFORMING...";
    else if(gameTime<f.feedbackUntil&&s.result==ISH_NO_HUMAN)label="NO LIVING HUMAN TO COPY";
    else label=infectionShapeHuman(p->id)?"YOU ARE MIMICKING "+infectionShapeName(p->id):
        keyName(g_set.key[ACT_GRENADE])+(pvpm.infectionCount(INFECTION_SURVIVOR)==1?
            " / BORROW AN INFECTED'S HUMAN IDENTITY / UNLIMITED":" / COPY NEAREST LIVING HUMAN / UNLIMITED");
    const float u=hud720(float(width),float(height));
    hud.centered(fontSmall,width*.5f,height*.73f,hudFit(.35f*u,fontSmall.measure(label,.35f*u),width*.8f),{.95f,.34f,.37f,1},label);
    if(infectionShapeHuman(p->id))hud.centered(fontSmall,width*.5f,height*.73f+24*u,.29f*u,{.8f,.7f,.7f,1},
        keyName(g_set.key[ACT_GRENADE])+" REVEAL AND HUNT / DECOY CANNOT ATTACK / +20% SPEED");
}

void infectionShapeEncode(std::ostream& out,const InfectionShape& s) {
    out<<' '<<s.request;if(!s.request)return;
    out<<' '<<s.result<<' '<<s.serial;if(!s.serial)return;
    out<<' '<<s.life<<' '<<int(s.human)<<' '<<std::lround(s.at*1000)<<' '<<s.target<<' '<<s.targetLife<<' '<<s.skin
        <<' '<<netArmoryEncode(s.weapon)<<' '<<std::quoted(s.name)<<' '<<(s.loadout.empty()?"-":s.loadout);
}
bool infectionShapeDecode(std::istream& in,InfectionShape& s,int life,float now) {
    s={};if(!(in>>s.request)||s.request<0||s.request>1000000)return false;
    if(!s.request)return true;
    if(!(in>>s.result>>s.serial)||s.result<ISH_CHANGED||s.result>ISH_BUSY||s.serial<0||s.serial>s.request)return false;
    if(!s.serial)return s.result!=ISH_CHANGED;
    int active,at;std::string weapon;
    if(!(in>>s.life>>active>>at>>s.target>>s.targetLife>>s.skin>>weapon>>std::quoted(s.name)>>s.loadout)||
        s.life!=life||active<0||active>1||at<0||at>(now+.1f)*1000||s.target<1||s.target>1000000||s.targetLife<1||s.targetLife>1000000||
        s.skin<0||s.skin>=SKIN_COUNT||s.name.empty()||s.name.size()>23||weapon.size()!=ARMORY_NET_TOKEN_SIZE||!netArmoryDecode(weapon,s.weapon))return false;
    for(unsigned char c:s.name)if(c<32||c==127)return false;
    if(s.loadout=="-")s.loadout.clear();
    else {armory::Loadout kit;if(s.loadout.size()!=LOADOUT_NET_TOKEN_SIZE||!netLoadoutDecode(s.loadout,kit))return false;}
    s.human=active!=0;s.at=at*.001f;return true;
}
