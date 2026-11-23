#include "static_model.h"
#include "material_loader.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

namespace {
struct Reader {
    const std::vector<unsigned char>& bytes;size_t at=0;bool valid=true;
    bool read(void* destination,size_t count) {
        if(!valid||at>bytes.size()||count>bytes.size()-at){valid=false;return false;}
        std::memcpy(destination,bytes.data()+at,count);at+=count;return true;
    }
    template<class T>T get(){T value{};read(&value,sizeof(value));return value;}
};
bool finite(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
struct DiskVertex {float position[3],normal[3],uv[2],tangent[4],wind[2];};
static_assert(sizeof(DiskVertex)==56,"BMESH001 vertex format");
}

bool parseStaticModel(const std::vector<unsigned char>& bytes,StaticModel& model,std::string& error) {
    model=StaticModel();error.clear();
    auto fail=[&](const char* reason){error=reason;return false;};
    if(bytes.size()<48||bytes.size()>64u*1024u*1024u)return fail("static model file exceeds size bounds");
    Reader reader{bytes};char magic[8];reader.read(magic,8);
    unsigned version=reader.get<uint32_t>(),lodCount=reader.get<uint32_t>();
    if(std::memcmp(magic,"BMESH001",8)||version!=1||lodCount<1||lodCount>4)return fail("unsupported static model header");
    StaticModel result;result.low=reader.get<Vec3>();result.high=reader.get<Vec3>();
    if(!finite(result.low)||!finite(result.high)||result.low.x>result.high.x||result.low.y>result.high.y||result.low.z>result.high.z||
       length2(result.low)>1000000||length2(result.high)>1000000)return fail("invalid static model bounds");
    float previous=-1;size_t totalVertices=0,totalIndices=0;
    for(unsigned l=0;l<lodCount;l++) {
        StaticModelLod lod;lod.distance=reader.get<float>();unsigned count=reader.get<uint32_t>();
        if(!reader.valid||!std::isfinite(lod.distance)||lod.distance<0||lod.distance<=previous||lod.distance>1000||count<1||count>32)return fail("invalid static model LOD");
        previous=lod.distance;
        for(unsigned p=0;p<count;p++) {
            char name[64];reader.read(name,sizeof(name));
            StaticModelPart part;part.flags=reader.get<uint32_t>();
            unsigned nv=reader.get<uint32_t>(),ni=reader.get<uint32_t>();
            if(!reader.valid||!std::memchr(name,0,sizeof(name))||!name[0]||part.flags>3||nv<3||nv>250000||ni<3||ni>1500000||ni%3)return fail("invalid static model part");
            part.name=name;totalVertices+=nv;totalIndices+=ni;
            if(totalVertices>1000000||totalIndices>6000000||size_t(nv)*sizeof(DiskVertex)+size_t(ni)*4>bytes.size()-reader.at)return fail("static model topology exceeds payload bounds");
            part.vertices.resize(nv);part.indices.resize(ni);
            for(auto& vertex:part.vertices) {
                DiskVertex disk=reader.get<DiskVertex>();
                vertex.pos={disk.position[0],disk.position[1],disk.position[2]};
                vertex.normal={disk.normal[0],disk.normal[1],disk.normal[2]};
                vertex.uv={disk.uv[0],disk.uv[1]};vertex.tangent={disk.tangent[0],disk.tangent[1],disk.tangent[2],disk.tangent[3]};
                vertex.color={disk.wind[0],disk.wind[1],1};
                float normalLength=length2(vertex.normal);
                Vec3 tangent(disk.tangent[0],disk.tangent[1],disk.tangent[2]);
                if(!reader.valid||!finite(vertex.pos)||!finite(vertex.normal)||normalLength<.8f||normalLength>1.2f||!finite(tangent)||!std::isfinite(disk.tangent[3])||std::fabs(disk.tangent[3])>1.001f||
                   !std::isfinite(vertex.uv.x)||!std::isfinite(vertex.uv.y)||std::fabs(vertex.uv.x)>128||std::fabs(vertex.uv.y)>128||
                   !std::isfinite(disk.wind[0])||!std::isfinite(disk.wind[1])||disk.wind[0]<0||disk.wind[0]>1||disk.wind[1]<0||disk.wind[1]>1)return fail("invalid static model vertex");
                const Vec3 e(.002f);
                if(vertex.pos.x<result.low.x-e.x||vertex.pos.y<result.low.y-e.y||vertex.pos.z<result.low.z-e.z||vertex.pos.x>result.high.x+e.x||vertex.pos.y>result.high.y+e.y||vertex.pos.z>result.high.z+e.z)return fail("static model vertex exceeds declared bounds");
            }
            reader.read(part.indices.data(),size_t(ni)*4);
            for(auto index:part.indices)if(index>=nv)return fail("static model index exceeds vertex count");
            lod.parts.push_back(std::move(part));
        }
        result.lods.push_back(std::move(lod));
    }
    if(!reader.valid||reader.at!=bytes.size())return fail("trailing or truncated static model data");
    model=std::move(result);return true;
}

bool loadStaticModel(const std::string& relative,StaticModel& model,std::string& error) {
    auto path=graphicsAssetPath(relative);
    if(path.empty()){model=StaticModel();error="missing static model: "+relative;return false;}
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    auto length=file.tellg();
    if(length<0||length>64u*1024u*1024u){model=StaticModel();error="static model exceeds file budget";return false;}
    std::vector<unsigned char> bytes(static_cast<size_t>(length));file.seekg(0);
    if(!file.read(reinterpret_cast<char*>(bytes.data()),bytes.size())){model=StaticModel();error="cannot read static model";return false;}
    return parseStaticModel(bytes,model,error);
}
