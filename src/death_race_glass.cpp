#include "game.h"
#include <algorithm>

void Game::deathRaceGlass(){
    if(!deathRaceOn()||!raceRt.ready)return;
    static Mesh pane;static bool ready=false;
    if(!ready){MeshBuilder b;b.addQuad({-.84f,1.44f,.75f},{.84f,1.44f,.75f},{.84f,2.18f,.75f},{-.84f,2.18f,.75f},{0,0,1},{0,0},{1,0},{1,1},{0,1},{.8f,.94f,1});pane=b.build();ready=true;}
    // Reuse the existing transparent optic shader. Preserve alpha blending,
    // depth writes and the world program for the remaining renderer passes.
    using Separate=void(APIENTRY*)(GLenum,GLenum,GLenum,GLenum);
    static auto separate=reinterpret_cast<Separate>(wglGetProcAddress("glBlendFuncSeparate"));
    if(!separate)return;
    GLint program=0,blend[4];GLboolean depthWrite;const GLboolean enabled=glIsEnabled(GL_BLEND),cull=glIsEnabled(GL_CULL_FACE);
    glGetIntegerv(0x8B8D,&program);const GLenum states[]={0x80C9,0x80C8,0x80CB,0x80CA};for(int i=0;i<4;++i)glGetIntegerv(states[i],&blend[i]);glGetBooleanv(GL_DEPTH_WRITEMASK,&depthWrite);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDisable(GL_CULL_FACE);glDepthMask(GL_FALSE);
    vmShader.use();vmShader.setMat4("uVP",sceneFrame.vp);vmShader.set1i("uGlass",1);vmShader.set3f("uGlassCam",sceneFrame.camPos);vmShader.set1i("uTonemap",!(postEnabled&&gfxQuality>0));
    const int first=length2(raceRt.visual[0].pos-sceneFrame.camPos)>length2(raceRt.visual[1].pos-sceneFrame.camPos)?0:1;
    for(int i:{first,1-first})if(raceRt.visual[i].respawn<=0){vmShader.setMat4("uModel",deathRaceTransform(raceRt.visual[i]));pane.draw();}
    vmShader.set1i("uGlass",0);separate(blend[0],blend[1],blend[2],blend[3]);glDepthMask(depthWrite);
    if(!enabled)glDisable(GL_BLEND);if(cull)glEnable(GL_CULL_FACE);glUseProgram(program);
}
