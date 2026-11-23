#include "material_array.h"
#include "material_loader.h"
#include "material_ids.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>

void logLine(const char*,...);
namespace {
std::vector<unsigned char> readBytes(const std::string& path) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file||file.tellg()<0||file.tellg()>32*1024*1024)return {};
    size_t size=size_t(file.tellg());file.seekg(0);std::vector<unsigned char> bytes(size);
    if(size&&!file.read(reinterpret_cast<char*>(bytes.data()),size))return {};
    return bytes;
}
GLenum formatFor(DdsFormat format,bool srgb) {
    return format==DdsFormat::BC5?0x8DBD:format==DdsFormat::BC1?(srgb?0x8C4C:0x83F0):
        format==DdsFormat::BC2?(srgb?0x8C4E:0x83F2):(srgb?0x8C4F:0x83F3);
}
void configureArray(int levels) {
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_REPEAT);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_R,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAX_LEVEL,levels-1);
    if(gfxHasExtension("GL_EXT_texture_filter_anisotropic")) {
        float maximum=1;glGetFloatv(0x84FF,&maximum);glTexParameterf(GL_TEXTURE_2D_ARRAY,0x84FE,std::min(maximum,4.f));
    }
}
GLuint compressedArray(const std::vector<int>& ids,const char* role,int firstMip,bool srgb,bool& rg,unsigned& width,size_t& allocated) {
    if(getenv("MW4_NODDS")||!glCompressedTexImage3D)return 0;
    std::vector<std::vector<unsigned char>> sources;
    for(int id:ids)sources.push_back(readBytes(graphicsAssetPath(std::string("pbr/")+materialDesc(id).name+"/"+role+".dds")));
    PackedTextureArray packed;std::string error;
    if(!packCompressedMaterialArray(sources,firstMip,packed,error)){logLine("[material-array] %s DDS fallback: %s",role,error.c_str());return 0;}
    if(packed.format!=DdsFormat::BC5&&!gfxHasExtension("GL_EXT_texture_compression_s3tc"))return 0;
    GLuint texture=0;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D_ARRAY,texture);
    while(glGetError()!=GL_NO_ERROR){}
    size_t bytes=0;
    for(size_t level=0;level<packed.mips.size();level++) {
        const auto& mip=packed.mips[level];
        glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY,GLint(level),formatFor(packed.format,srgb),mip.width,mip.height,packed.layers,0,GLsizei(mip.bytes.size()),mip.bytes.data());
        bytes+=mip.bytes.size();
    }
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&texture);return 0;}
    configureArray(int(packed.mips.size()));rg=packed.format==DdsFormat::BC5;width=packed.mips[0].width;
    allocated+=bytes;gfxTextureBytes+=bytes;return texture;
}
GLuint fallbackArray(const std::vector<int>& ids,const char* role,int firstMip,bool srgb,unsigned& width,size_t& allocated) {
    if(!glTexImage3D)return 0;
    int size=512>>firstMip;std::vector<unsigned char> pixels(size_t(size)*size*4*ids.size());
    for(size_t layer=0;layer<ids.size();layer++) {
        std::vector<unsigned char> source;int w=0,h=0;
        std::string extension=std::string(role)=="orm"?".png":".jpg";
        auto path=graphicsAssetPath(std::string("pbr/")+materialDesc(ids[layer]).name+"/"+role+extension);
        if(path.empty()||!loadImagePixels(path.c_str(),source,w,h)||w<1||h<1||w>4096||h>4096)return 0;
        for(int y=0;y<size;y++)for(int x=0;x<size;x++) {
            float sum[4]={};int count=0;
            for(int sy=y*h/size;sy<std::max(y*h/size+1,(y+1)*h/size);sy++)
            for(int sx=x*w/size;sx<std::max(x*w/size+1,(x+1)*w/size);sx++) {
                for(int c=0;c<4;c++) {
                    float value=source[(size_t(sy)*w+sx)*4+c]/255.f;
                    if(srgb&&c<3)value=value<=.04045f?value/12.92f:std::pow((value+.055f)/1.055f,2.4f);
                    sum[c]+=value;
                }
                count++;
            }
            for(int c=0;c<4;c++) {
                float value=sum[c]/count;
                if(srgb&&c<3)value=value<=.0031308f?value*12.92f:1.055f*std::pow(value,1/2.4f)-.055f;
                pixels[((layer*size+size-y-1)*size+x)*4+c]=static_cast<unsigned char>(clampf(value*255+.5f,0,255));
            }
        }
    }
    GLuint texture=0;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D_ARRAY,texture);
    while(glGetError()!=GL_NO_ERROR){}
    glTexImage3D(GL_TEXTURE_2D_ARRAY,0,srgb?0x8C43:GL_RGBA8,size,size,GLsizei(ids.size()),0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&texture);return 0;}
    int levels=0;size_t bytes=0;
    for(int n=size;n>0;n/=2){levels++;bytes+=size_t(n)*n*4*ids.size();}
    configureArray(levels);width=size;allocated+=bytes;gfxTextureBytes+=bytes;return texture;
}
}

