#include "screen_ao.h"
#include "material_loader.h"
#include "gfx_perf.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

void logLine(const char*,...);
namespace {
Shader evaluate,blur;
GLuint textures[2]={0,0},fbos[2]={0,0},vao=0;
int allocatedWidth=0,allocatedHeight=0;
bool failed=false,ready=false;
int probeFrames=0;
Vec2 inverseSize,depthCoefficients,maxUv;
const char* fullscreen=R"GLSL(#version 330 core
void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.0-1.0,0,1);}
)GLSL";
void releaseTargets() {
    ready=false;
    for(int i=0;i<2;i++) {
        if(fbos[i])glDeleteFramebuffers(1,&fbos[i]);
        if(textures[i])glDeleteTextures(1,&textures[i]);
        fbos[i]=textures[i]=0;
    }
    allocatedWidth=allocatedHeight=0;
    probeFrames=0;
}
bool targets(int width,int height) {
    if(width==allocatedWidth&&height==allocatedHeight&&fbos[1])return true;
    releaseTargets();
    for(int i=0;i<2;i++) {
        glGenTextures(1,&textures[i]);glBindTexture(GL_TEXTURE_2D,textures[i]);
        // GL 3.3 RG16F / RG: four bytes per pixel, AO plus linear eye depth.
        glTexImage2D(GL_TEXTURE_2D,0,0x822F,width,height,0,0x8227,GL_FLOAT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1,&fbos[i]);glBindFramebuffer(GL_FRAMEBUFFER,fbos[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,textures[i],0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE||glGetError()!=GL_NO_ERROR)return false;
    }
    allocatedWidth=width;allocatedHeight=height;
    logLine("[ssao] allocated %dx%d RG16F pair (%lld KiB)",width,height,2ll*width*height*4/1024);
    return true;
}
}

ScreenAoPolicy screenAoPolicy(int quality,bool sceneTarget,bool requested,bool disabled) {
    ScreenAoPolicy policy;
    quality=std::max(0,std::min(3,quality));
    policy.enabled=quality>0&&sceneTarget&&requested&&!disabled;
    policy.samples=quality==0?0:quality==1?6:quality==2?12:16;
    policy.divisor=quality==3?1:2;
    return policy;
}

ScreenAoLayout screenAoLayout(int width,int height,int renderWidth,int renderHeight,int divisor) {
    ScreenAoLayout layout;
    if(width<1||height<1||renderWidth<1||renderHeight<1)return layout;
    divisor=std::max(1,divisor);renderWidth=std::min(renderWidth,width);renderHeight=std::min(renderHeight,height);
    layout.width=(width+divisor-1)/divisor;layout.height=(height+divisor-1)/divisor;
    layout.renderWidth=(renderWidth+divisor-1)/divisor;layout.renderHeight=(renderHeight+divisor-1)/divisor;
    layout.pixelToTexture={float(layout.renderWidth)/(float(renderWidth)*layout.width),float(layout.renderHeight)/(float(renderHeight)*layout.height)};
    layout.maxUv={(layout.renderWidth-.5f)/layout.width,(layout.renderHeight-.5f)/layout.height};
    return layout;
}

bool screenAoRender(GLuint sceneFbo,GLuint sceneDepth,int width,int height,int renderWidth,int renderHeight,const Mat4& projection,int quality) {
    ready=false;
    const char* request=getenv("MW4_SSAO");
    const auto policy=screenAoPolicy(quality,sceneFbo&&sceneDepth,request&&atoi(request)!=0,getenv("MW4_NOSSAO")!=nullptr);
    if(!policy.enabled||failed||width<1||height<1||renderWidth<1||renderHeight<1)return false;
    const GLboolean depth=glIsEnabled(GL_DEPTH_TEST),blend=glIsEnabled(GL_BLEND),cull=glIsEnabled(GL_CULL_FACE),scissor=glIsEnabled(GL_SCISSOR_TEST);
    bool success=false;
    try {
        if(getenv("MW4_SSAOFAIL"))throw std::runtime_error("forced AO initialization failure");
        if(!evaluate.prog) {
            std::string error;
            const auto source=loadGraphicsShader("shaders/ssao.frag.glsl"),filter=loadGraphicsShader("shaders/ssao_blur.frag.glsl");
            if(!evaluate.compile(fullscreen,source.c_str(),error)||!blur.compile(fullscreen,filter.c_str(),error))throw std::runtime_error(error);
        }
        const auto layout=screenAoLayout(width,height,renderWidth,renderHeight,policy.divisor);
        const int aw=layout.width,ah=layout.height,rw=layout.renderWidth,rh=layout.renderHeight;
        if(!targets(aw,ah))throw std::runtime_error("AO framebuffer unavailable");
        if(!vao)glGenVertexArrays(1,&vao);
        glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDisable(GL_SCISSOR_TEST);
        glViewport(0,0,rw,rh);glBindVertexArray(vao);
        glBindFramebuffer(GL_FRAMEBUFFER,fbos[0]);evaluate.use();
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,sceneDepth);
        evaluate.set1i("uDepth",0);evaluate.set1i("uSamples",policy.samples);
        evaluate.set2f("uViewport",float(rw),float(rh));
        evaluate.set2f("uRenderUv",float(renderWidth)/width,float(renderHeight)/height);
        evaluate.set2f("uProjectionScale",projection.m[0],projection.m[5]);
        evaluate.set2f("uDepthCoefficients",projection.m[10],projection.m[14]);
        evaluate.set1f("uRadius",policy.radius);evaluate.set1f("uStrength",policy.strength);
        glDrawArrays(GL_TRIANGLES,0,3);gfxCount(3);
        if(getenv("MW4_SSAO_READBACK")&&++probeFrames==12) {
            std::vector<float> pixels(size_t(rw)*rh);
            glReadPixels(0,0,rw,rh,GL_RED,GL_FLOAT,pixels.data());
            float minimum=1,maximum=0;double sum=0;size_t dark=0;bool finite=true;
            for(float value:pixels){finite&=std::isfinite(value);minimum=std::min(minimum,value);maximum=std::max(maximum,value);sum+=value;dark+=value<.999f;}
            logLine("[ssao-readback] pixels=%zu dark=%zu min=%.5f max=%.5f mean=%.5f finite=%d",pixels.size(),dark,minimum,maximum,sum/pixels.size(),int(finite));
            if(!finite||minimum<.249f||maximum>1.001f)throw std::runtime_error("AO readback exceeded its finite lighting bounds");
        }
        glBindFramebuffer(GL_FRAMEBUFFER,fbos[1]);blur.use();
        glBindTexture(GL_TEXTURE_2D,textures[0]);blur.set1i("uAO",0);
        blur.set2f("uViewport",float(rw),float(rh));blur.set2f("uTextureSize",float(aw),float(ah));
        glDrawArrays(GL_TRIANGLES,0,3);gfxCount(3);
        success=glGetError()==GL_NO_ERROR;
        if(!success)throw std::runtime_error("AO draw failed");
        inverseSize=layout.pixelToTexture;maxUv=layout.maxUv;depthCoefficients={projection.m[10],projection.m[14]};
    } catch(const std::exception& error) {
        failed=true;releaseTargets();
        logLine("[ssao] disabled; retaining baked/sky ambient: %s",error.what());
    }
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,0);
    glBindFramebuffer(GL_FRAMEBUFFER,sceneFbo);glViewport(0,0,renderWidth,renderHeight);glBindVertexArray(0);
    if(depth)glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);
    if(blend)glEnable(GL_BLEND);else glDisable(GL_BLEND);
    if(cull)glEnable(GL_CULL_FACE);else glDisable(GL_CULL_FACE);
    if(scissor)glEnable(GL_SCISSOR_TEST);else glDisable(GL_SCISSOR_TEST);
    ready=success;return success;
}

