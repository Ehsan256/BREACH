#include "classic_dust2.h"
#include "level_kit.h"
#include <fstream>
#include <array>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {
struct Plane { Vec3 n; float d; };
struct Node { int plane,child[2]; };
struct Floor { Vec3 a,b,c; float x0,x1,z0,z1; };
struct Translucent { Mesh mesh; Vec3 center; unsigned atlas=0; float alpha=1; bool water=false; };
std::vector<Plane> planes;
std::vector<Node> nodes;
std::vector<std::array<int,4>> models;
std::vector<Floor> floors;
std::array<Texture,MAT_COUNT> atlases;
Texture sky;
Texture radar;
std::vector<Translucent> translucent;
std::vector<unsigned> translucentOrder;
Shader translucentShader;
using BlendSeparateProc=void(APIENTRY*)(GLenum,GLenum,GLenum,GLenum);
using BlendEquationProc=void(APIENTRY*)(GLenum,GLenum);
BlendSeparateProc blendSeparate=nullptr;
BlendEquationProc blendEquationSeparate=nullptr;
bool active=false;

const char* translucentVS=R"GLSL(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
layout(location=3) in vec3 aColor;
uniform mat4 uVP;
out vec3 vWorld;
out vec3 vNormal;
out vec2 vUV;
out vec3 vColor;
void main(){vWorld=aPos;vNormal=aNormal;vUV=aUV;vColor=aColor;gl_Position=uVP*vec4(aPos,1.0);}
)GLSL";
const char* translucentFS=R"GLSL(#version 330 core
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUV;
in vec3 vColor;
uniform sampler2D uAtlas;
uniform vec3 uEye;
uniform vec3 uFog;
uniform float uFogDensity;
uniform float uAlpha;
uniform int uThermal;
uniform int uTonemap;
out vec4 frag;
vec3 acesTM(vec3 x){return clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0.0,1.0);}
void main(){
    vec3 source=max(texture(uAtlas,vUV).rgb*vColor,vec3(0.0));
    if(uThermal==1){
        float luma=clamp(dot(source,vec3(.2126,.7152,.0722)),0.0,1.0);
        float relief=.48+.30*max(dot(normalize(vNormal),normalize(vec3(.35,.85,.4))),0.0);
        vec3 cold=mix(vec3(.024,.039,.054),vec3(.16,.205,.235),luma)*relief*(.92+.08*smoothstep(0.0,10.0,vWorld.y));
        if(uTonemap==1)cold=pow(acesTM(cold*1.15),vec3(.4545));
        frag=vec4(cold,uAlpha);return;
    }
    float distanceFog=length(uEye-vWorld)*uFogDensity;
    source=mix(source,uFog,clamp(1.0-exp(-distanceFog*distanceFog),0.0,.88));
    frag=vec4(uTonemap==1?source:pow(source,vec3(2.2)),uAlpha);
}
)GLSL";

