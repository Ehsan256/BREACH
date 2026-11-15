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
std::vector<Plane> planes;
std::vector<Node> nodes;
std::vector<std::array<int,4>> models;
std::vector<Floor> floors;
std::array<Texture,MAT_COUNT> atlases;
Texture sky;
Texture radar;
bool active=false;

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
    if(!file.read(reinterpret_cast<char*>(&value),sizeof(T)))throw std::runtime_error("Truncated Dust II world data");
}
template<class T> void readVector(std::ifstream& file,std::vector<T>& values,unsigned limit) {
    unsigned count;read(file,count);
    if(count>limit)throw std::runtime_error("Invalid Dust II world count");
    values.resize(count);
    if(count&&!file.read(reinterpret_cast<char*>(values.data()),sizeof(T)*count))throw std::runtime_error("Truncated Dust II world array");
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
void dust2Clear() {
    active=false;
    for(auto& a:atlases){if(a.id)glDeleteTextures(1,&a.id);a=Texture{};}
    if(sky.id)glDeleteTextures(1,&sky.id);sky=Texture{};
    if(radar.id)glDeleteTextures(1,&radar.id);radar=Texture{};
    planes.clear();nodes.clear();models.clear();floors.clear();
}

bool dust2Load(Mesh* meshes) {
    dust2Clear();
    std::string dir="assets/maps/dust2/";std::ifstream file(dir+"world.bin",std::ios::binary);
    if(!file){dir="../assets/maps/dust2/";file.open(dir+"world.bin",std::ios::binary);}
    try {
        char magic[8];if(!file.read(magic,8)||std::string(magic,8)!="D2WORLD1")throw std::runtime_error("Missing or invalid assets/maps/dust2/world.bin");
        // world.bin stays byte-compatible when the runtime vertex gains tangents/AO.
        struct DiskVertex {Vec3 pos,normal;Vec2 uv;Vec3 color;};
        static_assert(sizeof(Plane)==16&&sizeof(Node)==12&&sizeof(DiskVertex)==44,"Dust II binary layout mismatch");
        readVector(file,planes,32767);readVector(file,nodes,65536);readVector(file,models,400);
        if(planes.empty()||nodes.empty()||models.empty())throw std::runtime_error("Empty Dust II collision world");
        auto validChild=[](int c){return c<0?(c>=-15):(c<(int)nodes.size());};
        for(const auto& p:planes)if(!std::isfinite(p.d)||std::fabs(length(p.n)-1)>.01f)throw std::runtime_error("Invalid Dust II plane");
        for(const auto& n:nodes)if(n.plane<0||n.plane>=(int)planes.size()||!validChild(n.child[0])||!validChild(n.child[1]))throw std::runtime_error("Invalid Dust II node");
        for(const auto& m:models)for(int root:m)if(!validChild(root))throw std::runtime_error("Invalid Dust II hull root");
        unsigned count;read(file,count);if(!count||count>MAT_COUNT)throw std::runtime_error("Invalid Dust II atlas count");
        MeshBuilder builders[MAT_COUNT];
        size_t verts=0,indices=0;
        for(unsigned i=0;i<count;i++) {
            unsigned nv,ni;read(file,nv);read(file,ni);
            if(nv>1000000||ni>3000000||ni%3)throw std::runtime_error("Invalid Dust II mesh size");
            auto& b=builders[i];b.vertices.resize(nv);b.indices.resize(ni);
            std::vector<DiskVertex> diskVertices(nv);
            if(!file.read(reinterpret_cast<char*>(diskVertices.data()),nv*sizeof(DiskVertex))||
               !file.read(reinterpret_cast<char*>(b.indices.data()),ni*sizeof(uint32_t)))throw std::runtime_error("Truncated Dust II mesh");
            for(size_t v=0;v<nv;v++) {
                const auto& d=diskVertices[v];b.vertices[v]={d.pos,d.normal,d.uv,d.color};
            }
            for(const auto& v:b.vertices)if(!std::isfinite(v.pos.x)||!std::isfinite(v.pos.y)||!std::isfinite(v.pos.z)||!std::isfinite(v.uv.x)||!std::isfinite(v.uv.y))throw std::runtime_error("Invalid Dust II vertex");
            for(auto idx:b.indices)if(idx>=nv)throw std::runtime_error("Invalid Dust II triangle");
            for(size_t j=0;j<ni;j+=3) {
                const Vec3 a=b.vertices[b.indices[j]].pos,bp=b.vertices[b.indices[j+1]].pos,c=b.vertices[b.indices[j+2]].pos;
                Vec3 n=cross(bp-a,c-a);
                if(n.y>0&&n.y*n.y>length2(n)*.5f)floors.push_back({a,bp,c,std::min(a.x,std::min(bp.x,c.x)),std::max(a.x,std::max(bp.x,c.x)),std::min(a.z,std::min(bp.z,c.z)),std::max(a.z,std::max(bp.z,c.z))});
            }
            atlases[i]=atlasFile(dir+"atlas"+std::to_string(i)+".png",true);
            if(!atlases[i].w)throw std::runtime_error("Missing Dust II texture atlas");
            // Four pixels of gutter protect the first three mip levels. Clamp
            // deeper levels so small faces cannot sample another face's tile.
            if(atlases[i].id){glBindTexture(GL_TEXTURE_2D,atlases[i].id);glTexParameteri(GL_TEXTURE_2D,0x813D,2);} // GL_TEXTURE_MAX_LEVEL
            verts+=nv;indices+=ni;
        }
        sky=atlasFile(dir+"sky.png",false);
        if(!sky.w)throw std::runtime_error("Missing Dust II desert sky");
        if(glGenVertexArrays) {
            // Bake an overview of physically walkable floors once on map load.
            // This shares the exact bounds/projection used for players and drones.
            const int w=244,h=280;std::vector<unsigned char> pixels(w*h*4,0);
            std::vector<float> ys;
            for(int z=0;z<h;z++)for(int x=0;x<w;x++) {
                dust2Floors(-70.4f+(x+.5f)*121.6f/w,-98.4f+(z+.5f)*140.f/h,ys);
                if(ys.empty())continue;size_t at=(z*w+x)*4;
                pixels[at]=160;pixels[at+1]=177;pixels[at+2]=158;pixels[at+3]=170;
            }
            radar={createTextureRGBA(w,h,pixels.data(),false,false),w,h};
        }
        for(unsigned i=0;i<count;i++)meshes[i]=builders[i].build();
        if(g_buildBallisticHook)g_buildBallisticHook(builders,MAT_COUNT);
        levelBuildChunks(builders); // Source lightmaps already contain contact shadows.
        extern size_t g_kitLastIndices,g_kitLastVerts;extern int g_kitLastDraws;
        g_kitLastVerts=verts;g_kitLastIndices=indices;g_kitLastDraws=count;
        active=true;
        logLine("Dust II classic: %zu vertices, %zu triangles, %u atlases, %zu hull nodes, %zu solid models",verts,indices/3,count,nodes.size(),models.size());
        return true;
    } catch(const std::exception& e) {
        logLine("Dust II load failed: %s",e.what());dust2Clear();return false;
    }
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
