#include "vegetation.h"
#include "environment_probe.h"
#include "instance_batch.h"
#include "material_loader.h"
#include "static_model.h"
#include "material_ids.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

void logLine(const char*,...);
namespace {
struct Definition {const char* model;const char* atlas;VegetationKind kind;};
const Definition definitions[]={
    {"shrub_03_a","shrub_03",VEG_SHRUB},{"shrub_03_b","shrub_03",VEG_SHRUB},
    {"shrub_03_c","shrub_03",VEG_SHRUB},{"shrub_03_d","shrub_03",VEG_SHRUB},
    {"wild_rooibos_bush_c","wild_rooibos_bush",VEG_DRY_SHRUB},
    {"wild_rooibos_bush_d","wild_rooibos_bush",VEG_DRY_SHRUB},
    {"wild_rooibos_bush_e","wild_rooibos_bush",VEG_DRY_SHRUB},
    {"grass_bermuda_01_medium_a","grass_bermuda_01",VEG_GRASS},
    {"grass_bermuda_01_medium_c","grass_bermuda_01",VEG_GRASS},
    {"grass_bermuda_01_small_c","grass_bermuda_01",VEG_GRASS},
    {"grass_medium_01_tall_a_LOD0","grass_medium_01",VEG_TALL_GRASS},
    {"grass_medium_01_tall_b_LOD0","grass_medium_01",VEG_TALL_GRASS},
    {"desert_palm_1","palm_v3",VEG_PALM},{"desert_palm_2","palm_v3",VEG_PALM}
};
struct Placement {int model=0;Vec3 base,size,tint;float yaw=0,lean=0;unsigned seed=0;};
struct Cell {Vec3 low={1e9f,1e9f,1e9f},high={-1e9f,-1e9f,-1e9f};std::vector<size_t> placements;};
struct PartGpu {Mesh mesh;unsigned flags=0;std::string material;};
struct LodGpu {std::vector<PartGpu> parts;};
struct ModelGpu {Vec3 span;std::vector<LodGpu> lods;void destroy(){for(auto& lod:lods)for(auto& part:lod.parts)part.mesh.destroy();lods.clear();}};
std::vector<Placement> placements;
std::vector<Cell> cells;
std::map<int,ModelGpu> models;
std::map<std::string,MatMaps> atlases;
std::map<std::pair<int,int>,InstanceBatch> batches;
MeshBuilder physicsProxy;
Mesh fallbackMesh;
Shader colorShader,shadowShader;
bool active=false,failed=false,dirty=true;
int preparedQuality=-1;

bool grass(int id){return definitions[id].kind==VEG_GRASS||definitions[id].kind==VEG_TALL_GRASS;}
float drawDistance(int id,int quality,bool shadows) {
    static const bool noGrass=getenv("MW4_NOGRASS")||getenv("MW4_NOINSTANCING");
    if(definitions[id].kind==VEG_PALM) {
        static const float ranges[]={120,200,260,320};return shadows?std::min(ranges[quality],quality>=2?90.f:50.f):ranges[quality];
    }
    if(grass(id)) {
        if(noGrass||!glDrawElementsInstanced||quality==0)return 0;
        if(shadows&&quality<2)return 0;
        static const float ranges[]={0,25,44,70};return shadows?ranges[quality]*.65f:ranges[quality];
    }
    static const float ranges[]={50,85,125,170};return shadows?std::min(ranges[quality],quality>=2?65.f:40.f):ranges[quality];
}

void buildCells() {
    cells.clear();std::map<std::pair<int,int>,size_t> index;
    for(size_t i=0;i<placements.size();i++) {
        const auto& p=placements[i];auto key=std::make_pair(int(std::floor(p.base.x/24)),int(std::floor(p.base.z/24)));
        auto found=index.find(key);size_t cell;
        if(found==index.end()){cell=cells.size();index[key]=cell;cells.push_back(Cell());}else cell=found->second;
        float radius=std::max(p.size.x,p.size.z)*.75f+.3f;
        cells[cell].low=minv(cells[cell].low,p.base-Vec3(radius,.2f,radius));
        cells[cell].high=maxv(cells[cell].high,p.base+Vec3(radius,p.size.y*1.2f+.3f,radius));
        cells[cell].placements.push_back(i);
    }
    dirty=false;
}

void frameUniforms(Shader& shader,const VegetationFrame& f,bool shadow) {
    shader.use();shader.setMat4("uVP",shadow?f.shadowVP:f.vp);shader.set1i("uTex",0);
    shader.set1f("uTime",f.time);shader.set3f("uWind",getenv("MW4_NOWIND")?Vec3():f.wind);
    if(shadow)return;
    shader.set1i("uNormalMap",2);shader.set1i("uOrmMap",3);shader.set1i("uShadowMap",1);
    shader.set3f("uViewPos",f.camera);shader.set3f("uLightDir",normalize(f.lightDir));
    shader.set3f("uLightColor",f.lightColor);shader.set3f("uAmbient",f.ambient);
    bindEnvironmentProbe(shader,f.ambient);
    shader.set3f("uFogColor",f.fogColor);shader.set1f("uFogDensity",f.fogDensity);
    shader.set1i("uTonemap",f.tonemap?1:0);shader.set1i("uThermal",f.thermal?1:0);
    shader.setMat4("uShadowVP",f.shadowVP);shader.set1i("uShadowOn",f.sun&&f.shadowTexture?1:0);
    shader.set1f("uShadowTexel",1.f/std::max(f.shadowSize,1));shader.set1f("uShadowSpan",f.shadowSpan);
    shader.set1f("uShadowFit",f.shadowFit);shader.set1i("uShadowTaps",f.shadowTaps);
    shader.set2f("uShadowLod",f.quality>=2?28.f:22.f,f.quality>=2?55.f:45.f);
    shader.set1f("uNormalDist",f.quality>=2?25.f:16.f);
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,f.shadowTexture);glActiveTexture(GL_TEXTURE0);
}

