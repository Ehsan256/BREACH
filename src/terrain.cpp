#include "terrain.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <stdexcept>

namespace {
bool runtimeFallback=false;
float noise(float x,float z,unsigned seed) {
    int ix=int(std::floor(x)),iz=int(std::floor(z));float u=x-ix,v=z-iz;
    u=u*u*(3-2*u);v=v*v*(3-2*v);
    auto h=[&](int px,int pz){return hashf(unsigned(px)*0x8da6b343u^unsigned(pz)*0xd8163841u^seed);};
    return lerpf(lerpf(h(ix,iz),h(ix+1,iz),u),lerpf(h(ix,iz+1),h(ix+1,iz+1),u),v);
}
float relief(float x,float z,const TerrainDefinition& def) {
    float edge=std::max(std::fabs(x),std::fabs(z));
    if(edge<=def.flatHalfExtent)return 0;
    float flatten=smoothstepf(def.flatHalfExtent,def.flatHalfExtent+14,edge);
    float macro=noise(x*.017f,z*.017f,def.seed),detail=noise(x*.061f,z*.061f,def.seed+1);
    // Wind-aligned dune crests, warped at two scales; their phase is spatial,
    // never simulation-time noise. Broad valleys break up the ridge spacing.
    float along=x*.92f+z*.35f,across=-x*.35f+z*.92f;
    float phase=along*.105f+noise(x*.028f,z*.028f,def.seed+2)*5+std::sin(across*.027f)*1.4f;
    float crest=std::pow(.5f+.5f*std::sin(phase),2.4f);
    float dunes=1.2f+crest*(3.5f+7*macro)+detail*1.7f;
    // Eroded mesas break the northern horizon. Smooth plateau shoulders create
    // real steep faces for rock/sand triplanar transitions rather than boxes.
    float mesas=0;
    const Vec3 features[]={{-61,21,-58},{55,17,-71},{-98,18,33},{112,22,64}};
    for(int i=0;i<4;i++) {
        float dx=(x-features[i].x)/(19+i*2.f),dz=(z-features[i].z)/(15+i*3.f);
        float angle=std::atan2(dz,dx);
        float radius=std::sqrt(dx*dx+dz*dz)+(detail-.5f)*.14f+.06f*std::sin(angle*5+i*1.7f)+.03f*std::sin(angle*11-i*.9f);
        float shoulder=1-smoothstepf(.72f,1.17f,radius);
        shoulder=shoulder*.8f+std::floor(shoulder*5)*.04f;
        mesas=std::max(mesas,features[i].y*shoulder);
    }
    float radial=std::sqrt(x*x+z*z);
    float mountain=smoothstepf(110,160,radial)*(5+noise(x*.013f,z*.013f,def.seed+8)*15);
    return flatten*(std::max(dunes,mesas)+mountain);
}
void appendSkirt(MeshBuilder& mesh,unsigned first,unsigned second,float depth) {
    Vertex a=mesh.vertices[first],b=mesh.vertices[second],c=b,d=a;
    c.pos.y-=depth;d.pos.y-=depth;
    unsigned base=unsigned(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(),{a,b,c,d});
    mesh.indices.insert(mesh.indices.end(),{base,base+1,base+2,base,base+2,base+3});
    mesh.indices.insert(mesh.indices.end(),{base+2,base+1,base,base+3,base+2,base});
}
}

bool TerrainHeightfield::valid() const {
    return resolution>=2&&resolution<=1025&&std::isfinite(spacing)&&spacing>0&&
        std::isfinite(origin.x)&&std::isfinite(origin.y)&&heights.size()==size_t(resolution)*resolution;
}

float TerrainHeightfield::heightAt(float x,float z) const {
    if(!valid()||!std::isfinite(x)||!std::isfinite(z))return 0;
    if(flatHalfExtent>=0&&std::fabs(x)<=flatHalfExtent&&std::fabs(z)<=flatHalfExtent)return 0;
    float gx=clampf((x-origin.x)/spacing,0,float(resolution-1)),gz=clampf((z-origin.y)/spacing,0,float(resolution-1));
    int ix=std::min(int(gx),resolution-2),iz=std::min(int(gz),resolution-2);float fx=gx-ix,fz=gz-iz;
    auto h=[&](int px,int pz){return heights[size_t(pz)*resolution+px];};
    // Match the actual top triangles' b--c diagonal, rather than a bilinear
    // saddle which would let feet/particles hover above or sink below the mesh.
    if(fx+fz<=1)return h(ix,iz)+(h(ix+1,iz)-h(ix,iz))*fx+(h(ix,iz+1)-h(ix,iz))*fz;
    return h(ix+1,iz+1)+(h(ix,iz+1)-h(ix+1,iz+1))*(1-fx)+(h(ix+1,iz)-h(ix+1,iz+1))*(1-fz);
}

