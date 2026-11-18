#include "material_loader.h"
#include "material_ids.h"
#include "settings.h"
#include "dds.h"
#include "scene_fragment_embedded.h"
#include "game_shaders.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

void logLine(const char*,...);
long long gfxMaterialResidentBytes=0;

bool gfxHasExtension(const char* name) {
    if(!glGetStringi)return false;
    GLint count=0;glGetIntegerv(GL_NUM_EXTENSIONS,&count);
    for(int i=0;i<count;i++) {
        auto extension=reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS,i));
        if(extension&&std::strcmp(extension,name)==0)return true;
    }
    return false;
}

std::string graphicsAssetPath(const std::string& relative) {
    char buffer[MAX_PATH]={};GetModuleFileNameA(nullptr,buffer,MAX_PATH);
    std::string executable=buffer;auto slash=executable.find_last_of("\\/");
    executable=slash==std::string::npos?"":executable.substr(0,slash+1);
    // Resolve each file independently: older packaged builds may contain only six sets.
    for(const auto& root:{executable+"assets/",executable+"../assets/",std::string("assets/"),std::string("../assets/")}) {
        const std::string path=root+relative;
        DWORD attributes=GetFileAttributesA(path.c_str());
        if(attributes!=INVALID_FILE_ATTRIBUTES && !(attributes&FILE_ATTRIBUTE_DIRECTORY))return path;
    }
    return {};
}

namespace {
std::string readText(const std::string& path) {
    std::ifstream stream(path,std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(stream),{});
}
std::string expandShader(const std::string& path,int depth) {
    if(depth>8)throw std::runtime_error("shader include recursion limit");
    std::string source=readText(path);
    if(source.empty())throw std::runtime_error("missing shader: "+path);
    std::istringstream lines(source);std::string line,result;
    while(std::getline(lines,line)) {
        auto directive=line.find_first_not_of(" \t");
        if(directive!=std::string::npos&&line.compare(directive,8,"#include")==0) {
            auto first=line.find('"',directive+8),last=line.find('"',first+1);
            if(first==std::string::npos||last==std::string::npos)throw std::runtime_error("invalid shader include");
            auto name=line.substr(first+1,last-first-1);
            if(name.find("..")!=std::string::npos||name.find_first_of("/\\:")!=std::string::npos)throw std::runtime_error("shader include must name a sibling file");
            result+=expandShader(path.substr(0,path.find_last_of("\\/")+1)+name,depth+1);
        } else result+=line+'\n';
    }
    return result;
}

Texture compressed(const std::string& path,bool srgb,int firstMip,bool& normalRG,size_t& allocated) {
    Texture result;
    if(path.empty()||getenv("MW4_NODDS")||!glCompressedTexImage2D)return result;
    std::ifstream file(path,std::ios::binary);
    std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file),{}};
    DdsImage image;std::string error;
    if(!parseDds(bytes,image,error)){logLine("[material] DDS rejected %s: %s",path.c_str(),error.c_str());return result;}
    bool rgtc=image.format==DdsFormat::BC5;
    if(!rgtc&&!gfxHasExtension("GL_EXT_texture_compression_s3tc"))return result;
    GLenum format=rgtc?0x8DBD:image.format==DdsFormat::BC1?(srgb?0x8C4C:0x83F0):image.format==DdsFormat::BC2?(srgb?0x8C4E:0x83F2):(srgb?0x8C4F:0x83F3);
    firstMip=std::min(firstMip,int(image.mips.size())-1);
    glGenTextures(1,&result.id);glBindTexture(GL_TEXTURE_2D,result.id);
    while(glGetError()!=GL_NO_ERROR){}
    size_t actual=0;
    for(size_t level=firstMip;level<image.mips.size();level++) {
        const auto& mip=image.mips[level];
        glCompressedTexImage2D(GL_TEXTURE_2D,GLint(level-firstMip),format,mip.width,mip.height,0,GLsizei(mip.bytes),bytes.data()+mip.offset);
        actual+=mip.bytes;
    }
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&result.id);return {};}
    result.w=image.mips[firstMip].width;result.h=image.mips[firstMip].height;
    glTexParameteri(GL_TEXTURE_2D,0x813D,int(image.mips.size())-firstMip-1);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    if(gfxHasExtension("GL_EXT_texture_filter_anisotropic")) {
        float maximum=1;glGetFloatv(0x84FF,&maximum);glTexParameterf(GL_TEXTURE_2D,0x84FE,std::min(maximum,4.f));
    }
    normalRG=rgtc;allocated+=actual;gfxTextureBytes+=actual;
    return result;
}

