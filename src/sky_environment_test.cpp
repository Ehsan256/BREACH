#include "sky_environment.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

void logLine(const char*,...);
int runSkyEnvironmentTests() {
    int failed=0;
    auto check=[&](bool ok,const char* name){logLine("[graphicstest] %s %s",ok?"PASS":"FAIL",name);if(!ok)failed++;};
    bool periodic=true,finite=true;
    for(int i=0;i<200;i++) {
        float x=i*.173f-24.f,y=i*-.319f+11.f;
        float value=skyNoiseAt(x,y);
        periodic&=std::fabs(value-skyNoiseAt(x+16,y-32))<1e-4f;
        finite&=std::isfinite(value)&&value>=0&&value<=.93751f;
    }
    check(periodic&&finite,"cloud density is periodic across positive/negative tile boundaries without consuming map RNG");
    auto first=makeSkyNoise(256),second=makeSkyNoise(256);
    auto range=std::minmax_element(first.begin(),first.end());double sum=0;for(auto value:first)sum+=value;
    check(first==second&&first.size()==256*256&&*range.first<70&&*range.second>180&&sum/first.size()>90&&sum/first.size()<150,
        "baked R8 sky field is deterministic with usable cloud coverage and density range");
    bool bounded=true;
    for(int size:{0,15,17,2048})try{makeSkyNoise(size);bounded=false;}catch(const std::invalid_argument&){}
    check(bounded&&skyNoiseAt(std::numeric_limits<float>::infinity(),0)==0,
        "invalid sky allocation sizes and nonfinite coordinates fail safely");
    return failed;
}
