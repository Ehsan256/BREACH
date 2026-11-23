#pragma once
#include "math.h"
#include <string>
struct GraphicsCaptureSequence {
    int count=1,step=1;
    Vec3 movement;
    float yaw=0,pitch=0;
    bool valid=false;
};
GraphicsCaptureSequence parseGraphicsCaptureSequence(const char* text);
void graphicsCaptureCamera(Vec3& position,float& yaw,float& pitch,bool freecam,const std::string& path,int shotFrame,int frame);
bool graphicsCaptureFrame(int frame,int shotFrame,const std::string& path,std::string& image,bool& finished);
