#include "classic_ak.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <utility>

void logLine(const char* format, ...);

namespace {
constexpr size_t MAX_FILE=16u*1024u*1024u;
constexpr uint32_t PARTS=5, MAX_VERTICES=65536, MAX_INDICES=393216;
struct Asset {
    bool attempted=false, valid=false;
    ClassicAkGeometry geometry;
    std::array<MeshBuilder,PARTS> parts;
    uint32_t width=0,height=0;
    std::vector<unsigned char> pixels;
    GLuint texture=0;
};
Asset asset;
struct Reader {
    const std::vector<uint8_t>& bytes; size_t at=0; bool ok=true;
    bool read(void* out,size_t n) {
        if(!ok||at>bytes.size()||n>bytes.size()-at){ok=false;return false;}
        if(!n)return true;
        std::memcpy(out,bytes.data()+at,n);at+=n;return true;
    }
    template<class T> T get(){T value{};read(&value,sizeof(value));return value;}
};
bool finite(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool bounded(const Vec3& p,float bound){return finite(p)&&std::fabs(p.x)<=bound&&std::fabs(p.y)<=bound&&std::fabs(p.z)<=bound;}
bool atlasHeaderMatches(const std::string& path,uint32_t width,uint32_t height) {
    // Check the decode allocation before passing a local image to GDI+.
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file||file.tellg()<33||file.tellg()>std::streamoff(2*MAX_FILE))return false;
    unsigned char header[33]{};file.seekg(0);file.read(reinterpret_cast<char*>(header),sizeof(header));
    const unsigned char signature[8]={137,80,78,71,13,10,26,10};
    if(!file||std::memcmp(header,signature,8)||std::memcmp(header+12,"IHDR",4))return false;
    auto big32=[&](int offset){return (uint32_t(header[offset])<<24)|(uint32_t(header[offset+1])<<16)|(uint32_t(header[offset+2])<<8)|header[offset+3];};
    return big32(8)==13&&big32(16)==width&&big32(20)==height&&
        header[24]==8&&header[25]==6&&header[26]==0&&header[27]==0&&header[28]==0;
}
bool parse(const std::vector<uint8_t>& bytes,Asset& result,std::string* error) {
    auto fail=[&](const char* why){if(error)*error=why;return false;};
    static_assert(sizeof(Vec3)==12,"local model format uses three packed floats");
    static_assert(sizeof(ClassicAkGeometry)==164,"socket layout must match converter");
    if(bytes.size()<184+PARTS*8||bytes.size()>MAX_FILE)return fail("model size outside budget");
    Reader r{bytes};char magic[8];r.read(magic,8);
    if(std::memcmp(magic,"CSAK0001",8))return fail("unsupported model format");
    const auto count=r.get<uint32_t>();Asset a;
    a.width=r.get<uint32_t>();a.height=r.get<uint32_t>();
    if(count!=PARTS||a.width<16||a.height<16||a.width>4096||a.height>4096||size_t(a.width)*a.height>4194304)return fail("invalid parts or atlas dimensions");
    if(!r.read(&a.geometry,sizeof(a.geometry)))return fail("truncated sockets");
    const auto& g=a.geometry;
    for(const auto& p:{g.muzzle,g.eject,g.primary,g.support,g.magazineSeat,g.magazineContact,g.charge,g.ironRear,g.ironFront,g.optic,g.trigger})
        if(!bounded(p,4))return fail("invalid weapon socket");
    for(const auto& p:{g.primaryAxis,g.supportAxis})
        if(!finite(p)||length2(p)<.9f||length2(p)>1.1f)return fail("invalid hand axis");
    if(!std::isfinite(g.magazineTilt)||std::fabs(g.magazineTilt)>PI||!std::isfinite(g.boltTravel)||g.boltTravel<.01f||g.boltTravel>.25f)return fail("invalid moving-part range");
    if(g.ironFront.z>=g.ironRear.z-.05f||std::fabs(g.ironFront.y-g.ironRear.y)>.003f||std::fabs(g.ironFront.x-g.ironRear.x)>.003f)return fail("misaligned sight sockets");
    size_t vertices=0,indices=0,degenerate=0;
    for(uint32_t part=0;part<PARTS;part++) {
        const auto nv=r.get<uint32_t>(),ni=r.get<uint32_t>();
        if(!r.ok||nv>MAX_VERTICES||ni>MAX_INDICES||ni%3||(nv==0)!=(ni==0))return fail("invalid mesh counts");
        vertices+=nv;indices+=ni;
        if(vertices>MAX_VERTICES||indices>MAX_INDICES||size_t(nv)*32+size_t(ni)*4>bytes.size()-r.at)return fail("truncated or excessive geometry");
        auto& m=a.parts[part];m.vertices.reserve(nv);m.indices.resize(ni);
        for(uint32_t i=0;i<nv;i++) {
            Vertex v;v.pos=r.get<Vec3>();v.normal=r.get<Vec3>();v.uv=r.get<Vec2>();v.color=Vec3(1);
            if(!r.ok||!bounded(v.pos,4)||!finite(v.normal)||length2(v.normal)<.9f||length2(v.normal)>1.1f||
               !std::isfinite(v.uv.x)||!std::isfinite(v.uv.y)||v.uv.x<0||v.uv.x>1||v.uv.y<0||v.uv.y>1)return fail("invalid model vertex");
            m.vertices.push_back(v);
        }
        if(!r.read(m.indices.data(),size_t(ni)*4))return fail("truncated indices");
        for(auto index:m.indices)if(index>=nv)return fail("index outside mesh");
        for(size_t i=0;i<m.indices.size();i+=3) {
            const auto& a=m.vertices[m.indices[i]];const auto& b=m.vertices[m.indices[i+1]];const auto& c=m.vertices[m.indices[i+2]];
            // The original model includes two collapsed stitch triangles. Keep
            // its topology, but reject a corrupt mesh made mostly of zero area.
            if(length2(cross(b.pos-a.pos,c.pos-a.pos))<1.e-18f)++degenerate;
        }
    }
    if(!r.ok||r.at!=bytes.size())return fail("trailing or truncated model data");
    if(indices<300||a.parts[0].indices.empty()||a.parts[3].indices.empty()||a.parts[4].indices.empty())return fail("missing receiver, magazine or bolt");
    if(degenerate>indices/30)return fail("excessive degenerate geometry");
    a.attempted=a.valid=true;result=std::move(a);return true;
}
Asset* load() {
    if(asset.attempted)return asset.valid?&asset:nullptr;
    asset.attempted=true;
    const char* disabled=std::getenv("MW4_CLASSIC_AK_DISABLE");
    if(disabled&&std::strcmp(disabled,"1")==0){logLine("[classic-ak] Local import disabled for this run; using built-in AK-47");return nullptr;}
    const std::string relative="assets/weapons/cs16_ak47/";
    std::string directory=relative;
    std::ifstream file(directory+"pack.bin",std::ios::binary|std::ios::ate);
    if(!file){directory="../"+relative;file.clear();file.open(directory+"pack.bin",std::ios::binary|std::ios::ate);}
    if(!file){logLine("[classic-ak] Local CS1.6 model not installed; using built-in AK-47");return nullptr;}
    const auto size=file.tellg();
    if(size<0||size>std::streamoff(MAX_FILE)){logLine("[classic-ak] Rejected oversized local model; using built-in AK-47");return nullptr;}
    std::vector<uint8_t> bytes(static_cast<size_t>(size));file.seekg(0);file.read(reinterpret_cast<char*>(bytes.data()),size);
    Asset candidate;std::string error;
    if(!file||!parse(bytes,candidate,&error)){logLine("[classic-ak] Rejected local model (%s); using built-in AK-47",error.c_str());return nullptr;}
    int width=0,height=0;
    if(!atlasHeaderMatches(directory+"atlas.png",candidate.width,candidate.height)||
       !loadImagePixels((directory+"atlas.png").c_str(),candidate.pixels,width,height)||
       width!=int(candidate.width)||height!=int(candidate.height)||candidate.pixels.size()!=size_t(width)*height*4) {
        logLine("[classic-ak] Missing or mismatched original texture atlas; using built-in AK-47");return nullptr;
    }
    size_t triangles=0;for(const auto& p:candidate.parts)triangles+=p.indices.size()/3;
    asset=std::move(candidate);
    logLine("[classic-ak] Loaded original local CS1.6 AK-47: %u triangles, %ux%u atlas, separate magazine and bolt",unsigned(triangles),asset.width,asset.height);
    return &asset;
}
}

