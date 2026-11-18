#include "dds.h"
#include <algorithm>

namespace {
uint32_t word(const std::vector<unsigned char>& b,size_t at) {
    return uint32_t(b[at]) | uint32_t(b[at+1])<<8 | uint32_t(b[at+2])<<16 | uint32_t(b[at+3])<<24;
}
constexpr uint32_t fourcc(char a,char b,char c,char d) {
    return uint32_t(a)|uint32_t(b)<<8|uint32_t(c)<<16|uint32_t(d)<<24;
}
}

bool parseDds(const std::vector<unsigned char>& b,DdsImage& image,std::string& error) {
    image=DdsImage();error.clear();
    auto fail=[&](const char* reason){error=reason;image.mips.clear();return false;};
    if(b.size()<128 || word(b,0)!=fourcc('D','D','S',' ') || word(b,4)!=124 || word(b,76)!=32)
        return fail("invalid DDS header");
    unsigned w=word(b,16),h=word(b,12),count=std::max(1u,word(b,28));
    if(!w||!h||w>16384||h>16384||(w&(w-1))||(h&(h-1)))return fail("unsupported DDS dimensions");
    unsigned maximum=1;for(unsigned side=std::max(w,h);side>1;side>>=1)maximum++;
    if(count>maximum)return fail("invalid DDS mip count");
    if(word(b,24)>1 || word(b,112)!=0 || !(word(b,80)&4))return fail("DDS must be a compressed 2D surface");
    uint32_t code=word(b,84);size_t blockBytes=16;
    if(code==fourcc('D','X','T','1')){image.format=DdsFormat::BC1;blockBytes=8;}
    else if(code==fourcc('D','X','T','3'))image.format=DdsFormat::BC2;
    else if(code==fourcc('D','X','T','5'))image.format=DdsFormat::BC3;
    else if(code==fourcc('A','T','I','2')||code==fourcc('B','C','5','U'))image.format=DdsFormat::BC5;
    else return fail("unsupported DDS compression (use DXT1/3/5 or ATI2)");
    size_t offset=128;
    for(unsigned level=0;level<count;level++) {
        size_t size=size_t((w+3)/4)*((h+3)/4)*blockBytes;
        if(offset>b.size()||size>b.size()-offset)return fail("truncated DDS mip data");
        image.mips.push_back({w,h,offset,size});offset+=size;
        w=std::max(1u,w/2);h=std::max(1u,h/2);
    }
    if(offset!=b.size())return fail("unexpected DDS payload size");
    return true;
}
