#include "static_model.h"
#include "material_loader.h"
#include <windows.h>
#include <cstring>
#include <fstream>
#include <iterator>

void logLine(const char*,...);

int runStaticModelTests() {
    int failed=0;
    auto check=[&](bool result,const char* name){logLine("[graphicstest] %s %s",result?"PASS":"FAIL",name);if(!result)failed++;};
    const auto reference=graphicsAssetPath("models/plants/shrub_03_a.bmesh");
    const auto slash=reference.find_last_of("\\/");
    const auto root=slash==std::string::npos?std::string():reference.substr(0,slash+1);
    WIN32_FIND_DATAA entry{};HANDLE search=root.empty()?INVALID_HANDLE_VALUE:FindFirstFileA((root+"*.bmesh").c_str(),&entry);
    int count=0,cactusParts=0,pines=0,deadTrees=0,broadleaves=0;bool valid=search!=INVALID_HANDLE_VALUE,ordered=true,cutouts=true,opaqueCacti=true,pineLods=true,deadLods=true,broadleafLods=true;
    if(search!=INVALID_HANDLE_VALUE) {
        do {
            if(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;
            std::ifstream file(root+entry.cFileName,std::ios::binary);
            std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file),{}};
            StaticModel model;std::string error;
            if(!parseStaticModel(bytes,model,error)) {valid=false;logLine("[graphicstest] model error %s: %s",entry.cFileName,error.c_str());continue;}
            count++;ordered&=model.lods.size()==3;
            size_t previous=static_cast<size_t>(-1);
            for(const auto& lod:model.lods) {
                size_t triangles=0;for(const auto& part:lod.parts)triangles+=part.indices.size()/3;
                for(const auto& part:lod.parts) {
                    bool cactus=part.name=="cactus_skin"||part.name=="cactus_spines";
                    if(cactus) {
                        cactusParts++;opaqueCacti&=part.flags==0;
                        for(const auto& vertex:part.vertices)opaqueCacti&=vertex.color.x==0&&vertex.color.y==0;
                    } else if(part.name!="palm_bark"&&part.name!="bark")cutouts&=(part.flags&3)==3;
                    if(part.name=="bark")pineLods&=part.flags==0;
                }
                ordered&=triangles>0&&triangles<=previous;previous=triangles;
            }
            if(std::strncmp(entry.cFileName,"temperate_pine_",15)==0) {
                pines++;size_t nearTriangles=0,farTriangles=0;
                for(size_t lod=0;lod<model.lods.size();lod++) {
                    bool bark=false,needles=false;
                    for(const auto& part:model.lods[lod].parts) {
                        bark|=part.name=="bark"&&part.flags==0;
                        needles|=part.name=="pine_needles"&&(part.flags&3)==3;
                        if(lod==0)nearTriangles+=part.indices.size()/3;
                        if(lod==2)farTriangles+=part.indices.size()/3;
                    }
                    pineLods&=bark&&needles;
                }
                pineLods&=model.high.y>7&&model.high.y<10&&std::fabs(model.low.y)<.05f&&farTriangles*4<nearTriangles;
            }
            if(std::strncmp(entry.cFileName,"dead_",5)==0) {
                deadTrees++;size_t nearTriangles=0,farTriangles=0;
                for(size_t lod=0;lod<model.lods.size();lod++) {
                    deadLods&=model.lods[lod].parts.size()==1;
                    for(const auto& part:model.lods[lod].parts) {
                        deadLods&=part.name=="bark"&&part.flags==0;
                        if(lod==0)nearTriangles+=part.indices.size()/3;
                        if(lod==2)farTriangles+=part.indices.size()/3;
                    }
                }
                deadLods&=model.high.y>5&&model.high.y<10&&std::fabs(model.low.y)<.05f&&farTriangles*2<nearTriangles;
            }
            if(std::strncmp(entry.cFileName,"broadleaf_tree_",15)==0) {
                broadleaves++;size_t nearTriangles=0,farTriangles=0;
                for(size_t lod=0;lod<model.lods.size();lod++) {
                    bool bark=false,leaves=false;
                    for(const auto& part:model.lods[lod].parts) {
                        bark|=part.name=="bark"&&part.flags==0;
                        leaves|=part.name=="broadleaf_leaves"&&(part.flags&3)==3;
                        if(lod==0)nearTriangles+=part.indices.size()/3;
                        if(lod==2)farTriangles+=part.indices.size()/3;
                    }
                    broadleafLods&=bark&&leaves;
                }
                broadleafLods&=model.high.y>5&&model.high.y<10&&std::fabs(model.low.y)<.05f&&farTriangles*2<nearTriangles;
            }
        } while(FindNextFileA(search,&entry));
        FindClose(search);
    }
    check(valid&&count>=51,"all imported plant variants decode independently of the runtime Vertex layout");
    check(count>0&&ordered,"every plant has three valid LOD ranges with non-increasing triangle counts");
    check(count>0&&cutouts,"foliage atlas parts retain cutout and two-sided flags even when source glTF JPEG omitted alphaMode");
    check(cactusParts>=12&&opaqueCacti,"cactus skin and near-range spine parts remain opaque one-sided geometry with zero wind weights at every LOD");
    check(pines==2&&pineLods,"both metric pine variants retain opaque bark and cutout needles while dropping over three quarters of far geometry");
    check(deadTrees==2&&deadLods,"bare snag and spreading tree keep opaque connected bark at all three LODs with over half the far triangles removed");
    check(broadleaves==2&&broadleafLods,"broadleaf variants retain opaque wood and two-sided leaf sprigs across authored metric LODs");
    std::ifstream file(reference,std::ios::binary);
    std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file),{}};
    if(bytes.size()>124) {
        auto rejects=[&](const std::vector<unsigned char>& data){StaticModel model;std::string error;return !parseStaticModel(data,model,error)&&model.lods.empty()&&!error.empty();};
        bool truncated=true;
        for(size_t length:{size_t(0),size_t(8),size_t(39),size_t(47),size_t(111),size_t(123),bytes.size()/2,bytes.size()-1}) {
            std::vector<unsigned char> copy(bytes.begin(),bytes.begin()+length);truncated&=rejects(copy);
        }
        check(truncated,"truncated model headers, vertices and final indices fail without partial publication");
        auto countBytes=bytes;std::memset(countBytes.data()+116,255,4);
        check(rejects(countBytes),"malicious model vertex count fails before allocation");
        uint32_t vertices=0;std::memcpy(&vertices,bytes.data()+116,4);
        auto indexBytes=bytes;std::memset(indexBytes.data()+124+size_t(vertices)*56,255,4);
        check(rejects(indexBytes),"out-of-range model indices are rejected");
        auto bounds=bytes;uint32_t nan=0x7fc00000u;std::memcpy(bounds.data()+16,&nan,4);
        check(rejects(bounds),"non-finite declared model bounds are rejected");
        auto trailing=bytes;trailing.push_back(0);check(rejects(trailing),"unexpected model trailing bytes are rejected");
    } else check(false,"static model corruption fixture exists");
    return failed;
}
