#pragma once
#include "math.h"
#include "weapon_roster.h"
#include <array>
#include <map>
#include <string>
#include <vector>
// All quantities are rounds, never magazines. Rare ammunition has finite event budgets.
// cap is the total carry ceiling used for grants (loaded + reserve).
struct ExAmmoProfile { int loaded, reserve, cap, pickup; bool rare; };
extern const ExAmmoProfile EX_AMMO[MODERN_WEAPON_COUNT];
enum ExLootContext { EX_LOOT_CACHE, EX_LOOT_ARMORY, EX_LOOT_BOSS, EX_LOOT_SUPPORT, EX_LOOT_CONTEXT_COUNT };
struct ExLootRule {
    int minimum=0, maximum=0, budget=0;
    std::array<int,EX_LOOT_CONTEXT_COUNT> weight{};
};
struct ExLootRules {
    std::array<ExLootRule,MODERN_WEAPON_COUNT> weapon{};
    std::array<int,EX_LOOT_CONTEXT_COUNT> draws{{3,3,3,1}};
    int emergencyPerPlayer=8, emergencyTeamBase=12, emergencyPerExtraPlayer=2;
    float emergencyCooldown=18, emergencyPickupGrace=8, emergencyDwell=3;
};
struct ExAmmoDrop { int weapon=0, amount=0; };
struct ExAmmoAccount {
    bool ready=false;
    int primary=0, special=W_SPECTRE, seq=0, grant=0, spent=0;
    unsigned caches=0, bosses=0;
    unsigned discovered=0, lootBag=0;
    std::array<int,MODERN_WEAPON_COUNT> total{};
    std::array<int,MODERN_WEAPON_COUNT> granted{}; // finite campaign supply budget; spending never resets it
    std::array<int,MODERN_WEAPON_COUNT> emergencyGranted{}; // separate ordinary-only rescue allocations
    int emergencyClaims=0;
    float reportAge=0, pickupAge=1000, shortageTime=0;
};
struct ExSupply {
    int id=0, weapon=0, amount=0; Vec3 pos; bool active=true;
    bool emergency=false; int claimant=0;
};
struct ExSupplyContext {
    int currentWeapon=0, livingPlayers=1;
    float enemyHealth=0, teamCombatPower=0;
    bool objectivesRemain=true, nearbyLoot=false;
};
struct ExSupplyDecision { int weapon=-1, amount=0; float urgency=0; };
constexpr int EX_EMERGENCY_MAX=24;
struct ExAmmoState {
    int primary=0, special=W_SPECTRE, seq=0, ack=0, used=0, lastStage=-1, lastKills=0;
    float reportT=0, rollT=18, cooldown=0, syncT=0;
    int emergencyUsed=0;
    float emergencyT=0, emergencyCooldown=0;
    unsigned random=1;
    ExLootRules rules;
    std::map<int,ExAmmoAccount> accounts;
    std::vector<ExSupply> supplies;
};
void exAmmoIssue(ExAmmoAccount& a,int primary,int special);
bool exAmmoReport(ExAmmoAccount& a,int seq,int ack,const std::array<int,MODERN_WEAPON_COUNT>& totals);
bool exAmmoNeedy(const ExAmmoAccount& a,int stage,int kills);
bool exAmmoCompatible(const ExAmmoAccount& a,int weapon);
ExLootRules exAmmoDefaultLootRules();
bool exAmmoLootConfigLine(ExLootRules& rules,const std::string& line);
// Rolls change only the per-player bag, not inventory. Apply each accepted grant on the host.
std::vector<ExAmmoDrop> exAmmoRollLoot(ExAmmoAccount& a,const ExLootRules& rules,ExLootContext context,unsigned& random);
int exAmmoApplyGrant(ExAmmoAccount& a,const ExLootRules& rules,int weapon,int requested);
int exAmmoApplyEmergencyGrant(ExAmmoAccount& a,const ExLootRules& rules,int weapon,int requested);
float exAmmoCombatPower(const ExAmmoAccount& a);
int exAmmoEmergencyTeamLimit(const ExLootRules& rules,int participants);
ExSupplyDecision exAmmoAssistance(const ExAmmoAccount& a,const ExLootRules& rules,const ExSupplyContext& context);
class Game;
int runExtractionSupplyTests(Game& g);
int runExtractionSupplyNetTests(Game& g);
