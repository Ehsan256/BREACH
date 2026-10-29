#pragma once
#include "math.h"
#include <vector>
#include <string>
#include <deque>

enum ExAttackFx { EX_FX_WINDUP, EX_FX_MELEE, EX_FX_POISON_LAUNCH, EX_FX_POISON_IMPACT,
    EX_FX_SLAM, EX_FX_ERUPTION, EX_FX_CHARGE, EX_FX_SCREAM, EX_FX_PHASE, EX_FX_COUNT };
struct ExAttackEvent { int id=0,kind=0,source=0; Vec3 pos; float radius=1,intensity=1; };
struct ExToxicProjectile {
    int id=0,source=0; Vec3 pos,vel; float life=0,radius=2.8f,damage=13;
};
struct ExCombatState {
    int nextEvent=1,nextProjectile=1,projectileSeq=0;
    float syncT=0;
    std::vector<ExToxicProjectile> projectiles;
    std::deque<int> seenEvents;
    unsigned presented=0;
    void reset(){*this=ExCombatState();}
};
std::string exAttackEncode(int epoch,const ExAttackEvent& event);
bool exAttackDecode(const std::string& line,int epoch,ExAttackEvent& event);
std::string exProjectilesEncode(int epoch,int seq,const std::vector<ExToxicProjectile>& projectiles);
bool exProjectilesDecode(const std::string& line,int epoch,int& seq,std::vector<ExToxicProjectile>& projectiles);
struct Game;
int runExtractionCombatTests(Game& game);
int runExtractionCombatNetTests(Game& game);