void render(const VegetationFrame& frame,Shader& fallback,bool shadow) {
    if(!active)return;
    const int quality=clampInt(frame.quality,0,3);
    static const bool noLodFade=getenv("MW4_NOLODFADE")!=nullptr;
    if(!vegetationPrepare(quality)) {
        if(!fallbackMesh.vao&&!physicsProxy.indices.empty())fallbackMesh=physicsProxy.build();
        fallback.use();fallback.setMat4("uModel",Mat4());
        if(!shadow){fallback.set1i("uUseTex",0);fallback.set1i("uUseNormal",0);fallback.set1i("uUseRough",0);fallback.set1i("uPhysicalMaterial",0);fallback.set3f("uBaseColor",1,1,1);fallback.set1f("uEmissive",0);fallback.set1i("uOperatorSurface",0);}
        fallbackMesh.draw();return;
    }
    if(dirty)buildCells();
    std::map<std::pair<int,int>,std::vector<InstanceData>> visible;
    const Mat4& cull=shadow?frame.shadowVP:frame.vp;
    const float lodScale=quality==0?.65f:quality==1?1.f:quality==2?1.5f:2.1f;
    for(const auto& cell:cells) {
        if(!instanceBoundsVisible(cull,cell.low,cell.high))continue;
        for(size_t index:cell.placements) {
            const auto& p=placements[index];float maximum=drawDistance(p.model,quality,shadow);if(maximum<=0)continue;
            float distance=length(p.base-frame.camera);if(distance>maximum)continue;
            auto model=models.find(p.model);if(model==models.end())continue;
            Vec3 span=model->second.span;
            bool palm=definitions[p.model].kind==VEG_PALM;
            float scale=palm?p.size.y/8.f:std::min(p.size.x/std::max(span.x,.01f),std::min(p.size.y/std::max(span.y,.01f),p.size.z/std::max(span.z,.01f)));
            InstanceData instance;instance.model=Mat4::translation(p.base)*Mat4::rotationY(p.yaw)*Mat4::scaling(Vec3(scale));
            instance.tintSeed=Vec4(p.tint,hashf(p.seed));instance.params={1,0,grass(p.model)?1.3f:.8f,p.lean};
            if(!shadow&&distance>maximum-5)instance.params.x=clampf((maximum-distance)/5,0,1);
            float first=18*lodScale,second=40*lodScale;
            int lod=distance<first?0:distance<second?1:2;if(quality==0)lod=std::max(lod,1);
            bool transition=false;
            if(!shadow&&quality>0&&!noLodFade)for(int boundary=0;boundary<2;boundary++) {
                float edge=boundary==0?first:second;
                if(distance>edge-2&&distance<edge+2) {
                    float fraction=(distance-edge+2)*.25f;
                    instance.params.x=fraction;instance.params.y=1;
                    visible[{p.model,boundary}].push_back(instance);
                    instance.params.y=0;visible[{p.model,boundary+1}].push_back(instance);transition=true;break;
                }
            }
            if(!transition)visible[{p.model,lod}].push_back(instance);
        }
    }
    Shader& shader=shadow?shadowShader:colorShader;frameUniforms(shader,frame,shadow);
    glDisable(GL_BLEND);
    for(auto& group:visible) {
        int id=group.first.first,lod=group.first.second;
        auto model=models.find(id);
        if(model==models.end())continue;
        auto& batch=batches[group.first];batch.upload(group.second);
        shader.set1f("uPlantHeight",definitions[id].kind==VEG_PALM?8.f:model->second.span.y);
        for(const auto& part:model->second.lods[lod].parts) {
            auto atlas=atlases.find(part.material);if(atlas==atlases.end())continue;
            auto& maps=atlas->second;
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,maps.albedo.id);
            if(!shadow){glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,maps.normal.id);glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,maps.rough.id);glActiveTexture(GL_TEXTURE0);shader.set1i("uNormalRG",maps.normalRG?1:0);}
            shader.set1i("uCutout",part.flags&1?1:0);
            if(part.flags&2)glDisable(GL_CULL_FACE);else glEnable(GL_CULL_FACE);
            batch.draw(part.mesh,shader);
        }
    }
    glEnable(GL_CULL_FACE);glActiveTexture(GL_TEXTURE0);glBindVertexArray(0);
}
}

