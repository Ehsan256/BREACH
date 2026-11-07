#include "pvp_evolution.h"
#include "pvp.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

namespace {
std::array<int,PVP_EVOLUTION_STAGES> evolutionOrder(unsigned seed) {
    std::array<int,PVP_EVOLUTION_STAGES> order={{
        0,7,8,5,W_SPECTRE,W_BASTION,W_THUNDER,2,6,3,W_SANDSTORM,9,1,4
    }};
    if(seed)for(int i=PVP_EVOLUTION_STAGES-2;i>1;i--) {
        // A dedicated stream avoids changing combat spread, effects or bots.
        seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
        std::swap(order[i],order[1+seed%(unsigned)i]);
    }
    return order;
}
}

int pvpEvolutionWeapon(int stage) {
    return pvpEvolutionWeapon(stage,0);
}
int pvpEvolutionWeapon(int stage,unsigned seed) {
    return evolutionOrder(seed)[stage<0?0:stage>=PVP_EVOLUTION_STAGES?PVP_EVOLUTION_STAGES-1:stage];
}
unsigned pvpEvolutionNextSeed(unsigned previous) {
    static std::uint32_t serial=0;
    const auto stamp=(std::uint64_t)std::chrono::steady_clock::now().time_since_epoch().count();
    unsigned next=(unsigned)(stamp^(stamp>>32)^(++serial*0x9e3779b9u))&0x7fffffffu;
    if(!next)next=1;
    // A restart must actually change the order, even if two seeds collide.
    while(next==previous||evolutionOrder(next)==evolutionOrder(previous))next=next==0x7fffffffu?1:next+1;
    return next;
}
bool pvpEvolutionValidStage(int stage) { return stage >= 0 && stage < PVP_EVOLUTION_STAGES; }
bool pvpEvolutionKatanaMarked(const PvpMatch& match,const PvpPlayer& player) {
    return match.active&&!match.over&&match.mode==PVP_EVOLUTION&&player.present&&
        player.alive&&player.health>0&&player.life>0&&player.evolutionStage==PVP_EVOLUTION_STAGES-1;
}
