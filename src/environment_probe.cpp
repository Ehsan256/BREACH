#include "environment_probe.h"
#include "settings.h"
#include "render.h"
#include "sky_environment.h"
#include "frame_constants.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

void logLine(const char*,...);
namespace {
constexpr GLenum cubeTarget=0x8513,cubeFace=0x8515,cubeBinding=0x8514;
constexpr GLenum currentProgram=0x8B8D,vertexArrayBinding=0x85B5,activeTexture=0x84E0;
constexpr GLenum drawFramebufferBinding=0x8CA6,readFramebufferBinding=0x8CAA;
GLuint probe=0;EnvironmentSH coefficients{};
float referenceLuminance=1,maxLod=0;
bool available=false;int preparedTier=-1;
Vec3 preparedSun;float preparedNight=-1;
float luminance(const Vec3& c){return .2126f*c.x+.7152f*c.y+.0722f*c.z;}
std::array<float,9> basis(const Vec3& n) {
    return {.282094792f,.488602512f*n.y,.488602512f*n.z,.488602512f*n.x,
        1.092548431f*n.x*n.y,1.092548431f*n.y*n.z,.315391565f*(3*n.z*n.z-1),
        1.092548431f*n.x*n.z,.546274215f*(n.x*n.x-n.y*n.y)};
}
bool validCube(const EnvironmentCube& cube) {
    if(cube.size<1||cube.size>512)return false;
    for(const auto& face:cube.faces)if(face.size()!=size_t(cube.size)*cube.size)return false;
    return true;
}
float radicalInverse(unsigned bits) {
    bits=(bits<<16)|(bits>>16);
    bits=((bits&0x55555555u)<<1)|((bits&0xaaaaaaaau)>>1);
    bits=((bits&0x33333333u)<<2)|((bits&0xccccccccu)>>2);
    bits=((bits&0x0f0f0f0fu)<<4)|((bits&0xf0f0f0f0u)>>4);
    bits=((bits&0x00ff00ffu)<<8)|((bits&0xff00ff00u)>>8);
    return float(double(bits)*2.3283064365386963e-10);
}
// Capturing a probe may happen between maps, while the HDR FBO is bound. Restore
// every state changed here, including separate read/draw targets and texture unit.
struct CaptureState {
    GLint viewport[4],drawFbo,readFbo,program,vao,buffer,unit,texture,cube,noise;
    GLboolean depth,cull,blend,scissor,seamless,colorMask[4];
    CaptureState() {
        glGetIntegerv(GL_VIEWPORT,viewport);glGetIntegerv(drawFramebufferBinding,&drawFbo);glGetIntegerv(readFramebufferBinding,&readFbo);
        glGetIntegerv(currentProgram,&program);glGetIntegerv(vertexArrayBinding,&vao);glGetIntegerv(0x8894,&buffer);glGetIntegerv(activeTexture,&unit);
        glActiveTexture(GL_TEXTURE0+4);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
        glGetIntegerv(cubeBinding,&cube);glActiveTexture(GL_TEXTURE0+5);glGetIntegerv(GL_TEXTURE_BINDING_2D,&noise);
        depth=glIsEnabled(GL_DEPTH_TEST);cull=glIsEnabled(GL_CULL_FACE);blend=glIsEnabled(GL_BLEND);scissor=glIsEnabled(GL_SCISSOR_TEST);
        glGetBooleanv(GL_COLOR_WRITEMASK,colorMask);
        seamless=glIsEnabled(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    }
    ~CaptureState() {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,drawFbo);glBindFramebuffer(GL_READ_FRAMEBUFFER,readFbo);
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);glUseProgram(program);glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,buffer);
        auto restore=[](GLenum cap,GLboolean on){if(on)glEnable(cap);else glDisable(cap);};
        restore(GL_DEPTH_TEST,depth);restore(GL_CULL_FACE,cull);restore(GL_BLEND,blend);restore(GL_SCISSOR_TEST,scissor);
        restore(GL_TEXTURE_CUBE_MAP_SEAMLESS,seamless);
        glColorMask(colorMask[0],colorMask[1],colorMask[2],colorMask[3]);
        glActiveTexture(GL_TEXTURE0+4);glBindTexture(GL_TEXTURE_2D,texture);glBindTexture(cubeTarget,cube);
        glActiveTexture(GL_TEXTURE0+5);glBindTexture(GL_TEXTURE_2D,noise);glActiveTexture(unit);
    }
};
}