void vegetationBeginMap(bool desert) {
    for(auto& batch:batches)batch.second.destroy();batches.clear();
    placements.clear();cells.clear();physicsProxy=MeshBuilder();fallbackMesh.destroy();dirty=true;failed=false;preparedQuality=-1;
    active=desert&&!getenv("MW4_NOVEG")&&!getenv("MW4_OLDPBR")&&!getenv("MW4_OLDMATERIALS")&&!getenv("MW4_NOPBR")&&
        !graphicsAssetPath("models/plants/shrub_03_a.bmesh").empty()&&!graphicsAssetPath("shaders/foliage.vert.glsl").empty();
    if(!active){vegetationRelease();return;}
    // Decorative, deterministic scatter. It never enters collision/nav/ballistics.
    for(unsigned i=0;i<480;i++) {
        unsigned seed=hashU(0xDE5E2700u+i);
        float angle=hashf(seed)*2*PI,radius=4.7f+hashf(seed+1)*5.3f;
        Vec3 p(24+std::cos(angle)*radius,-.025f,24+std::sin(angle)*radius);
        if(p.x>32.3f||p.z>32.3f)continue;
        vegetationAdd(i%7==0?VEG_TALL_GRASS:VEG_GRASS,p,.35f+hashf(seed+2)*.30f,seed);
    }
    for(unsigned i=0;i<160;i++) {
        unsigned seed=hashU(0xB00C2300u+i);float along=-30+hashf(seed)*60;
        Vec3 p=i%2?Vec3(31.5f-hashf(seed+1)*1.6f,-.025f,along):Vec3(along,-.025f,-31.5f+hashf(seed+1)*1.6f);
        vegetationAdd(VEG_TALL_GRASS,p,.22f+hashf(seed+2)*.22f,seed);
    }
}
bool vegetationUseInstances(){return active;}
size_t vegetationCount(){return placements.size();}

void vegetationAdd(VegetationKind kind,const Vec3& base,float size,unsigned seed) {
    if(!active)return;
    int candidates[12],count=0;
    for(int i=0;i<int(sizeof(definitions)/sizeof(definitions[0]));i++)if(definitions[i].kind==kind)candidates[count++]=i;
    if(!count)return;
    // These source shrub variants are scanned sprigs, rather than whole crowns.
    // Assemble a small clump, keeping its height/extent near the retained native
    // bush. Grass remains one tuft and the rooibos models are already whole shrubs.
    const int stems=kind==VEG_SHRUB?5:1;
    for(int stem=0;stem<stems;stem++) {
        unsigned local=stem?hashU(seed+unsigned(stem)*7919u):seed;
        Placement placement;placement.model=candidates[hashU(local)%count];placement.base=base;
        if(kind==VEG_SHRUB) {
            float angle=stem*2.39996f+hashf(seed+11)*2*PI;
            float radius=stem?size*(.22f+.14f*hashf(local+13)):0;
            placement.base+=Vec3(std::cos(angle)*radius,-.025f,std::sin(angle)*radius);
            placement.size={size*.95f,size*(.65f+.20f*hashf(local+17)),size*.95f};
        } else if(kind==VEG_DRY_SHRUB)placement.size={size*1.1f,size*.60f,size*1.1f};
        else placement.size={size,size,size};
        placement.seed=local;placement.yaw=hashf(local+73)*2*PI;
        float tint=.86f+.16f*hashf(local+91);placement.tint={tint*1.06f,tint*.93f,tint*.85f};
        placements.push_back(placement);
    }
    dirty=true;
}

