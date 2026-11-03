#include "game.h"

void Game::combatPeerImpact(int id,const Vec3& source,float damage,bool head,bool killed) {
    if(damage<=0)return;
    // Offline bots and remote human meshes share the same reaction/ground fit.
    for(auto& e:enemies)if(e.pvpBotId==id) {
        combatActorImpact(e,source,damage,head,killed);e.alive=!killed;return;
    }
    if(id==pvpLocalId())return; // the local first-person hurt presentation owns this camera
    const auto* p=net.findById(id);if(!p)return;
    if(remoteGeneration!=net.generation){remoteAnimations.clear();remoteGeneration=net.generation;}
    auto& e=remoteAnimations[id];
    const int life=airLife(id);
    if(e.pvpBotLife!=life)e=Enemy();
    e.pvpBotLife=life;
    e.pos={p->rx,p->ry,p->rz};e.yaw=p->rYaw;e.alive=!killed;
    e.passive=true;e.operatorId=p->skin;e.operatorWeapon=p->weapon;e.worldWarFaction=worldWarOn()?p->team:-1;
    combatActorImpact(e,source,damage,head,killed);
}
