#pragma once
#include <map>
#include <string>

namespace pve {
struct Result {
    float seconds=0, damage=0;
    int downs=0, budget=0, humans=1;
};
struct Plan {
    float pressure=1, hpMul=1, damageMul=1, countMul=1;
    int humans=1, bots=0, total=8, aliveCap=9;
};
struct State : Plan {
    int wave=0, mode=-1, seq=0, seen=0;
    float sync=0;
    Result result;
    std::map<int,float> lastHealth;
    std::map<int,bool> lastAlive;
};
Plan plan(int wave,bool zombie,int humans,int bots,float previousPressure,const Result* previous);
std::string encode(int map,int mode,const State& state);
bool decode(const std::string& line,int& map,int& mode,State& out);
}
