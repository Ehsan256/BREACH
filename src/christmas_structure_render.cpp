#include "game.h"
#include "christmas_structure.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace {
struct ClipBox {
    Vec4 p[6];
    explicit ClipBox(const Mat4& m){for(int axis=0;axis<3;axis++)for(int side=0;side<2;side++){
        const float sign=side?1.f:-1.f;p[axis*2+side]={m.m[3]+sign*m.m[axis],m.m[7]+sign*m.m[4+axis],m.m[11]+sign*m.m[8+axis],m.m[15]+sign*m.m[12+axis]};
    }}
    bool sees(const AABB& b)const{for(const auto& a:p){Vec3 c(a.x>=0?b.mx.x:b.mn.x,a.y>=0?b.mx.y:b.mn.y,a.z>=0?b.mx.z:b.mn.z);if(a.x*c.x+a.y*c.y+a.z*c.z+a.w<0)return false;}return true;}
};
struct SurfaceMesh {int material=0;bool glow=false;Mesh mesh;};
struct DrawChunk {unsigned revision=0;AABB bounds;std::vector<SurfaceMesh> surfaces;};
struct Cache {const Game* owner=nullptr;unsigned generation=0;std::vector<DrawChunk> chunks;};
Cache cache;
void destroy(DrawChunk& c){for(auto& s:c.surfaces)s.mesh.destroy();c.surfaces.clear();}
void append(MeshBuilder& to,const MeshBuilder& from,float shade){
    const uint32_t base=(uint32_t)to.vertices.size();to.vertices.reserve(to.vertices.size()+from.vertices.size());to.indices.reserve(to.indices.size()+from.indices.size());
    for(auto v:from.vertices){v.color=v.color*shade;to.vertices.push_back(v);}for(auto i:from.indices)to.indices.push_back(base+i);
}
void updateStructureMeshes(const Game* owner,const ChristmasStructures& s){
    if(cache.owner!=owner||cache.generation!=s.generation||cache.chunks.size()!=s.chunks.size()){
        for(auto& c:cache.chunks)destroy(c);cache=Cache();cache.owner=owner;cache.generation=s.generation;cache.chunks.resize(s.chunks.size());
    }
    const auto& defs=christmasStructureLayout();
    for(size_t i=0;i<s.chunks.size();i++){
        const auto& group=s.chunks[i];auto& out=cache.chunks[i];if(out.revision==group.revision)continue;
        destroy(out);out.bounds=group.bounds;std::map<std::pair<int,bool>,MeshBuilder> meshes;
        for(int index:group.cells){const auto& p=s.items[index];if(p.health<=0)continue;const auto& d=defs[index];
            const float ratio=p.health/std::max(1.f,d.health),shade=ratio<.34f?.67f:ratio<.67f?.82f:1.f;
            for(const auto& surface:d.surfaces){
                append(meshes[{surface.material,surface.glow}],surface.mesh,surface.glow?1.f:shade);
                // Authored pitched roofs and hanging trim may extend above or
                // beyond their supporting collision tile. Keep them visible.
                for(const auto& v:surface.mesh.vertices){out.bounds.mn=minv(out.bounds.mn,v.pos);out.bounds.mx=maxv(out.bounds.mx,v.pos);}
            }
            // The authored shell owns the intact silhouette (round log posts,
            // pitched roofs, trim). Reveal closed material cores only after a
            // sibling layer is removed, rather than boxing in every curve.
            const int base=index-d.layer;bool breached=false;
            if(base>=0&&base+2<(int)s.items.size())for(int layer=0;layer<3;layer++)breached|=s.items[base+layer].health<=0;
            if(breached){const Vec3 size=d.bounds.size();meshes[{d.material,false}].addBox(d.bounds.center(),{std::max(.0005f,size.x-.002f),std::max(.0005f,size.y-.002f),std::max(.0005f,size.z-.002f)},d.tint*shade,1.7f);}
        }
        for(auto& pair:meshes)if(!pair.second.indices.empty())out.surfaces.push_back({pair.first.first,pair.first.second,pair.second.build()});
        out.revision=group.revision;
    }
}
}

