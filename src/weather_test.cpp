#include "weather.h"
#include <cmath>
#include <limits>

void logLine(const char*,...);
int runWeatherGraphicsTests() {
    int failed=0;
    auto check=[&](bool ok,const char* name){logLine("[graphicstest] %s %s",ok?"PASS":"FAIL",name);if(!ok)failed++;};
    bool integral=true;
    for(float time:{0.f,2.f,10.f,123.f}) {
        Vec3 speed=(weatherWindTravel(2,time+.01f)-weatherWindTravel(2,time-.01f))/.02f;
        integral&=length(speed-weatherWind(2,time))<.005f;
    }
    check(integral&&length2(weatherWindTravel(2,0))<1e-10f,"shared wind travel integrates gust velocity without time-growing drift errors");
    auto first=weatherDustMotes(2,1,2,{-1,1.7f,-1},.8f),second=weatherDustMotes(2,1,2,{-1,1.7f,-1},.8f),ultra=weatherDustMotes(2,3,2,{-1,1.7f,-1},.8f);
    bool valid=!first.empty()&&first.size()==second.size()&&ultra.size()>=first.size();
    for(size_t i=0;valid&&i<first.size();i++)valid=length2(first[i].position-second[i].position)==0&&first[i].opacity==second[i].opacity&&
        length(first[i].position-Vec3(-1,1.7f,-1))<14.01f&&first[i].radius>.008f&&first[i].radius<.028f&&first[i].opacity>0&&first[i].opacity<=.14f;
    check(valid,"world dust is deterministic, spatially bounded and more detailed at higher quality");
    check(weatherDustMotes(2,0,2,{0,1,0},1).empty()&&weatherDustMotes(2,1,2,{0,1,0},0).empty()&&
        weatherDustMotes(2,1,std::numeric_limits<float>::quiet_NaN(),{0,1,0},1).empty(),
        "LOW, zero density and invalid dust time publish no particles");
    return failed;
}
