#include "frame_constants.h"
#include "vegetation.h"
#include "environment_probe.h"
#include <cstddef>
#include <cstdlib>
#include <unordered_set>

void logLine(const char*,...);
static_assert(GL_UNIFORM_BUFFER==0x8A11,"Uniform buffer target must match the Khronos registry");
static_assert(sizeof(FrameConstants)==1184,"Frame std140 size changed");
static_assert(offsetof(FrameConstants,shadowVP)==80&&offsetof(FrameConstants,pointPositions)==192&&
              offsetof(FrameConstants,pointColors)==384&&offsetof(FrameConstants,spotPositionIntensity)==576&&
              offsetof(FrameConstants,iblParameters)==608&&offsetof(FrameConstants,iblCoefficients)==624,"Frame std140 offsets changed");
static_assert(offsetof(FrameConstants,cascadeMatrices)==768&&offsetof(FrameConstants,cascadeRectangles)==1024&&
              offsetof(FrameConstants,cascadeSampling)==1088&&offsetof(FrameConstants,cascadeSplits)==1152&&
              offsetof(FrameConstants,cascadeForward)==1168,"Cascade std140 offsets changed");
namespace {
GLuint buffer=0;bool unavailable=false;
std::unordered_set<GLuint> programs;
bool prepare() {
    static const bool disabled=getenv("MW4_NOUBO")!=nullptr;
    if(disabled||unavailable||!glGenBuffers||!glGetUniformBlockIndex||!glUniformBlockBinding||!glBindBufferBase||!glGetActiveUniformBlockiv)return false;
    if(buffer)return true;
    while(glGetError()!=GL_NO_ERROR){}
    GLint maximum=0;glGetIntegerv(0x8A30,&maximum); // GL_MAX_UNIFORM_BLOCK_SIZE
    if(maximum<int(sizeof(FrameConstants))){unavailable=true;logLine("[frame-ubo] insufficient block capacity; individual uniform fallback");return false;}
    glGenBuffers(1,&buffer);glBindBuffer(GL_UNIFORM_BUFFER,buffer);
    FrameConstants initial{};glBufferData(GL_UNIFORM_BUFFER,sizeof(initial),&initial,GL_DYNAMIC_DRAW);
    GLenum error=glGetError();glBindBuffer(GL_UNIFORM_BUFFER,0);
    if(error!=GL_NO_ERROR||!buffer){if(buffer)glDeleteBuffers(1,&buffer);buffer=0;unavailable=true;logLine("[frame-ubo] allocation unavailable (GL 0x%04x); individual uniform fallback",unsigned(error));return false;}
    glBindBufferBase(GL_UNIFORM_BUFFER,0,buffer);logLine("[frame-ubo] %zu-byte std140 block, binding 0; individual-uniform A/B: MW4_NOUBO",sizeof(initial));return true;
}
}

FrameConstants buildFrameConstants(const VegetationFrame& frame) {
    FrameConstants data{};
    data.lightDirection=Vec4(normalize(frame.lightDir),0);data.lightColor=Vec4(frame.lightColor,0);data.ambient=Vec4(frame.ambient,0);
    data.viewTime=Vec4(frame.camera,frame.time);data.fog=Vec4(frame.fogColor,frame.fogDensity);data.shadowVP=frame.shadowVP;
    data.shadowInfo={1.f/std::max(frame.shadowSize,1),frame.shadowSpan,frame.shadowFit,0};
    data.flags={frame.sun&&frame.shadowTexture?1:0,frame.shadowTaps,frame.tonemap?1:0,frame.thermal?1:0};
    int count=frame.pointPositions&&frame.pointColors?clampInt(frame.pointCount,0,12):0;data.counts[0]=count;
    for(int i=0;i<count;i++) {
        const float* p=frame.pointPositions+i*4;const float* c=frame.pointColors+i*3;
        data.pointPositions[i]={p[0],p[1],p[2],p[3]};data.pointColors[i]={c[0],c[1],c[2],0};
    }
    data.spotPositionIntensity=Vec4(frame.spotPosition,frame.spotIntensity);data.spotDirection=Vec4(frame.spotDirection,frame.spotRange);
    auto environment=environmentProbeFrame(frame.ambient);data.counts[1]=environment.available?1:0;data.counts[2]=environment.specular?1:0;
    data.iblParameters={environment.gain,environment.maxLod,0,0};
    for(int i=0;i<9;i++)data.iblCoefficients[i]=Vec4(environment.coefficients[i],0);
    data.counts[3]=clampInt(frame.cascades.count,0,4);
    data.cascadeMatrices=frame.cascades.matrices;data.cascadeRectangles=frame.cascades.rectangles;data.cascadeSampling=frame.cascades.sampling;
    data.cascadeSplits=frame.cascades.splits;data.cascadeForward=frame.cascades.forward;
    return data;
}

std::string frameConstantsShaderSource(const char* source) {
    std::string result=source?source:"";
    // Legacy actors/viewmodels and arbitrary MW4_SCENEFS overrides retain their
    // existing uniform contract. Only opted-in surface sources share this block.
    if(result.find("uniform BreachFrameConstants")==std::string::npos||result.find("#define F_LEGACY_ONLY")!=std::string::npos||!prepare())return result;
    auto line=result.find('\n');if(line!=std::string::npos)result.insert(line+1,"#define F_FRAME_UBO\n");return result;
}

bool frameConstantsAttach(unsigned program) {
    if(!buffer||!glGetUniformBlockIndex)return false;
    GLuint index=glGetUniformBlockIndex(program,"BreachFrameConstants");if(index==0xffffffffu)return false;
    GLint bytes=0;glGetActiveUniformBlockiv(program,index,0x8A40,&bytes); // GL_UNIFORM_BLOCK_DATA_SIZE
    if(bytes<=0||bytes>int(sizeof(FrameConstants))){logLine("[frame-ubo] rejected program %u block size %d / %zu",program,bytes,sizeof(FrameConstants));return false;}
    glUniformBlockBinding(program,index,0);glBindBufferBase(GL_UNIFORM_BUFFER,0,buffer);programs.insert(program);
    logLine("[frame-ubo] program %u bound, driver block %d bytes",program,bytes);return true;
}
bool frameConstantsBound(unsigned program){return programs.count(program)!=0;}
bool frameConstantsReady(){return buffer!=0&&!unavailable;}
void frameConstantsDisable(){unavailable=true;logLine("[frame-ubo] individual uniform fallback selected; existing valid blocks remain updated");}
void frameConstantsForget(unsigned program){programs.erase(program);}
void frameConstantsUpdate(const VegetationFrame& frame) {
    if(!buffer)return;
    auto data=buildFrameConstants(frame);glBindBuffer(GL_UNIFORM_BUFFER,buffer);
    // Orphaning avoids waiting for a previous frame using the same small store.
    glBufferData(GL_UNIFORM_BUFFER,sizeof(data),nullptr,GL_DYNAMIC_DRAW);
    glBufferSubData(GL_UNIFORM_BUFFER,0,sizeof(data),&data);glBindBuffer(GL_UNIFORM_BUFFER,0);
    glBindBufferBase(GL_UNIFORM_BUFFER,0,buffer);
}
void frameConstantsRelease() {
    programs.clear();if(buffer)glDeleteBuffers(1,&buffer);buffer=0;unavailable=false;
}
