#include "level_christmas_structures.h"
#include "level_kit.h"
#include "christmas_structure.h"
#include "christmas.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
std::vector<ChristmasStructureDef> layout;
int captureDepth=0,buildingId=0;
bool staticLayout=false;
constexpr float tileSpan=1.25f;
float component(const Vec3& p,int a){return (&p.x)[a];}
float& component(Vec3& p,int a){return (&p.x)[a];}
float boxDistance(const AABB& b,Vec3 p){
    Vec3 q(clampf(p.x,b.mn.x,b.mx.x),clampf(p.y,b.mn.y,b.mx.y),clampf(p.z,b.mn.z,b.mx.z));return length2(p-q);
}
Vertex interpolate(const Vertex& a,const Vertex& b,float t){
    Vertex v;v.pos=lerp(a.pos,b.pos,t);v.normal=normalize(lerp(a.normal,b.normal,t));
    v.uv={lerpf(a.uv.x,b.uv.x,t),lerpf(a.uv.y,b.uv.y,t)};v.color=lerp(a.color,b.color,t);v.bakedAO=lerpf(a.bakedAO,b.bakedAO,t);return v;
}
Vertex stretch(Vertex v){v.pos=christmasStretchZ(v.pos);v.normal.z/=CHRISTMAS_Z_SCALE;v.normal=normalize(v.normal);v.tangent={};return v;}
using ClippedFace=std::vector<Vertex>;
ClippedFace clipped(const ClippedFace& in,int axis,float edge,bool low){
    ClippedFace out;if(in.empty())return out;out.reserve(in.size()+2);
    Vertex previous=in.back();float pd=component(previous.pos,axis)-edge;bool pin=low?pd>=-.00001f:pd<=.00001f;
    for(auto current:in){const float cd=component(current.pos,axis)-edge;const bool cin=low?cd>=-.00001f:cd<=.00001f;
        if(cin!=pin){const float denom=pd-cd;if(std::fabs(denom)>.0000001f)out.push_back(interpolate(previous,current,clampf(pd/denom,0,1)));}
        if(cin)out.push_back(current);previous=current;pd=cd;pin=cin;
    }return out;
}
ChristmasStructureSurface& surface(ChristmasStructureDef& d,int material,bool glow){
    for(auto& s:d.surfaces)if(s.material==material&&s.glow==glow)return s;
    d.surfaces.push_back({material,{},glow});return d.surfaces.back();
}
void appendClippedFace(ChristmasStructureDef& def,int material,bool glow,const ClippedFace& p){
    if(p.size()<3)return;auto& b=surface(def,material,glow).mesh;
    for(size_t i=1;i+1<p.size();i++){
        if(length2(cross(p[i].pos-p[0].pos,p[i+1].pos-p[0].pos))<1e-11f)continue;
        const auto base=(uint32_t)b.vertices.size();b.vertices.insert(b.vertices.end(),{p[0],p[i],p[i+1]});b.indices.insert(b.indices.end(),{base,base+1,base+2});
    }
}
struct Grid {AABB bounds;int axis=0,u=1,v=2,nu=1,nv=1;size_t first=0;};
size_t layerCell(const Grid& g,int u,int v,int layer){return g.first+((v*g.nu+u)*3+layer);}
bool pitchedRoof(const Grid& g){return g.axis==1&&g.bounds.size().y<.5f&&g.bounds.center().y>3.f;}
void assignTriangle(const std::vector<Grid>& grids,int material,bool glow,ClippedFace tri){
    Vec3 center=(tri[0].pos+tri[1].pos+tri[2].pos)/3.f;
    int closest=0;float distance=std::numeric_limits<float>::max();
    // A building has only a few structural boxes. Associate each original
    // triangle with its real supporting wall/ceiling before clipping its face.
    for(int i=0;i<(int)grids.size();i++){
        float d=boxDistance(grids[i].bounds,center);
        if(d<distance){distance=d;closest=i;}
    }
    // Sloping roof/snow triangles belong to their ceiling footprint even near
    // a tall post or wall. Nearest-box association alone can attach an eave to
    // the neighboring wall and make its visible hole disagree with the shot.
    if(!glow&&(material==MAT_WHITE||material==MAT_ROOF_TILES)&&tri[0].normal.y>.2f){
        int roof=-1;float best=1e30f;
        for(int i=0;i<(int)grids.size();i++)if(pitchedRoof(grids[i])){
            const auto& b=grids[i].bounds;
            if(center.y<b.mn.y-.08f||center.x<b.mn.x-.3f||center.x>b.mx.x+.3f||center.z<b.mn.z-.3f||center.z>b.mx.z+.3f)continue;
            const float d=boxDistance(b,center);if(d<best){best=d;roof=i;}
        }if(roof>=0)closest=roof;
    }
    const Grid& g=grids[closest];const Vec3 size=g.bounds.size();
    const int layer=component(center,g.axis)<component(g.bounds.center(),g.axis)?0:2;
    const float ulo=component(g.bounds.mn,g.u),vlo=component(g.bounds.mn,g.v),du=component(size,g.u)/g.nu,dv=component(size,g.v)/g.nv;
    float mnU=1e20f,mxU=-1e20f,mnV=1e20f,mxV=-1e20f;
    for(const auto& p:tri){mnU=std::min(mnU,component(p.pos,g.u));mxU=std::max(mxU,component(p.pos,g.u));mnV=std::min(mnV,component(p.pos,g.v));mxV=std::max(mxV,component(p.pos,g.v));}
    // Small trim/bulbs are attached intact to one support cell, never left as
    // floating static decoration after that part of the building disappears.
    if((mxU-mnU<.75f&&mxV-mnV<.75f)||mxU<ulo||mnU>ulo+du*g.nu||mxV<vlo||mnV>vlo+dv*g.nv){
        const int u=clampInt(int((component(center,g.u)-ulo)/du),0,g.nu-1),v=clampInt(int((component(center,g.v)-vlo)/dv),0,g.nv-1);
        appendClippedFace(layout[layerCell(g,u,v,layer)],material,glow,tri);return;
    }
    int u0=clampInt((int)std::floor((mnU-ulo)/du),0,g.nu-1),u1=clampInt((int)std::floor((mxU-ulo)/du),0,g.nu-1);
    int v0=clampInt((int)std::floor((mnV-vlo)/dv),0,g.nv-1),v1=clampInt((int)std::floor((mxV-vlo)/dv),0,g.nv-1);
    for(int v=v0;v<=v1;v++)for(int u=u0;u<=u1;u++){
        ClippedFace p=tri;
        // Extend the boundary tiles a little to retain the authored roof
        // overhang; interior cuts remain exactly on the collision tile edges.
        p=clipped(p,g.u,u?ulo+u*du:std::min(ulo,mnU),true);
        p=clipped(p,g.u,u+1<g.nu?ulo+(u+1)*du:std::max(ulo+g.nu*du,mxU),false);
        p=clipped(p,g.v,v?vlo+v*dv:std::min(vlo,mnV),true);
        p=clipped(p,g.v,v+1<g.nv?vlo+(v+1)*dv:std::max(vlo+g.nv*dv,mxV),false);
        appendClippedFace(layout[layerCell(g,u,v,layer)],material,glow,p);
    }
}
bool coversXZ(const Vertex& a,const Vertex& b,const Vertex& c,Vec3 p){
    auto side=[](Vec3 u,Vec3 v,Vec3 q){return (v.x-u.x)*(q.z-u.z)-(v.z-u.z)*(q.x-u.x);};
    const float x=side(a.pos,b.pos,p),y=side(b.pos,c.pos,p),z=side(c.pos,a.pos,p);
    return (x>=-.001f&&y>=-.001f&&z>=-.001f)||(x<=.001f&&y<=.001f&&z<=.001f);
}
void fitRoofLayers(const std::vector<Grid>& grids){
    for(const auto& g:grids)if(pitchedRoof(g))for(int v=0;v<g.nv;v++)for(int u=0;u<g.nu;u++){
        const size_t base=layerCell(g,u,v,0);Vec3 midpoint=layout[base].bounds.center();
        float roof=-1e20f,low=1e20f,high=-1e20f;MeshBuilder underside;
        for(int layer=0;layer<3;layer++)for(const auto& s:layout[base+layer].surfaces){
            if(s.glow||(s.material!=MAT_WHITE&&s.material!=MAT_ROOF_TILES))continue;
            for(size_t i=0;i+2<s.mesh.indices.size();i+=3){
                Vertex a=s.mesh.vertices[s.mesh.indices[i]],b=s.mesh.vertices[s.mesh.indices[i+1]],c=s.mesh.vertices[s.mesh.indices[i+2]];
                Vec3 n=normalize(cross(b.pos-a.pos,c.pos-a.pos));
                if(n.y<.2f||std::min(a.pos.y,std::min(b.pos.y,c.pos.y))<g.bounds.mn.y-.08f)continue;
                low=std::min(low,std::min(a.pos.y,std::min(b.pos.y,c.pos.y)));high=std::max(high,std::max(a.pos.y,std::max(b.pos.y,c.pos.y)));
                if(coversXZ(a,b,c,midpoint))roof=std::max(roof,a.pos.y-(n.x*(midpoint.x-a.pos.x)+n.z*(midpoint.z-a.pos.z))/n.y);
                if(s.material==MAT_ROOF_TILES){
                    for(auto* vertex:{&a,&b,&c}){vertex->pos.y-=.22f;vertex->normal=vertex->normal*-1;vertex->color={.45f,.28f,.16f};}
                    const auto first=(uint32_t)underside.vertices.size();underside.vertices.insert(underside.vertices.end(),{a,c,b});underside.indices.insert(underside.indices.end(),{first,first+1,first+2});
                }
            }
        }
        if(high<low)continue;if(roof<low)roof=(low+high)*.5f;roof=clampf(roof,low,high);
        // Cover the actual clipped slope span, not a thin plate at its center:
        // adjacent cells must overlap through their full joint, otherwise an
        // oblique bullet can pass between pristine steps in a pitched roof.
        // These bounds stay around the real roof, never the former attic slab.
        const float bottom=low-.22f,top=high+.015f;
        for(int layer=0;layer<3;layer++){
            auto& d=layout[base+layer];d.bounds.mn.y=lerpf(bottom,top,layer/3.f);d.bounds.mx.y=lerpf(bottom,top,(layer+1)/3.f);
            // Remove the original flat ceiling and its underside. The new
            // inner sloping timber skin below is both visible and hittable.
            for(auto& s:d.surfaces)if(!s.glow){MeshBuilder kept;
                for(size_t i=0;i+2<s.mesh.indices.size();i+=3){
                    const Vertex a=s.mesh.vertices[s.mesh.indices[i]],b=s.mesh.vertices[s.mesh.indices[i+1]],c=s.mesh.vertices[s.mesh.indices[i+2]];
                    const float y=(a.pos.y+b.pos.y+c.pos.y)/3.f;
                    const bool flat=std::fabs(a.normal.y)>.8f&&std::fabs(a.pos.y-b.pos.y)<.025f&&std::fabs(a.pos.y-c.pos.y)<.025f&&y>=g.bounds.mn.y-.04f&&y<=g.bounds.mx.y+.04f;
                    if(flat)continue;const auto first=(uint32_t)kept.vertices.size();kept.vertices.insert(kept.vertices.end(),{a,b,c});kept.indices.insert(kept.indices.end(),{first,first+1,first+2});
                }s.mesh=std::move(kept);
            }
        }
        if(!underside.indices.empty()){auto& mesh=surface(layout[base],MAT_WOOD_PLANKS,false).mesh;const auto first=(uint32_t)mesh.vertices.size();mesh.vertices.insert(mesh.vertices.end(),underside.vertices.begin(),underside.vertices.end());for(auto i:underside.indices)mesh.indices.push_back(first+i);}
    }
}
}