void Game::christmasStructureDrawWorld(){
    if(mapIndex!=christmasMapId()||christmasStructures.items.empty()||!glGenVertexArrays)return;
    updateStructureMeshes(this,christmasStructures);
    const Mat4 vp=Mat4::perspective(deg2rad(std::min(135.f,currentFov()+8)),width/(float)std::max(1,height),.025f,1500.f)*Mat4::lookAt(cameraPos(),cameraPos()+cameraForward(),cameraUp());
    ClipBox frustum(vp);const int previous=sceneVarCur;
    for(int material=0;material<MAT_COUNT;material++){
        auto& maps=matMaps[material];bool any=false;
        for(const auto& chunk:cache.chunks)if(state==ST_MENU||frustum.sees(chunk.bounds))for(const auto& surface:chunk.surfaces)if(surface.material==material){any=true;break;}
        if(!any)continue;
        const bool physical=maps.physical;const int variant=physical?(gfxQuality<=0?5:4):(gfxQuality<=0?1:0);
        if(sceneVarCur!=variant){sceneSelect(variant);sceneShader.use();sceneUploadFrame();}
        sceneShader.use();sceneShader.setMat4("uModel",Mat4());sceneShader.set3f("uBaseColor",1,1,1);sceneShader.set1f("uHeat",0);sceneShader.set1i("uOperatorSurface",0);sceneShader.set1i("uBakedMap",0);
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,maps.albedo.id?maps.albedo.id:texWhite.id);
        glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,maps.normal.id);glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,maps.rough.id);glActiveTexture(GL_TEXTURE0);
        const bool detailed=gfxQuality>0&&material!=MAT_WHITE&&maps.normal.id&&maps.rough.id;
        sceneShader.set1i("uUseTex",maps.albedo.id||texWhite.id?1:0);sceneShader.set1i("uUseNormal",detailed?1:0);sceneShader.set1i("uUseRough",detailed?1:0);sceneShader.set1i("uPhysicalMaterial",physical?1:0);sceneShader.set1i("uNormalRG",maps.normalRG?1:0);
        sceneShader.set1i("uWorldUV",materialDesc(material).worldUV?1:0);sceneShader.set1i("uAntiTile",gfxQuality>0&&materialDesc(material).worldUV?1:0);sceneShader.set1f("uRepeatMeters",materialDesc(material).repeatMeters);
        sceneShader.set1f("uDetail",detailed?.6f:0);sceneShader.set1f("uRoughness",materialDesc(material).roughness);sceneShader.set1f("uSpecular",.04f);
        for(int glow=0;glow<2;glow++){
            sceneShader.set1f("uEmissive",glow?1.f:0.f);
            if(glow){glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE);glDepthMask(GL_FALSE);}
            for(const auto& chunk:cache.chunks)if(state==ST_MENU||frustum.sees(chunk.bounds))for(const auto& surface:chunk.surfaces)if(surface.material==material&&surface.glow==bool(glow))surface.mesh.draw();
            if(glow){glDepthMask(GL_TRUE);glDisable(GL_BLEND);}
        }
    }
    sceneSelect(previous);sceneShader.use();sceneUploadFrame();sceneShader.setMat4("uModel",Mat4());sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1i("uWorldUV",0);sceneShader.set1i("uPhysicalMaterial",0);sceneShader.set1i("uAntiTile",0);sceneShader.set1f("uEmissive",0);sceneShader.set1f("uDetail",0);
}
void Game::christmasStructureDrawShadows(){
    if(mapIndex!=christmasMapId()||christmasStructures.items.empty()||!glGenVertexArrays)return;
    updateStructureMeshes(this,christmasStructures);ClipBox frustum(shadowVP);shadowShader.use();shadowShader.setMat4("uModel",Mat4());
    for(const auto& chunk:cache.chunks)if(frustum.sees(chunk.bounds))for(const auto& surface:chunk.surfaces)if(!surface.glow)surface.mesh.draw();
}