Texture fallbackImage(const std::string& path,bool srgb,int maxSize,size_t& allocated,bool flipRows=true) {
    std::vector<unsigned char> pixels;int w=0,h=0;
    if(path.empty()||!loadImagePixels(path.c_str(),pixels,w,h))return {};
    const int targetW=std::min(maxSize,w),targetH=std::min(maxSize,h);
    std::vector<unsigned char> target(size_t(targetW)*targetH*4);
    for(int y=0;y<targetH;y++)for(int x=0;x<targetW;x++) {
        float sum[4]={};int count=0;
        for(int sy=y*h/targetH;sy<std::max(y*h/targetH+1,(y+1)*h/targetH);sy++)
        for(int sx=x*w/targetW;sx<std::max(x*w/targetW+1,(x+1)*w/targetW);sx++) {
            for(int c=0;c<4;c++) {
                float value=pixels[(size_t(sy)*w+sx)*4+c]/255.f;
                if(srgb&&c<3)value=value<=.04045f?value/12.92f:std::pow((value+.055f)/1.055f,2.4f);
                sum[c]+=value;
            }
            count++;
        }
        for(int c=0;c<4;c++) {
            float value=sum[c]/count;
            if(srgb&&c<3)value=value<=.0031308f?value*12.92f:1.055f*std::pow(value,1/2.4f)-.055f;
            int row=flipRows?targetH-y-1:y;
            target[(size_t(row)*targetW+x)*4+c]=(unsigned char)std::max(0.f,std::min(255.f,value*255.f+.5f));
        }
    }
    Texture result{createTextureEx(targetW,targetH,target.data(),4,srgb),targetW,targetH};
    for(int mw=targetW,mh=targetH;;mw=std::max(1,mw/2),mh=std::max(1,mh/2)) {
        allocated+=size_t(mw)*mh*4;if(mw==1&&mh==1)break;
    }
    return result;
}

std::string shaderOptions(std::string source) {
    if(getenv("MW4_NOLOCALLIGHTCULL")) {
        const auto newline=source.find('\n');
        if(newline!=std::string::npos)source.insert(newline+1,"#define F_NO_LOCAL_LIGHT_CULL\n");
    }
    return source;
}
}

std::string loadGraphicsShader(const std::string& relative) {
    auto path=graphicsAssetPath(relative);
    if(path.empty())throw std::runtime_error("missing graphics shader: "+relative);
    return shaderOptions(expandShader(path,0));
}

std::string loadSceneFragment(const char* fallback) {
    if(const char* overridePath=getenv("MW4_SCENEFS"))return shaderOptions(expandShader(overridePath,0));
    if(getenv("MW4_OLDPBR"))return fallback;
    auto path=graphicsAssetPath("shaders/scene.frag.glsl");
    if(path.empty()){logLine("[graphics] external scene shader absent; using embedded PBR shader");return PBR_SCENE_FS;}
    return shaderOptions(expandShader(path,0));
}

