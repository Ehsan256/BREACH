#include "game.h"
#include "extraction_animation.h"
#include <algorithm>
#include <cmath>

namespace {
struct Part { Mat4 m; int id; };
std::vector<Part> pose(const Enemy& e,float time) {
    std::vector<Part> out;
    extractionEmitParts(e,time,[&](const Mat4& m,int id){out.push_back({m,(id-EXTRACTION_MESH_ID)%8});});
    return out;
}
float difference(const std::vector<Part>& a,const std::vector<Part>& b) {
    if(a.size()!=b.size())return 1e9f;
    float d=0;
    for(size_t i=0;i<a.size();i++)for(Vec3 p:{Vec3(),Vec3(0,-.3f,0)})
        d=std::max(d,length(a[i].m.transformPoint(p)-b[i].m.transformPoint(p)));
    return d;
}
}

int runExtractionAnimationTests() {
    int fail=0;
    auto check=[&](const char* name,bool ok){logLine("[extractionanim] %s %s",ok?"PASS":"FAIL",name);if(!ok)fail++;};
    bool planted=true,joined=true,finite=true,rest=true,continuous=true,settled=true;
    for(int k=0;k<XC_COUNT;k++) {
        Enemy e;e.creature=k;e.scale=EX_CREATURES[k].scale;e.exArmor=100;e.seed=2.3f;
        auto idle=pose(e,1);e.walkPhase=2.4f;
        rest&=difference(idle,pose(e,1))<.0001f;
        auto previous=pose(e,0);
        for(int frame=0;frame<360;frame++) {
            float t=frame/60.f;e.animSpd=frame<120?3.f:0;
            e.walkPhase+=e.animSpd/60*3.7f;
            e.tele=frame>=120&&frame<180?(frame-120)/60.f:0;
            e.exRecover=frame>=180&&frame<240?1:0;
            e.chargeT=frame>=180&&frame<210?.85f-(frame-180)/60.f:0;
            e.alive=frame<240;e.deathTime=frame>=240?(frame-240)/60.f:0;
            extractionAnimate(e,1.f/60);
            auto parts=pose(e,t);
            continuous&=difference(previous,parts)<.30f*e.scale;
            previous=parts;
            int foot=0;float lowest=1e9f;
            for(size_t i=0;i<parts.size();i++) {
                for(float v:parts[i].m.m)finite&=std::isfinite(v);
                if(parts[i].id==2&&i+2<parts.size()) {
                    Vec3 knee=parts[i].m.transformPoint({0,-.49f,0});
                    Vec3 ankle=parts[i+1].m.transformPoint({0,-.49f,0});
                    joined&=length(knee-parts[i+1].m.transformPoint(Vec3()))<.0001f*e.scale;
                    joined&=length(ankle-parts[i+2].m.transformPoint(Vec3()))<.0001f*e.scale;
                }
                if(parts[i].id==4) {
                    bool leg=k==XC_STALKER||k==XC_LURKER||foot>=2;foot++;
                    if(leg)lowest=std::min(lowest,parts[i].m.m[13]/e.scale);
                }
            }
            if(frame<120)planted&=lowest>=.06f&&lowest<.070f;
        }
        auto corpse=pose(e,6);
        for(int frame=0;frame<120;frame++){e.deathTime+=1.f/60;extractionAnimate(e,1.f/60);}
        settled&=difference(corpse,pose(e,8))<.001f;
    }
    check("stationary creatures plant their limbs regardless of the last stride phase",rest);
    check("walking creatures keep a supporting foot on the floor",planted);
    check("all limb joints stay connected through stride windup charge recovery and death",joined);
    check("all nine rigs remain finite through 3240 transition frames",finite);
    check("attack and death transitions have bounded per-frame pose travel",continuous);
    check("settled corpses stop breathing and moving",settled);
    return fail;
}