Vec3 TerrainHeightfield::normalAt(float x,float z) const {
    if(!valid())return {0,1,0};
    float delta=spacing;
    return normalize(Vec3(heightAt(x-delta,z)-heightAt(x+delta,z),2*delta,heightAt(x,z-delta)-heightAt(x,z+delta)));
}

TerrainHeightfield generateTerrainHeightfield(const TerrainDefinition& def) {
    if(def.resolution<3||def.resolution>1025||!(def.resolution&1)||!std::isfinite(def.spacing)||def.spacing<=0||
       def.spacing>16||!std::isfinite(def.flatHalfExtent)||def.flatHalfExtent<0)
        throw std::invalid_argument("Invalid terrain definition");
    TerrainHeightfield field;field.resolution=def.resolution;field.spacing=def.spacing;
    field.flatHalfExtent=def.flatHalfExtent;
    float half=(def.resolution-1)*def.spacing*.5f;field.origin={-half,-half};field.heights.resize(size_t(def.resolution)*def.resolution);
    for(int z=0;z<def.resolution;z++)for(int x=0;x<def.resolution;x++)
        field.heights[size_t(z)*def.resolution+x]=relief(x*def.spacing-half,z*def.spacing-half,def);
    return field;
}

Vec4 terrainLayerWeights(const TerrainHeightfield& field,float x,float z) {
    Vec3 normal=field.normalAt(x,z);
    float rock=smoothstepf(.12f,.55f,1-normal.y);
    float path=(1-smoothstepf(5,8,std::fabs(x)))*smoothstepf(-38,-30,z)*(1-smoothstepf(28,36,z));
    float dx=x-24,dz=z-24,oasis=1-smoothstepf(5,14,std::sqrt(dx*dx+dz*dz));
    float soil=clampf(.1f+path*.75f+oasis*.65f,0,1)*(1-rock);
    float gravel=(.08f+.20f*noise(x*.08f,z*.08f,0x6a4e1u))*(1-rock)*(1-soil);
    float sand=std::max(0.f,1-rock-soil-gravel),sum=sand+gravel+soil+rock;
    return {sand/sum,gravel/sum,soil/sum,rock/sum};
}

float terrainGroundCover(float x,float z) {
    if(!std::isfinite(x)||!std::isfinite(z))return 0;
    float dx=x-24,dz=z-24;
    float pond=dx*dx/(4.4f*4.4f)+dz*dz/(3.8f*3.8f);
    if(pond<1.1f)return 0;
    return (1-smoothstepf(7,13,std::sqrt(dx*dx+dz*dz)))*(.65f+.35f*noise(x*.3f,z*.3f,0x0a515u));
}

TerrainPatchData buildTerrainPatch(const TerrainHeightfield& field,int patchX,int patchZ,int step,int patchCells,float skirt) {
    if(!field.valid()||patchX<0||patchZ<0||patchCells<1||patchCells>128||step<1||step>patchCells||patchCells%step||
       (step&(step-1))||patchX>(field.resolution-1)/patchCells-1||patchZ>(field.resolution-1)/patchCells-1||
       !std::isfinite(skirt)||skirt<0||skirt>32)throw std::invalid_argument("Invalid terrain patch");
    TerrainPatchData patch;patch.low=Vec3(1e10f);patch.high=Vec3(-1e10f);
    int segments=patchCells/step,row=segments+1;
    for(int z=0;z<=segments;z++)for(int x=0;x<=segments;x++) {
        Vertex vertex;vertex.pos={field.origin.x+(patchX*patchCells+x*step)*field.spacing,0,field.origin.y+(patchZ*patchCells+z*step)*field.spacing};
        vertex.pos.y=field.heightAt(vertex.pos.x,vertex.pos.z);vertex.normal=field.normalAt(vertex.pos.x,vertex.pos.z);vertex.uv={vertex.pos.x,vertex.pos.z};
        Vec4 weights=terrainLayerWeights(field,vertex.pos.x,vertex.pos.z);vertex.color={weights.x,weights.y,weights.z};vertex.bakedAO=weights.w;
        patch.low=minv(patch.low,vertex.pos);patch.high=maxv(patch.high,vertex.pos);patch.mesh.vertices.push_back(vertex);
    }
    for(int z=0;z<segments;z++)for(int x=0;x<segments;x++) {
        unsigned a=unsigned(z*row+x),b=a+1,c=a+row,d=c+1;
        patch.mesh.indices.insert(patch.mesh.indices.end(),{a,c,b,b,c,d});
    }
    if(skirt>0)for(int i=0;i<segments;i++) {
        appendSkirt(patch.mesh,unsigned(i+1),unsigned(i),skirt);
        appendSkirt(patch.mesh,unsigned(segments*row+i),unsigned(segments*row+i+1),skirt);
        appendSkirt(patch.mesh,unsigned(i*row),unsigned((i+1)*row),skirt);
        appendSkirt(patch.mesh,unsigned((i+1)*row+segments),unsigned(i*row+segments),skirt);
    }
    if(skirt>0)patch.low.y-=skirt;
    return patch;
}