Vec3 environmentDirection(int face,float u,float v) {
    switch(face) {
        case 0:return normalize(Vec3(1,-v,-u));case 1:return normalize(Vec3(-1,-v,u));
        case 2:return normalize(Vec3(u,1,v));case 3:return normalize(Vec3(u,-1,-v));
        case 4:return normalize(Vec3(u,-v,1));case 5:return normalize(Vec3(-u,-v,-1));
        default:throw std::invalid_argument("Invalid cubemap face");
    }
}

Vec3 environmentSample(const EnvironmentCube& cube,const Vec3& d) {
    if(cube.size<1||!std::isfinite(d.x)||!std::isfinite(d.y)||!std::isfinite(d.z))return {};
    Vec3 a(std::fabs(d.x),std::fabs(d.y),std::fabs(d.z));float u=0,v=0;int face=0;
    if(a.x>=a.y&&a.x>=a.z) {if(a.x<1e-10f)return {};face=d.x>0?0:1;u=(d.x>0?-d.z:d.z)/a.x;v=-d.y/a.x;}
    else if(a.y>=a.z){face=d.y>0?2:3;u=d.x/a.y;v=(d.y>0?d.z:-d.z)/a.y;}
    else {face=d.z>0?4:5;u=(d.z>0?d.x:-d.x)/a.z;v=-d.y/a.z;}
    if(cube.faces[face].size()!=size_t(cube.size)*cube.size)return {};
    float x=(u*.5f+.5f)*cube.size-.5f,y=(v*.5f+.5f)*cube.size-.5f;
    int ix=int(std::floor(x)),iy=int(std::floor(y));float fx=x-ix,fy=y-iy;
    auto pixel=[&](int px,int py){return cube.faces[face][size_t(clampInt(py,0,cube.size-1))*cube.size+clampInt(px,0,cube.size-1)];};
    auto mix=[](Vec3 a,Vec3 b,float t){return a+(b-a)*t;};
    return mix(mix(pixel(ix,iy),pixel(ix+1,iy),fx),mix(pixel(ix,iy+1),pixel(ix+1,iy+1),fx),fy);
}

EnvironmentSH environmentProject(const EnvironmentCube& cube) {
    if(!validCube(cube))throw std::invalid_argument("Invalid environment cube");
    EnvironmentSH sh{};double total=0;
    for(int face=0;face<6;face++)for(int y=0;y<cube.size;y++)for(int x=0;x<cube.size;x++) {
        float u=(x+.5f)*2/cube.size-1,v=(y+.5f)*2/cube.size-1;
        float weight=4.f/(cube.size*cube.size*std::pow(1+u*u+v*v,1.5f));
        auto b=basis(environmentDirection(face,u,v));const Vec3& color=cube.faces[face][size_t(y)*cube.size+x];
        for(int i=0;i<9;i++)sh[i]+=color*(weight*b[i]);
        total+=weight;
    }
    // Store irradiance / pi: Lambert convolution factors for bands 0, 1, 2.
    for(int i=0;i<9;i++)sh[i]=sh[i]*float((4*PI/total)*(i==0?1.:i<4?2./3.:.25));
    return sh;
}

Vec3 environmentDiffuse(const EnvironmentSH& sh,const Vec3& normal) {
    auto b=basis(normalize(normal));Vec3 color;
    for(int i=0;i<9;i++)color+=sh[i]*b[i];
    return maxv(color,Vec3(0));
}