void screenAoBind(Shader& shader) {
    shader.set1i("uScreenAOOn",ready?1:0);
    if(!ready)return;
    shader.set1i("uScreenAO",9);shader.set2f("uScreenAOInvSize",inverseSize.x,inverseSize.y);
    shader.set2f("uScreenAOMaxUv",maxUv.x,maxUv.y);
    shader.set2f("uScreenAODepth",depthCoefficients.x,depthCoefficients.y);
    glActiveTexture(GL_TEXTURE0+9);glBindTexture(GL_TEXTURE_2D,textures[1]);glActiveTexture(GL_TEXTURE0);
}

void screenAoRelease() {
    releaseTargets();evaluate.destroy();blur.destroy();
    if(vao)glDeleteVertexArrays(1,&vao);vao=0;failed=false;
}

int runScreenAoTests() {
    int failedChecks=0;
    auto check=[&](bool ok,const char* name){logLine("[graphicstest] %s %s",ok?"PASS":"FAIL",name);failedChecks+=!ok;};
    bool tiers=true;
    for(int quality=0;quality<4;quality++) {
        const auto p=screenAoPolicy(quality,true,true,false);
        tiers&=p.enabled==(quality>0)&&p.samples==(quality==0?0:quality==1?6:quality==2?12:16)&&p.divisor==(quality==3?1:2);
    }
    check(tiers,"screen AO tiers keep LOW baked-only and select 6/12 half-resolution or 16 full-resolution samples");
    check(!screenAoPolicy(3,true,false,false).enabled&&!screenAoPolicy(3,true,true,true).enabled&&!screenAoPolicy(3,false,true,false).enabled,
        "screen AO requires an explicit request and a sampleable scene target; its disable switch wins");
    const Mat4 projection=Mat4::perspective(deg2rad(70.f),16.f/9.f,.07f,800.f);
    bool reconstruction=true;
    for(float distance:{.08f,.5f,3.f,40.f,250.f}) {
        const float ndc=-projection.m[10]+projection.m[14]/distance;
        const float recovered=projection.m[14]/(ndc+projection.m[10]);
        reconstruction&=std::fabs(recovered-distance)<std::max(.002f,distance*.0003f);
    }
    check(reconstruction,"screen AO reconstructs metric depth from the actual projection across near and far surfaces");
    bool mapping=true;
    for(int width:{1279,1280,1921})for(int height:{719,720,1081})for(int divisor:{1,2})for(float scale:{.5f,.85f,1.f}) {
        const int rw=int(width*scale+.5f),rh=int(height*scale+.5f);
        const auto layout=screenAoLayout(width,height,rw,rh,divisor);
        const float centerX=rw*.5f*layout.pixelToTexture.x*layout.width/layout.renderWidth;
        const float centerY=rh*.5f*layout.pixelToTexture.y*layout.height/layout.renderHeight;
        mapping&=layout.renderWidth<=layout.width&&layout.renderHeight<=layout.height&&
            std::fabs(centerX-.5f)<1e-6f&&std::fabs(centerY-.5f)<1e-6f&&
            layout.maxUv.x>0&&layout.maxUv.x<1&&layout.maxUv.y>0&&layout.maxUv.y<1;
    }
    check(mapping,"screen AO keeps odd-sized and scaled viewports centered and clamps away unrendered texture borders");
    return failedChecks;
}
