#include "tactical_hands.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <utility>
#include "tactical_hand_fallback.inl"

void logLine(const char*,...);
namespace {
constexpr size_t MAX_BYTES=8*1024*1024;
const char* names[]={"ghost","price","soap","farah","default"};
struct Data {bool loaded=false,fromDisk=false,readyAttempted=false,ready=false;MeshBuilder mesh;std::vector<uint8_t> b0,b1;std::vector<float> weights;GLuint textures[3]{};bool attempted[3]{};};
Data variants[5];int selected=4;unsigned textureUploads=0;
struct Reader {
    const uint8_t* bytes;size_t size,at=0;bool good=true;
    template<class T>T get(){T value{};if(!good||at>size||sizeof(T)>size-at){good=false;return value;}std::memcpy(&value,bytes+at,sizeof(T));at+=sizeof(T);return value;}
};
bool finite(const Vec3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
bool parse(const uint8_t* bytes,size_t size,Data& data,std::string* error) {
    auto fail=[&](const char* s){if(error)*error=s;return false;};
    if(size<16||size>MAX_BYTES||std::memcmp(bytes,"TACGLV01",8))return fail("invalid anatomical mesh header");
    Reader r{bytes,size,8};const auto nv=r.get<uint32_t>(),ni=r.get<uint32_t>();
    if(nv<100||nv>50000||ni<300||ni>300000||ni%3||size!=16+size_t(nv)*40+size_t(ni)*4)return fail("invalid mesh allocation budget");
    Data candidate;candidate.mesh.vertices.reserve(nv);candidate.b0.reserve(nv);candidate.b1.reserve(nv);candidate.weights.reserve(nv);bool bones[16]={};
    for(uint32_t i=0;i<nv;++i) {
        Vertex v;v.pos=r.get<Vec3>();v.normal=r.get<Vec3>();v.uv=r.get<Vec2>();v.color=Vec3(1);
        const auto a=r.get<uint8_t>(),b=r.get<uint8_t>();const auto reserved=r.get<uint16_t>();const float w=r.get<float>();
        if(!r.good||!finite(v.pos)||std::fabs(v.pos.x)>.16f||v.pos.y<-.09f||v.pos.y>.25f||std::fabs(v.pos.z)>.08f||
           !finite(v.normal)||std::fabs(length(v.normal)-1)>.01f||!std::isfinite(v.uv.x)||!std::isfinite(v.uv.y)||v.uv.x<0||v.uv.x>1||v.uv.y<0||v.uv.y>1||
           a>15||b>15||reserved||!std::isfinite(w)||w<0||w>1)return fail("invalid vertex or normalized bone weights");
        bones[a]=true;if(w>0)bones[b]=true;candidate.mesh.vertices.push_back(v);candidate.b0.push_back(a);candidate.b1.push_back(b);candidate.weights.push_back(w);
    }
    for(uint32_t i=0;i<ni;++i){const auto index=r.get<uint32_t>();if(index>=nv)return fail("index exceeds anatomical mesh");candidate.mesh.indices.push_back(index);}
    for(bool present:bones)if(!present)return fail("missing articulated anatomical bone");
    if(!r.good||r.at!=size)return fail("truncated mesh");candidate.loaded=true;data=std::move(candidate);return true;
}
std::string directory(int variant) {
    std::string path="assets/operators/hands/"+std::string(names[variant])+"/";
    std::ifstream file(path+"hand.bin",std::ios::binary);if(!file)path="../"+path;return path;
}
Data& load() {
    auto& data=variants[selected];if(data.loaded)return data;
    std::ifstream file(directory(selected)+"hand.bin",std::ios::binary|std::ios::ate);std::vector<uint8_t> bytes;
    const char* embedded=std::getenv("MW4_TACTICAL_HANDS_EMBEDDED");
    if(!(embedded&&std::strcmp(embedded,"1")==0)&&file&&file.tellg()>0&&file.tellg()<=std::streamoff(MAX_BYTES)){bytes.resize(size_t(file.tellg()));file.seekg(0);file.read(reinterpret_cast<char*>(bytes.data()),bytes.size());if(!file)bytes.clear();}
    std::string error;
    if(!parse(bytes.data(),bytes.size(),data,&error)) {
        // The baked neutral sculpt is compiled into the engine. Missing art
        // never returns the previous primitive hands or an invisible mesh.
        parse(reinterpret_cast<const uint8_t*>(tacticalFallbackWords),sizeof(tacticalFallbackWords),data,nullptr);
        logLine("[operator-hands] %s asset unavailable (%s); using embedded anatomical neutral mesh",names[selected],error.c_str());
    } else {data.fromDisk=true;logLine("[operator-hands] %s: %u articulated vertices, %u triangles",names[selected],unsigned(data.mesh.vertices.size()),unsigned(data.mesh.indices.size()/3));}
    return data;
}
bool pngSafe(const std::string& path) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);if(!file||file.tellg()<33||file.tellg()>std::streamoff(MAX_BYTES))return false;
    unsigned char h[33]{};file.seekg(0);file.read(reinterpret_cast<char*>(h),33);const unsigned char sig[]={137,80,78,71,13,10,26,10};
    auto be=[&](int p){return (uint32_t(h[p])<<24)|(uint32_t(h[p+1])<<16)|(uint32_t(h[p+2])<<8)|h[p+3];};
    return file&&std::memcmp(h,sig,8)==0&&be(8)==13&&std::memcmp(h+12,"IHDR",4)==0&&be(16)==1024&&be(20)==1024&&h[24]==8&&h[25]==6&&h[28]==0;
}
}
int tacticalHandsVariant(){return selected;}
void tacticalHandsSetVariant(int variant){selected=clampInt(variant,0,4);}
bool tacticalHandsAssetsReady(int variant) {
    variant=clampInt(variant,0,4);const int previous=selected;selected=variant;auto& data=load();selected=previous;
    if(data.readyAttempted)return data.ready;data.readyAttempted=true;data.ready=data.fromDisk;
    for(const char* name:{"albedo.png","normal.png","roughness.png"}) {
        const std::string path=directory(variant)+name;std::vector<unsigned char> pixels;int w=0,h=0;
        data.ready&=pngSafe(path)&&loadImagePixels(path.c_str(),pixels,w,h)&&w==1024&&h==1024&&pixels.size()==1024u*1024u*4;
    }
    return data.ready;
}
bool tacticalHandsMesh(int side,MeshBuilder& mesh,std::vector<uint8_t>& b0,std::vector<uint8_t>& b1,std::vector<float>& weights) {
    const auto& data=load();if(!data.loaded)return false;const auto offset=uint32_t(mesh.vertices.size());
    for(auto vertex:data.mesh.vertices){if(side){vertex.pos.z=-vertex.pos.z;vertex.normal.z=-vertex.normal.z;}mesh.vertices.push_back(vertex);}
    for(size_t i=0;i<data.mesh.indices.size();i+=3)for(int corner:{0,side?2:1,side?1:2})mesh.indices.push_back(offset+data.mesh.indices[i+corner]);
    b0=data.b0;b1=data.b1;weights=data.weights;return true;
}
bool tacticalHandsValidate(const std::vector<uint8_t>& bytes,std::string* error){Data data;return parse(bytes.data(),bytes.size(),data,error);}
GLuint tacticalHandsTexture(int map) {
    map=clampInt(map,0,2);auto& data=load();if(data.attempted[map])return data.textures[map];data.attempted[map]=true;
    const char* files[]={"albedo.png","normal.png","roughness.png"};const std::string path=directory(selected)+files[map];
    std::vector<unsigned char> pixels;int width=0,height=0;
    if(pngSafe(path)&&loadImagePixels(path.c_str(),pixels,width,height)&&width==1024&&height==1024&&pixels.size()==1024u*1024u*4) {
        ++textureUploads;data.textures[map]=createTextureRGBA(width,height,pixels.data(),false,true);return data.textures[map];
    }
    // Neutral physically plausible defaults preserve readable new geometry if
    // a material file is absent. No fabricated reference-derived texture.
    const unsigned char fallback[3][4]={{104,96,79,255},{128,128,255,255},{205,205,205,255}};
    ++textureUploads;data.textures[map]=createTextureRGBA(1,1,fallback[map],false,false);return data.textures[map];
}
unsigned tacticalHandsTextureUploadCount(){return textureUploads;}
void tacticalHandsDestroyTextures(){for(auto& data:variants)for(int map=0;map<3;++map){if(data.textures[map])glDeleteTextures(1,&data.textures[map]);data.textures[map]=0;data.attempted[map]=false;}}