bool solid(int contents) {return contents==-2||contents==-6;}
bool contains(int root,const Vec3& p) {
    for(int depth=0;root>=0&&depth<512;depth++) {
        const Node& n=nodes[root];const Plane& plane=planes[n.plane];
        root=n.child[dot(plane.n,p)>=plane.d?0:1];
    }
    return root>=0||solid(root);
}
struct Trace { float fraction=1; Vec3 normal; bool startSolid=false; };
// Visit intervals in travel order. Each leaf reports its exact entry plane;
// retaining the nearest hit across solid submodels handles rotated crates too.
bool visit(int node,const Vec3& a,const Vec3& b,float lo,float hi,const Vec3& normal,Trace& tr,int depth=0) {
    if(depth>512)return true;
    if(node<0) {
        if(!solid(node))return false;
        tr.fraction=lo;tr.normal=normal;return true;
    }
    const auto& n=nodes[node];const auto& p=planes[n.plane];
    float da=dot(p.n,a)-p.d,db=dot(p.n,b)-p.d;
    if(da>=0&&db>=0)return visit(n.child[0],a,b,lo,hi,normal,tr,depth+1);
    if(da<0&&db<0)return visit(n.child[1],a,b,lo,hi,normal,tr,depth+1);
    const int side=da<0?1:0;
    const float f=clampf(da/(da-db),0,1),mid=lo+(hi-lo)*f;
    Vec3 at=a+(b-a)*f;
    if(visit(n.child[side],a,at,lo,mid,normal,tr,depth+1))return true;
    return visit(n.child[side^1],at,b,mid,hi,side==0?p.n:-p.n,tr,depth+1);
}
Trace trace(int hull,const Vec3& a,const Vec3& b) {
    Trace best;
    for(const auto& m:models) {
        Trace t;t.startSolid=contains(m[hull],a);
        if(t.startSolid){best.startSolid=true;best.fraction=0;return best;}
        if(visit(m[hull],a,b,0,1,Vec3(),t)&&t.fraction<best.fraction)best=t;
    }
    return best;
}
bool occupied(int hull,const Vec3& p) {
    for(const auto& m:models)if(contains(m[hull],p))return true;
    return false;
}
template<class T> void read(std::ifstream& file,T& value) {
    if(!file.read(reinterpret_cast<char*>(&value),sizeof(T)))throw std::runtime_error("Truncated classic BSP world data");
}
template<class T> void readVector(std::ifstream& file,std::vector<T>& values,unsigned limit) {
    unsigned count;read(file,count);
    if(count>limit)throw std::runtime_error("Invalid classic BSP world count");
    values.resize(count);
    if(count&&!file.read(reinterpret_cast<char*>(values.data()),sizeof(T)*count))throw std::runtime_error("Truncated classic BSP world array");
}
Texture atlasFile(const std::string& path,bool mip) {
    if(glGenVertexArrays)return loadTextureFile(path.c_str(),false,mip);
    // The native regression runner builds CPU worlds before creating a GL
    // context. Validate the image without calling unloaded GL entry points.
    Texture t;std::vector<unsigned char> pixels;
    loadImagePixels(path.c_str(),pixels,t.w,t.h);return t;
}
}

Vec3 dust2Point(float x,float y,float z) {return Vec3(x*.025f,(z+320)*.025f,-y*.025f);}
bool dust2Active(){return active;}
int dust2NodeCount(){return (int)nodes.size();}
Texture dust2Atlas(int page){return page>=0&&page<MAT_COUNT?atlases[page]:Texture{};}
Texture dust2Sky(){return sky;}
Texture dust2Radar(){return radar;}
int dust2TranslucentCount(){return (int)translucent.size();}
void dust2Clear() {
    active=false;
    for(auto& surface:translucent)surface.mesh.destroy();
    translucent.clear();translucentOrder.clear();translucentShader.destroy();
    for(auto& a:atlases){if(a.id)glDeleteTextures(1,&a.id);a=Texture{};}
    if(sky.id)glDeleteTextures(1,&sky.id);sky=Texture{};
    if(radar.id)glDeleteTextures(1,&radar.id);radar=Texture{};
    planes.clear();nodes.clear();models.clear();floors.clear();
}

bool dust2Load(Mesh* meshes) {
    return dust2Load(meshes,"assets/maps/dust2/",{-70.4f,-98.4f,51.2f,41.6f},"Dust II");
}

