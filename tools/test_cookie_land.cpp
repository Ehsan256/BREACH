// CPU-only regression checks against the same geometry used by the game.
// Compile this unity translation unit with -O1 -fwhole-program: unreachable
// Game/renderer entry points are removed without stubbing the geometry.
#include "../src/level_christmas.cpp"
#include "../src/level_christmas_structures.cpp"
#include "../src/christmas_mountains.cpp"
#include "../src/level_kit.cpp"
#include "../src/level_kit_ext.cpp"
#include "../src/level_props.cpp"
#define V3 cookieLandNightV3
#include "../src/level_night.cpp"
#undef V3
#include "../src/render.cpp"
#include "../src/material_ids.cpp"
#include "../src/collision.cpp"
#include "level_kit.h"
#include "level_christmas.h"
#include "christmas_structure.h"
#include <cstdio>
#include <deque>
#include <cstdarg>

void logLine(const char* format,...){va_list args;va_start(args,format);std::vprintf(format,args);std::puts("");va_end(args);}

int main(){
    int failed=0,passed=0;
    auto check=[&](const char* name,bool ok){std::printf("%s %s\n",ok?"PASS":"FAIL",name);if(ok)++passed;else ++failed;};
    std::vector<AABB> colliders;std::vector<Lamp> lamps;std::vector<Ramp> ramps;
    LevelKit kit(colliders,lamps,ramps);buildCookieLandLayout(kit);
    auto blocked=[&](float x,float z){for(const auto& b:colliders){
        if(b.flags&CF_NO_PLAYER||b.mn.y>=1.82f||b.mx.y<=.5f)continue;
        const float dx=x-clampf(x,b.mn.x,b.mx.x),dz=z-clampf(z,b.mn.z,b.mx.z);
        if(dx*dx+dz*dz<.42f*.42f)return true;
    }return false;};
    const auto& spawns=cookieLandSpawns();
    check("24 spread-out Evolution spawn candidates",spawns.size()==24);
    bool clear=true,unique=true;
    for(size_t i=0;i<spawns.size();i++){
        const auto& p=spawns[i];
        const bool ok=std::fabs(p.x)<147&&p.z>christmasZ(444)&&p.z<christmasZ(814)&&!blocked(p.x,p.z);
        if(!ok)std::printf("blocked spawn %zu: %.2f %.2f\n",i,p.x,p.z);
        clear&=ok;
        for(size_t j=0;j<i;j++)unique&=length(p-spawns[j])>8;
    }
    check("every spawn has standing room inside the arena",clear);
    check("spawn pockets are separated by at least eight metres",unique);
    check("no campaign gate colliders or destructible siege cells",christmasPortalColliders().empty()&&christmasStructureLayout().empty());
    check("solid perimeter seals the former campaign entrance",blocked(0,christmasZ(442))&&blocked(-150,800)&&blocked(150,800)&&blocked(0,christmasZ(816)));
    bool valid=true;size_t triangles=0;
    for(const auto& mesh:kit.mb){triangles+=mesh.indices.size()/3;for(auto index:mesh.indices)valid&=index<mesh.vertices.size();
        for(const auto& v:mesh.vertices)valid&=std::isfinite(v.pos.x+v.pos.y+v.pos.z+v.normal.x+v.normal.y+v.normal.z);}
    check("original realm has valid, finite mesh geometry",valid&&triangles>10000);
    // Conservative ground-level connectivity, including all spawn pockets.
    // It deliberately does not count jumping over a wall as a valid route.
    constexpr int width=148,height=242;constexpr float step=2;
    const float x0=-147,z0=christmasZ(443)+1;
    std::vector<unsigned char> open(width*height),seen(width*height);
    auto index=[&](Vec3 p){int x=clampInt((int)std::round((p.x-x0)/step),0,width-1),z=clampInt((int)std::round((p.z-z0)/step),0,height-1);return z*width+x;};
    for(int z=0;z<height;z++)for(int x=0;x<width;x++)open[z*width+x]=!blocked(x0+x*step,z0+z*step);
    std::deque<int> todo;const int start=index(spawns[0]);todo.push_back(start);seen[start]=1;
    while(!todo.empty()){int i=todo.front();todo.pop_front();int x=i%width,z=i/width;
        const int dx[]={1,-1,0,0},dz[]={0,0,1,-1};
        for(int d=0;d<4;d++){int nx=x+dx[d],nz=z+dz[d];if(nx<0||nx>=width||nz<0||nz>=height)continue;
            int next=nz*width+nx;if(!open[next]||seen[next])continue;
            if(blocked(x0+(x+nx)*step*.5f,z0+(z+nz)*step*.5f))continue;
            seen[next]=1;todo.push_back(next);
        }
    }
    bool connected=true;for(const auto& p:spawns)connected&=seen[index(p)]!=0;
    check("all spawn pockets share a walkable arena",connected);
    const size_t before=colliders.size();colliders.clear();lamps.clear();ramps.clear();
    LevelKit again(colliders,lamps,ramps);buildCookieLandLayout(again);
    check("rebuilding preserves collision and clears campaign state",colliders.size()==before&&christmasStructureLayout().empty()&&christmasPortalColliders().empty());
    std::printf("Cookie Land: %d passed, %d failed; %zu triangles, %zu colliders\n",passed,failed,triangles,before);
    return failed?1:0;
}
