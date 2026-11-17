#pragma once
#include "render.h"

struct ScreenAoPolicy {bool enabled=false;int samples=0,divisor=2;float radius=.75f,strength=1.25f;};
ScreenAoPolicy screenAoPolicy(int quality,bool sceneTarget,bool requested,bool disabled);
struct ScreenAoLayout {int width=0,height=0,renderWidth=0,renderHeight=0;Vec2 pixelToTexture,maxUv;};
ScreenAoLayout screenAoLayout(int width,int height,int renderWidth,int renderHeight,int divisor);
// Called after opaque depth, before any world colour; never samples an attached
// render target. Projection and allocation/viewport sizes follow this exact frame.
bool screenAoRender(GLuint sceneFbo,GLuint sceneDepth,int width,int height,int renderWidth,int renderHeight,const Mat4& projection,int quality);
void screenAoBind(Shader& shader);
void screenAoRelease();
int runScreenAoTests();
