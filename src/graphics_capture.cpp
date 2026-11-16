#include "graphics_capture.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
void logLine(const char*,...);

GraphicsCaptureSequence parseGraphicsCaptureSequence(const char* text) {
    GraphicsCaptureSequence s;if(!text)return s;
    int used=0;
    int fields=sscanf(text,"%d,%d,%f,%f,%f,%f,%f%n",&s.count,&s.step,&s.movement.x,&s.movement.y,&s.movement.z,&s.yaw,&s.pitch,&used);
    if(fields!=7)return {};
    while(text[used]&&std::isspace(static_cast<unsigned char>(text[used])))used++;
    if(text[used]||s.count<2||s.count>48||s.step<1||s.step>4||
       !std::isfinite(s.movement.x)||!std::isfinite(s.movement.y)||!std::isfinite(s.movement.z)||!std::isfinite(s.yaw)||!std::isfinite(s.pitch)||
       std::fabs(s.movement.x)>1||std::fabs(s.movement.y)>1||std::fabs(s.movement.z)>1||std::fabs(s.yaw)>.2f||std::fabs(s.pitch)>.2f)return {};
    s.valid=true;return s;
}
namespace {
struct CaptureState {
    bool initialized=false;
    GraphicsCaptureSequence sequence;
    Vec3 origin,position;
    float yaw=0,pitch=0,currentYaw=0,currentPitch=0;
    int completed=0;
};
CaptureState capture;
}
void graphicsCaptureCamera(Vec3& position,float& yaw,float& pitch,bool freecam,const std::string& path,int shotFrame,int frame) {
    if(!capture.initialized) {
        capture={};capture.initialized=true;
        const char* setting=getenv("MW4_CAPTURE_SEQUENCE");
        if(setting) {
            capture.sequence=parseGraphicsCaptureSequence(setting);
            if(!capture.sequence.valid||path.empty()||!freecam) {
                capture.sequence={};logLine("[capture-sequence] invalid configuration or missing --shot/--freecam; ordinary screenshot fallback");
            } else logLine("[capture-sequence] %d images every %d frames in one GL context",capture.sequence.count,capture.sequence.step);
        }
        capture.origin=position;capture.yaw=yaw;capture.pitch=pitch;
    }
    if(!capture.sequence.valid)return;
    float elapsed=float(std::max(0,frame-shotFrame-6));
    capture.position=position=capture.origin+capture.sequence.movement*elapsed;
    capture.currentYaw=yaw=capture.yaw+capture.sequence.yaw*elapsed;
    capture.currentPitch=pitch=clampf(capture.pitch+capture.sequence.pitch*elapsed,-1.5f,1.5f);
}
bool graphicsCaptureFrame(int frame,int shotFrame,const std::string& path,std::string& image,bool& finished) {
    finished=false;image.clear();
    if(!capture.initialized||!capture.sequence.valid)return false;
    if(frame<shotFrame+6+capture.completed*capture.sequence.step)return true;
    std::string stem=path;auto dot=stem.find_last_of('.');if(dot!=std::string::npos)stem.resize(dot);
    image=path;
    if(capture.completed){char suffix[32];snprintf(suffix,sizeof(suffix),"-seq%03d.bmp",capture.completed);image=stem+suffix;}
    std::string csv=stem+".sequence.csv";
    if(FILE* output=fopen(csv.c_str(),capture.completed?"a":"w")) {
        if(!capture.completed)fputs("index,frame,x,y,z,yaw,pitch\n",output);
        fprintf(output,"%d,%d,%.9g,%.9g,%.9g,%.9g,%.9g\n",capture.completed,frame,capture.position.x,capture.position.y,capture.position.z,capture.currentYaw,capture.currentPitch);
        fclose(output);
    } else logLine("[capture-sequence] could not write camera trace: %s",csv.c_str());
    capture.completed++;
    finished=capture.completed>=capture.sequence.count;
    return true;
}
