#include "game.h"
#include <algorithm>

void Game::deathRaceGlass(){
    if(!deathRaceOn()||!raceRt.ready)return;
    // Rear pane (shared) plus a windshield fitted to each car's A-pillars:
    // blue pillars run (±.93,1.35,-.96)->(±.93,2.27,-.81), red pillars the
    // much more sloped (±.90,1.20,-1.07)->(±.89,2.23,-.33).
    static Mesh pane,shield[2];static bool ready=false;
    if(!ready){MeshBuilder b;b.addQuad({-.84f,1.44f,.75f},{.84f,1.44f,.75f},{.84f,2.18f,.75f},{-.84f,2.18f,.75f},{0,0,1},{0,0},{1,0},{1,1},{0,1},{.8f,.94f,1});pane=b.build();
        MeshBuilder blue;blue.addQuad({-.88f,1.42f,-.945f},{.88f,1.42f,-.945f},{.88f,2.20f,-.825f},{-.88f,2.20f,-.825f},{0,.18f,-.98f},{0,0},{1,0},{1,1},{0,1},{.8f,.94f,1});shield[0]=blue.build();
        MeshBuilder red;red.addQuad({-.84f,1.30f,-1.0f},{.84f,1.30f,-1.0f},{.84f,2.16f,-.40f},{-.84f,2.16f,-.40f},{0,.55f,-.83f},{0,0},{1,0},{1,1},{0,1},{.8f,.94f,1});shield[1]=red.build();ready=true;}
    // Reuse the existing transparent optic shader. Preserve alpha blending,
    // depth writes and the world program for the remaining renderer passes.
    using Separate=void(APIENTRY*)(GLenum,GLenum,GLenum,GLenum);
    static auto separate=reinterpret_cast<Separate>(wglGetProcAddress("glBlendFuncSeparate"));
    if(!separate)return;
    GLint program=0,blend[4];GLboolean depthWrite;const GLboolean enabled=glIsEnabled(GL_BLEND),cull=glIsEnabled(GL_CULL_FACE);
    glGetIntegerv(0x8B8D,&program);const GLenum states[]={0x80C9,0x80C8,0x80CB,0x80CA};for(int i=0;i<4;++i)glGetIntegerv(states[i],&blend[i]);glGetBooleanv(GL_DEPTH_WRITEMASK,&depthWrite);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDisable(GL_CULL_FACE);glDepthMask(GL_FALSE);
    vmShader.use();vmShader.setMat4("uVP",sceneFrame.vp);vmShader.set1i("uGlass",1);vmShader.set3f("uGlassCam",sceneFrame.camPos);vmShader.set1i("uTonemap",!(postEnabled&&gfxQuality>0));
    struct Pane{Mesh* mesh;int team;float dist2;};
    Pane panes[16];int count=0;   // Phase 5: up to 8 derby cars x 2 panes
    for(int i=0;i<race.carCount;++i)if(raceRt.visual[i].respawn<=0){
        const Mat4 root=deathRaceTransform(raceRt.visual[i]);
        panes[count++]={&pane,i,length2(root.transformPoint({0,1.81f,.75f})-sceneFrame.camPos)};
        panes[count++]={&shield[i&1],i,length2(root.transformPoint((i&1)?Vec3(0,1.73f,-.70f):Vec3(0,1.81f,-.885f))-sceneFrame.camPos)};
    }
    std::sort(panes,panes+count,[](const Pane& a,const Pane& b){return a.dist2>b.dist2;});
    for(int i=0;i<count;++i){vmShader.setMat4("uModel",deathRaceTransform(raceRt.visual[panes[i].team]));panes[i].mesh->draw();}
    vmShader.set1i("uGlass",0);separate(blend[0],blend[1],blend[2],blend[3]);glDepthMask(depthWrite);
    if(!enabled)glDisable(GL_BLEND);if(cull)glEnable(GL_CULL_FACE);glUseProgram(program);
}