bool dust2Load(Mesh* meshes,const char* directory,const MapBounds& bounds,const char* displayName) {
    dust2Clear();
    const char* name=displayName&&*displayName?displayName:"Classic BSP";
    try {
        if(!directory||!*directory||!meshes)throw std::runtime_error("Missing classic BSP load configuration");
        const float spanX=bounds.maxX-bounds.minX,spanZ=bounds.maxZ-bounds.minZ;
        if(!std::isfinite(bounds.minX)||!std::isfinite(bounds.minZ)||!std::isfinite(spanX)||!std::isfinite(spanZ)||spanX<=0||spanZ<=0)
            throw std::runtime_error("Invalid classic BSP map bounds");
        std::string dir=directory;
        if(dir.back()!='/'&&dir.back()!='\\')dir+='/';
        std::ifstream file(dir+"world.bin",std::ios::binary);
        if(!file){dir="../"+dir;file.open(dir+"world.bin",std::ios::binary);}
        char magic[8];if(!file.read(magic,8)||std::string(magic,8)!="D2WORLD1")throw std::runtime_error("Missing or invalid "+dir+"world.bin");
        // Disk layout stays fixed when runtime vertices gain tangent/AO fields.
        struct DiskVertex {Vec3 pos,normal;Vec2 uv;Vec3 color;};
        static_assert(sizeof(Plane)==16&&sizeof(Node)==12&&sizeof(DiskVertex)==44,"Classic BSP binary layout mismatch");
        readVector(file,planes,32767);readVector(file,nodes,65536);readVector(file,models,400);
        if(planes.empty()||nodes.empty()||models.empty())throw std::runtime_error("Empty classic BSP collision world");
        auto validChild=[](int c){return c<0?(c>=-15):(c<(int)nodes.size());};
        for(const auto& p:planes)if(!std::isfinite(p.d)||std::fabs(length(p.n)-1)>.01f)throw std::runtime_error("Invalid classic BSP plane");
        for(const auto& n:nodes)if(n.plane<0||n.plane>=(int)planes.size()||!validChild(n.child[0])||!validChild(n.child[1]))throw std::runtime_error("Invalid classic BSP node");
        for(const auto& m:models)for(int root:m)if(!validChild(root))throw std::runtime_error("Invalid classic BSP hull root");
        unsigned count;read(file,count);if(!count||count>MAT_COUNT)throw std::runtime_error("Invalid classic BSP atlas count");
        MeshBuilder builders[MAT_COUNT];
        size_t verts=0,indices=0;
        for(unsigned i=0;i<count;i++) {
            unsigned nv,ni;read(file,nv);read(file,ni);
            if(nv>1000000||ni>3000000||ni%3)throw std::runtime_error("Invalid classic BSP mesh size");
            auto& b=builders[i];b.vertices.resize(nv);b.indices.resize(ni);
            std::vector<DiskVertex> diskVertices(nv);
            if(!file.read(reinterpret_cast<char*>(diskVertices.data()),nv*sizeof(DiskVertex))||
               !file.read(reinterpret_cast<char*>(b.indices.data()),ni*sizeof(uint32_t)))throw std::runtime_error("Truncated classic BSP mesh");
            for(size_t v=0;v<nv;v++) {
                const auto& d=diskVertices[v];b.vertices[v]={d.pos,d.normal,d.uv,d.color};
            }
            for(const auto& v:b.vertices)if(!std::isfinite(v.pos.x)||!std::isfinite(v.pos.y)||!std::isfinite(v.pos.z)||!std::isfinite(v.uv.x)||!std::isfinite(v.uv.y))throw std::runtime_error("Invalid classic BSP vertex");
            for(auto idx:b.indices)if(idx>=nv)throw std::runtime_error("Invalid classic BSP triangle");
            for(size_t j=0;j<ni;j+=3) {
                const Vec3 a=b.vertices[b.indices[j]].pos,bp=b.vertices[b.indices[j+1]].pos,c=b.vertices[b.indices[j+2]].pos;
                Vec3 n=cross(bp-a,c-a);
                if(n.y>0&&n.y*n.y>length2(n)*.5f)floors.push_back({a,bp,c,std::min(a.x,std::min(bp.x,c.x)),std::max(a.x,std::max(bp.x,c.x)),std::min(a.z,std::min(bp.z,c.z)),std::max(a.z,std::max(bp.z,c.z))});
            }
            atlases[i]=atlasFile(dir+"atlas"+std::to_string(i)+".png",true);
            if(!atlases[i].w)throw std::runtime_error("Missing classic BSP texture atlas");
            // Four pixels of gutter protect the first three mip levels. Clamp
            // deeper levels so small faces cannot sample another face's tile.
            if(atlases[i].id){glBindTexture(GL_TEXTURE_2D,atlases[i].id);glTexParameteri(GL_TEXTURE_2D,0x813D,2);} // GL_TEXTURE_MAX_LEVEL
            verts+=nv;indices+=ni;
        }
        // Optional source water/glass polygons use the same baked texture atlas,
        // but must never enter the opaque depth pre-pass or cast solid shadows.
        MeshBuilder solidEffects[MAT_COUNT];
        std::ifstream effects(dir+"surfaces.bin",std::ios::binary);
        if(effects) {
            char fxMagic[8];unsigned groups;
            if(!effects.read(fxMagic,8)||std::string(fxMagic,8)!="BSPFX001")throw std::runtime_error("Invalid classic BSP translucent surfaces");
            read(effects,groups);
            if(groups>4096)throw std::runtime_error("Too many classic BSP translucent surfaces");
            size_t effectVertices=0,effectIndices=0;
            translucent.reserve(groups);translucentOrder.reserve(groups);
            for(unsigned group=0;group<groups;group++) {
                unsigned atlas,water,nv,ni;float alpha;
                read(effects,atlas);read(effects,alpha);read(effects,water);read(effects,nv);read(effects,ni);
                effectVertices+=nv;effectIndices+=ni;
                if(atlas>=count||water>1||!std::isfinite(alpha)||alpha<0||alpha>1||nv<3||ni<3||ni%3||effectVertices>1000000||effectIndices>3000000)
                    throw std::runtime_error("Invalid classic BSP translucent mesh metadata");
                MeshBuilder b;b.vertices.resize(nv);b.indices.resize(ni);
                std::vector<DiskVertex> diskVertices(nv);
                if(!effects.read(reinterpret_cast<char*>(diskVertices.data()),nv*sizeof(DiskVertex))||
                   !effects.read(reinterpret_cast<char*>(b.indices.data()),ni*sizeof(uint32_t)))throw std::runtime_error("Truncated classic BSP translucent mesh");
                for(size_t v=0;v<nv;v++) {
                    const auto& d=diskVertices[v];b.vertices[v]={d.pos,d.normal,d.uv,d.color};
                }
                Vec3 center;
                for(const auto& v:b.vertices) {
                    for(float value:{v.pos.x,v.pos.y,v.pos.z,v.normal.x,v.normal.y,v.normal.z,v.uv.x,v.uv.y,v.color.x,v.color.y,v.color.z})
                        if(!std::isfinite(value)||std::fabs(value)>1000000.f)throw std::runtime_error("Invalid classic BSP translucent vertex");
                    center+=v.pos/(float)nv;
                }
                for(auto index:b.indices)if(index>=nv)throw std::runtime_error("Invalid classic BSP translucent triangle");
                translucent.emplace_back();auto& surface=translucent.back();
                surface.center=center;surface.atlas=atlas;surface.alpha=alpha;surface.water=water!=0;
                surface.mesh=b.build();translucentOrder.push_back(group);
                if(!water) {
                    auto& collision=solidEffects[atlas];uint32_t base=(uint32_t)collision.vertices.size();
                    collision.vertices.insert(collision.vertices.end(),b.vertices.begin(),b.vertices.end());
                    for(auto index:b.indices)collision.indices.push_back(base+index);
                }
            }
            verts+=effectVertices;indices+=effectIndices;
            if(effects.peek()!=std::ifstream::traits_type::eof())throw std::runtime_error("Trailing classic BSP translucent data");
            if(!translucent.empty()&&glGenVertexArrays) {
                std::string error;
                if(!translucentShader.compile(translucentVS,translucentFS,error))throw std::runtime_error("Classic BSP translucent shader: "+error);
                blendSeparate=reinterpret_cast<BlendSeparateProc>(wglGetProc("glBlendFuncSeparate"));
                blendEquationSeparate=reinterpret_cast<BlendEquationProc>(wglGetProc("glBlendEquationSeparate"));
                if(!blendSeparate||!blendEquationSeparate)throw std::runtime_error("Classic BSP transparency requires OpenGL 3.3 blending");
            }
        }
        sky=atlasFile(dir+"sky.png",false);
        if(!sky.w)throw std::runtime_error("Missing classic BSP sky");
        if(glGenVertexArrays) {
            // Bake an overview of physically walkable floors once on map load.
            // This shares the exact bounds/projection used for players and drones.
            const int w=std::max(32,std::min(512,(int)std::ceil(std::min(spanX,256.f)*2)));
            const int h=std::max(32,std::min(512,(int)std::ceil(std::min(spanZ,256.f)*2)));
            std::vector<unsigned char> pixels(w*h*4,0);
            std::vector<float> ys;
            for(int z=0;z<h;z++)for(int x=0;x<w;x++) {
                dust2Floors(bounds.minX+(x+.5f)*spanX/w,bounds.minZ+(z+.5f)*spanZ/h,ys);
                if(ys.empty())continue;size_t at=(z*w+x)*4;
                pixels[at]=160;pixels[at+1]=177;pixels[at+2]=158;pixels[at+3]=170;
            }
            radar={createTextureRGBA(w,h,pixels.data(),false,false),w,h};
        }
        for(unsigned i=0;i<count;i++)meshes[i]=builders[i].build();
        levelBuildChunks(builders); // Source lightmaps already contain contact shadows.
        if(g_buildBallisticHook) {
            // Glass still blocks firearms. Water is not bulletproof and is
            // excluded from this geometry independently of its visible alpha.
            for(unsigned i=0;i<count;i++) {
                uint32_t base=(uint32_t)builders[i].vertices.size();
                builders[i].vertices.insert(builders[i].vertices.end(),solidEffects[i].vertices.begin(),solidEffects[i].vertices.end());
                for(auto index:solidEffects[i].indices)builders[i].indices.push_back(base+index);
            }
            g_buildBallisticHook(builders,MAT_COUNT);
        }
        extern size_t g_kitLastIndices,g_kitLastVerts;extern int g_kitLastDraws;
        g_kitLastVerts=verts;g_kitLastIndices=indices;g_kitLastDraws=count+(int)translucent.size();
        active=true;
        logLine("%s classic: %zu vertices, %zu triangles, %u atlases, %zu hull nodes, %zu solid models",name,verts,indices/3,count,nodes.size(),models.size());
        if(!translucent.empty())logLine("%s classic: %zu original translucent surface groups",name,translucent.size());
        return true;
    } catch(const std::exception& e) {
        logLine("%s load failed: %s",name,e.what());dust2Clear();return false;
    }
}

