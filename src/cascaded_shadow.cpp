#include "cascaded_shadow.h"
#include "render.h"
#include "frame_constants.h"
#include <cstdlib>

void logLine(const char*,...);
namespace {
GLuint atlas=0,fbo=0;
int preparedTier=-1,failedTier=-1;
ShadowAtlasLayout layout;
bool allocate(int quality) {
    if(preparedTier==quality&&atlas&&fbo)return true;
    if(failedTier==quality)return false;
    const auto wanted=shadowAtlasLayout(quality);
    GLint maximum=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximum);
    if(!shadowAtlasLayoutValid(wanted)||maximum<wanted.width||maximum<wanted.height){failedTier=quality;return false;}
    GLuint nextTexture=0,nextFbo=0;GLint depthBits=0;bool valid=false;
    const bool faultProbe=getenv("MW4_CSMFAILALLOC")!=nullptr;
    glGenTextures(1,&nextTexture);glGenFramebuffers(1,&nextFbo);
    const bool prefer24=getenv("MW4_CSMD24")!=nullptr;
    const GLint formats[]={prefer24?GLint(GL_DEPTH_COMPONENT24):GLint(0x81A5),prefer24?GLint(0x81A5):GLint(GL_DEPTH_COMPONENT24)};
    for(GLint format:formats) { // GL_DEPTH_COMPONENT16, bandwidth first
        while(glGetError()!=GL_NO_ERROR){}
        glBindTexture(GL_TEXTURE_2D,nextTexture);
        glTexImage2D(GL_TEXTURE_2D,0,faultProbe?0:format,wanted.width,wanted.height,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_BORDER);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,0x884E); // GL_COMPARE_REF_TO_TEXTURE (also private to render.cpp)
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_FUNC,GL_LEQUAL);
        const float border[]={1,1,1,1};glTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_BORDER_COLOR,border);
        glBindFramebuffer(GL_FRAMEBUFFER,nextFbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,nextTexture,0);
        glDrawBuffer(GL_NONE);glReadBuffer(GL_NONE);
        const GLenum status=glCheckFramebufferStatus(GL_FRAMEBUFFER),error=glGetError();
        if(status==GL_FRAMEBUFFER_COMPLETE&&error==GL_NO_ERROR){
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,0x884A,&depthBits); // GL_TEXTURE_DEPTH_SIZE
            valid=true;break;
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);glBindTexture(GL_TEXTURE_2D,0);
    if(!valid) {
        glDeleteTextures(1,&nextTexture);glDeleteFramebuffers(1,&nextFbo);failedTier=quality;
        logLine("[csm] atlas allocation failed for tier %d; single-map fallback",quality);return false;
    }
    if(atlas)glDeleteTextures(1,&atlas);if(fbo)glDeleteFramebuffers(1,&fbo);
    atlas=nextTexture;fbo=nextFbo;layout=wanted;preparedTier=quality;failedTier=-1;
    logLine("[csm] tier %d: %d cascades, %dx%d D%d depth atlas; MW4_NOCSM selects single-map control",quality,layout.count,layout.width,layout.height,depthBits);
    return true;
}
}
unsigned cascadedShadowPrepare(int map,int quality,bool sun,const Vec3& camera,const Vec3& forward,const Vec3& up,
                               float tanX,float tanY,const Vec3& light,CascadedShadowFrame& frame) {
    frame={};quality=clampInt(quality,0,3);
    // The Desert slice establishes the cost/quality contract before global rollout.
    // An arbitrary fragment override may know only the old single-map interface.
    // Physical surface programs require the validated shared block on this
    // driver. Legacy actors still use their tested individual cascade fields.
    if(map!=2||quality==0||!sun||!frameConstantsReady()||getenv("MW4_NOCSM")||getenv("MW4_SCENEFS"))return 0;
    if(!allocate(quality))return 0;
    static const float ranges[]={40,80,130,220};
    if(!buildCascadedShadowFrame(layout,camera,forward,up,tanX,tanY,light,ranges[quality],frame))return 0;
    return atlas;
}
void cascadedShadowBegin() {
    glBindFramebuffer(GL_FRAMEBUFFER,fbo);glViewport(0,0,layout.width,layout.height);
    // A full clear lets Intel retain its fast-clear/depth-compression path.
    // Clearing each tile separately increased the later shadow sampling cost.
    glDisable(GL_SCISSOR_TEST);glDepthMask(GL_TRUE);glClear(GL_DEPTH_BUFFER_BIT);glCullFace(GL_FRONT);
}
void cascadedShadowTile(int index) {
    if(index<0||index>=layout.count)return;
    auto tile=layout.tiles[index];glViewport(tile.x,tile.y,tile.size,tile.size);
    glEnable(GL_SCISSOR_TEST);glScissor(tile.x,tile.y,tile.size,tile.size);
}
void cascadedShadowEnd(int width,int height) {
    glDisable(GL_SCISSOR_TEST);glCullFace(GL_BACK);glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,width,height);
}
void cascadedShadowUniforms(Shader& shader,const CascadedShadowFrame& frame) {
    if(frameConstantsBound(shader.prog))return;
    shader.set1i("uCascadeCount",frame.count);
    if(!frame.count)return;
    glUniformMatrix4fv(shader.u("uCascadeVP"),4,GL_FALSE,frame.matrices[0].m);
    glUniform4fv(shader.u("uCascadeRect"),4,&frame.rectangles[0].x);
    glUniform4fv(shader.u("uCascadeSample"),4,&frame.sampling[0].x);
    shader.set4f("uCascadeSplits",frame.splits.x,frame.splits.y,frame.splits.z,frame.splits.w);
    shader.set3f("uCascadeForward",Vec3(frame.forward.x,frame.forward.y,frame.forward.z));
}
void cascadedShadowRelease() {
    if(atlas)glDeleteTextures(1,&atlas);if(fbo)glDeleteFramebuffers(1,&fbo);
    atlas=fbo=0;preparedTier=failedTier=-1;layout={};
}