const std::vector<ChristmasStructureDef>& christmasStructureLayout(){return layout;}
void christmasStructureLayoutReset(){layout.clear();buildingId=0;captureDepth=0;}
ChristmasStructureCapture::ChristmasStructureCapture(LevelKit& k,bool immune,int role,int point):kit(k),kind(role),defense(point){
    owner=captureDepth++==0&&!immune&&!staticLayout;if(!owner)return;
    for(int m=0;m<MAT_COUNT;m++){vertices[m]=k.mb[m].vertices.size();indices[m]=k.mb[m].indices.size();}
    colliders=k.col.size();lamps=k.lamps.size();glowVertices=k.glowMb.vertices.size();glowIndices=k.glowMb.indices.size();
}
ChristmasStructureCapture::~ChristmasStructureCapture(){
    --captureDepth;if(!owner)return;const int group=++buildingId;
    std::vector<Grid> grids;
    for(size_t c=colliders;c<kit.col.size();c++){
        AABB bounds=kit.col[c];bounds.mn=christmasStretchZ(bounds.mn);bounds.mx=christmasStretchZ(bounds.mx);Vec3 size=bounds.size();
        if(size.x<.001f||size.y<.001f||size.z<.001f)continue;
        Grid g;g.bounds=bounds;g.axis=size.x<size.y?(size.x<size.z?0:2):(size.y<size.z?1:2);
        g.u=(g.axis+1)%3;g.v=(g.axis+2)%3;g.nu=std::max(1,(int)std::ceil(component(size,g.u)/tileSpan));g.nv=std::max(1,(int)std::ceil(component(size,g.v)/tileSpan));g.first=layout.size();
        // Entry panels break in full-height strips. A chest-height attack can
        // therefore create a walkable opening instead of a crawl-only hole.
        if(kind==CHS_DOOR||kind==CHS_BARRICADE){if(g.u==1)g.nu=1;if(g.v==1)g.nv=1;}
        const int parent=materialDesc(bounds.mat).physicalParent;
        const int mat=parent==MAT_WOOD?(bounds.mat==MAT_BARK||bounds.mat==MAT_PALM_BARK?bounds.mat:MAT_WOOD_PLANKS):parent==MAT_METAL?MAT_PAINTED_METAL:MAT_STONE_BLOCKS;
        const Vec3 tint=parent==MAT_WOOD?Vec3(.43f,.28f,.16f):parent==MAT_METAL?Vec3(.22f,.28f,.29f):Vec3(.47f,.49f,.50f);
        for(int v=0;v<g.nv;v++)for(int u=0;u<g.nu;u++)for(int layer=0;layer<3;layer++){
            ChristmasStructureDef d;d.bounds=bounds;d.shelter=group;d.layer=layer;d.material=mat;d.tint=tint;d.health=layer==1?(parent==MAT_WOOD?28.f:45.f):14.f;
            d.kind=kind;d.defense=defense;
            if(kind==CHS_BARRICADE)d.health=layer==1?108.f:54.f;
            else if(kind==CHS_DOOR)d.health=layer==1?75.f:35.f;
            component(d.bounds.mn,g.u)+=component(size,g.u)*u/g.nu;component(d.bounds.mx,g.u)=component(bounds.mn,g.u)+component(size,g.u)*(u+1)/g.nu;
            component(d.bounds.mn,g.v)+=component(size,g.v)*v/g.nv;component(d.bounds.mx,g.v)=component(bounds.mn,g.v)+component(size,g.v)*(v+1)/g.nv;
            component(d.bounds.mn,g.axis)+=component(size,g.axis)*layer/3;component(d.bounds.mx,g.axis)=component(bounds.mn,g.axis)+component(size,g.axis)*(layer+1)/3;
            // Intact visibility is exclusively the authored skin. The engine
            // reveals generated cut faces only after a sibling layer breaks.
            layout.push_back(std::move(d));
        }grids.push_back(g);
    }
    // A fully visual prop still needs an erasable support cell, but should not
    // manufacture a player-blocking volume. Callers normally supply colliders.
    if(grids.empty())return;
    for(int m=0;m<=MAT_COUNT;m++){
        auto& source=m==MAT_COUNT?kit.glowMb:kit.mb[m];const size_t first=m==MAT_COUNT?glowIndices:indices[m];
        for(size_t i=first;i+2<source.indices.size();i+=3){ClippedFace tri;tri.reserve(3);for(int j=0;j<3;j++)tri.push_back(stretch(source.vertices[source.indices[i+j]]));assignTriangle(grids,m==MAT_COUNT?MAT_WHITE:m,m==MAT_COUNT,std::move(tri));}
    }
    fitRoofLayers(grids);
    for(size_t i=lamps;i<kit.lamps.size();i++){
        const auto& lamp=kit.lamps[i];const Vec3 p=christmasStretchZ(lamp.pos);size_t chosen=grids.front().first;float best=1e30f;
        for(const auto& g:grids)for(size_t j=g.first;j<g.first+(size_t)g.nu*g.nv*3;j++){const float d=boxDistance(layout[j].bounds,p);if(d<best){best=d;chosen=j;}}
        layout[chosen].lamps.push_back({p,lamp.color});
    }
    for(int m=0;m<MAT_COUNT;m++){kit.mb[m].vertices.resize(vertices[m]);kit.mb[m].indices.resize(indices[m]);}
    kit.col.resize(colliders);kit.lamps.resize(lamps);kit.glowMb.vertices.resize(glowVertices);kit.glowMb.indices.resize(glowIndices);
}

ChristmasStaticLayout::ChristmasStaticLayout(bool enabled):previous(staticLayout){staticLayout=enabled;}
ChristmasStaticLayout::~ChristmasStaticLayout(){staticLayout=previous;}