bool rayTerrainHeightfield(const TerrainHeightfield& field,const Vec3& origin,const Vec3& direction,float maxT,float& distance,Vec3& normal,float surfaceOffset) {
    if(!field.valid()||!std::isfinite(maxT)||maxT<=.001f||maxT>1000000||!std::isfinite(surfaceOffset))return false;
    for(float value:{origin.x,origin.y,origin.z,direction.x,direction.y,direction.z})
        if(!std::isfinite(value)||std::fabs(value)>1000000)return false;
    if(length2(direction)<1e-16f)return false;
    auto flat=[&](float x,float z){return field.flatHalfExtent>=0&&std::fabs(x)<=field.flatHalfExtent&&std::fabs(z)<=field.flatHalfExtent;};
    if(flat(origin.x,origin.z)) {
        if(direction.y<-.000001f) {
            float t=(surfaceOffset-origin.y)/direction.y;Vec3 p=origin+direction*t;
            if(t>.001f&&t<maxT&&flat(p.x,p.z)){distance=t;normal={0,1,0};return true;}
        }
        Vec3 end=origin+direction*maxT;
        // Flat convex compound: virtually every AI visibility ray takes this
        // path and never walks the heightmap or changes its old ground policy.
        if(flat(end.x,end.z)&&origin.y>=surfaceOffset&&end.y>=surfaceOffset)return false;
    }
    float span=(field.resolution-1)*field.spacing;
    double entry=0,exit=maxT;
    auto clip=[&](float o,float d,float low,float high) {
        if(std::fabs(d)<1e-12f)return o>=low&&o<=high;
        double a=(double(low)-o)/d,b=(double(high)-o)/d;if(a>b)std::swap(a,b);
        entry=std::max(entry,a);exit=std::min(exit,b);return entry<=exit;
    };
    if(!clip(origin.x,direction.x,field.origin.x,field.origin.x+span)||!clip(origin.z,direction.z,field.origin.y,field.origin.y+span))return false;
    int ix=clampInt(int(std::floor((origin.x+double(direction.x)*(entry+1e-6)-field.origin.x)/field.spacing)),0,field.resolution-2);
    int iz=clampInt(int(std::floor((origin.z+double(direction.z)*(entry+1e-6)-field.origin.y)/field.spacing)),0,field.resolution-2);
    int sx=direction.x>0?1:direction.x<0?-1:0,sz=direction.z>0?1:direction.z<0?-1:0;
    const double infinity=std::numeric_limits<double>::infinity();
    double tx=sx?(field.origin.x+(ix+(sx>0?1:0))*field.spacing-double(origin.x))/direction.x:infinity;
    double tz=sz?(field.origin.y+(iz+(sz>0?1:0))*field.spacing-double(origin.z))/direction.z:infinity;
    double dx=sx?field.spacing/std::fabs(direction.x):infinity,dz=sz?field.spacing/std::fabs(direction.z):infinity;
    auto triangle=[&](const Vec3& a,const Vec3& b,const Vec3& c,float limit,float& t,Vec3& n) {
        Vec3 e1=b-a,e2=c-a,p=cross(direction,e2);float determinant=dot(e1,p);
        if(std::fabs(determinant)<1e-9f)return false;
        float inv=1/determinant;Vec3 s=origin-a;float u=dot(s,p)*inv;
        if(u<-.00001f||u>1.00001f)return false;
        Vec3 q=cross(s,e1);float v=dot(direction,q)*inv;
        if(v<-.00001f||u+v>1.00001f)return false;
        float hit=dot(e2,q)*inv;if(hit<=.001f||hit>limit)return false;
        t=hit;n=normalize(cross(e1,e2));if(dot(n,direction)>0)n=-1*n;return true;
    };
    for(int visited=0;visited<2*field.resolution+4&&entry<=exit+1e-6;visited++) {
        auto vertex=[&](int x,int z){return Vec3(field.origin.x+x*field.spacing,field.heights[size_t(z)*field.resolution+x]+surfaceOffset,field.origin.y+z*field.spacing);};
        Vec3 a=vertex(ix,iz),b=vertex(ix+1,iz),c=vertex(ix,iz+1),d=vertex(ix+1,iz+1),n;
        float nearest=float(std::min(exit,std::min(tx,tz)))+.0001f,t;bool hit=false;
        if(triangle(a,c,b,nearest,t,n)&&t>=entry-.0001){nearest=t;normal=n;hit=true;}
        if(triangle(b,c,d,nearest,t,n)&&t>=entry-.0001){nearest=t;normal=n;hit=true;}
        if(hit){distance=nearest;return true;}
        if(tx<tz){entry=tx;tx+=dx;ix+=sx;}else{entry=tz;tz+=dz;iz+=sz;}
        if(ix<0||iz<0||ix>=field.resolution-1||iz>=field.resolution-1)break;
    }
    return false;
}

