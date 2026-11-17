#include "game.h"
#include "level_rocket_riot.h"
#include "rocket_riot_cover.h"
#include <cmath>
namespace {
Mesh wood;
const Game* renderOwner=nullptr;
unsigned renderGeneration=0,renderRevision=0;
void updateRiotCoverMesh(const Game* owner,const RocketRiotCover& state) {
    if(renderOwner==owner&&renderGeneration==state.generation&&renderRevision==state.revision&&wood.indexCount)return;
    MeshBuilder mesh;const auto& defs=rocketRiotCoverLayout();
    for(size_t i=0;i<state.items.size();i++) {
        const auto& d=defs[i];const int stage=state.items[i].stage;const Vec3 c=d.center,s=d.size;
        Vec3 color=d.tint*(stage==1?.69f:1.f);
        if(stage==2) {
            for(int j=0;j<6;j++) {
                const float a=(i*7+j)*2.39996f;
                const Vec3 at{c.x+std::sin(a)*s.x*.37f,c.y-s.y*.5f+.022f+j*.004f,c.z+std::cos(a)*s.z*.38f};
                mesh.addBoxMat(Mat4::translation(at)*Mat4::rotationY(a),{.14f,.035f,.5f+(j%3)*.2f},d.tint*.62f,1.7f);
            }
            continue;
        }
        mesh.addBox(c,s,color,1.5f);
        // Broad timber planks, metal ties and recessed knots read as actual
        // supply crates at play distance; everything shares one cached mesh.
        for(int axis=0;axis<2;axis++)for(int face:{-1,1}) {
            const float span=axis?s.z:s.x,depth=axis?s.x:s.z;
            const int n=(int)std::ceil(span/.38f);
            for(int j=0;j<n;j++) {
                Vec3 at=c;at.y-=.01f;
                if(axis){at.x+=face*(depth*.5f+.006f);at.z+=-span*.5f+(j+.5f)*span/n;}
                else{at.z+=face*(depth*.5f+.006f);at.x+=-span*.5f+(j+.5f)*span/n;}
                mesh.addBox(at,axis?Vec3(.016f,s.y-.02f,span/n-.018f):Vec3(span/n-.018f,s.y-.02f,.016f),color*(j%3==0?1.12f:.94f),1.5f);
            }
            for(float h:{-.34f,.34f}) {
                Vec3 at=c+Vec3(0,s.y*h,0);
                if(axis)at.x+=face*(depth*.5f+.025f);else at.z+=face*(depth*.5f+.025f);
                mesh.addBox(at,axis?Vec3(.035f,.085f,span):Vec3(span,.085f,.035f),{.18f,.20f,.19f},1.2f);
            }
        }
        if(stage==1)for(int j=0;j<5;j++) {
            const float a=(i+j)*2.39996f;
            mesh.addBox(c+Vec3(std::sin(a)*s.x*.32f,std::cos(a)*s.y*.28f,-s.z*.5f-.021f),{.035f,.35f+(j%3)*.12f,.018f},{.12f,.07f,.03f},1);
        }
    }
    wood.destroy();wood=mesh.build();renderOwner=owner;renderGeneration=state.generation;renderRevision=state.revision;
}
}
void Game::riotCoverDrawWorld() {
    if(mapIndex!=rocketRiotMapId()||riotCover.items.empty())return;
    updateRiotCoverMesh(this,riotCover);sceneShader.use();sceneShader.setMat4("uModel",Mat4());
    sceneShader.set1i("uUseTex",1);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texWood.id);
    sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1f("uHeat",0);sceneShader.set1f("uEmissive",0);sceneShader.set1f("uRoughness",.91f);sceneShader.set1f("uSpecular",.035f);
    sceneShader.set3f("uBaseColor",1,1,1);wood.draw();sceneShader.set1i("uUseTex",0);
}
void Game::riotCoverDrawShadows() {
    if(mapIndex!=rocketRiotMapId()||riotCover.items.empty())return;
    updateRiotCoverMesh(this,riotCover);shadowShader.use();shadowShader.setMat4("uModel",Mat4());wood.draw();
}
