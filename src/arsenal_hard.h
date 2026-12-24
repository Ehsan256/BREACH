#pragma once
#include "arsenal_art.h"
#include <vector>

// Machined shapes for the heavy guns: flat faces with narrow chamfers, so receivers,
// feed covers and stocks keep a crisp profile. The pillow blocks read as inflated plastic.
namespace arsenal_hard {
using namespace arsenal_art;

inline void hardFace(MeshBuilder& m,const Vec3* p,int count,Vec3 normal,Vec3 color){
    const unsigned base=unsigned(m.vertices.size());
    const Vec3 a(std::fabs(normal.x),std::fabs(normal.y),std::fabs(normal.z));
    for(int i=0;i<count;i++){
        Vertex v;v.pos=p[i];v.normal=normal;v.color=color;
        v.uv=a.x>a.y&&a.x>a.z?Vec2(p[i].z,p[i].y):a.y>a.z?Vec2(p[i].z,p[i].x):Vec2(p[i].x,p[i].y);
        v.uv=v.uv*(1.f/.24f);m.vertices.push_back(v);
    }
    for(int i=1;i+1<count;i++)addTriFix(m,base,base+i,base+i+1);
}
// Box with 45 degree chamfers on every edge.
inline void plate(MeshBuilder& m,Vec3 at,Vec3 size,Vec3 color,float chamfer=.003f,const Mat4& rotation=Mat4()){
    const Mat4 frame=T(at)*rotation;
    if(g_detail<.3f){m.addBoxMat(frame,size,color,.24f);return;}
    const Vec3 h=size*.5f;const float c=std::min(chamfer,.45f*std::min(size.x,std::min(size.y,size.z)));
    // corner(sign,axis): the corner vertex lying on the face of that axis
    auto corner=[&](float x,float y,float z,int axis){
        return frame.transformPoint({x*(h.x-(axis==0?0:c)),y*(h.y-(axis==1?0:c)),z*(h.z-(axis==2?0:c))});
    };
    auto emit=[&](std::vector<Vec3> p,Vec3 n){hardFace(m,p.data(),int(p.size()),normalize(frame.transformDir(n)),color);};
    for(float s:{-1.f,1.f}){
        emit({corner(s,-1,-1,0),corner(s,1,-1,0),corner(s,1,1,0),corner(s,-1,1,0)},{s,0,0});
        emit({corner(-1,s,-1,1),corner(1,s,-1,1),corner(1,s,1,1),corner(-1,s,1,1)},{0,s,0});
        emit({corner(-1,-1,s,2),corner(1,-1,s,2),corner(1,1,s,2),corner(-1,1,s,2)},{0,0,s});
        for(float t:{-1.f,1.f}){
            emit({corner(s,t,-1,0),corner(s,t,-1,1),corner(s,t,1,1),corner(s,t,1,0)},{s,t,0});
            emit({corner(s,-1,t,0),corner(s,-1,t,2),corner(s,1,t,2),corner(s,1,t,0)},{s,0,t});
            emit({corner(-1,s,t,1),corner(-1,s,t,2),corner(1,s,t,2),corner(1,s,t,1)},{0,s,t});
            for(float u:{-1.f,1.f})emit({corner(s,t,u,0),corner(s,t,u,1),corner(s,t,u,2)},{s,t,u});
        }
    }
}
// Side profile, points are (z,y), extruded from x0 to x1 with chamfered rims.
inline void slab(MeshBuilder& m,std::vector<Vec2> o,float x0,float x1,Vec3 color,float chamfer=.004f){
    const int n=int(o.size());float area=0;
    for(int i=0;i<n;i++){const Vec2&a=o[i],&b=o[(i+1)%n];area+=a.x*b.y-b.x*a.y;}
    if(area<0)std::reverse(o.begin(),o.end());
    const float c=g_detail<.3f?0:std::min(chamfer,(x1-x0)*.45f);
    std::vector<Vec2> out(n),in(n);
    for(int i=0;i<n;i++){const Vec2&a=o[i],&b=o[(i+1)%n];const float dx=b.x-a.x,dy=b.y-a.y,l=std::sqrt(dx*dx+dy*dy);out[i]={dy/l,-dx/l};}
    for(int i=0;i<n;i++){const Vec2&a=out[(i+n-1)%n],&b=out[i];const float k=c/std::max(.35f,1+a.x*b.x+a.y*b.y);in[i]={o[i].x-(a.x+b.x)*k,o[i].y-(a.y+b.y)*k};}
    for(int side=0;side<2;side++){
        const float s=side?1.f:-1.f,x=side?x1:x0;
        // ear clipping: profiles may be concave
        std::vector<int> left(n);for(int i=0;i<n;i++)left[i]=i;
        auto turn=[&](int a,int b,int d){return (in[b].x-in[a].x)*(in[d].y-in[a].y)-(in[b].y-in[a].y)*(in[d].x-in[a].x);};
        auto tri=[&](int a,int b,int d){const Vec3 p[]={{x,in[a].y,in[a].x},{x,in[b].y,in[b].x},{x,in[d].y,in[d].x}};hardFace(m,p,3,{s,0,0},color);};
        int guard=0;
        while(left.size()>3&&guard++<200)for(size_t i=0;i<left.size();i++){
            const int a=left[(i+left.size()-1)%left.size()],b=left[i],d=left[(i+1)%left.size()];
            if(turn(a,b,d)<=1e-10f)continue;
            bool clear=true;for(int q:left)if(q!=a&&q!=b&&q!=d&&turn(a,b,q)>=0&&turn(b,d,q)>=0&&turn(d,a,q)>=0){clear=false;break;}
            if(!clear)continue;
            tri(a,b,d);left.erase(left.begin()+i);break;
        }
        if(left.size()==3)tri(left[0],left[1],left[2]);
        if(c>0)for(int i=0;i<n;i++){const int j=(i+1)%n;const Vec3 p[]={{x,in[i].y,in[i].x},{x,in[j].y,in[j].x},{x-s*c,o[j].y,o[j].x},{x-s*c,o[i].y,o[i].x}};hardFace(m,p,4,normalize(Vec3(s,out[i].y,out[i].x)),color);}
    }
    for(int i=0;i<n;i++){const int j=(i+1)%n;const Vec3 p[]={{x0+c,o[i].y,o[i].x},{x0+c,o[j].y,o[j].x},{x1-c,o[j].y,o[j].x},{x1-c,o[i].y,o[i].x}};hardFace(m,p,4,{0,out[i].y,out[i].x},color);}
}
inline void pin(MeshBuilder& m,float side,float x,float y,float z,float r,Vec3 color){cyl(m,basisZ({side*x,y,z},{side,0,0}),-.002f,.0025f,r,color,12,.0006f);}
// Low window sight: slim frame, one flat glass pane, nothing below the aim point but its foot.
inline void reflexSight(ArsenalModel& out,const ArsenalGeometry& g,int lod,Vec3 body,Vec3 trim,float half=.027f){
    auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;
    const float axis=g.opticAxisHeight,low=axis-.020f,high=axis+.021f,z=.012f,depth=.034f;
    plate(m,{0,.008f,0},{.042f,.018f,.072f},body,.003f);
    plate(m,{0,(low+.012f)*.5f,z},{half*2+.004f,low-.010f,depth+.008f},body,.003f);
    for(int side:{-1,1})plate(m,{side*(half+.0025f),(low+high)*.5f,z},{.006f,high-low+.004f,depth},body,.002f);
    plate(m,{0,high+.003f,z},{half*2+.011f,.0065f,depth},body,.002f);
    if(lod<2){plate(m,{half+.010f,low+.006f,z},{.012f,.013f,.016f},trim,.003f);for(int side:{-1,1})plate(m,{side*.022f,.008f,.018f},{.006f,.010f,.014f},trim,.002f);}
    if(lod==0){auto& lens=arPart(out,"Optic_Lens",ARS_GLASS);lens.local=T(g.opticRail);
        lens.mesh.addQuad({-half,low,z+.006f},{half,low,z+.006f},{half,high,z+.006f},{-half,high,z+.006f},{0,0,1},{0,0},{1,0},{1,1},{0,1},Vec3(1));}
}
// Folded bail: the handle lies flat against the side of the receiver, clear of every sight line.
inline void foldedHandle(MeshBuilder& m,float x,float y,float z,float half,Vec3 metal,Vec3 grip){
    const float s=x<0?-1.f:1.f;   // x is the receiver wall; its sign picks the side
    for(float end:{z-half,z+half})arStrut(m,{x-s*.008f,y+.012f,end},{x+s*.017f,y-.006f,end},.0055f,metal);
    arStrut(m,{x+s*.017f,y-.006f,z-half-.004f},{x+s*.017f,y-.006f,z+half+.004f},.0095f,grip);
}
// Linked rounds along a path of centres, bullets toward the muzzle.
inline void belt(MeshBuilder& m,const std::vector<Vec3>& at,float length,float r,int lod){
    for(size_t i=0;i<at.size();i++){
        const Vec3 p=at[i];
        cyl(m,T(p),-length*.30f,length*.5f,r,{.52f,.37f,.13f},lod==0?12:8,.0008f);
        cyl(m,T(p),-length*.5f,-length*.30f,r*.62f,{.40f,.22f,.12f},lod==0?12:8,.0012f);
        if(lod<2&&i+1<at.size()){const Vec3 d=at[i+1]-p;plate(m,p+d*.5f+Vec3(0,0,length*.12f),{.006f,std::sqrt(d.x*d.x+d.y*d.y),.012f},{.13f,.14f,.15f},.001f,RZ(std::atan2(-d.x,d.y)));}
    }
}
}
