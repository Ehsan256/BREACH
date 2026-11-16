#include "depth_mesh.h"
#include "gfx_perf.h"
#include "instance_batch.h"
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <unordered_map>

namespace {
struct DepthStream {GLuint vao=0,vbo=0;};
std::unordered_map<GLuint,DepthStream> streams;
bool capturing=false;
struct ShadowGpuBatch {GLuint vao=0,vbo=0;int count=0;Vec3 low,high;};
std::vector<ShadowGpuBatch> shadowBatches;
bool disabled(){static bool value=getenv("MW4_NODEPTHSTREAM")!=nullptr;return value;}
}

DepthMeshCapture::DepthMeshCapture(){previous=capturing;capturing=!disabled();}
DepthMeshCapture::~DepthMeshCapture(){capturing=previous;}

void depthMeshReleased(GLuint colorVao) {
    auto found=streams.find(colorVao);if(found==streams.end())return;
    if(found->second.vao)glDeleteVertexArrays(1,&found->second.vao);
    if(found->second.vbo)glDeleteBuffers(1,&found->second.vbo);
    streams.erase(found);
}

void depthMeshUploaded(const Mesh& mesh,const std::vector<Vertex>& vertices) {
    depthMeshReleased(mesh.vao);
    if(!capturing||!mesh.vao||vertices.empty())return;
    std::vector<Vec3> positions;positions.reserve(vertices.size());
    for(const auto& vertex:vertices)positions.push_back(vertex.pos);
    DepthStream stream;glGenVertexArrays(1,&stream.vao);glGenBuffers(1,&stream.vbo);
    glBindVertexArray(stream.vao);glBindBuffer(GL_ARRAY_BUFFER,stream.vbo);
    glBufferData(GL_ARRAY_BUFFER,positions.size()*sizeof(Vec3),positions.data(),GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,mesh.ebo);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vec3),nullptr);
    glBindVertexArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);
    gfxMeshBytes+=positions.size()*sizeof(Vec3);
    streams.emplace(mesh.vao,stream);
}

void drawMeshDepth(const Mesh& mesh) {
    auto stream=streams.find(mesh.vao);
    if(disabled()||stream==streams.end()){mesh.draw();return;}
    if(!mesh.indexCount)return;
    glBindVertexArray(stream->second.vao);glDrawElements(GL_TRIANGLES,mesh.indexCount,GL_UNSIGNED_INT,nullptr);
    gfxCount(mesh.indexCount);
}

std::vector<ShadowDepthBatch> buildShadowDepthBatches(const MeshBuilder* meshes,int count) {
    std::vector<ShadowDepthBatch> result;std::map<std::pair<int,int>,size_t> cells;
    if(!meshes||count<0||count>256)return result;
    for(int material=0;material<count;material++) {
        const auto& mesh=meshes[material];
        if(mesh.indices.size()%3)throw std::runtime_error("Unaligned static shadow triangles");
        for(size_t i=0;i<mesh.indices.size();i+=3) {
            Vec3 points[3],center;
            for(int k=0;k<3;k++) {
                auto index=mesh.indices[i+k];if(index>=mesh.vertices.size())throw std::runtime_error("Invalid static shadow index");
                points[k]=mesh.vertices[index].pos;center+=points[k]*(1.f/3.f);
                if(!std::isfinite(points[k].x)||!std::isfinite(points[k].y)||!std::isfinite(points[k].z)||
                   std::fabs(points[k].x)>100000||std::fabs(points[k].y)>100000||std::fabs(points[k].z)>100000)
                    throw std::runtime_error("Invalid static shadow position");
            }
            auto key=std::make_pair(int(std::floor(center.x/16)),int(std::floor(center.z/16)));
            auto found=cells.find(key);size_t cell;
            if(found==cells.end()) {
                cell=result.size();cells[key]=cell;ShadowDepthBatch batch;batch.low=batch.high=points[0];result.push_back(std::move(batch));
            } else cell=found->second;
            auto& batch=result[cell];
            for(const auto& point:points){batch.low=minv(batch.low,point);batch.high=maxv(batch.high,point);batch.triangles.push_back(point);}
        }
    }
    return result;
}

void releaseShadowDepthBatches() {
    for(auto& batch:shadowBatches){if(batch.vao)glDeleteVertexArrays(1,&batch.vao);if(batch.vbo)glDeleteBuffers(1,&batch.vbo);}
    shadowBatches.clear();
}
void uploadShadowDepthBatches(const MeshBuilder* meshes,int count) {
    releaseShadowDepthBatches();if(!glGenVertexArrays)return;
    try {
        auto source=buildShadowDepthBatches(meshes,count);
        while(glGetError()!=GL_NO_ERROR){}
        for(const auto& batch:source) {
            shadowBatches.push_back({});auto& gpu=shadowBatches.back();gpu.low=batch.low;gpu.high=batch.high;gpu.count=int(batch.triangles.size());
            glGenVertexArrays(1,&gpu.vao);glGenBuffers(1,&gpu.vbo);glBindVertexArray(gpu.vao);glBindBuffer(GL_ARRAY_BUFFER,gpu.vbo);
            glBufferData(GL_ARRAY_BUFFER,batch.triangles.size()*sizeof(Vec3),batch.triangles.data(),GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vec3),nullptr);
            if(!gpu.vao||!gpu.vbo||glGetError()!=GL_NO_ERROR)throw std::runtime_error("Static shadow upload unavailable");
            gfxMeshBytes+=batch.triangles.size()*sizeof(Vec3);
        }
    } catch(...) {releaseShadowDepthBatches();} // the original immutable meshes remain a valid fallback
    glBindVertexArray(0);glBindBuffer(GL_ARRAY_BUFFER,0);
}
bool drawShadowDepthBatches(const Mat4& vp,const CascadedShadowFrame& cascades,int cascade,const Vec3& camera,const Vec3& light) {
    if(shadowBatches.empty())return false;
    for(const auto& batch:shadowBatches) {
        if(!instanceBoundsVisible(vp,batch.low,batch.high)||!cascadedShadowCasterVisible(cascades,cascade,camera,light,batch.low,batch.high,-2.f))continue;
        glBindVertexArray(batch.vao);glDrawArrays(GL_TRIANGLES,0,batch.count);gfxCount(batch.count);
    }
    return true;
}
