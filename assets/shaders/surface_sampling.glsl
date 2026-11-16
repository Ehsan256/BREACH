// Geometric-normal-preserving triplanar mapping, shared by terrain and rocks.
// Projection bases are right-handed on positive and negative faces. A flat
// normal map returns the geometric normal on every axis and at blend seams.
struct SurfaceData {vec3 color,normal,orm;};
uniform int uAntiTile;
#ifdef F_ARRAY_MATERIALS
#define SURFACE_SAMPLER sampler2DArray
#define SURFACE_FETCH(map,uv,dx,dy) textureGrad(map,vec3(uv,float(layer)),dx,dy)
#else
#define SURFACE_SAMPLER sampler2D
#define SURFACE_FETCH(map,uv,dx,dy) textureGrad(map,uv,dx,dy)
#endif
vec3 surfaceDecodeNormal(vec3 encoded,bool rg) {
    vec3 n=encoded*2.0-1.0;
    if(rg)n.z=sqrt(max(1.0-dot(n.xy,n.xy),.001));
    return normalize(n);
}
vec3 surfaceColor(SURFACE_SAMPLER map,vec2 uv,vec2 dx,vec2 dy,int layer) {
    vec3 c=SURFACE_FETCH(map,uv,dx,dy).rgb;
    if(uAntiTile==1) {
        vec2 macro=vec2(-uv.y,uv.x)*.371+vec2(7.31,3.73);
        vec3 m=SURFACE_FETCH(map,macro,vec2(-dx.y,dx.x)*.371,vec2(-dy.y,dy.x)*.371).rgb;
        c=mix(c,m,.18+.08*sin(dot(vWorld,vec3(.071,.046,.093))));
    }
    return c;
}
vec3 surfacePerturb(vec3 ng,vec3 n,vec3 t,vec3 b) {
    vec3 perturb=t*n.x+b*n.y;
    perturb-=ng*dot(ng,perturb);
    return ng*max(n.z,.08)+perturb;
}
SurfaceData surfaceSample(SURFACE_SAMPLER colorMap,SURFACE_SAMPLER normalMap,SURFACE_SAMPLER ormMap,
                          vec3 ng,float repeatMeters,bool rg,bool triplanar,bool normalOn,int layer,vec3 worldDx,vec3 worldDy) {
    SurfaceData s;vec3 signN=mix(vec3(-1),vec3(1),step(vec3(0),ng));
    vec3 p=vWorld/repeatMeters,dx=worldDx/repeatMeters,dy=worldDy/repeatMeters;
    if(!triplanar) {
        vec2 uv=vec2(p.x,-p.z*signN.y),ux=vec2(dx.x,-dx.z*signN.y),uy=vec2(dy.x,-dy.z*signN.y);
        vec3 tangent=vec3(1,0,0),bitangent=vec3(0,0,-signN.y),an=abs(ng);
        if(an.x>an.y&&an.x>=an.z) {
            uv=vec2(-p.z*signN.x,p.y);ux=vec2(-dx.z*signN.x,dx.y);uy=vec2(-dy.z*signN.x,dy.y);
            tangent=vec3(0,0,-signN.x);bitangent=vec3(0,1,0);
        } else if(an.z>an.y) {
            uv=vec2(p.x*signN.z,p.y);ux=vec2(dx.x*signN.z,dx.y);uy=vec2(dy.x*signN.z,dy.y);
            tangent=vec3(signN.z,0,0);bitangent=vec3(0,1,0);
        }
        s.color=surfaceColor(colorMap,uv,ux,uy,layer);s.orm=SURFACE_FETCH(ormMap,uv,ux,uy).rgb;s.normal=ng;
        if(normalOn)s.normal=normalize(surfacePerturb(ng,surfaceDecodeNormal(SURFACE_FETCH(normalMap,uv,ux,uy).rgb,rg),tangent,bitangent));
        return s;
    }
    vec3 w=pow(abs(ng),vec3(4));w/=max(w.x+w.y+w.z,1e-5);
    w*=smoothstep(vec3(0),vec3(.002),w);w/=max(w.x+w.y+w.z,1e-5);
    vec2 uvX=vec2(-p.z*signN.x,p.y),uvY=vec2(p.x,-p.z*signN.y),uvZ=vec2(p.x*signN.z,p.y);
    vec2 dxX=vec2(-dx.z*signN.x,dx.y),dxY=vec2(dx.x,-dx.z*signN.y),dxZ=vec2(dx.x*signN.z,dx.y);
    vec2 dyX=vec2(-dy.z*signN.x,dy.y),dyY=vec2(dy.x,-dy.z*signN.y),dyZ=vec2(dy.x*signN.z,dy.y);
    s.color=vec3(0);s.orm=vec3(0);s.normal=vec3(0);
    if(w.x>1e-5) {
        s.color+=surfaceColor(colorMap,uvX,dxX,dyX,layer)*w.x;s.orm+=SURFACE_FETCH(ormMap,uvX,dxX,dyX).rgb*w.x;
        vec3 nx=normalOn?surfaceDecodeNormal(SURFACE_FETCH(normalMap,uvX,dxX,dyX).rgb,rg):vec3(0,0,1);
        s.normal+=surfacePerturb(ng,nx,vec3(0,0,-signN.x),vec3(0,1,0))*w.x;
    }
    if(w.y>1e-5) {
        s.color+=surfaceColor(colorMap,uvY,dxY,dyY,layer)*w.y;s.orm+=SURFACE_FETCH(ormMap,uvY,dxY,dyY).rgb*w.y;
        vec3 ny=normalOn?surfaceDecodeNormal(SURFACE_FETCH(normalMap,uvY,dxY,dyY).rgb,rg):vec3(0,0,1);
        s.normal+=surfacePerturb(ng,ny,vec3(1,0,0),vec3(0,0,-signN.y))*w.y;
    }
    if(w.z>1e-5) {
        s.color+=surfaceColor(colorMap,uvZ,dxZ,dyZ,layer)*w.z;s.orm+=SURFACE_FETCH(ormMap,uvZ,dxZ,dyZ).rgb*w.z;
        vec3 nz=normalOn?surfaceDecodeNormal(SURFACE_FETCH(normalMap,uvZ,dxZ,dyZ).rgb,rg):vec3(0,0,1);
        s.normal+=surfacePerturb(ng,nz,vec3(signN.z,0,0),vec3(0,1,0))*w.z;
    }
    s.normal=normalize(s.normal);
    return s;
}
#undef SURFACE_SAMPLER
#undef SURFACE_FETCH
