#include "vegetation.h"
#include "settings.h"
#include "environment_probe.h"
#include "screen_ao.h"
#include "frame_constants.h"
#include "cascaded_shadow.h"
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
    {"desert_palm_1","palm_v3",VEG_PALM},{"desert_palm_2","palm_v3",VEG_PALM},
    {"fractured_rock_01","pbr:rock",VEG_ROCK},{"fractured_rock_02","pbr:rock",VEG_ROCK},
    {"fractured_rock_03","pbr:rock",VEG_ROCK},{"fractured_rock_04","pbr:rock",VEG_ROCK},
    {"fractured_rock_05","pbr:rock",VEG_ROCK},{"fractured_rock_06","pbr:rock",VEG_ROCK},
    {"fractured_rock_07","pbr:rock",VEG_ROCK},{"fractured_rock_08","pbr:rock",VEG_ROCK},
    {"plateau_cliff_01","pbr:sandstone",VEG_CLIFF},
    {"column_cactus_01","cactus_001",VEG_CACTUS},{"column_cactus_02","cactus_001",VEG_CACTUS},
    {"column_cactus_03","cactus_001",VEG_CACTUS},
    {"temperate_pine_1","pine_needles",VEG_TREE},{"temperate_pine_2","pine_needles",VEG_TREE},
    {"dead_pine_snag","pbr:bark",VEG_DEAD_TREE},{"dead_spreading_tree","pbr:bark",VEG_DEAD_TREE},
    {"broadleaf_tree_1","broadleaf_leaves",VEG_BROADLEAF},{"broadleaf_tree_2","broadleaf_leaves",VEG_BROADLEAF},
    // Appended after the palms so vegetationAddPalm's hard-coded model indices
    // (12/13) stay valid. Dead bermuda is the straw-coloured tuft used on the
    // dry grass/dirt yard of the imported maps.
    {"grass_bermuda_01_dead_a","grass_bermuda_01",VEG_DRY_GRASS},
    {"grass_bermuda_01_dead_b","grass_bermuda_01",VEG_DRY_GRASS}
};
struct Placement {int model=0;Vec3 base,size,tint;float yaw=0,lean=0;unsigned seed=0;};
struct Cell {Vec3 low={1e9f,1e9f,1e9f},high={-1e9f,-1e9f,-1e9f};std::vector<size_t> placements;};
struct PartGpu {Mesh mesh;unsigned flags=0;std::string material;Vec3 baseFactor={1,1,1};};
struct LodGpu {std::vector<PartGpu> parts;};
struct ModelGpu {Vec3 low,span;std::vector<LodGpu> lods;void destroy(){for(auto& lod:lods)for(auto& part:lod.parts)part.mesh.destroy();lods.clear();}};
std::vector<Placement> placements;
std::vector<Cell> cells;
std::map<int,ModelGpu> models;
std::map<std::string,MatMaps> atlases;
std::map<std::pair<int,int>,InstanceBatch> batches;
MeshBuilder physicsProxy;
Mesh fallbackMesh;
Shader colorShader,colorLitShader,rockShader,rockLitShader,shadowShader;
bool active=false,failed=false,dirty=true;
int preparedQuality=-1;

bool grass(int id){return definitions[id].kind==VEG_GRASS||definitions[id].kind==VEG_TALL_GRASS||definitions[id].kind==VEG_DRY_GRASS;}
bool rock(int id){return definitions[id].kind==VEG_ROCK||definitions[id].kind==VEG_CLIFF;}
bool tree(int id){return definitions[id].kind==VEG_TREE||definitions[id].kind==VEG_DEAD_TREE||definitions[id].kind==VEG_BROADLEAF;}
float drawDistance(int id,int quality,bool shadows) {
    static const bool noGrass=getenv("MW4_NOGRASS")||getenv("MW4_NOINSTANCING");
    if(rock(id)) {
        static const float ranges[]={100,150,220,300};
        return shadows?std::min(ranges[quality],quality>=2?100.f:65.f):ranges[quality];
    }
    if(definitions[id].kind==VEG_PALM||tree(id)) {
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
        float below=rock(p.model)&&definitions[p.model].kind!=VEG_CLIFF?p.size.y*.5f+.05f:.2f;
        float above=rock(p.model)?(definitions[p.model].kind==VEG_CLIFF?p.size.y+.05f:p.size.y*.5f+.05f):p.size.y*1.2f+.3f;
        cells[cell].low=minv(cells[cell].low,p.base-Vec3(radius,below,radius));
        cells[cell].high=maxv(cells[cell].high,p.base+Vec3(radius,above,radius));
        cells[cell].placements.push_back(i);
    }
    dirty=false;
}