namespace { Shader physicalVariants[2];bool physicalPrepared[2]={false,false}; }
Shader& physicalSceneShader(int variant) {
    variant=variant==0?0:1;
    Shader& shader=physicalVariants[variant];
    // A prepared slot is temporarily empty while Game checks its program out.
    if(!physicalPrepared[variant]) {
        std::string source=loadSceneFragment(SCENE_FS);
        size_t newline=source.find('\n');
        source.insert(newline+1,std::string("#define F_NORMAL\n#define F_PBR_ONLY\n")+(variant==0?"#define F_LIGHTS\n":""));
        std::string vertex=SCENE_VS;
        vertex.insert(vertex.find('\n')+1,"#define F_PBR_VERTEX\n");
        std::string error;
        if(!shader.compile(vertex.c_str(),source.c_str(),error))throw std::runtime_error("PBR scene shader: "+error);
        physicalPrepared[variant]=true;
    }
    return shader;
}
void releasePhysicalSceneShaders() {for(int i=0;i<2;i++){physicalVariants[i].destroy();physicalPrepared[i]=false;}}

namespace {bool weaponShaderPhysical=false;}
bool weaponPbrShaderReady(){return weaponShaderPhysical&&!getenv("MW4_NOWEAPONPBR");}
bool compileWeaponShader(Shader& shader,const char* vertex,const char* legacy,std::string& error) {
    if(!getenv("MW4_NOWEAPONPBR"))try {
        const char* overridePath=getenv("MW4_VMFS");
        const auto source=overridePath?expandShader(overridePath,0):loadGraphicsShader("shaders/weapon.frag.glsl");
        if(shader.compile(vertex,source.c_str(),error)) {
            weaponShaderPhysical=source.find("uPhysicalMaterial")!=std::string::npos&&source.find("uNormalRG")!=std::string::npos;
            logLine("[weapon-pbr] shader=%s",weaponShaderPhysical?"physical":"custom legacy");return true;
        }
        logLine("[weapon-pbr] compile failed, selecting legacy shader: %s",error.c_str());
    }catch(const std::exception& e){logLine("[weapon-pbr] shader unavailable, selecting legacy: %s",e.what());}
    weaponShaderPhysical=false;error.clear();return shader.compile(vertex,legacy,error);
}

bool loadWeaponFinish(int finish,int quality,MatMaps& out) {
    static const char* names[]={"metal_black","metal_blued","aluminum","polymer_black","polymer_tan","rubber","wood","glass","painted_color","worn_edges"};
    if(finish<0||finish>=10||!glGenVertexArrays||!weaponPbrShaderReady())return false;
    const std::string base=std::string("weapons/materials/")+names[finish]+"/";
    int mip=quality<=0?1:0;size_t allocated=0;bool ignored=false,normalRG=false;MatMaps next;
    next.albedo=compressed(graphicsAssetPath(base+"color.dds"),true,mip,ignored,allocated);
    if(!next.albedo.id)next.albedo=fallbackImage(graphicsAssetPath(base+"color.jpg"),true,256>>mip,allocated);
    next.normal=compressed(graphicsAssetPath(base+"normal.dds"),false,mip,normalRG,allocated);
    if(!next.normal.id)next.normal=fallbackImage(graphicsAssetPath(base+"normal.jpg"),false,256>>mip,allocated);
    next.rough=compressed(graphicsAssetPath(base+"orm.dds"),false,mip,ignored,allocated);
    if(!next.rough.id)next.rough=fallbackImage(graphicsAssetPath(base+"orm.png"),false,256>>mip,allocated);
    if(!next.albedo.id||!next.normal.id||!next.rough.id){next.destroy();logLine("[weapon-pbr] incomplete finish %s, using procedural fallback",names[finish]);return false;}
    next.physical=true;next.normalRG=normalRG;next.residentBytes=allocated;
    out.destroy();out=next;gfxMaterialResidentBytes+=allocated;
    logLine("[weapon-pbr] finish=%s size=%d normal=%s payload=%zu bytes",names[finish],out.albedo.w,normalRG?"BC5":"RGB",allocated);return true;
}

