#include "pvp_evolution.h"
#include "pvp.h"
#include "game.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

bool pvpEvolutionHardStage(int weapon) {
    if(weapon<0||weapon>=WEAPON_COUNT||weapon==W_KATANA)return false;
    const WeaponDef& d=WEAPONS[weapon];
    // Launchers need an armed blast, shotguns need point-blank range and bolt
    // snipers need a scoped hit: all three stall a small group when clustered.
    // The Flint-Knock is hard by hand: one ball per 1.65 s reload, and every
    // shot throws the shooter, so it stalls a race exactly like the others.
    return weapon==W_FLINTKNOCK||d.kind==2||d.pellets>1||(d.rpm<=65.f&&d.damage>=80.f);
}

namespace {
// Can the remaining hard/easy guns still fill the rest of a rotation without
// a hard opener (first two slots), adjacent hard stages, or a hard closer?
// Memoized on (hard,easy,prevHard); the slot index follows from the counts.
bool evolutionShapeFeasible(int hard,int easy,int count,bool prevHard,signed char memo[41][41][2]) {
    const int pos=count-hard-easy;
    if(pos==count)return hard==0&&easy==0;
    if(hard<0||easy<0||hard>40||easy>40)return false;
    signed char& seen=memo[hard][easy][prevHard?1:0];
    if(seen>=0)return seen!=0;
    bool ok=false;
    if(easy>0&&evolutionShapeFeasible(hard,easy-1,count,false,memo))ok=true;
    else if(hard>0&&pos>=2&&pos<count-1&&!prevHard&&
            evolutionShapeFeasible(hard-1,easy,count,true,memo))ok=true;
    seen=ok?1:0;
    return ok;
}
std::array<int,PVP_EVOLUTION_MAX_STAGES> evolutionOrder(unsigned seed,int count=20) {
    count=pvpEvolutionGunCount(count);
    std::array<int,PVP_EVOLUTION_MAX_STAGES> order;order.fill(W_KATANA);
    // Caps keep the expected mix (6 launchers / 28 hard guns in an 87-gun
    // pool) while removing the clustered tails: at 20 guns an unshaped draw
    // averages 1.4 launchers but reaches 3+ in ~14% of rotations.
    const int launcherCap=count/10; // 10->1, 20->2, 30->3, 40->4
    const int hardCap=(count+2)/3; // 10->4, 20->7, 30->10, 40->14
    for(int rotation=0;rotation<PVP_EVOLUTION_ROTATIONS;rotation++) {
        std::array<int,WEAPON_COUNT-1> pool{};int n=0;
        for(int weapon=0;weapon<WEAPON_COUNT;weapon++)if(weapon!=W_KATANA)pool[n++]=weapon;
        // Independent deterministic streams; never consume combat/bot RNG.
        unsigned rng=(seed?seed:0x9e3779b9u)^(0x85ebca6bu*(rotation+1));
        // Mix all seed bits before choosing a swap. Taking the low bits of
        // an LCG directly biased larger append-only IDs out of short baskets.
        auto draw=[&](){rng+=0x9e3779b9u;unsigned z=rng;
            z=(z^(z>>16))*0x21f0aaadu;z=(z^(z>>15))*0x735a2d97u;return z^(z>>15);};
        for(int i=n-1;i>0;i--)std::swap(pool[i],pool[draw()%unsigned(i+1)]);
        // Repair the basket (first `count` of the shuffle) against the caps by
        // swapping excess guns with the earliest suitable gun outside it. The
        // shuffle order still decides which specific guns survive.
        auto basketCount=[&](bool launchers){
            int total=0;
            for(int i=0;i<count;i++)total+=launchers?WEAPONS[pool[i]].kind==2:pvpEvolutionHardStage(pool[i]);
            return total;
        };
        for(int pass=0;pass<2;pass++) {
            const bool launchers=pass==0;
            while(basketCount(launchers)>(launchers?launcherCap:hardCap)) {
                int excess=-1,spare=-1;
                for(int i=count-1;i>=0;i--)
                    if(launchers?WEAPONS[pool[i]].kind==2:pvpEvolutionHardStage(pool[i])){excess=i;break;}
                for(int i=count;i<n;i++)if(!pvpEvolutionHardStage(pool[i])){spare=i;break;}
                if(excess<0||spare<0)break;
                std::swap(pool[excess],pool[spare]);
            }
        }
        // Order the basket greedily in shuffled order, taking the earliest gun
        // whose category still lets the rest of the rotation be shaped. The
        // rotation boundary also never repeats the previous rotation's closer.
        std::array<int,40> basket{};std::array<bool,40> used{};
        for(int i=0;i<count;i++)basket[i]=pool[i];
        int hardLeft=basketCount(false),easyLeft=count-hardLeft;
        bool prevHard=false;
        signed char shapeMemo[41][41][2];
        for(auto& byEasy:shapeMemo)for(auto& byPrev:byEasy)byPrev[0]=byPrev[1]=-1;
        for(int pos=0;pos<count;pos++) {
            int pick=-1;
            for(int i=0;i<count&&pick<0;i++) {
                if(used[i])continue;
                if(rotation&&pos==0&&basket[i]==order[rotation*count-1])continue;
                const bool hard=pvpEvolutionHardStage(basket[i]);
                if(evolutionShapeFeasible(hardLeft-(hard?1:0),easyLeft-(hard?0:1),count,hard,shapeMemo)&&
                   (!hard||(pos>=2&&pos<count-1&&!prevHard)))pick=i;
            }
            if(pick<0)for(int i=0;i<count;i++)if(!used[i]){pick=i;break;} // unreachable with the caps above
            used[pick]=true;
            const bool hard=pvpEvolutionHardStage(basket[pick]);
            hardLeft-=hard?1:0;easyLeft-=hard?0:1;prevHard=hard;
            order[rotation*count+pos]=basket[pick];
        }
    }
    return order;
}
}

int pvpEvolutionWeapon(int stage) {
    return pvpEvolutionWeapon(stage,0);
}
int pvpEvolutionWeapon(int stage,unsigned seed) {
    return pvpEvolutionWeapon(stage,seed,20);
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
bool pvpEvolutionAcceptBurst(PvpEvolutionRun& run,int life,float now) {
    if(run.burstLife!=life||run.burstAt<0){run.burstLife=life;run.burstTokens=3;run.burstAt=now;}
    const float cadence=3.f/(2.f*60.f/WEAPONS[W_TRIDENT].rpm+.24f);
    run.burstTokens=std::min(3.f,run.burstTokens+std::max(0.f,now-run.burstAt)*cadence);
    run.burstAt=std::max(run.burstAt,now);
    if(run.burstTokens<1.f-.001f)return false;
    run.burstTokens=std::max(0.f,run.burstTokens-1.f);return true;
}
bool pvpEvolutionKatanaMarked(const PvpMatch& match,const PvpPlayer& player) {
    return match.active&&!match.over&&match.mode==PVP_EVOLUTION&&player.present&&
        player.alive&&player.health>0&&player.life>0&&player.evolutionStage==match.evolutionStageCount()-1;
}