void dust2DrawTranslucent(const Mat4& vp,const Vec3& eye,const Vec3& fog,float fogDensity,bool thermal,bool tonemap) {
    if(!active||translucent.empty()||!translucentShader.prog)return;
    // Save every state changed by this pass; the caller can resume its ordinary
    // actor/particle pipeline without inheriting water blending or texture state.
    const GLboolean blend=glIsEnabled(GL_BLEND),cull=glIsEnabled(GL_CULL_FACE),depth=glIsEnabled(GL_DEPTH_TEST);
    const GLboolean polygonOffset=glIsEnabled(GL_POLYGON_OFFSET_FILL);
    GLfloat offsetFactor,offsetUnits;
    glGetFloatv(GL_POLYGON_OFFSET_FACTOR,&offsetFactor);glGetFloatv(GL_POLYGON_OFFSET_UNITS,&offsetUnits);
    GLboolean depthWrite;glGetBooleanv(GL_DEPTH_WRITEMASK,&depthWrite);
    GLint depthFunc,program,vao,textureUnit,texture,srcRgb,dstRgb,srcAlpha,dstAlpha,equationRgb,equationAlpha;
    glGetIntegerv(GL_DEPTH_FUNC,&depthFunc);glGetIntegerv(0x8B8D,&program); // GL_CURRENT_PROGRAM
    glGetIntegerv(0x85B5,&vao);glGetIntegerv(0x84E0,&textureUnit); // VAO / active texture
    glGetIntegerv(0x80C9,&srcRgb);glGetIntegerv(0x80C8,&dstRgb);
    glGetIntegerv(0x80CB,&srcAlpha);glGetIntegerv(0x80CA,&dstAlpha);
    glGetIntegerv(0x8009,&equationRgb);glGetIntegerv(0x883D,&equationAlpha);
    glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
    glEnable(GL_BLEND);glDisable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);
    glDisable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1.f,1.f);
    blendSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    blendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
    translucentShader.use();translucentShader.setMat4("uVP",vp);translucentShader.set1i("uAtlas",0);
    translucentShader.set3f("uEye",eye);translucentShader.set3f("uFog",fog);translucentShader.set1f("uFogDensity",std::max(0.f,fogDensity));
    translucentShader.set1i("uThermal",thermal?1:0);translucentShader.set1i("uTonemap",tonemap?1:0);
    std::sort(translucentOrder.begin(),translucentOrder.end(),[&](unsigned a,unsigned b){
        const float da=length2(translucent[a].center-eye),db=length2(translucent[b].center-eye);
        return da==db?a<b:da>db;
    });
    bool offsetOn=false;
    for(unsigned index:translucentOrder) {
        const auto& surface=translucent[index];glBindTexture(GL_TEXTURE_2D,atlases[surface.atlas].id);
        // Original water brushes retain their side/bottom polygons, coincident
        // with the tiled basin. A small positive depth bias lets the opaque
        // tiles win those ties without changing source vertices or the visible
        // free surface. Shower glass receives no water-specific offset.
        if(surface.water!=offsetOn) {
            offsetOn=surface.water;
            if(offsetOn)glEnable(GL_POLYGON_OFFSET_FILL);else glDisable(GL_POLYGON_OFFSET_FILL);
        }
        translucentShader.set1f("uAlpha",surface.alpha);surface.mesh.draw();
    }
    glBindTexture(GL_TEXTURE_2D,(GLuint)texture);glActiveTexture((GLenum)textureUnit);
    glBindVertexArray((GLuint)vao);glUseProgram((GLuint)program);
    blendSeparate((GLenum)srcRgb,(GLenum)dstRgb,(GLenum)srcAlpha,(GLenum)dstAlpha);
    blendEquationSeparate((GLenum)equationRgb,(GLenum)equationAlpha);
    glPolygonOffset(offsetFactor,offsetUnits);
    if(polygonOffset)glEnable(GL_POLYGON_OFFSET_FILL);else glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthFunc((GLenum)depthFunc);glDepthMask(depthWrite);
    if(!blend)glDisable(GL_BLEND);if(cull)glEnable(GL_CULL_FACE);if(!depth)glDisable(GL_DEPTH_TEST);
}

