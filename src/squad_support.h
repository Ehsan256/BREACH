#pragma once
#include "math.h"
#include <array>
#include <string>
#include <vector>

namespace squad {
enum Kind { OBJECTIVE, ENEMY, SUPPLY, HELP, AMMO, KIND_COUNT };
constexpr int CAP=64;
struct Ping { int owner=0,sequence=0,kind=OBJECTIVE;Vec3 pos;float expires=0; };
struct Request { int epoch=0,life=0,sequence=0,kind=OBJECTIVE;Vec3 pos; };
struct State {
    int epoch=0,request=0,generation=-1;
    float clock=0,heartbeat=0,hold=0,localNext=0,audioNext=0;
    bool held=false,holdSent=false;
    std::array<int,CAP> seen{};
    std::array<float,CAP> next{};
    std::vector<Ping> pings;
};
bool decodeRequest(const std::string&,Request&);
bool decodePing(const std::string&,int& epoch,int& map,int& mode,Ping&);
std::string encodePing(int epoch,int map,int mode,const Ping&);
bool accept(State&,int sender,const Request&,int life,const Vec3& origin,bool active,bool downed,
            float minX,float maxX,float minZ,float maxZ);
bool receive(State&,int epoch,const Ping&);
void expire(State&,float dt);
const char* name(int kind);
// Pure threat selection is also used by the offline regression suite.
int threatSound(int zombieKind);
}
class Game;
int runSquadSupportTests(Game&);