EnvironmentCube environmentPrefilter(const EnvironmentCube& cube,int size,float roughness,int samples) {
    if(!validCube(cube)||size<1||size>512||samples<1||samples>1024||!std::isfinite(roughness))
        throw std::invalid_argument("Invalid environment filter request");
    EnvironmentCube filtered;filtered.size=size;roughness=clampf(roughness,0,1);
    for(int face=0;face<6;face++) {
        auto& out=filtered.faces[face];out.resize(size_t(size)*size);
        for(int y=0;y<size;y++)for(int x=0;x<size;x++) {
            Vec3 N=environmentDirection(face,(x+.5f)*2/size-1,(y+.5f)*2/size-1),color;float total=0;
            if(roughness<.001f){out[size_t(y)*size+x]=environmentSample(cube,N);continue;}
            Vec3 T=normalize(cross(std::fabs(N.z)<.999f?Vec3(0,0,1):Vec3(1,0,0),N)),B=cross(N,T);
            float a2=roughness*roughness*roughness*roughness;
            for(int i=0;i<samples;i++) {
                float phi=2*PI*float(i)/samples,xi=radicalInverse(unsigned(i));
                float cosine=std::sqrt((1-xi)/(1+(a2-1)*xi)),sine=std::sqrt(std::max(0.f,1-cosine*cosine));
                Vec3 H=T*(std::cos(phi)*sine)+B*(std::sin(phi)*sine)+N*cosine;
                Vec3 L=H*(2*dot(N,H))-N;float weight=std::max(dot(N,L),0.f);
                if(weight>0){color+=environmentSample(cube,L)*weight;total+=weight;}
            }
            out[size_t(y)*size+x]=color/std::max(total,1e-6f);
        }
    }
    return filtered;
}

void prepareEnvironmentProbe(int map,int quality,Shader& sky,const Vec3& sun,float night,const Vec3& ambient) {
    quality=clampInt(quality,0,3);
    if(!graphicsVeryLow()&&available&&map==2&&preparedTier==quality&&length2(preparedSun-sun)<1e-10f&&preparedNight==night&&
       std::fabs(referenceLuminance-std::max(luminance(ambient),.001f))<1e-6f)return;
    releaseEnvironmentProbe();
    static const bool disabled=getenv("MW4_NOIBL")!=nullptr;
    // Prove the lighting change in Desert first. Other map art remains in its
    // existing lighting until the slice is approved for the global rollout.
    if(graphicsVeryLow()||disabled||map!=2||!glGenFramebuffers||!sky.prog)return;
    if(sky.u("uIblCapture")<0){logLine("[ibl] legacy/override sky has no capture contract; retaining hemispheric ambient");return;}
    static const int sizes[]={16,32,64,128};int size=sizes[quality];
    LARGE_INTEGER start,end,frequency;QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&start);
    CaptureState restore;
    GLuint fbo=0,target=0;glGenFramebuffers(1,&fbo);glGenTextures(1,&target);
    glActiveTexture(GL_TEXTURE0+4);glBindTexture(GL_TEXTURE_2D,target);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,size,size,0,GL_RGBA,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,target,0);
    bool success=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    if(success) {
        GLint originalVao=restore.vao;
        // A small owned sky quad works even before Game::skyVao is created.
        GLuint quadVao=0,quadVbo=0;float quad[]={-1,-1,1,-1,1,1,-1,1};
        glGenVertexArrays(1,&quadVao);glGenBuffers(1,&quadVbo);glBindVertexArray(quadVao);glBindBuffer(GL_ARRAY_BUFFER,quadVbo);
        glBufferData(GL_ARRAY_BUFFER,sizeof quad,quad,GL_STATIC_DRAW);glEnableVertexAttribArray(0);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,2*sizeof(float),nullptr);
        glViewport(0,0,size,size);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        sky.use();bindSkyEnvironment(sky);sky.set1f("uTanHalfFov",1);sky.set1f("uAspect",1);sky.set1f("uTime",0);sky.set2f("uCloudTravel",0,0);
        sky.set3f("uSunDir",normalize(sun));sky.set1f("uNight",night);sky.set1i("uTonemap",0);sky.set1i("uThermal",0);sky.set1i("uClassic",0);sky.set1i("uIblCapture",1);
        EnvironmentCube captured;captured.size=size;
        for(int face=0;face<6;face++) {
            Vec3 forward=environmentDirection(face,0,0),right=environmentDirection(face,1,0)*std::sqrt(2.f)-forward,up=environmentDirection(face,0,1)*std::sqrt(2.f)-forward;
            sky.set3f("uCamForward",forward);sky.set3f("uCamRight",right);sky.set3f("uCamUp",up);
            glDrawArrays(GL_TRIANGLE_FAN,0,4);std::vector<float> rgba(size_t(size)*size*4);glReadPixels(0,0,size,size,GL_RGBA,GL_FLOAT,rgba.data());
            auto& pixels=captured.faces[face];pixels.resize(size_t(size)*size);
            for(size_t i=0;i<pixels.size();i++){
                pixels[i]={rgba[i*4],rgba[i*4+1],rgba[i*4+2]};
                for(float channel:{pixels[i].x,pixels[i].y,pixels[i].z})if(!std::isfinite(channel)||channel<0||channel>64)success=false;
            }
        }
        sky.set1i("uIblCapture",0);glBindVertexArray(originalVao);glDeleteBuffers(1,&quadVbo);glDeleteVertexArrays(1,&quadVao);
        if(success) {
            coefficients=environmentProject(captured);
            referenceLuminance=std::max(luminance(ambient),.001f);
            float mean=std::max(luminance(coefficients[0])*.282094792f,.001f);
            float exposure=referenceLuminance*.82f/mean;
            for(auto& c:coefficients)c=c*exposure;
            if(quality>0) {
                glActiveTexture(GL_TEXTURE0+4);glGenTextures(1,&probe);glBindTexture(cubeTarget,probe);
                maxLod=float(int(std::log2(size)));
                for(int mip=0,mipSize=size;mipSize>0;mip++,mipSize/=2) {
                    auto filtered=environmentPrefilter(captured,mipSize,mip/maxLod,64);
                    for(int face=0;face<6;face++) {
                        std::vector<float> rgba(size_t(mipSize)*mipSize*4);
                        for(size_t i=0;i<filtered.faces[face].size();i++){auto c=filtered.faces[face][i]*exposure;rgba[i*4]=c.x;rgba[i*4+1]=c.y;rgba[i*4+2]=c.z;rgba[i*4+3]=1;}
                        glTexImage2D(cubeFace+face,mip,GL_RGBA16F,mipSize,mipSize,0,GL_RGBA,GL_FLOAT,rgba.data());
                    }
                }
                glTexParameteri(cubeTarget,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);glTexParameteri(cubeTarget,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexParameteri(cubeTarget,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(cubeTarget,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glTexParameteri(cubeTarget,GL_TEXTURE_WRAP_R,GL_CLAMP_TO_EDGE);
                glTexParameteri(cubeTarget,GL_TEXTURE_MAX_LEVEL,int(maxLod));
            }
            available=true;preparedTier=quality;preparedSun=sun;preparedNight=night;
            QueryPerformanceCounter(&end);
            size_t bytes=0;if(probe)for(int n=size;n>0;n/=2)bytes+=size_t(n)*n*6*8;
            logLine("[ibl] Desert sky probe %dx%d: 9 convolved SH coefficients, %s GGX-prefiltered cubemap, direct disc excluded; exposure %.3f; resident %.1f KiB; capture/filter %.1f ms",size,size,probe?"64-sample":"no LOW",exposure,bytes/1024.,(end.QuadPart-start.QuadPart)*1000./frequency.QuadPart);
        }
    }
    glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&target);
    if(!success)logLine("[ibl] sky capture unavailable; retaining hemispheric ambient");
}

