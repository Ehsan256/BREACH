#include "classic_ak.h"
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>

void logLine(const char* format,...);

namespace {
using Bytes=std::vector<uint8_t>;
template<class T> void append(Bytes& bytes,const T& value) {
    const auto* first=reinterpret_cast<const uint8_t*>(&value);
    bytes.insert(bytes.end(),first,first+sizeof(value));
}
template<class T> void overwrite(Bytes& bytes,size_t offset,const T& value) {
    std::memcpy(bytes.data()+offset,&value,sizeof(value));
}
Bytes syntheticPack() {
    // Original test geometry, not game assets: five tiled rectangular surfaces.
    // Every triangle has its own vertices, unit normal and ordinary atlas UVs.
    Bytes bytes={'C','S','A','K','0','0','0','1'};
    append<uint32_t>(bytes,5);append<uint32_t>(bytes,64);append<uint32_t>(bytes,64);
    ClassicAkGeometry sockets;
    sockets.muzzle={0,0,-1.1f};sockets.ironRear={0,.1f,-.6f};sockets.ironFront={0,.1f,-1.1f};
    sockets.primaryAxis={0,1,0};sockets.supportAxis={0,0,-1};sockets.boltTravel=.08f;
    append(bytes,sockets);
    for(int part=0;part<5;++part) {
        append<uint32_t>(bytes,60);append<uint32_t>(bytes,60);
        for(int triangle=0;triangle<20;++triangle)for(int corner=0;corner<3;++corner) {
            append(bytes,Vec3((triangle%5)*.02f+(corner==1?.01f:0),(triangle/5)*.02f+(corner==2?.01f:0),-.4f-part*.1f));
            append(bytes,Vec3(0,0,1));append(bytes,Vec2(corner==1?.7f:.3f,corner==2?.7f:.3f));
        }
        for(uint32_t index=0;index<60;++index)append(bytes,index);
    }
    return bytes;
}
}

int runClassicAkAssetTests() {
    int passed=0,failed=0;
    auto check=[&](const char* name,const Bytes& bytes,bool expected) {
        std::string error;const bool result=classicAkValidateBytes(bytes,&error);
        const bool ok=result==expected;(ok?passed:failed)++;
        logLine("[classicakassettest] %s %s%s%s",ok?"PASS":"FAIL",name,error.empty()?"":" : ",error.c_str());
    };
    const Bytes original=syntheticPack();
    check("license-free complete valid fixture",original,true);
    Bytes data=original;data.resize(180);check("truncated socket header",data,false);
    data=original;data[0]='X';check("wrong format magic",data,false);
    data=original;overwrite<uint32_t>(data,8,6);check("wrong part count",data,false);
    data=original;overwrite<uint32_t>(data,12,100000);check("oversized texture allocation",data,false);
    data=original;overwrite<float>(data,20,std::numeric_limits<float>::quiet_NaN());check("nonfinite socket",data,false);
    data=original;overwrite<float>(data,152,20);check("invalid primary grip axis",data,false);
    data=original;overwrite<float>(data,180,10);check("excessive action travel",data,false);
    data=original;overwrite<float>(data,120,2);check("misaligned iron sights",data,false);
    data=original;overwrite<uint32_t>(data,184,1000000);check("excessive vertex allocation",data,false);
    data=original;overwrite<float>(data,192,10);check("out of bounds vertex",data,false);
    data=original;overwrite<float>(data,204,10);check("non-unit normal",data,false);
    data=original;overwrite<float>(data,216,-1);check("UV outside texture atlas",data,false);
    data=original;overwrite<uint32_t>(data,192+60*32,60);check("index outside vertex buffer",data,false);
    data=original;data.pop_back();check("truncated final mesh",data,false);
    data=original;data.push_back(0);check("unexpected trailing data",data,false);
    data=original;const size_t finalPart=184+4*(8+60*32+60*4);
    data.resize(finalPart);append<uint32_t>(data,0);append<uint32_t>(data,0);check("required charging handle missing",data,false);
    data=original;for(int v=0;v<60;++v)overwrite(data,192+v*32,Vec3());
    check("excessive collapsed geometry",data,false);
    data=original;overwrite(data,192+32,Vec3());overwrite(data,192,Vec3());
    check("a legacy collapsed stitch triangle is tolerated",data,true);

    // Validate real local imports when present, without checking copyrighted
    // bytes into source control or requiring them for a fresh checkout's tests.
    std::ifstream file("assets/weapons/cs16_ak47/pack.bin",std::ios::binary|std::ios::ate);
    if(!file){file.clear();file.open("../assets/weapons/cs16_ak47/pack.bin",std::ios::binary|std::ios::ate);}
    if(file) {
        const auto size=file.tellg();
        if(size<0||size>16*1024*1024){++failed;logLine("[classicakassettest] FAIL installed pack size exceeds test budget");}
        else {Bytes actual(static_cast<size_t>(size));file.seekg(0);file.read(reinterpret_cast<char*>(actual.data()),size);check("actual installed local model",actual,true);}
    } else if(std::getenv("MW4_REQUIRE_CLASSIC_AK")) {
        ++failed;logLine("[classicakassettest] FAIL required local model is not installed");
    } else logLine("[classicakassettest] Local game model absent; synthetic parser coverage completed");
    logLine("[classicakassettest] %d passed, %d failed",passed,failed);
    return failed?1:0;
}
