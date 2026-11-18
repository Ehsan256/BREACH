#include "instance_batch.h"
#include "gfx_perf.h"
#include <cstdlib>

namespace {
bool hardwareInstancing() {
    static const bool disabled=getenv("MW4_NOINSTANCING")!=nullptr;
    return !disabled&&glDrawElementsInstanced&&glVertexAttribDivisor;
}
}

void InstanceBatch::upload(const std::vector<InstanceData>& data) {
    instances=data;
    if(data.empty()||!glGenBuffers||!hardwareInstancing())return;
    if(!buffer)glGenBuffers(1,&buffer);
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    bool grew=data.size()>capacity;
    if(grew) {
        capacity=16;while(capacity<data.size())capacity*=2;
    }
    // A batch is uploaded in both shadow and colour passes. Rename its backing
    // store so updating the colour instances cannot wait for the shadow draw.
    static const bool keepBacking=getenv("MW4_NOBUFFERORPHAN")!=nullptr;
    if(grew||!keepBacking)glBufferData(GL_ARRAY_BUFFER,capacity*sizeof(InstanceData),nullptr,GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER,0,data.size()*sizeof(InstanceData),data.data());
    glBindBuffer(GL_ARRAY_BUFFER,0);
}

void InstanceBatch::draw(const Mesh& mesh,Shader& shader) const {
    if(instances.empty()||!mesh.vao||!mesh.indexCount)return;
    if(!hardwareInstancing()||!buffer) {
        shader.set1i("uInstanced",0);
        for(const auto& instance:instances) {
            shader.setMat4("uModel",instance.model);
            shader.set4f("uTintSeed",instance.tintSeed.x,instance.tintSeed.y,instance.tintSeed.z,instance.tintSeed.w);
            shader.set4f("uInstanceParams",instance.params.x,instance.params.y,instance.params.z,instance.params.w);
            mesh.draw();
        }
        return;
    }
    shader.set1i("uInstanced",1);glBindVertexArray(mesh.vao);glBindBuffer(GL_ARRAY_BUFFER,buffer);
    for(unsigned column=0;column<4;column++) {
        glEnableVertexAttribArray(8+column);
        glVertexAttribPointer(8+column,4,GL_FLOAT,GL_FALSE,sizeof(InstanceData),(void*)(sizeof(float)*4*column));
        glVertexAttribDivisor(8+column,1);
    }
    glEnableVertexAttribArray(12);glVertexAttribPointer(12,4,GL_FLOAT,GL_FALSE,sizeof(InstanceData),(void*)offsetof(InstanceData,tintSeed));glVertexAttribDivisor(12,1);
    glEnableVertexAttribArray(13);glVertexAttribPointer(13,4,GL_FLOAT,GL_FALSE,sizeof(InstanceData),(void*)offsetof(InstanceData,params));glVertexAttribDivisor(13,1);
    glDrawElementsInstanced(GL_TRIANGLES,mesh.indexCount,GL_UNSIGNED_INT,nullptr,static_cast<GLsizei>(instances.size()));
    gfxCount(static_cast<long>(mesh.indexCount)*static_cast<long>(instances.size()));
    // Attribute state belongs to this VAO. Disable instance inputs for ordinary draws.
    for(unsigned attribute=8;attribute<=13;attribute++){glVertexAttribDivisor(attribute,0);glDisableVertexAttribArray(attribute);}
    glBindBuffer(GL_ARRAY_BUFFER,0);glBindVertexArray(0);
}

void InstanceBatch::destroy() {
    if(buffer&&glDeleteBuffers)glDeleteBuffers(1,&buffer);
    buffer=0;capacity=0;instances.clear();
}

bool instanceBoundsVisible(const Mat4& vp,const Vec3& low,const Vec3& high) {
    for(int axis=0;axis<3;axis++)for(int sign:{-1,1}) {
        float plane[4];for(int column=0;column<4;column++)plane[column]=vp.m[column*4+3]+sign*vp.m[column*4+axis];
        float x=plane[0]>=0?high.x:low.x,y=plane[1]>=0?high.y:low.y,z=plane[2]>=0?high.z:low.z;
        if(plane[0]*x+plane[1]*y+plane[2]*z+plane[3]<0)return false;
    }
    return true;
}