bool packCompressedMaterialArray(const std::vector<std::vector<unsigned char>>& sources,int firstMip,PackedTextureArray& result,std::string& error) {
    result={};error.clear();
    auto fail=[&](const char* reason){error=reason;result={};return false;};
    if(sources.empty()||sources.size()>16||firstMip<0||firstMip>12)return fail("Invalid array layer count or mip drop");
    std::vector<DdsImage> images(sources.size());
    for(size_t layer=0;layer<sources.size();layer++) {
        if(!parseDds(sources[layer],images[layer],error))return false;
        const auto& image=images[layer];
        if(image.mips[0].width>4096||image.mips[0].height>4096)return fail("Array layer exceeds 4096");
        if(layer&&(image.format!=images[0].format||image.mips.size()!=images[0].mips.size()||
                   image.mips[0].width!=images[0].mips[0].width||image.mips[0].height!=images[0].mips[0].height))
            return fail("Array layer formats/dimensions/mips differ");
    }
    firstMip=std::min(firstMip,int(images[0].mips.size())-1);result.layers=unsigned(sources.size());result.format=images[0].format;
    size_t total=0;
    for(size_t level=firstMip;level<images[0].mips.size();level++) {
        const auto& first=images[0].mips[level];size_t bytes=first.bytes*sources.size();
        if(bytes>128u*1024*1024-total)return fail("Array payload exceeds bound");total+=bytes;
        PackedArrayMip mip;mip.width=first.width;mip.height=first.height;mip.bytes.reserve(bytes);
        for(size_t layer=0;layer<sources.size();layer++) {
            const auto& source=images[layer].mips[level];
            mip.bytes.insert(mip.bytes.end(),sources[layer].begin()+source.offset,sources[layer].begin()+source.offset+source.bytes);
        }
        result.mips.push_back(std::move(mip));
    }
    return true;
}

void MaterialArray::destroy() {
    GLuint textures[]={color,normal,orm};for(auto id:textures)if(id)glDeleteTextures(1,&id);
    gfxMaterialResidentBytes-=static_cast<long long>(residentBytes);*this={};
}

bool loadMaterialArray(const std::vector<int>& ids,int quality,MaterialArray& out) {
    if(!glGenVertexArrays||!glTexImage3D||ids.empty()||ids.size()>16||getenv("MW4_NOARRAYS"))return false;
    for(int id:ids)if(id<MAT_DESERT_SAND||id>=MAT_COUNT)return false;
    quality=clampInt(quality,0,3);static const long long budgets[]={96ll<<20,192ll<<20,384ll<<20,512ll<<20};
    int firstMip=quality==0?1:0;
    while(firstMip<3&&(72ll<<20)+gfxMaterialResidentBytes+static_cast<long long>(ids.size())*(4ll<<20)/(1<<(firstMip*2))>budgets[quality])firstMip++;
    MaterialArray next;next.layers=unsigned(ids.size());size_t allocated=0;bool ignored=false,rg=false;unsigned width=0;
    glActiveTexture(GL_TEXTURE0);
    next.color=compressedArray(ids,"color",firstMip,true,ignored,width,allocated);
    if(!next.color)next.color=fallbackArray(ids,"color",firstMip,true,width,allocated);next.width=width;
    next.normal=compressedArray(ids,"normal",firstMip,false,rg,width,allocated);
    if(!next.normal){rg=false;next.normal=fallbackArray(ids,"normal",firstMip,false,width,allocated);}
    next.orm=compressedArray(ids,"orm",firstMip,false,ignored,width,allocated);
    if(!next.orm)next.orm=fallbackArray(ids,"orm",firstMip,false,width,allocated);
    if(!next.color||!next.normal||!next.orm){next.destroy();return false;}
    next.normalMask=rg?(1u<<ids.size())-1u:0;next.residentBytes=allocated;
    out.destroy();out=next;gfxMaterialResidentBytes+=static_cast<long long>(allocated);
    logLine("[material-array] %u layers, color %ux%u, normal %s, payload %.2f MiB; material resident %.1f MiB + legacy estimate 72 MiB / budget %lld MiB",out.layers,out.width,out.width,rg?"BC5":"RGB",allocated/1048576.,gfxMaterialResidentBytes/1048576.,budgets[quality]>>20);
    return true;
}
