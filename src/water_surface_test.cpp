#include "water_surface.h"
#include <cmath>
#include <limits>
#include <stdexcept>

void logLine(const char*,...);
int runWaterSurfaceTests() {
    int failed=0;auto check=[&](bool ok,const char* name){logLine("[graphicstest] %s %s",ok?"PASS":"FAIL",name);if(!ok)failed++;};
    auto normal=waterOptics(0,1),grazing=waterOptics(0,0);
    float iorFresnel=std::pow((1.333f-1)/(1.333f+1),2.f);
    check(std::fabs(normal.fresnel-iorFresnel)<.0001f&&grazing.fresnel==1&&length2(normal.transmittance-Vec3(1))==0,
          "water Fresnel matches the air/water IOR at normal incidence and conserves clear shallow transmission");
    bool bounded=true;
    for(int d=0;d<50;d++)for(int a=0;a<=20;a++) {
        auto value=waterOptics(d*.1f,a/20.f);auto deeper=waterOptics(d*.1f+.1f,a/20.f);
        bounded&=value.transmittance.x<=value.transmittance.y&&value.transmittance.y<=value.transmittance.z&&
            deeper.transmittance.x<=value.transmittance.x&&deeper.transmittance.y<=value.transmittance.y&&deeper.transmittance.z<=value.transmittance.z;
        for(float t:{value.transmittance.x,value.transmittance.y,value.transmittance.z})bounded&=t>=0&&t<=1&&t*(1-value.fresnel)+value.fresnel<=1.00001f;
    }
    check(bounded,"water absorption attenuates red first, increases with depth and keeps reflection plus transmission bounded");
    auto mesh=buildWaterDisk({24,.0275f,24},4.4f);bool winding=true;
    for(size_t i=0;i<mesh.indices.size();i+=3) {
        Vec3 a=mesh.vertices[mesh.indices[i]].pos,b=mesh.vertices[mesh.indices[i+1]].pos,c=mesh.vertices[mesh.indices[i+2]].pos;
        winding&=cross(b-a,c-a).y>0&&a.y==.0275f&&b.y==.0275f&&c.y==.0275f;
    }
    bool rejected=false;try{buildWaterDisk({},std::numeric_limits<float>::quiet_NaN());}catch(const std::invalid_argument&){rejected=true;}
    auto nonfinite=waterOptics(std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity());
    check(winding&&rejected&&std::isfinite(nonfinite.fresnel)&&nonfinite.transmittance.x==1,
          "water disks retain the native surface plane and upward winding while invalid allocations/optics fail safely");
    return failed;
}
