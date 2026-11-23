#include "material_array.h"
#include <algorithm>

void logLine(const char*,...);
namespace {
std::vector<unsigned char> fixture(unsigned width,unsigned height,unsigned char value,bool bc5=false) {
    std::vector<unsigned char> bytes(128);
    auto put=[&](int at,unsigned v){for(int i=0;i<4;i++)bytes[size_t(at+i)]=static_cast<unsigned char>(v>>(i*8));};
    put(0,0x20534444);put(4,124);put(76,32);put(12,height);put(16,width);put(28,3);put(80,4);put(84,bc5?0x32495441:0x31545844);
    for(int mip=0;mip<3;mip++) {
        size_t count=size_t((width+3)/4)*((height+3)/4)*(bc5?16:8);
        bytes.insert(bytes.end(),count,static_cast<unsigned char>(value+mip));width=std::max(1u,width/2);height=std::max(1u,height/2);
    }
    return bytes;
}
}
int runMaterialArrayTests() {
    int failed=0;
    auto check=[&](bool ok,const char* name){logLine("[graphicstest] %s %s",ok?"PASS":"FAIL",name);if(!ok)failed++;};
    PackedTextureArray packed;std::string error;
    std::vector<std::vector<unsigned char>> sources={fixture(4,4,0x11),fixture(4,4,0x22)};
    bool ordered=packCompressedMaterialArray(sources,1,packed,error)&&packed.layers==2&&packed.mips.size()==2&&packed.mips[0].width==2;
    ordered=ordered&&packed.mips[0].bytes.size()==16&&packed.mips[0].bytes[0]==0x12&&packed.mips[0].bytes[8]==0x23&&
        packed.mips[1].bytes[0]==0x13&&packed.mips[1].bytes[8]==0x24;
    check(ordered,"compressed material arrays preserve per-mip layer order when dropping the top mip");
    auto mismatch=sources;mismatch[1]=fixture(8,4,0x22);
    bool reject=!packCompressedMaterialArray(mismatch,0,packed,error)&&packed.mips.empty()&&!error.empty();
    mismatch=sources;mismatch[1]=fixture(4,4,0x22,true);
    reject&=!packCompressedMaterialArray(mismatch,0,packed,error)&&packed.mips.empty();
    mismatch=sources;mismatch[1].pop_back();
    reject&=!packCompressedMaterialArray(mismatch,0,packed,error)&&packed.mips.empty();
    check(reject,"array upload rejects mismatched dimensions/formats and truncated layers before GL allocation");
    check(!packCompressedMaterialArray({},0,packed,error)&&!packCompressedMaterialArray(sources,-1,packed,error)&&
          !packCompressedMaterialArray(std::vector<std::vector<unsigned char>>(17,sources[0]),0,packed,error),
        "material array layer counts and mip requests stay bounded");
    return failed;
}