EnvironmentProbeFrame environmentProbeFrame(const Vec3& ambient) {
    EnvironmentProbeFrame result;if(!available)return result;
    result.available=true;result.specular=probe&&preparedTier>0;result.coefficients=coefficients;
    result.gain=std::max(luminance(ambient),0.f)/referenceLuminance;result.maxLod=maxLod;return result;
}

void bindEnvironmentProbe(Shader& shader,const Vec3& ambient,int textureUnit) {
    if(frameConstantsBound(shader.prog)) {
        shader.set1i("uIblCube",textureUnit);
        if(available&&probe){glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);glActiveTexture(GL_TEXTURE0+textureUnit);glBindTexture(cubeTarget,probe);glActiveTexture(GL_TEXTURE0);}
        return;
    }
    GLint location=shader.u("uIblOn");if(location<0)return;
    glUniform1i(location,available?1:0);if(!available)return;
    glUniform3fv(shader.u("uIblSH"),9,&coefficients[0].x);
    shader.set1f("uIblGain",std::max(luminance(ambient),0.f)/referenceLuminance);
    shader.set1f("uIblMaxLod",maxLod);shader.set1i("uIblSpecular",probe&&preparedTier>0?1:0);shader.set1i("uIblCube",textureUnit);
    if(probe){glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);glActiveTexture(GL_TEXTURE0+textureUnit);glBindTexture(cubeTarget,probe);glActiveTexture(GL_TEXTURE0);}
}

void releaseEnvironmentProbe() {
    if(probe)glDeleteTextures(1,&probe);probe=0;available=false;preparedTier=-1;maxLod=0;coefficients={};
}