void frameUniforms(Shader& shader,const VegetationFrame& f,bool shadow) {
    shader.use();shader.setMat4("uVP",shadow?f.shadowVP:f.vp);shader.set1i("uTex",0);
    shader.set1f("uTime",f.time);shader.set3f("uWind",getenv("MW4_NOWIND")?Vec3():f.wind);
    if(shadow)return;
    bool sharedFrame=frameConstantsBound(shader.prog);
    cascadedShadowUniforms(shader,f.cascades);
    shader.set1i("uNormalMap",2);shader.set1i("uOrmMap",3);shader.set1i("uShadowMap",1);
    if(!sharedFrame){
        shader.set3f("uViewPos",f.camera);shader.set3f("uLightDir",normalize(f.lightDir));
        shader.set3f("uLightColor",f.lightColor);shader.set3f("uAmbient",f.ambient);
    }
    bindEnvironmentProbe(shader,f.ambient);
    screenAoBind(shader);
    if(!sharedFrame){
        shader.set3f("uFogColor",f.fogColor);shader.set1f("uFogDensity",f.fogDensity);
        shader.set1i("uTonemap",f.tonemap?1:0);shader.set1i("uThermal",f.thermal?1:0);
        shader.setMat4("uShadowVP",f.shadowVP);shader.set1i("uShadowOn",f.sun&&f.shadowTexture?1:0);
        shader.set1f("uShadowTexel",1.f/std::max(f.shadowSize,1));shader.set1f("uShadowSpan",f.shadowSpan);
        shader.set1f("uShadowFit",f.shadowFit);shader.set1i("uShadowTaps",f.shadowTaps);
    }
    shader.set2f("uShadowLod",f.quality>=2?28.f:22.f,f.quality>=2?55.f:45.f);
    shader.set1f("uNormalDist",f.quality>=2?25.f:16.f);
    if(!sharedFrame){
        int count=f.pointPositions&&f.pointColors?clampInt(f.pointCount,0,12):0;
        shader.set1i("uPointCount",count);
        if(count){glUniform4fv(shader.u("uPointPos"),count,f.pointPositions);glUniform3fv(shader.u("uPointColor"),count,f.pointColors);}
        shader.set3f("uSpotPos",f.spotPosition);shader.set3f("uSpotDir",f.spotDirection);shader.set1f("uSpotI",f.spotIntensity);shader.set1f("uSpotRange",f.spotRange);
    }
    static const bool noTiling=getenv("MW4_NOTILING")!=nullptr;
    shader.set1i("uAntiTile",f.quality>0&&!noTiling?1:0);shader.set1i("uSurfaceTier",f.quality);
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
        if(shadow&&!cascadedShadowCasterVisible(frame.cascades,frame.shadowCascade,frame.camera,frame.lightDir,cell.low,cell.high,-2.f))continue;
        for(size_t index:cell.placements) {
            const auto& p=placements[index];float maximum=drawDistance(p.model,quality,shadow);if(maximum<=0)continue;
            float distance=length(p.base-frame.camera);if(distance>maximum)continue;
            auto model=models.find(p.model);if(model==models.end())continue;
            Vec3 span=model->second.span;
            bool palm=definitions[p.model].kind==VEG_PALM;
            float scale=palm?p.size.y/8.f:tree(p.model)?p.size.y/std::max(span.y,.01f):std::min(p.size.x/std::max(span.x,.01f),std::min(p.size.y/std::max(span.y,.01f),p.size.z/std::max(span.z,.01f)));
            InstanceData instance;instance.model=Mat4::translation(p.base)*Mat4::rotationY(p.yaw)*Mat4::scaling(Vec3(scale));
            bool cactus=definitions[p.model].kind==VEG_CACTUS;
            if(rock(p.model)||cactus) {
                Vec3 pivot=models[p.model].low+span*.5f;
                if(definitions[p.model].kind==VEG_CLIFF||cactus)pivot.y=models[p.model].low.y;
                Vec3 stretch(p.size.x/std::max(span.x,.01f),p.size.y/std::max(span.y,.01f),p.size.z/std::max(span.z,.01f));
                instance.model=Mat4::translation(p.base)*Mat4::rotationY(p.yaw)*Mat4::scaling(stretch)*Mat4::translation(pivot*-1);
            }
            instance.tintSeed=Vec4(p.tint,hashf(p.seed));instance.params={1,0,(rock(p.model)||cactus)?0.f:grass(p.model)?1.3f:.8f,p.lean};
            if(shadow&&frame.shadowCascade>=0) {
                Vec3 localHalf=span*.5f,localCenter=model->second.low+localHalf;
                if(palm)localHalf.x+=std::fabs(p.lean)*8.f;
                Vec3 center=instance.model.transformPoint(localCenter);const auto& m=instance.model.m;
                Vec3 half(std::fabs(m[0])*localHalf.x+std::fabs(m[4])*localHalf.y+std::fabs(m[8])*localHalf.z,
                          std::fabs(m[1])*localHalf.x+std::fabs(m[5])*localHalf.y+std::fabs(m[9])*localHalf.z,
                          std::fabs(m[2])*localHalf.x+std::fabs(m[6])*localHalf.y+std::fabs(m[10])*localHalf.z);
                half+=Vec3(.4f); // full shared-wind envelope, applied after the model transform
                if(!cascadedShadowCasterVisible(frame.cascades,frame.shadowCascade,frame.camera,frame.lightDir,center-half,center+half,-2.f))continue;
            }
            if(!shadow&&distance>maximum-5)instance.params.x=clampf((maximum-distance)/5,0,1);
            float first=18*lodScale,second=40*lodScale;
            int lod=distance<first?0:distance<second?1:2;if(quality==0)lod=std::max(lod,1);
            const char* treeLod=tree(p.model)?getenv("MW4_TREELOD"):nullptr;
            if(treeLod)lod=clampInt(atoi(treeLod),0,2);
            bool transition=false;
            if(!shadow&&quality>0&&!noLodFade&&!treeLod)for(int boundary=0;boundary<2;boundary++) {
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
    Shader* previousShader=nullptr;
    bool lit=frame.pointCount>0||frame.spotIntensity>.001f;
    glDisable(GL_BLEND);
    for(auto& group:visible) {
        int id=group.first.first,lod=group.first.second;
        auto model=models.find(id);
        if(model==models.end())continue;
        Shader& shader=shadow?shadowShader:rock(id)?(lit?rockLitShader:rockShader):(lit?colorLitShader:colorShader);
        if(previousShader!=&shader){frameUniforms(shader,frame,shadow);previousShader=&shader;}
        auto& batch=batches[group.first];batch.upload(group.second);
        shader.set1f("uPlantHeight",definitions[id].kind==VEG_PALM?8.f:model->second.span.y);
        for(const auto& part:model->second.lods[lod].parts) {
            auto atlas=atlases.find(part.material);if(atlas==atlases.end())continue;
            auto& maps=atlas->second;
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,maps.albedo.id);
            if(!shadow){glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,maps.normal.id);glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,maps.rough.id);glActiveTexture(GL_TEXTURE0);shader.set1i("uNormalRG",maps.normalRG?1:0);}
            shader.set1i("uCutout",part.flags&1?1:0);
            if(!shadow) {
                shader.set3f("uBaseColorFactor",part.baseFactor);
                shader.set1f("uRoughnessFloor",definitions[id].kind==VEG_CACTUS?.28f:.55f);
                shader.set1f("uRepeatMeters",materialDesc(definitions[id].kind==VEG_CLIFF?MAT_SANDSTONE:MAT_ROCK).repeatMeters);
                if(rock(id)) {
                    auto& dust=atlases.at("pbr:desert_sand");
                    GLuint textures[]={dust.albedo.id,dust.normal.id,dust.rough.id};
                    for(int i=0;i<3;i++){glActiveTexture(GL_TEXTURE0+5+i);glBindTexture(GL_TEXTURE_2D,textures[i]);}
                    shader.set1i("uDustColor",5);shader.set1i("uDustNormal",6);shader.set1i("uDustOrm",7);
                    shader.set1i("uDustNormalRG",dust.normalRG?1:0);shader.set1f("uDustRepeatMeters",materialDesc(MAT_DESERT_SAND).repeatMeters);
                    glActiveTexture(GL_TEXTURE0);
                }
            }
            if(part.flags&2)glDisable(GL_CULL_FACE);else glEnable(GL_CULL_FACE);
            batch.draw(part.mesh,shader);
        }
    }
    glEnable(GL_CULL_FACE);glActiveTexture(GL_TEXTURE0);glBindVertexArray(0);
}
}

