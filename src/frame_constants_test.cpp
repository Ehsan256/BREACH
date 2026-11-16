#include "frame_constants.h"
#include "vegetation.h"
#include <cstddef>
#include <cstring>

void logLine(const char*,...);
int runFrameConstantsTests() {
    int failed=0;auto check=[&](bool ok,const char* name){logLine("[graphicstest] %s %s",ok?"PASS":"FAIL",name);if(!ok)failed++;};
    float positions[48],colors[36];
    for(int i=0;i<48;i++)positions[i]=i*.25f;
    for(int i=0;i<36;i++)colors[i]=i*.02f;
    VegetationFrame frame;frame.camera={3,4,5};frame.time=17;frame.lightDir={0,3,0};frame.shadowTexture=77;
    frame.pointCount=100;frame.pointPositions=positions;frame.pointColors=colors;
    frame.spotPosition={7,8,9};frame.spotIntensity=.6f;frame.shadowVP=Mat4::rotationY(.3f);
    auto packed=buildFrameConstants(frame);
    check(sizeof(packed)==768&&alignof(FrameConstants)==16&&offsetof(FrameConstants,flags)==160&&offsetof(FrameConstants,counts)==176&&
          offsetof(FrameConstants,pointPositions)==192&&offsetof(FrameConstants,pointColors)==384&&offsetof(FrameConstants,iblCoefficients)==624&&
          std::memcmp(&packed.shadowVP,&frame.shadowVP,sizeof(Mat4))==0,
          "frame constants follow std140 16-byte slots, matrix order and explicit array offsets");
    check(packed.counts[0]==12&&packed.pointColors[11].x==colors[33]&&packed.pointColors[11].y==colors[34]&&
          packed.pointColors[11].z==colors[35]&&packed.pointColors[11].w==0&&packed.pointPositions[11].w==positions[47]&&
          packed.viewTime.w==17&&packed.lightDirection.y==1&&packed.spotPositionIntensity.w==.6f,
          "frame packing expands RGB light arrays to std140 vec4 stride and bounds the light count");
    frame.pointPositions=nullptr;frame.sun=false;frame.thermal=true;auto empty=buildFrameConstants(frame);
    bool zero=true;for(const auto& color:empty.pointColors)zero&=color.x==0&&color.y==0&&color.z==0&&color.w==0;
    const char* custom="#version 330 core\nout vec4 color;void main(){color=vec4(1);}\n";
    check(empty.counts[0]==0&&empty.flags[0]==0&&empty.flags[3]==1&&zero&&frameConstantsShaderSource(custom)==custom,
          "missing light arrays clear all stale slots and custom shader sources retain their uniform contract");
    return failed;
}
