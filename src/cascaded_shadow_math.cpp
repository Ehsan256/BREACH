#include "cascaded_shadow_math.h"

namespace {
bool finite(const Vec3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
}
ShadowAtlasLayout shadowAtlasLayout(int quality) {
    ShadowAtlasLayout l;
    if(quality<=0){l.count=1;l.width=l.height=1024;l.tiles[0]={0,0,1024};}
    else if(quality<=2) {
        l.count=quality+1;l.width=3072;l.height=2048;
        l.tiles[0]={0,0,2048};l.tiles[1]={2048,0,1024};
        if(quality==2)l.tiles[2]={2048,1024,1024};
    } else {
        l.count=4;l.width=6144;l.height=4096;l.tiles[0]={0,0,4096};l.tiles[1]={4096,0,2048};
        l.tiles[2]={4096,2048,1024};l.tiles[3]={5120,2048,1024};
    }
    return l;
}
bool shadowAtlasLayoutValid(const ShadowAtlasLayout& l) {
    if(l.count<1||l.count>4||l.width<64||l.height<64||l.width>8192||l.height>8192)return false;
    for(int i=0;i<l.count;i++) {
        const auto& a=l.tiles[i];
        if(a.size<64||a.size>4096||(a.size&(a.size-1))||a.x<0||a.y<0||a.x>l.width-a.size||a.y>l.height-a.size)return false;
        for(int j=0;j<i;j++){const auto& b=l.tiles[j];if(a.x<b.x+b.size&&a.x+a.size>b.x&&a.y<b.y+b.size&&a.y+a.size>b.y)return false;}
    }
    return true;
}
bool buildCascadedShadowFrame(const ShadowAtlasLayout& layout,const Vec3& camera,const Vec3& direction,const Vec3& up,
                             float tanX,float tanY,const Vec3& light,float farDistance,CascadedShadowFrame& output) {
    // Validate before changing output: a failed fit must never publish half a frame.
    if(!shadowAtlasLayoutValid(layout)||!finite(camera)||!finite(direction)||!finite(up)||!finite(light)||
       !std::isfinite(tanX)||!std::isfinite(tanY)||tanX<.01f||tanY<.01f||tanX>10||tanY>10||
       !std::isfinite(farDistance)||farDistance<10||farDistance>1000||length2(direction)<.5f||length2(light)<.5f)return false;
    Vec3 f=normalize(direction),r=normalize(cross(f,up)),u=cross(r,f),sun=normalize(light);
    if(length2(r)<.5f)return false;
    Vec3 lightUp=std::fabs(sun.y)>.98f?Vec3(0,0,1):Vec3(0,1,0);
    Mat4 basis=Mat4::lookAt(sun,Vec3(),lightUp);
    Vec3 right(basis.m[0],basis.m[4],basis.m[8]),vertical(basis.m[1],basis.m[5],basis.m[9]);
    CascadedShadowFrame result;result.count=layout.count;result.forward=Vec4(f,0);
    const float nearDistance=.1f;float previous=nearDistance,overlap=nearDistance;
    for(int i=0;i<layout.count;i++) {
        float ratio=float(i+1)/layout.count;
        float end=lerpf(nearDistance+(farDistance-nearDistance)*ratio,nearDistance*std::pow(farDistance/nearDistance,ratio),.45f);
        if(i==layout.count-1)end=farDistance;
        float blend=end-clampf((end-previous)*.12f,1.5f,5.f);
        blend=std::max(previous,blend);
        (&result.splits.x)[i]=end;
        const auto& tile=layout.tiles[i];
        float halfLength=(end-overlap)*.5f;
        // A rotation-invariant sphere keeps texel scale fixed while the camera turns.
        float radius=std::sqrt(end*end*(tanX*tanX+tanY*tanY)+halfLength*halfLength);
        radius=std::ceil(radius*8.f)/8.f;
        radius/=1.f-2.f/tile.size; // one texel per side for snapping/filter coverage
        const float texel=2*radius/tile.size;
        Vec3 center=camera+f*((end+overlap)*.5f);
        float x=dot(right,center),y=dot(vertical,center);
        center+=right*(std::floor(x/texel+.5f)*texel-x)+vertical*(std::floor(y/texel+.5f)*texel-y);
        float depth=std::max(220.f,2*radius+120.f);
        result.matrices[i]=Mat4::ortho(-radius,radius,-radius,radius,1,depth)*Mat4::lookAt(center+sun*(depth*.5f),center,lightUp);
        result.rectangles[i]={float(tile.size)/layout.width,float(tile.size)/layout.height,float(tile.x)/layout.width,float(tile.y)/layout.height};
        result.sampling[i]={texel,220.f/(depth-1),blend,1.f/tile.size};
        previous=end;overlap=blend;
    }
    output=result;return true;
}

bool cascadedShadowCasterVisible(const CascadedShadowFrame& frame,int cascade,const Vec3& camera,const Vec3& light,
                                const Vec3& low,const Vec3& high,float receiverFloor) {
    if(cascade<0||cascade>=frame.count||frame.count>4)return true;
    Vec3 sun=normalize(light),forward(frame.forward.x,frame.forward.y,frame.forward.z);
    if(sun.y<.08f||!finite(low)||!finite(high)||!std::isfinite(receiverFloor))return true;
    Vec3 center=(low+high)*.5f,half=(high-low)*.5f;
    float depth=dot(center-camera,forward),extent=std::fabs(forward.x*half.x)+std::fabs(forward.y*half.y)+std::fabs(forward.z*half.z);
    // Sweep the whole box away from the sun until below the lowest receiver.
    // This also keeps off-camera blockers whose shadows reach the visible slice.
    float travel=std::max(0.f,(high.y-receiverFloor)/sun.y),shift=-dot(sun,forward)*travel;
    float nearDepth=cascade?frame.sampling[cascade-1].z:.1f,end=(&frame.splits.x)[cascade];
    return depth+extent+std::max(0.f,shift)>=nearDepth-.25f&&depth-extent+std::min(0.f,shift)<=end+.25f;
}
