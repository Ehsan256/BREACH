#include "sky_environment.h"
#include "render.h"
#include "material_loader.h"
#include "sky_fragment_embedded.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

void logLine(const char*,...);
namespace {
GLuint cloudNoise=0;
bool legacySky(){static const bool value=getenv("MW4_OLDSKY")!=nullptr;return value;}
float lattice(int x,int y,int period,unsigned seed) {
    x=(x%period+period)%period;y=(y%period+period)%period;
    return hashf(unsigned(x)*0x8da6b343u^unsigned(y)*0xd8163841u^seed);
}
float octave(float x,float y,int period,unsigned seed) {
    int ix=int(std::floor(x)),iy=int(std::floor(y));
    float fx=x-ix,fy=y-iy;fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);
    return lerpf(lerpf(lattice(ix,iy,period,seed),lattice(ix+1,iy,period,seed),fx),
        lerpf(lattice(ix,iy+1,period,seed),lattice(ix+1,iy+1,period,seed),fx),fy);
}
}

float skyNoiseAt(float x,float y) {
    if(!std::isfinite(x)||!std::isfinite(y))return 0;
    // Reduce before converting to lattice integers, including very long runs.
    x=std::fmod(x,16.f);y=std::fmod(y,16.f);
    float result=0,weight=.5f;
    for(int level=0;level<4;level++) {
        int frequency=1<<level;
        result+=octave(x*frequency,y*frequency,16*frequency,0xc10d5500u+level*0x9e3779b9u)*weight;
        weight*=.5f;
    }
    return result;
}

std::vector<unsigned char> makeSkyNoise(int size) {
    if(size<16||size>1024||(size&(size-1)))throw std::invalid_argument("Sky noise size must be a bounded power of two");
    std::vector<unsigned char> image(size_t(size)*size);
    for(int y=0;y<size;y++)for(int x=0;x<size;x++)
        image[size_t(y)*size+x]=static_cast<unsigned char>(clampInt(int(skyNoiseAt((x+.5f)*16/size,(y+.5f)*16/size)*255+.5f),0,255));
    return image;
}

std::string loadSkyFragment(const char* legacy) {
    if(legacySky())return legacy?legacy:"";
    if(!graphicsAssetPath("shaders/sky.frag.glsl").empty()) {
        try{return loadGraphicsShader("shaders/sky.frag.glsl");}
        catch(const std::exception& error){logLine("[sky] source assembly fallback: %s",error.what());}
    }
    return FAST_SKY_FS;
}

void prepareSkyEnvironment() {
    if(cloudNoise||!glGenVertexArrays||(legacySky()&&!getenv("MW4_SKYFS")))return;
    auto pixels=makeSkyNoise(256);
    glActiveTexture(GL_TEXTURE0);
    cloudNoise=createTextureEx(256,256,pixels.data(),1,false);
    logLine("[sky] periodic cloud field 256x256 R8 with mips, approximately 85 KiB; runtime four-octave hash replaced by filtered lookups");
}

void bindSkyEnvironment(Shader& shader) {
    shader.set1i("uSkyNoiseOn",cloudNoise?1:0);
    if(!cloudNoise)return;
    shader.set1i("uSkyNoise",5);
    glActiveTexture(GL_TEXTURE0+5);glBindTexture(GL_TEXTURE_2D,cloudNoise);glActiveTexture(GL_TEXTURE0);
}

void releaseSkyEnvironment() {
    if(cloudNoise)glDeleteTextures(1,&cloudNoise);
    cloudNoise=0;
}
