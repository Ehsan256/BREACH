#include "game.h"
#include "world_war.h"
#include "mapdef.h"
#include <algorithm>

int worldWarMapId() { const auto* m=mapDefByKey("saint_martin");return m?m->id:0; }
bool Game::worldWarOn() const { return pvpOn() && pvpm.mode==PVP_WW2; }
int Game::worldWarTeam() const {
    const auto* p=pvpm.find(pvpLocalId());
    return p&&worldWarOn()?p->team:std::max(0,net.preferredTeam());
}
int Game::weaponSlot(int row) const {
    if(huntOn()){const auto* p=hunt.find(pvpLocalId());if(!p||row<0||row>1)return -1;const auto kit=huntKit(hunt.hunter(p->id),p->klass);return row?kit.secondary:kit.primary;}
    return worldWarOn()?worldWarWeapon(worldWarTeam(),row):operatorWeaponRow(row,g_set.skin);
}
int Game::weaponRows() const { return huntOn()?2:worldWarOn()?3:STANDARD_WEAPON_COUNT+2; }
int Game::nextMatchWeapon(int w,int dir) const {
    if(huntOn())return w==weaponSlot(0)?weaponSlot(1):weaponSlot(0);
    if(!worldWarOn())return nextOperatorWeapon(w,dir,g_set.skin);
    int base=worldWarWeapon(worldWarTeam(),0);
    return base+((w-base+(dir<0?-1:1)+3)%3+3)%3;
}
void Game::worldWarLoadout(bool force) {
    if(!worldWarOn()){worldWarLife=worldWarEpoch=0;worldWarAppliedTeam=-1;return;}
    const auto* p=pvpm.find(pvpLocalId());if(!p||p->life<=0)return;
    // Repeated snapshots or opening a menu never refill ammunition.
    if(!force&&worldWarLife==p->life&&worldWarEpoch==pvpm.epoch&&worldWarAppliedTeam==p->team) {
        if(!worldWarCanUseWeapon(curWeapon,p->team)){curWeapon=lastWeapon=worldWarWeapon(p->team,0);cancelReload();actQueue=ActionQueue();vm.poseValid=false;}
        return;
    }
    worldWarLife=p->life;worldWarEpoch=pvpm.epoch;worldWarAppliedTeam=p->team;
    for(int i=0;i<WEAPON_COUNT;i++){
        weapons[i]=WeaponState();
        if(worldWarCanUseWeapon(i,p->team)){weapons[i].mag=WEAPONS[i].magSize;weapons[i].reserve=WEAPONS[i].startReserve;}
    }
    curWeapon=lastWeapon=worldWarWeapon(p->team,0);
    grenades=2;smokeGren=1;flashGren=0;grenadeType=GT_FRAG;pvpDroneCharges=0;
    aiming=adsLatch=false;adsT=scopeFade=0;actQueue=ActionQueue();wheelQueue=0;
    cooking=false;cookT=throwTimer=meleeTimer=0;
    wpnMenuOpen=wpnMenuSticky=false;upg.open=false;g_upgLocal=UpgLevels();
    vm.inspectT=vm.inspectBlend=vm.inspectBlendV=vm.inspectPoseT=vm.reloadBlend=0;
    vm.poseValid=false;bloom=vmKick=vmFlash=0;recoilShot=0;
}