bool loadScannedMaterial(int id,int quality,MatMaps& out) {
    if(id<MAT_DESERT_SAND||id>=MAT_COUNT||!glGenVertexArrays)return false;
    const auto& desc=materialDesc(id);const std::string base=std::string("pbr/")+desc.name+"/";
    if(graphicsVeryLow()) {
        auto next=genMaterialMaps(desc.physicalParent,128);out.destroy();out=next;
        logLine("[material] %s basic 128x128 (Very Low; scanned set bypassed)",desc.name);
        return out.albedo.id!=0;
    }
    // A bounded residency policy. These are texture payload bytes, not a driver VRAM query.
    static const long long budgets[]={96ll<<20,192ll<<20,384ll<<20,512ll<<20};
    quality=std::max(0,std::min(quality,3));
    const long long legacyEstimate=72ll<<20;
    int firstMip=quality==0?1:0;
    while(firstMip<3 && legacyEstimate+gfxMaterialResidentBytes+(16ll<<20)/(1<<(firstMip*2))>budgets[quality])firstMip++;
    bool ignored=false,normalRG=false;size_t allocated=0;
    MatMaps next;
    next.albedo=compressed(graphicsAssetPath(base+"color.dds"),true,firstMip,ignored,allocated);
    if(!next.albedo.id)next.albedo=fallbackImage(graphicsAssetPath(base+"color.jpg"),true,512>>firstMip,allocated);
    next.normal=compressed(graphicsAssetPath(base+"normal.dds"),false,firstMip,normalRG,allocated);
    if(!next.normal.id)next.normal=fallbackImage(graphicsAssetPath(base+"normal.jpg"),false,512>>firstMip,allocated);
    next.rough=compressed(graphicsAssetPath(base+"orm.dds"),false,firstMip,ignored,allocated);
    if(!next.rough.id)next.rough=fallbackImage(graphicsAssetPath(base+"orm.png"),false,512>>firstMip,allocated);
    if(!next.albedo.id||!next.normal.id||!next.rough.id){next.destroy();logLine("[material] incomplete scanned set %s",desc.name);return false;}
    next.physical=true;next.normalRG=normalRG;next.residentBytes=allocated;
    out.destroy();out=next;gfxMaterialResidentBytes+=allocated;
    logLine("[material] %s %dx%d normal=%s payload=%zu KiB | scanned resident %.1f MiB + legacy estimate 72 MiB / budget %lld MiB",
        desc.name,out.albedo.w,out.albedo.h,normalRG?"BC5":"RGB",allocated/1024,gfxMaterialResidentBytes/1048576.,budgets[quality]>>20);
    return true;
}

bool loadFoliageMaps(const std::string& atlas,int quality,MatMaps& out) {
    if(!glGenVertexArrays)return false;
    if(atlas.empty()||atlas.find_first_of("/\\:")!=std::string::npos||atlas.find("..")!=std::string::npos)return false;
    const std::string base="foliage/"+atlas+"/";
    int mip=quality<=0?1:0;size_t allocated=0;bool ignored=false,normalRG=false;
    MatMaps next;
    next.albedo=compressed(graphicsAssetPath(base+"color.dds"),true,mip,ignored,allocated);
    if(!next.albedo.id)next.albedo=fallbackImage(graphicsAssetPath(base+"color.png"),true,512>>mip,allocated,false);
    next.normal=compressed(graphicsAssetPath(base+"normal.dds"),false,mip,normalRG,allocated);
    if(!next.normal.id)next.normal=fallbackImage(graphicsAssetPath(base+"normal.jpg"),false,512>>mip,allocated,false);
    next.rough=compressed(graphicsAssetPath(base+"orm.dds"),false,mip,ignored,allocated);
    if(!next.rough.id)next.rough=fallbackImage(graphicsAssetPath(base+"orm.png"),false,512>>mip,allocated,false);
    if(!next.albedo.id||!next.normal.id||!next.rough.id){next.destroy();return false;}
    next.physical=true;next.normalRG=normalRG;next.residentBytes=allocated;
    out.destroy();out=next;gfxMaterialResidentBytes+=allocated;
    logLine("[foliage] %s %dx%d atlas payload %zu KiB",atlas.c_str(),out.albedo.w,out.albedo.h,allocated/1024);
    return true;
}
