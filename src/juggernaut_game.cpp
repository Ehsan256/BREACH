#include "game.h"
#include "phase4.h"
#include <algorithm>

bool Game::juggernautOn() const { return pvpOn() && pvpm.mode==PVP_JUGGERNAUT; }
float Game::pvpMaxHealth(int id) const {
    if (infectionOn()) return pvpm.infectionHealth(id);
    if(christmasOn())return christmas.isSanta(id)?1000.f:100.f;
    if(newModeOn()&&pvpm.nmMaxHealth(id)>0)return pvpm.nmMaxHealth(id) * (matchApplied.partyLobby&&pvpm.find(id)?p4::handicapForMode({pvpm.find(id)->handicapHp,1,1},true).hp:1.f);
    { float base = juggernautOn() && id==pvpm.juggernautId ? (float)pvpm.juggernautHealth : huntMaxHealth(id);
      if (matchApplied.partyLobby) if (const auto* p = pvpm.find(id)) {
          const bool special = juggernautOn()||huntOn()||christmasOn()||deathRaceOn();
          base *= p4::handicapForMode({p->handicapHp,1,1}, special).hp;
      }
      return base; }
}
float Game::pvpMaxArmor(int id) const {
    if (infectionOn()) return 0;
    if(christmasOn())return 0;
    if(skyfallOn()||evolveOn())return 0;
    return juggernautOn() && id==pvpm.juggernautId ? PVP_JUGGERNAUT_ARMOR : huntMaxArmor(id);
}
void Game::juggernautUpdate(float dt) {
    (void)dt;
    if(!juggernautOn())return;
    const bool authority=!net.active()||net.isHost();
    const bool changed=juggernautAppliedEpoch!=pvpm.epoch||juggernautAppliedEvent!=pvpm.juggernautEvent;
    if(changed) {
        juggernautAppliedEpoch=pvpm.epoch;juggernautAppliedEvent=pvpm.juggernautEvent;
        // Role changes are not spawns: retain life, inventory, deployed equipment
        // and the current weapon. Only the authoritative match grants armor/HP.
        for(auto& p:pvpm.pl)if(p.present) {
            if(net.active()) {
                if(authority)net.setAssignedTeam(p.id,p.team);
                else net.applyPvpTeam(p.id,p.team);
            }
        }
        if(authority) {
            // Publish the role before its same-life health grant. PH also accepts
            // the mode ceiling so UDP reordering cannot discard boosted health.
            if(net.isHost()) {auto s=pvpm.snapshot();s.seq=++pvpSnapshotSeq;s.map=mapIndex;net.sendPvp(pvpEncodeState(s),true);}
            for(auto& p:pvpm.pl)if(p.present&&p.life>0)pvpSyncVitals(p.id);
            pvpSyncT=0;
        }
    }
    for(auto& e:enemies)if(e.pvpBotId) {
        const auto* p=pvpm.find(e.pvpBotId);
        e.juggernautArmor=e.alive&&p&&p->alive&&p->id==pvpm.juggernautId;
        e.juggernautIntegrity=p?clampf(p->health/std::max(1.f,(float)pvpm.juggernautHealth),0,1):0;
        if(p){e.health=p->health;e.maxHealth=pvpMaxHealth(p->id);}
    }
}