void vegetationBeginMap(bool desert,bool port) {
    for(auto& batch:batches)batch.second.destroy();batches.clear();
    placements.clear();cells.clear();physicsProxy=MeshBuilder();fallbackMesh.destroy();dirty=true;failed=false;preparedQuality=-1;
    active=(desert||port)&&!getenv("MW4_NOVEG")&&!getenv("MW4_OLDPBR")&&!getenv("MW4_OLDMATERIALS")&&!getenv("MW4_NOPBR")&&
        !graphicsAssetPath("models/plants/shrub_03_a.bmesh").empty()&&!graphicsAssetPath("shaders/foliage.vert.glsl").empty();
    if(!active){vegetationRelease();return;}
    if(getenv("MW4_TREECHECK"))return; // Isolated tree review stage; no Desert scatter.
    // Imported maps (SHIPMENT - SOURCE) enable the instanced grass renderer but
    // scatter their own yard tufts from the map builder, where the imported
    // colliders and spawns are known.
    if(port)return;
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
bool vegetationUseRocks(){static const bool disabled=getenv("MW4_NOROCKS")!=nullptr;return active&&!disabled;}
bool vegetationUseCacti(){static const bool disabled=getenv("MW4_NOCACTI")!=nullptr;return active&&!disabled;}
size_t vegetationCount(){return placements.size();}

void vegetationAddCactus(const Vec3& base,float height) {
    if(!vegetationUseCacti())return;
    unsigned seed=hashU(unsigned(int(std::lround(base.x*100)))*0x8da6b343u^unsigned(int(std::lround(base.z*100)))*0xd8163841u);
    int candidates[8],count=0;
    for(int i=0;i<int(sizeof(definitions)/sizeof(definitions[0]));i++)if(definitions[i].kind==VEG_CACTUS)candidates[count++]=i;
    if(!count)return;
    Placement p;p.model=candidates[seed%count];p.base=base;p.size={1.7f,height,.44f};p.seed=seed;
    p.tint=Vec3(.94f+.10f*hashf(seed+73));placements.push_back(p);dirty=true;
}

void vegetationAddRock(const Vec3& pivot,const Vec3& fullSize,float yaw,const Vec3& tint,unsigned seed,bool cliff) {
    if(!vegetationUseRocks())return;
    int candidates[16],count=0;
    for(int i=0;i<int(sizeof(definitions)/sizeof(definitions[0]));i++)if(definitions[i].kind==(cliff?VEG_CLIFF:VEG_ROCK))candidates[count++]=i;
    if(!count)return;
    Placement placement;placement.model=candidates[hashU(seed)%count];placement.base=pivot;placement.size=fullSize;placement.yaw=yaw;placement.seed=seed;
    Vec3 linear(std::pow(clampf(tint.x,0,1),2.2f),std::pow(clampf(tint.y,0,1),2.2f),std::pow(clampf(tint.z,0,1),2.2f));
    float variation=.94f+.10f*hashf(seed+91);placement.tint=(Vec3(.65f)+linear*.35f)*variation;
    placements.push_back(placement);dirty=true;
}

std::vector<AABB> vegetationRockContacts() {
    std::vector<AABB> result;
    if(!active||failed)return result;
    for(const auto& p:placements)if(rock(p.model)) {
        float c=std::fabs(std::cos(p.yaw)),s=std::fabs(std::sin(p.yaw));
        float halfX=.5f*(c*p.size.x+s*p.size.z),halfZ=.5f*(s*p.size.x+c*p.size.z);
        float below=definitions[p.model].kind==VEG_CLIFF?0:p.size.y*.5f;
        float above=definitions[p.model].kind==VEG_CLIFF?p.size.y:p.size.y*.5f;
        result.push_back({p.base-Vec3(halfX,below,halfZ),p.base+Vec3(halfX,above,halfZ)});
    }
    return result;
}

void vegetationAdd(VegetationKind kind,const Vec3& base,float size,unsigned seed) {
    if(!active)return;
    const bool isTree=kind==VEG_TREE||kind==VEG_DEAD_TREE||kind==VEG_BROADLEAF;
    if(isTree&&getenv("MW4_NOTREES"))return;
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
        else if(kind==VEG_DRY_GRASS)placement.size={size*1.15f,size,size*1.15f};
        else placement.size={size,size,size};
        placement.seed=local;placement.yaw=hashf(local+73)*2*PI;
        float tint=.86f+.16f*hashf(local+91);
        // Dry grass keeps its straw albedo: a small warm lift only, never the
        // green bias the live bermuda tufts use.
        placement.tint=isTree?Vec3(tint):kind==VEG_DRY_GRASS?Vec3(tint*1.10f,tint*1.02f,tint*.86f):Vec3(tint*1.06f,tint*.93f,tint*.85f);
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
    if(graphicsVeryLow()) {
        if(!models.empty()||!atlases.empty()) {
            for(auto& model:models)model.second.destroy();models.clear();
            for(auto& atlas:atlases)atlas.second.destroy();atlases.clear();
            for(auto& batch:batches)batch.second.destroy();batches.clear();
            logLine("[very-low] vegetation uses retained basic geometry; scanned atlases released");
        }
        preparedQuality=-1;dirty=true;return false;
    }
    if(failed)return false;
    if(!glGenVertexArrays)return true;
    quality=clampInt(quality,0,3);
    if(preparedQuality==quality&&!dirty)return true;
    try {
        if(!colorShader.prog) {
            std::string vertex=loadGraphicsShader("shaders/foliage.vert.glsl"),color=loadGraphicsShader("shaders/foliage.frag.glsl"),shadow=loadGraphicsShader("shaders/foliage_shadow.frag.glsl"),error;
            if(!colorShader.compile(vertex.c_str(),color.c_str(),error)||!shadowShader.compile(vertex.c_str(),shadow.c_str(),error))throw std::runtime_error(error);
            color.insert(color.find('\n')+1,"#define F_LIGHTS\n");
            if(!colorLitShader.compile(vertex.c_str(),color.c_str(),error))throw std::runtime_error(error);
            auto rockSource=loadGraphicsShader("shaders/rock.frag.glsl");
            if(!rockShader.compile(vertex.c_str(),rockSource.c_str(),error))throw std::runtime_error(error);
            rockSource.insert(rockSource.find('\n')+1,"#define F_LIGHTS\n");
            if(!rockLitShader.compile(vertex.c_str(),rockSource.c_str(),error))throw std::runtime_error(error);
        }
        std::set<int> needed;std::set<std::string> neededAtlases;
        for(const auto& p:placements)if(!grass(p.model)||drawDistance(p.model,quality,false)>0){needed.insert(p.model);neededAtlases.insert(definitions[p.model].atlas);if(definitions[p.model].kind==VEG_PALM)neededAtlases.insert("pbr:palm_bark");if(tree(p.model))neededAtlases.insert("pbr:bark");if(rock(p.model))neededAtlases.insert("pbr:desert_sand");}
        for(auto i=models.begin();i!=models.end();)if(!needed.count(i->first)){i->second.destroy();i=models.erase(i);}else ++i;
        for(auto i=atlases.begin();i!=atlases.end();)if(!neededAtlases.count(i->first)){i->second.destroy();i=atlases.erase(i);}else ++i;
        for(const auto& name:neededAtlases)if(!atlases.count(name)||preparedQuality!=quality) {
            int material=-1;if(name.compare(0,4,"pbr:")==0)for(int i=MAT_DESERT_SAND;i<MAT_COUNT;i++)if(name.substr(4)==materialDesc(i).name){material=i;break;}
            bool loaded=material>=0?loadScannedMaterial(material,quality,atlases[name]):loadFoliageMaps(name,quality,atlases[name]);
            if(!loaded)throw std::runtime_error("cannot load foliage atlas: "+name);
        }
        for(int id:needed)if(!models.count(id)) {
            StaticModel source;std::string error;
            if(!loadStaticModel(std::string(rock(id)?"models/rocks/":"models/plants/")+definitions[id].model+".bmesh",source,error))throw std::runtime_error(error);
            ModelGpu model;model.low=source.low;model.span=source.high-source.low;
            for(const auto& lod:source.lods) {
                LodGpu gpu;
                for(const auto& part:lod.parts){PartGpu result;result.flags=part.flags;result.material=part.name=="palm_bark"?"pbr:palm_bark":part.name=="bark"?"pbr:bark":definitions[id].atlas;
                    if(result.material=="palm_v3")result.baseFactor={1.9f,2.36f,1.9f};
                    result.mesh.upload(part.vertices,part.indices);gpu.parts.push_back(result);}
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
        colorShader.destroy();colorLitShader.destroy();rockShader.destroy();rockLitShader.destroy();shadowShader.destroy();
        failed=true;logLine("[vegetation] native geometry fallback: %s",error.what());return false;
    }
}

void vegetationDraw(const VegetationFrame& frame,Shader& fallback){render(frame,fallback,false);}
void vegetationDrawShadow(const VegetationFrame& frame,Shader& fallback){render(frame,fallback,true);}
void vegetationRelease() {
    for(auto& model:models)model.second.destroy();models.clear();
    for(auto& atlas:atlases)atlas.second.destroy();atlases.clear();
    for(auto& batch:batches)batch.second.destroy();batches.clear();
    fallbackMesh.destroy();colorShader.destroy();colorLitShader.destroy();rockShader.destroy();rockLitShader.destroy();shadowShader.destroy();
    placements.clear();cells.clear();physicsProxy=MeshBuilder();active=false;preparedQuality=-1;failed=false;dirty=true;
}
