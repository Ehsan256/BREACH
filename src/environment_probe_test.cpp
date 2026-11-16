#include "environment_probe.h"
#include <cmath>
#include <stdexcept>

void logLine(const char*,...);
int runEnvironmentProbeTests() {
    int failed=0;
    auto check=[&](bool ok,const char* name){logLine("[graphicstest] %s %s",ok?"PASS":"FAIL",name);if(!ok)failed++;};
    EnvironmentCube cube;cube.size=32;Vec3 constant(.3f,.5f,.8f);
    for(auto& face:cube.faces)face.assign(32*32,constant);
    auto sh=environmentProject(cube);bool energy=true;
    for(Vec3 n:{Vec3(1,0,0),Vec3(0,1,0),Vec3(0,0,-1),normalize(Vec3(-1,2,3))})energy&=length(environmentDiffuse(sh,n)-constant)<.001f;
    check(energy,"constant HDR environment conserves Lambert irradiance across SH directions");
    for(int f=0;f<6;f++)for(int y=0;y<32;y++)for(int x=0;x<32;x++)cube.faces[f][size_t(y)*32+x]=environmentDirection(f,(x+.5f)/16-1,(y+.5f)/16-1)*.5f+Vec3(.5f);
    bool orientation=true;
    for(int f=0;f<6;f++)for(float u:{-.8f,0.f,.8f})for(float v:{-.8f,0.f,.8f}) {
        Vec3 n=environmentDirection(f,u,v);orientation&=length(environmentSample(cube,n)-(n*.5f+Vec3(.5f)))<.002f;
    }
    check(orientation,"all six OpenGL cubemap face orientations survive direction and bilinear lookup round trips");
    for(auto& face:cube.faces)face.assign(32*32,constant);
    bool filtered=true;
    for(float roughness:{0.f,.25f,.7f,1.f}) {
        auto mip=environmentPrefilter(cube,4,roughness,64);
        for(auto& face:mip.faces)for(auto& c:face)filtered&=length(c-constant)<.0001f;
    }
    check(filtered,"GGX importance-filtered mips preserve constant radiance at every roughness");
    bool rejects=false;try{environmentPrefilter(cube,1024,.5f);}catch(const std::invalid_argument&){rejects=true;}
    check(rejects&&length2(environmentSample(cube,Vec3()))==0,"invalid environment allocations and zero directions fail safely");
    return failed;
}