bool terrainEnabledForMap(int map) {
    static const bool disabled=getenv("MW4_NOTERRAIN")||getenv("MW4_NOARRAYS")||getenv("MW4_OLDMATERIALS")||getenv("MW4_OLDPBR")||getenv("MW4_NOPBR")||getenv("MW4_MATERIALCHECK")||getenv("MW4_TREECHECK");
    return map==2&&!disabled&&!runtimeFallback;
}

void terrainSetRuntimeFallback(bool failed){runtimeFallback=failed;}

const TerrainHeightfield& desertTerrainHeightfield() {
    static const TerrainHeightfield field=generateTerrainHeightfield(TerrainDefinition());return field;
}

float terrainHeightForMap(int map,float x,float z) {
    if(!terrainEnabledForMap(map)||!std::isfinite(x)||!std::isfinite(z))return 0;
    if(std::fabs(x)<=36&&std::fabs(z)<=36)return 0;
    const auto& field=desertTerrainHeightfield();float extent=-field.origin.x;
    if(std::fabs(x)>extent||std::fabs(z)>extent)return 0;
    return field.heightAt(x,z);
}

bool terrainRayForMap(int map,const Vec3& origin,const Vec3& direction,float maxT,float& distance,Vec3& normal,float surfaceOffset) {
    if(!terrainEnabledForMap(map))return false;
    const Vec3 end=origin+direction*maxT;
    if(surfaceOffset>0&&std::fabs(origin.x)<=36&&std::fabs(origin.z)<=36&&std::fabs(end.x)<=36&&std::fabs(end.z)<=36) {
        // Walker/vision rays retain the native one-sided y=.01 plane policy
        // inside the unchanged compound. Bullet mesh queries remain two-sided.
        if(direction.y>=-.00001f)return false;
        float t=(surfaceOffset-origin.y)/direction.y;
        if(t<=.001f||t>=maxT||!std::isfinite(t))return false;
        distance=t;normal={0,1,0};return true;
    }
    return rayTerrainHeightfield(desertTerrainHeightfield(),origin,direction,maxT,distance,normal,surfaceOffset);
}

float terrainSupportHeight(int map,float x,float z,float radius) {
    if(!terrainEnabledForMap(map)||!std::isfinite(radius)||radius<0)return 0;
    if(std::fabs(x)+radius<=36&&std::fabs(z)+radius<=36)return 0;
    float h=terrainHeightForMap(map,x,z);
    for(Vec2 offset:{Vec2(radius,0),Vec2(-radius,0),Vec2(0,radius),Vec2(0,-radius)})
        h=std::max(h,terrainHeightForMap(map,x+offset.x,z+offset.y));
    return h;
}

bool terrainWalkBlocked(int map,float x,float z,float feetY,float radius,float stepHeight) {
    if(!terrainEnabledForMap(map)||(std::fabs(x)+radius<=36&&std::fabs(z)+radius<=36))return false;
    float h=terrainSupportHeight(map,x,z,radius);
    if(h>feetY+stepHeight+.001f)return true;
    return h>feetY+.03f&&desertTerrainHeightfield().normalAt(x,z).y<.55f;
}

float terrainContactOcclusion(const Vec3& p,const std::vector<AABB>& occluders) {
    if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return 1;
    float visibility=1;
    for(const auto& b:occluders) {
        if(b.mx.y<=p.y+.02f||b.mn.y>p.y+3.5f)continue;
        float dx=p.x-clampf(p.x,b.mn.x,b.mx.x),dz=p.z-clampf(p.z,b.mn.z,b.mx.z);
        float distanceSquared=dx*dx+dz*dz;if(distanceSquared>=9)continue;
        float distance=std::sqrt(distanceSquared)+std::max(b.mn.y-p.y,0.f)*.25f;
        float fade=clampf(1-distance/3,0,1),height=clampf((b.mx.y-p.y)/2,0,1);
        visibility*=1-.28f*height*fade*fade;
        if(visibility<.35f)return .35f;
    }
    return visibility;
}
