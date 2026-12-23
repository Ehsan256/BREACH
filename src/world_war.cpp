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
    if (loadoutCarryActive()) { const auto held = loadoutWeapons(); return row >= 0 && row < (int)held.size() ? held[row] : -1; }
    if (infectionOn()) return row >= 0 && row < armory::GUN_SLOTS ? infectionGuns[row] : -1;
    if(rocketArenaOn())return row==0?RIOT_WEAPON:-1;
    if(christmasOn()&&christmas.stage!=CHRISTMAS_HUNT)return row==0?(christmas.stage==CHRISTMAS_SIEGE?W_M4:W_DEAGLE):-1;
    if(juggernautOn()||christmasOn()||deathRaceOn())return row>=0&&row<WEAPON_COUNT?row:-1;
    if(huntOn()){const auto* p=hunt.find(pvpLocalId());if(!p||row<0||row>1)return -1;const auto kit=huntKit(hunt.hunter(p->id),p->klass);return row?kit.secondary:kit.primary;}
    if(worldWarOn())return worldWarWeapon(worldWarTeam(),row);
    // rows 0..9 are the number keys, then any standard gun / RPG left without a key, then the signature
    if(row<0)return -1;
    if(row<10)return prog::g_prof.weaponKeys[row];
    auto assigned=[](int w){for(int key:prog::g_prof.weaponKeys)if(key==w)return true;return false;};
    int extra=row-10;
    for(int w=0;w<=STANDARD_WEAPON_COUNT;w++) {
        const int gun=w<STANDARD_WEAPON_COUNT?w:W_RPG;
        if(!assigned(gun)&&extra--==0)return gun;
    }
    const int signature=signatureWeapon(g_set.skin);
    return extra==0&&!assigned(signature)?signature:-1;
}
int Game::weaponRows() const {
    if (loadoutCarryActive()) return (int)loadoutWeapons().size();
    if (infectionOn()) return armory::GUN_SLOTS;
    if (rocketArenaOn()||(christmasOn()&&christmas.stage!=CHRISTMAS_HUNT)) return 1;
    if (juggernautOn()||christmasOn()||deathRaceOn()) return WEAPON_COUNT;
    if (huntOn()) return 2;
    if (worldWarOn()) return WW2_SLOTS;
    int rows=10;while(weaponSlot(rows)>=0)rows++;
    return rows;
}
int Game::nextMatchWeapon(int w,int dir) const {
    if(huntOn())return w==weaponSlot(0)?weaponSlot(1):weaponSlot(0);
    if(!worldWarOn()) {
        int row=0;for(int r=0;r<weaponRows();r++)if(weaponSlot(r)==w){row=r;break;}
        return weaponSlot((row+(dir<0?-1:1)+weaponRows())%weaponRows());
    }
    int base=worldWarWeapon(worldWarTeam(),0);
    return base+((w-base+(dir<0?-1:1)+WW2_SLOTS)%WW2_SLOTS+WW2_SLOTS)%WW2_SLOTS;
}
std::vector<int> Game::quickWeaponList() const {
    std::vector<int> out;
    auto add=[&](int w) {
        if(w<0||w>=WEAPON_COUNT)return;
        const auto* meta=armory::weaponMeta(w);
        if(wpnMenuCategory>=0&&(!meta||int(meta->category)!=wpnMenuCategory))return;
        if(std::find(out.begin(),out.end(),w)==out.end())out.push_back(w);
    };
    for(int row=0;row<weaponRows();row++)add(weaponSlot(row));
    if(!loadoutCarryActive()&&!christmasOn()&&!huntOn()&&!worldWarOn()&&!rocketArenaOn()&&!pvpEvolutionOn()&&gameMode!=MODE_EXTRACTION) {
        add(curWeapon);add(lastWeapon);
        for(int w=0;w<WEAPON_COUNT;w++)if(weapons[w].armoryConfigured)add(w);
    }
    return out;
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
