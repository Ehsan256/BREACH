#pragma once
#include "math.h"
#include <map>
#include <string>
#include <vector>
namespace tactics {
enum Order { REGROUP=0,DEFEND=1,FOCUS=2,COVER=3 };
struct Build {int id=0,kind=0,owner=0,boss=0;Vec3 pos;float hp=200,maximum=200,yaw=0,expires=0,pulse=0;};
struct Boss {int id=0,phase=0,source=0;float armor=1,interrupt=0,stagger=0;};
struct State {
    int epoch=0,sequence=0,seen=0,request=0,nextId=1,order=0,owner=0,target=0,selected=0,page=0,joined=-1;
    Vec3 destination;float clock=0,sync=0,orderUntil=0,ready=0;
    bool wheel=false,received=false,captured=false;std::vector<Build> builds;std::map<int,Boss> bosses;
    std::map<int,int> requests;std::map<int,float> rate;
};
inline AABB bounds(const Build& b){const Vec3 size=b.kind==0?(std::fabs(std::sin(b.yaw))>.7f?Vec3(.4f,1.3f,2.6f):Vec3(2.6f,1.3f,.4f)):Vec3(.6f,b.kind==2?1.8f:.2f,.6f);return {b.pos+Vec3(-size.x*.5f,0,-size.z*.5f),b.pos+Vec3(size.x*.5f,size.y,size.z*.5f)};}
inline int cost(int action){return action==4?350:action==5?500:action==6?150:0;}
}
class Game;
int runCoopTacticsTests(Game&);