bool classicAkAvailable(){return load()!=nullptr;}
const ClassicAkGeometry* classicAkGeometry(){const auto* a=load();return a?&a->geometry:nullptr;}
bool classicAkBuildPart(int part,MeshBuilder& output) {
    const auto* a=load();if(!a||part<0||part>=int(PARTS))return false;
    const auto& source=a->parts[part];const uint32_t offset=uint32_t(output.vertices.size());
    output.vertices.insert(output.vertices.end(),source.vertices.begin(),source.vertices.end());
    for(auto index:source.indices)output.indices.push_back(offset+index);
    return true;
}
bool classicAkValidateBytes(const std::vector<uint8_t>& bytes,std::string* error){Asset candidate;return parse(bytes,candidate,error);}
Vec3 classicAkSampleColor(const Vec2& uv) {
    const auto* a=load();if(!a)return Vec3(1);
    const int x=clampInt(int(uv.x*a->width),0,int(a->width)-1),y=clampInt(int(uv.y*a->height),0,int(a->height)-1);
    const size_t at=(size_t(y)*a->width+x)*4;
    return {a->pixels[at]/255.f,a->pixels[at+1]/255.f,a->pixels[at+2]/255.f};
}
GLuint classicAkTexture() {
    auto* a=load();if(!a)return 0;
    if(!a->texture)a->texture=createTextureRGBA(int(a->width),int(a->height),a->pixels.data(),false,true);
    return a->texture;
}
void classicAkDestroyTexture(){if(asset.texture){glDeleteTextures(1,&asset.texture);asset.texture=0;}}