void vegetationAddPalm(const Vec3& base,float height,float lean,float yaw,unsigned seed) {
    if(!active)return;
    Placement placement;placement.model=12+int(hashU(seed)%2);placement.base=base;
    placement.size={height*.75f,height,height*.75f};placement.lean=lean;placement.yaw=-yaw;placement.seed=seed;
    float tint=.92f+.12f*hashf(seed+91);placement.tint={tint,tint,tint};
    placements.push_back(placement);dirty=true;
}

void vegetationPhysicsProxy(const MeshBuilder& proxy) {
    uint32_t base=static_cast<uint32_t>(physicsProxy.vertices.size());
    physicsProxy.vertices.insert(physicsProxy.vertices.end(),proxy.vertices.begin(),proxy.vertices.end());
    for(auto index:proxy.indices)physicsProxy.indices.push_back(base+index);
}

bool vegetationPrepare(int quality) {
    if(!active)return true;
    if(failed)return false;
    if(!glGenVertexArrays)return true;
    quality=clampInt(quality,0,3);
    if(preparedQuality==quality&&!dirty)return true;
    try {
        if(!colorShader.prog) {
            std::string vertex=loadGraphicsShader("shaders/foliage.vert.glsl"),color=loadGraphicsShader("shaders/foliage.frag.glsl"),shadow=loadGraphicsShader("shaders/foliage_shadow.frag.glsl"),error;
            if(!colorShader.compile(vertex.c_str(),color.c_str(),error)||!shadowShader.compile(vertex.c_str(),shadow.c_str(),error))throw std::runtime_error(error);
        }
        std::set<int> needed;std::set<std::string> neededAtlases;
        for(const auto& p:placements)if(!grass(p.model)||drawDistance(p.model,quality,false)>0){needed.insert(p.model);neededAtlases.insert(definitions[p.model].atlas);if(definitions[p.model].kind==VEG_PALM)neededAtlases.insert("pbr:palm_bark");}
        for(auto i=models.begin();i!=models.end();)if(!needed.count(i->first)){i->second.destroy();i=models.erase(i);}else ++i;
        for(auto i=atlases.begin();i!=atlases.end();)if(!neededAtlases.count(i->first)){i->second.destroy();i=atlases.erase(i);}else ++i;
        for(const auto& name:neededAtlases)if(!atlases.count(name)||preparedQuality!=quality) {
            bool loaded=name=="pbr:palm_bark"?loadScannedMaterial(MAT_PALM_BARK,quality,atlases[name]):loadFoliageMaps(name,quality,atlases[name]);
            if(!loaded)throw std::runtime_error("cannot load foliage atlas: "+name);
        }
        for(int id:needed)if(!models.count(id)) {
            StaticModel source;std::string error;
            if(!loadStaticModel(std::string("models/plants/")+definitions[id].model+".bmesh",source,error))throw std::runtime_error(error);
            ModelGpu model;model.span=source.high-source.low;
            for(const auto& lod:source.lods) {
                LodGpu gpu;
                for(const auto& part:lod.parts){PartGpu result;result.flags=part.flags;result.material=part.name=="palm_bark"?"pbr:palm_bark":definitions[id].atlas;result.mesh.upload(part.vertices,part.indices);gpu.parts.push_back(result);}
                model.lods.push_back(std::move(gpu));
            }
            models.emplace(id,std::move(model));
        }
        buildCells();preparedQuality=quality;
        logLine("[vegetation] prepared %zu placements, %zu cells, %zu models, %zu atlases, tier %d",placements.size(),cells.size(),models.size(),atlases.size(),quality);
        return true;
    } catch(const std::exception& error) {
        for(auto& model:models)model.second.destroy();models.clear();
        for(auto& atlas:atlases)atlas.second.destroy();atlases.clear();
        colorShader.destroy();shadowShader.destroy();
        failed=true;logLine("[vegetation] native geometry fallback: %s",error.what());return false;
    }
}

void vegetationDraw(const VegetationFrame& frame,Shader& fallback){render(frame,fallback,false);}
void vegetationDrawShadow(const VegetationFrame& frame,Shader& fallback){render(frame,fallback,true);}
void vegetationRelease() {
    for(auto& model:models)model.second.destroy();models.clear();
    for(auto& atlas:atlases)atlas.second.destroy();atlases.clear();
    for(auto& batch:batches)batch.second.destroy();batches.clear();
    fallbackMesh.destroy();colorShader.destroy();shadowShader.destroy();
    placements.clear();cells.clear();physicsProxy=MeshBuilder();active=false;preparedQuality=-1;failed=false;dirty=true;
}
