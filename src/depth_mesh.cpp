#include "depth_mesh.h"
#include "gfx_perf.h"
#include <cstdlib>
#include <unordered_map>

namespace {
struct DepthStream {GLuint vao=0,vbo=0;};
std::unordered_map<GLuint,DepthStream> streams;
bool capturing=false;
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
