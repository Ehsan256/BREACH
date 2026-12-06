#pragma once
#include "math.h"
#include <algorithm>
#include <cmath>

// Unit-direction continuous sphere contact. Initial overlap counts as t=0.
namespace sweep {
inline Vec3 segmentPoint(const Vec3& p,const Vec3& a,const Vec3& b) {
    const Vec3 ab=b-a;return a+ab*clampf(dot(p-a,ab)/std::max(1e-12f,length2(ab)),0,1);
}
inline bool capsule(const Vec3& ro,const Vec3& rd,const Vec3& a,const Vec3& b,float radius,float limit,float& hit) {
    if(length2(ro-segmentPoint(ro,a,b))<=radius*radius){hit=0;return true;}
    const Vec3 ba=b-a,oa=ro-a;const float baba=length2(ba),bard=dot(ba,rd),baoa=dot(ba,oa);
    const float aa=baba-bard*bard,bb=baba*dot(rd,oa)-baoa*bard,cc=baba*length2(oa)-baoa*baoa-radius*radius*baba;
    float best=limit+1;const float disc=bb*bb-aa*cc;
    if(aa>1e-10f&&disc>=0){const float t=(-bb-std::sqrt(disc))/aa,y=baoa+t*bard;if(t>=0&&t<=limit&&y>=0&&y<=baba)best=t;}
    for(const Vec3& end:{a,b}){
        const Vec3 oc=ro-end;const float d=dot(rd,oc),det=d*d-length2(oc)+radius*radius;
        if(det>=0){const float t=-d-std::sqrt(det);if(t>=0&&t<=limit)best=std::min(best,t);}
    }
    if(best>limit)return false;hit=best;return true;
}
inline Vec3 trianglePoint(const Vec3& p,const Vec3& a,const Vec3& b,const Vec3& c) {
    const Vec3 ab=b-a,ac=c-a,ap=p-a;const float d1=dot(ab,ap),d2=dot(ac,ap);
    if(d1<=0&&d2<=0)return a;
    const Vec3 bp=p-b;const float d3=dot(ab,bp),d4=dot(ac,bp);if(d3>=0&&d4<=d3)return b;
    const float vc=d1*d4-d3*d2;if(vc<=0&&d1>=0&&d3<=0)return a+ab*(d1/(d1-d3));
    const Vec3 cp=p-c;const float d5=dot(ab,cp),d6=dot(ac,cp);if(d6>=0&&d5<=d6)return c;
    const float vb=d5*d2-d1*d6;if(vb<=0&&d2>=0&&d6<=0)return a+ac*(d2/(d2-d6));
    const float va=d3*d6-d5*d4;if(va<=0&&d4-d3>=0&&d5-d6>=0)return b+(c-b)*((d4-d3)/((d4-d3)+(d5-d6)));
    const float inverse=1/(va+vb+vc);return a+ab*(vb*inverse)+ac*(vc*inverse);
}
inline bool triangle(const Vec3& ro,const Vec3& rd,float radius,float limit,const Vec3& a,const Vec3& b,const Vec3& c,float& hit,Vec3& normal) {
    const Vec3 n=normalize(cross(b-a,c-a)),close=trianglePoint(ro,a,b,c);
    if(length2(ro-close)<=radius*radius){hit=0;normal=length2(ro-close)>.000001f?normalize(ro-close):-rd;return true;}
    float best=limit+1;Vec3 contact;
    const float dist=dot(ro-a,n),speed=dot(rd,n);
    if(std::fabs(speed)>1e-8f)for(float side:{-1.f,1.f}){
        const float t=(side*radius-dist)/speed;if(t<0||t>limit)continue;
        const Vec3 at=ro+rd*t-n*(side*radius);
        if(length2(at-trianglePoint(at,a,b,c))<1e-8f&&t<best){best=t;contact=at;}
    }
    const Vec3 ends[]={a,b,c,a};
    for(int i=0;i<3;++i){float t;if(capsule(ro,rd,ends[i],ends[i+1],radius,std::min(limit,best),t)&&t<best){best=t;contact=segmentPoint(ro+rd*t,ends[i],ends[i+1]);}}
    if(best>limit)return false;hit=best;normal=normalize(ro+rd*best-contact);return true;
}
}