bool dust2Ray(const Vec3& origin,const Vec3& direction,float limit,float& distance,Vec3& normal) {
    Trace t=trace(0,origin,origin+direction*limit);
    if(t.fraction>=1)return false;
    distance=std::max(.0011f,t.fraction*limit);normal=t.normal;return true;
}

float dust2Ground(float x,float z,float feet,float step) {
    // Hull 3 is a 32x32x36-unit crouched box. Its bottom reproduces the
    // original stair/slope support while fitting below tunnel ceilings.
    Vec3 a(x,feet+step+.452f,z);
    if(occupied(3,a))a.y=feet+.452f;
    Trace t=trace(3,a,Vec3(x,.45f,z));
    if(t.startSolid)return feet;
    return t.fraction<1?a.y+(0.45f-a.y)*t.fraction-.45f+.002f:0;
}

bool dust2Blocked(float x,float z,float feet,float height,float step) {
    float floor=dust2Ground(x,z,feet,step);
    float y=std::max(feet,floor);
    int hull=height<1.4f?3:1;float half=hull==3?.45f:.9f;
    // Native operators are slightly taller than the original hull: test the
    // same hull at both ends to preserve head clearance while crouching/jumping.
    return occupied(hull,Vec3(x,y+half+.003f,z))||occupied(hull,Vec3(x,y+std::max(half,height-half)+.003f,z));
}

