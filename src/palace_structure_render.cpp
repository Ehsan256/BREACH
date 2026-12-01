#include "game.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace {
struct Chunk {Mesh mesh;unsigned hash=0;Vec3 centre;};
std::map<std::pair<int,int>,Chunk> chunks;
const Game* renderOwner=nullptr;unsigned renderGeneration=0,renderRevision=0;
void buildPiece(MeshBuilder& mesh,const PalaceStructureDef& d,int stage,int seed,const PalaceStructures& state) {
    const Vec3 c=d.center,s=d.size;const bool roof=d.kind==PS_ROOF,alongX=s.x>s.z;
    Vec3 tint=d.tint*(stage==1?.72f:1.f),dark=d.tint*.48f;
    auto box=[&](Vec3 at,Vec3 size,Vec3 color){mesh.addBox(at,size,color,1.5f);};
    if(stage==2) {
        // Edge splinters stay at the sides of a breach; flat rubble never
        // creates a new walking obstacle or closes the visible firing lane.
        if(roof) {
            // Splinters must stay attached to surviving neighbouring timber.
            // Two adjacent broken tiles must never leave wood floating in air.
            for(int axis=0;axis<2;axis++)for(int edge:{-1,1}) {
                const float face=(axis?c.z:c.x)+edge*(axis?s.z:s.x)*.5f;
                bool supported=axis?std::fabs(std::fabs(face)-46.8f)<.02f:
                    std::fabs(std::fabs(face)-41.2f)<.02f||std::fabs(std::fabs(face)-96.8f)<.02f;
                const auto& defs=palaceStructureLayout();
                for(size_t i=0;i<defs.size()&&!supported;i++)if(defs[i].kind==PS_ROOF&&state.items[i].stage<2) {
                    const auto& n=defs[i];const float neighbourFace=(axis?n.center.z:n.center.x)-edge*(axis?n.size.z:n.size.x)*.5f;
                    supported=std::fabs(neighbourFace-face)<.02f&&std::fabs(axis?n.center.x-c.x:n.center.z-c.z)<.02f;
                }
                if(supported)for(int j=0;j<7;j++) {
                    const float reach=.25f+(j%3)*.15f;Vec3 at=c;
                    if(axis){at.z=face-edge*reach*.5f;at.x+=(j-3)*s.x/8;}
                    else{at.x=face-edge*reach*.5f;at.z+=(j-3)*s.z/8;}
                    at.y-=.12f;
                    box(at,axis?Vec3(.22f,.18f,reach):Vec3(reach,.18f,.22f),tint*.65f);
                }
            }
        }else if(d.kind!=PS_COVER) {
            float bottom=c.y-s.y*.5f;
            for(int edge:{-1,1})for(int j=0;j<3;j++) {
                Vec3 at=c;at.y=bottom+.24f+j*.75f;
                if(alongX)at.x+=edge*(s.x*.5f-.08f);else at.z+=edge*(s.z*.5f-.08f);
                box(at,alongX?Vec3(.16f,.28f,s.z*.55f):Vec3(s.x*.55f,.28f,.16f),tint*.60f);
            }
        }
        const float ground=roof?15.f:c.y-s.y*.5f;
        for(int j=0;j<5;j++) {
            float angle=(seed*3+j)*2.39996f;Vec3 at=c+Vec3(std::sin(angle)*std::min(2.f,s.x*.32f),0,std::cos(angle)*std::min(2.f,s.z*.32f));at.y=ground+.035f+j*.006f;
            mesh.addBoxMat(Mat4::translation(at)*Mat4::rotationY(angle),{.16f,.045f,.65f+(j%3)*.22f},tint*.65f,1.8f);
        }
        return;
    }
    box(c,s,tint);
    if(roof) {
        for(int i=0;i<10;i++) {
            float x=-s.x*.5f+(i+.5f)*s.x/10;
            for(int side:{-1,1})box(c+Vec3(x,side*(s.y*.5f+.003f),0),{s.x/10-.025f,.012f,s.z-.018f},tint*(i%3==0?1.12f:.94f));
        }
        for(float x:{-.3f,.3f})box(c+Vec3(s.x*x,-s.y*.5f+.04f,0),{.18f,.08f,s.z},dark);
    }else {
        const float span=alongX?s.x:s.z,depth=alongX?s.z:s.x;
        const int boards=std::max(3,std::min(16,(int)std::ceil(span/.42f)));
        for(int face:{-1,1}) {
            for(int i=0;i<boards;i++) {
                float offset=-span*.5f+(i+.5f)*span/boards;Vec3 at=c;
                if(alongX){at.x+=offset;at.z+=face*(depth*.5f+.004f);}else{at.z+=offset;at.x+=face*(depth*.5f+.004f);}
                box(at,alongX?Vec3(span/boards-.015f,s.y,.012f):Vec3(.012f,s.y,span/boards-.015f),tint*(i%3==0?1.10f:.95f));
            }
            for(float y:{-.32f,.32f}) {
                Vec3 at=c+Vec3(0,s.y*y,0);if(alongX)at.z+=face*(depth*.5f+.035f);else at.x+=face*(depth*.5f+.035f);
                box(at,alongX?Vec3(span,.15f,.065f):Vec3(.065f,.15f,span),dark);
            }
        }
        if(d.kind==PS_DOOR)for(int edge:{-1,1})for(float h:{-.32f,.32f}) {
            Vec3 at=c+Vec3(-s.x*.5f-.046f,s.y*h,edge*(s.z*.5f-.2f));
            box(at,{.04f,.15f,.35f},{.14f,.16f,.17f});
        }
        if(d.kind==PS_COVER&&s.y>=3.2f)for(int edge:{-1,1}) {
            // The mid-height binding reads as two stacked supply crates; the
            // whole bonded stack disappears together when its cover is broken.
            box(c+Vec3(edge*(s.x*.5f+.014f),0,0),{.035f,.08f,s.z},dark);
            box(c+Vec3(0,0,edge*(s.z*.5f+.014f)),{s.x,.08f,.035f},dark);
        }
    }
    if(stage==1) {
        // Surface splits and exposed pale wood communicate structural damage.
        for(int i=0;i<6;i++) {
            float a=(seed+i)*2.39996f;Vec3 at=c+Vec3(std::sin(a)*s.x*.32f,std::sin(a*.7f)*s.y*.35f,std::cos(a)*s.z*.32f);
            Vec3 size;
            if(roof){at.y=c.y+s.y*.5f+.012f;size={.035f,.014f,.45f+(i%3)*.2f};}
            else if(alongX){at.z=c.z-s.z*.5f-.013f;size={.025f,.4f+(i%3)*.18f,.014f};}
            else{at.x=c.x-s.x*.5f-.013f;size={.014f,.4f+(i%3)*.18f,.025f};}
            box(at,size,{.13f,.075f,.035f});
        }
    }
}
void updateMeshes(const Game* owner,const PalaceStructures& state) {
    if(owner==renderOwner&&renderGeneration==state.generation&&renderRevision==state.visualRevision&&!chunks.empty())return;
    if(owner!=renderOwner||renderGeneration!=state.generation) {
        for(auto& p:chunks)p.second.mesh.destroy();chunks.clear();renderOwner=owner;renderGeneration=state.generation;
    }
    std::map<std::pair<int,int>,std::vector<int>> groups;const auto& defs=palaceStructureLayout();
    unsigned roofHash=2166136261u;for(size_t i=0;i<state.items.size();i++)if(defs[i].kind==PS_ROOF)roofHash=(roofHash^state.items[i].stage)*16777619u;
    for(size_t i=0;i<state.items.size();i++)groups[{(int)std::floor(defs[i].center.x/24),(int)std::floor(defs[i].center.z/24)}].push_back((int)i);
    for(const auto& group:groups) {
        unsigned hash=2166136261u;bool roofs=false;for(int i:group.second){hash=(hash^(unsigned)(i*3+state.items[i].stage))*16777619u;roofs|=defs[i].kind==PS_ROOF;}if(roofs)hash^=roofHash;
        auto& chunk=chunks[group.first];if(chunk.hash==hash&&chunk.mesh.indexCount)continue;
        MeshBuilder builder;for(int i:group.second)buildPiece(builder,defs[i],state.items[i].stage,i,state);
        chunk.mesh.destroy();chunk.mesh=builder.build();chunk.hash=hash;chunk.centre={(group.first.first+.5f)*24,10,(group.first.second+.5f)*24};
    }
    renderRevision=state.visualRevision;
}
}
void Game::structureDrawWorld() {
    if(mapIndex==christmasMapId()){christmasStructureDrawWorld();return;}
    if(!palaceOn()||palaceStructures.items.empty())return;
    updateMeshes(this,palaceStructures);sceneShader.use();sceneShader.setMat4("uModel",Mat4());
    sceneShader.set1i("uUseTex",1);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texWood.id);
    sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uOperatorSurface",0);
    sceneShader.set1f("uHeat",0);sceneShader.set1f("uEmissive",0);sceneShader.set1f("uRoughness",.89f);sceneShader.set1f("uSpecular",.035f);sceneShader.set3f("uBaseColor",1,1,1);
    const Vec3 eye=cameraPos();for(auto& p:chunks)if(gunshipActive()||freecam||length2(p.second.centre-eye)<190.f*190.f)p.second.mesh.draw();
    sceneShader.set1i("uUseTex",0);
}
void Game::structureDrawShadows() {
    if(mapIndex==christmasMapId()){christmasStructureDrawShadows();return;}
    if(!palaceOn()||palaceStructures.items.empty())return;
    updateMeshes(this,palaceStructures);shadowShader.use();shadowShader.setMat4("uModel",Mat4());
    for(auto& p:chunks)p.second.mesh.draw();
}
