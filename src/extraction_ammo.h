#pragma once
#include "math.h"
#include <array>
#include <map>
#include <vector>
// All quantities are rounds, never magazines. Rare ammunition is hand-placed only.
// cap is the total carry ceiling used for grants (loaded + reserve).
struct ExAmmoProfile { int loaded, reserve, cap, pickup; bool rare; };
extern const ExAmmoProfile EX_AMMO[14];
struct ExAmmoAccount {
    bool ready=false;
    int primary=0, special=10, seq=0, grant=0, spent=0;
    unsigned caches=0, bosses=0;
    std::array<int,14> total{};
};
struct ExSupply { int id=0, weapon=0, amount=0; Vec3 pos; bool active=true; };
struct ExAmmoState {
    int primary=0, special=10, seq=0, ack=0, used=0, lastStage=-1, lastKills=0;
    float reportT=0, rollT=18, cooldown=0, syncT=0;
    unsigned random=1;
    std::map<int,ExAmmoAccount> accounts;
    std::vector<ExSupply> supplies;
};
void exAmmoIssue(ExAmmoAccount& a,int primary,int special);
bool exAmmoReport(ExAmmoAccount& a,int seq,int ack,const std::array<int,14>& totals);
bool exAmmoNeedy(const ExAmmoAccount& a,int stage,int kills);