float dust2Ceiling(float x,float z,float feet) {
    Vec3 a(x,feet+.452f,z);Trace t=trace(3,a,Vec3(x,40,z));
    return t.fraction<1?a.y+(40-a.y)*t.fraction+.45f:1e30f;
}

void dust2Move(Vec3& pos,const Vec3& delta,float height,float step) {
    int hull=height<1.4f?3:1;float half=hull==3?.45f:.9f;
    const float lower=half+.003f,upper=std::max(half,height-half)+.003f;
    auto blocked=[&](const Vec3& p){return occupied(hull,p+Vec3(0,lower,0))||occupied(hull,p+Vec3(0,upper,0));};
    // Ground snapping runs after horizontal movement. On a ramp its support
    // can raise the hull into an overhang even though the horizontal sweep
    // itself is clear. Validate that eventual standing position as well.
    auto safePosition=[&](const Vec3& p){
        if(blocked(p))return false;
        Vec3 supported=p;supported.y=std::max(p.y,dust2Ground(p.x,p.z,p.y,step));
        return !blocked(supported);
    };
    // A trace starting inside an expanded BSP hull has no contact normal.
    // Recover small numerical overlaps locally instead of making every later
    // move return fraction zero forever. Point traces prevent crossing a wall.
    if(blocked(pos)) {
        const float radii[]={.002f,.004f,.008f,.016f,.032f,.064f,.128f,.192f};
        const float angle=std::atan2(delta.z,delta.x);
        bool found=false;
        for(float radius:radii) {
            for(int side=0;side<32;side++) {
                const int turn=side%2?(side+1)/2:-(side/2);
                const float a=angle+turn*(2*PI/32);
                Vec3 candidate=pos+Vec3(std::cos(a)*radius,0,std::sin(a)*radius);
                if(!safePosition(candidate))continue;
                bool clear=true;
                for(float y:{.2f,std::max(.2f,height-.2f)}) {
                    Trace sight=trace(0,candidate+Vec3(0,y,0),pos+Vec3(0,y,0));
                    if(sight.startSolid||sight.fraction<1){clear=false;break;}
                }
                if(clear){pos=candidate;found=true;break;}
            }
            if(found)break;
        }
        if(!found)return;
    }
    int steps=std::max(1,(int)std::ceil(std::max(std::fabs(delta.x),std::fabs(delta.z))/.12f));
    steps=std::min(steps,512);Vec3 part=delta/(float)steps;part.y=0;
    auto sweep=[&](const Vec3& p,const Vec3& d) {
        Trace a=trace(hull,p+Vec3(0,lower,0),p+d+Vec3(0,lower,0));
        Trace b=trace(hull,p+Vec3(0,upper,0),p+d+Vec3(0,upper,0));
        return a.fraction<b.fraction?a:b;
    };
    for(int s=0;s<steps;s++) {
        Vec3 remaining=part;
        for(int slide=0;slide<3&&length2(remaining)>1e-8f;slide++) {
            Trace t=sweep(pos,remaining);
            if(t.fraction>=1){const Vec3 next=pos+remaining;if(safePosition(next))pos=next;break;}
            // Step only from supported ground. Airborne players must not climb
            // a wall by repeatedly raising the collision test.
            float floor=dust2Ground(pos.x,pos.z,pos.y,.01f);
            if(step>0&&std::fabs(floor-pos.y)<.07f) {
                Vec3 up(0,step,0);Trace rise=sweep(pos,up);
                if(rise.fraction>=1) {
                    Vec3 raised=pos+up;Trace over=sweep(raised,remaining);
                    float landing=dust2Ground(raised.x+remaining.x,raised.z+remaining.z,raised.y,0);
                    if(over.fraction>=1&&landing>pos.y+.003f&&landing<=pos.y+step+.01f&&safePosition(Vec3(pos.x+remaining.x,landing,pos.z+remaining.z))) {
                        pos+=remaining;pos.y=landing;break;
                    }
                }
            }
            float safe=std::max(0.f,t.fraction-.001f/std::max(.001f,length(remaining)));
            const Vec3 next=pos+remaining*safe;
            if(!safePosition(next))break;
            pos=next;remaining=remaining*(1-safe);
            Vec3 n=t.normal;n.y=0;
            if(length2(n)<.01f)break;n=normalize(n);
            remaining-=n*std::min(0.f,dot(remaining,n));
        }
    }
}

void dust2Floors(float x,float z,std::vector<float>& heights) {
    heights.clear();
    for(const auto& f:floors) {
        if(x<f.x0-.001f||x>f.x1+.001f||z<f.z0-.001f||z>f.z1+.001f)continue;
        Vec3 v=f.b-f.a,w=f.c-f.a;float det=v.x*w.z-v.z*w.x;
        if(std::fabs(det)<1e-7f)continue;
        float u=((x-f.a.x)*w.z-(z-f.a.z)*w.x)/det;
        float t=(v.x*(z-f.a.z)-v.z*(x-f.a.x))/det;
        if(u<-.001f||t<-.001f||u+t>1.001f)continue;
        float h=f.a.y+u*v.y+t*w.y;
        // On slopes the box rests slightly above the centre-point triangle.
        // Resolve that support before testing clearance, otherwise every ramp
        // is incorrectly removed from the navigation graph.
        h=dust2Ground(x,z,h,.5f);
        if(occupied(1,Vec3(x,h+.903f,z)))continue;
        if(std::none_of(heights.begin(),heights.end(),[&](float y){return std::fabs(y-h)<.05f;}))heights.push_back(h);
    }
}
