#include "pvp_evolution.h"
#include "pvp.h"
#include "game.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

// Every gun in play takes part except the finale's katana and the Flint-Knock.
bool pvpEvolutionGunEligible(int weapon) {
    // The Flint-Knock stays a loadout gun: its launch and one-ball reload
    // would change the ladder every other stage was balanced around.
    if(weapon<0||weapon>=WEAPON_COUNT||weapon==W_KATANA||weapon==W_FLINTKNOCK)return false;
    return !isHiddenWeapon(weapon);
}

namespace {
// Two shuffled baskets of 40: the first 40 guns are all different, a longer ladder brings some back.
std::array<int,PVP_EVOLUTION_MAX_STAGES> evolutionOrder(unsigned seed,int count=PVP_EVOLUTION_DEFAULT_GUNS) {
    count=pvpEvolutionGunCount(count);
    constexpr int BASKET=PVP_EVOLUTION_MAX_GUNS/2;
    std::array<int,PVP_EVOLUTION_MAX_STAGES> order;order.fill(W_KATANA);
    std::array<bool,WEAPON_COUNT> used{};
    for(int basket=0;basket<2;basket++) {
        std::array<int,WEAPON_COUNT> pool{};int n=0;
        for(int weapon=0;weapon<WEAPON_COUNT;weapon++)if(pvpEvolutionGunEligible(weapon))pool[n++]=weapon;
        // Independent deterministic streams; never consume combat/bot RNG.
        unsigned rng=(seed?seed:0x9e3779b9u)^(0x85ebca6bu*(basket+1));
        // Mix all seed bits before choosing a swap. Taking the low bits of
        // an LCG directly biased larger append-only IDs out of short baskets.
        auto draw=[&](){rng+=0x9e3779b9u;unsigned z=rng;
            z=(z^(z>>16))*0x21f0aaadu;z=(z^(z>>15))*0x735a2d97u;return z^(z>>15);};
        for(int i=n-1;i>0;i--)std::swap(pool[i],pool[draw()%unsigned(i+1)]);
        // Guns the match has not seen yet come first.
        std::stable_partition(pool.begin(),pool.begin()+n,[&](int weapon){return !used[weapon];});
        const int fresh=(int)std::count_if(pool.begin(),pool.begin()+n,[&](int weapon){return !used[weapon];});
        if(fresh<BASKET)for(int i=BASKET-1;i>0;i--)std::swap(pool[i],pool[draw()%unsigned(i+1)]);
        if(basket&&pool[0]==order[BASKET-1])std::swap(pool[0],pool[1]);
        for(int i=0;i<BASKET;i++){const int at=basket*BASKET+i;if(at<count)order[at]=pool[i];used[pool[i]]=true;}
    }
    return order;
}
}

int pvpEvolutionWeapon(int stage) {
    return pvpEvolutionWeapon(stage,0);
}
int pvpEvolutionWeapon(int stage,unsigned seed) {
    return pvpEvolutionWeapon(stage,seed,PVP_EVOLUTION_DEFAULT_GUNS);
}
int pvpEvolutionWeapon(int stage,unsigned seed,int count) {
    count=pvpEvolutionGunCount(count);
    static unsigned cachedSeed=0;static int cachedCount=0;
    static std::array<int,PVP_EVOLUTION_MAX_STAGES> cached{};
    if(cachedCount!=count||cachedSeed!=seed){cached=evolutionOrder(seed,count);cachedSeed=seed;cachedCount=count;}
    return cached[std::max(0,std::min(stage,pvpEvolutionStageCount(count)-1))];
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
bool pvpEvolutionValidStage(int stage) { return stage >= 0 && stage < PVP_EVOLUTION_MAX_STAGES; }
float pvpEvolutionDamageMultiplier(int weapon,float distance) {
    if(weapon==W_M320)return 3.f;
    if(weapon<0||weapon>=WEAPON_COUNT||WEAPONS[weapon].pellets<=1)return 1.f;
    // Smooth falloff avoids an abrupt lethality cliff at the close-range edge.
    return 5.f-4.f*smoothstepf(6.f,12.f,std::max(0.f,distance));
}
float pvpEvolutionKatanaDamage(PvpEvolutionRun& run,int attacker,int life,float now,float damage) {
    if(!std::isfinite(damage)||damage<=0)return 0;
    if(run.katanaBy==attacker&&run.katanaLife==life&&now>=run.katanaAt&&now-run.katanaAt<PVP_EVO_KATANA_REPEAT)return 0;
    run.katanaBy=attacker;run.katanaLife=life;run.katanaAt=now;
    return std::min(damage,PVP_EVO_KATANA_HIT);
}
int pvpEvolutionShuffleGun(unsigned seed,int serial,int player) {
    unsigned x=seed^(unsigned(serial)*0x9e3779b9u)^(unsigned(player)*0x85ebca6bu);
    int pick=W_M4;
    for(int tries=0;tries<64;tries++) {
        x+=0x9e3779b9u;unsigned z=x;z=(z^(z>>16))*0x21f0aaadu;z=(z^(z>>15))*0x735a2d97u;z^=z>>15;
        const int w=int(z%unsigned(WEAPON_COUNT));
        if(pvpEvolutionGunEligible(w)&&WEAPONS[w].kind==0){pick=w;break;}   // guns only: nobody is handed a launcher by surprise
    }
    return pick;
}
bool pvpEvolutionAcceptBurst(PvpEvolutionRun& run,int life,float now,int weapon) {
    if(run.burstLife!=life||run.burstAt<0){run.burstLife=life;run.burstTokens=3;run.burstAt=now;}
    const float cadence=weaponBurstCadence(weapon);
    run.burstTokens=std::min(3.f,run.burstTokens+std::max(0.f,now-run.burstAt)*cadence);
    run.burstAt=std::max(run.burstAt,now);
    if(run.burstTokens<1.f-.001f)return false;
    run.burstTokens=std::max(0.f,run.burstTokens-1.f);return true;
}
bool pvpEvolutionKatanaMarked(const PvpMatch& match,const PvpPlayer& player) {
    return match.active&&!match.over&&match.mode==PVP_EVOLUTION&&player.present&&
        player.alive&&player.health>0&&player.life>0&&player.evolutionStage==match.evolutionStageCount()-1;
}
