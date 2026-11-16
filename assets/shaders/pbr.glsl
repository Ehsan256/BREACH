// Metallic/roughness BRDF. Values and lighting stay linear until the HDR composite.
const float PBR_PI = 3.14159265359;
#include "ibl.glsl"
vec3 pbrFresnel(vec3 f0, float cosine) {
    float x = 1.0 - clamp(cosine, 0.0, 1.0);
    float x2 = x*x;
    return f0 + (1.0-f0)*(x2*x2*x);
}
vec3 pbrBrdf(vec3 base, float metal, float rough, vec3 N, vec3 V, vec3 L) {
    vec3 H = normalize(V+L);
    float nv = max(dot(N,V), .001), nl = max(dot(N,L), 0.0);
    float nh = clamp(dot(N,H), 0.0, 1.0), vh = clamp(dot(V,H), 0.0, 1.0);
    float alpha = rough*rough, a2 = alpha*alpha;
    float denominator = nh*nh*(a2-1.0)+1.0;
    float D = a2 / (PBR_PI*max(denominator*denominator, 1e-10));
    float k = (rough+1.0)*(rough+1.0)*.125;
    float visibility = .25 / max((nv*(1.0-k)+k)*(nl*(1.0-k)+k), .00001);
    vec3 F = pbrFresnel(mix(vec3(.04), base, metal), vh);
    return ((1.0-F)*(1.0-metal)*base/PBR_PI + D*visibility*F)*nl;
}

// Shared stochastic coordinates for all three maps. No trigonometric hash and
// no repeated hash work per sampler; normals rotate back into the same basis.
struct PbrUv {
    vec2 first,second,basis0,basis1,scale;
    float blend;
};
vec3 pbrHash(float seed) {
    vec3 p=fract(vec3(seed)*vec3(.1031,.1030,.0973)+vec3(.131,.077,.319));
    p+=dot(p,p.yzx+33.33);
    return fract((p.xxy+p.yzz)*p.zyx);
}
vec2 pbrQuarterTurn(float rotation) {
    return rotation<1.0?vec2(1,0):rotation<2.0?vec2(0,1):rotation<3.0?vec2(-1,0):vec2(0,-1);
}
vec2 pbrRotate(vec2 vector,vec2 basis) {
    return vec2(basis.x*vector.x-basis.y*vector.y,basis.y*vector.x+basis.x*vector.y);
}
PbrUv pbrCoordinates(vec2 uv) {
    PbrUv result;
    result.first=uv;result.second=uv;result.basis0=vec2(1,0);result.basis1=vec2(1,0);
    result.scale=vec2(1);result.blend=0.0;
    if(uAntiTile == 0)return result;
    float field=2.1*sin(dot(vWorld,vec3(.071,.046,.093)))+1.7*sin(dot(vWorld,vec3(-.053,.037,.061)))+4.0;
    if(uAntiTile == 2) {
        // Homogeneous ground/plaster: smooth macro color over coherent fine
        // relief and roughness. Patterned rock/brick keep the full map blend.
        result.second=vec2(-uv.y,uv.x)*.371+vec2(7.31,3.73);
        result.basis1=vec2(0,1);result.scale.y=.371;
        result.blend=.18+.12*sin(field);
        return result;
    }
    float seed=floor(field);
    vec3 h0=pbrHash(seed),h1=pbrHash(seed+1.0);
    result.basis0=pbrQuarterTurn(floor(h0.z*4.0));result.basis1=pbrQuarterTurn(floor(h1.z*4.0));
    result.scale=mod(seed,2.0)<1.0?vec2(1.0,.371):vec2(.371,1.0);
    result.first=pbrRotate(uv,result.basis0)*result.scale.x+h0.xy*19.0;
    result.second=pbrRotate(uv,result.basis1)*result.scale.y+h1.xy*19.0;
    result.blend=smoothstep(.18,.82,fract(field));
    return result;
}
vec4 pbrSample(sampler2D tex,PbrUv coordinates,vec2 dx,vec2 dy,int role) {
    if(uAntiTile == 0)return textureGrad(tex,coordinates.first,dx,dy);
    if(uAntiTile == 2) {
        vec4 fine=textureGrad(tex,coordinates.first,dx,dy);
        if(role!=0)return fine;
        vec4 macro=textureGrad(tex,coordinates.second,vec2(-dx.y,dx.x)*.371,vec2(-dy.y,dy.x)*.371);
        return mix(fine,macro,coordinates.blend);
    }
    vec4 a=textureGrad(tex,coordinates.first,pbrRotate(dx,coordinates.basis0)*coordinates.scale.x,pbrRotate(dy,coordinates.basis0)*coordinates.scale.x);
    vec4 b=textureGrad(tex,coordinates.second,pbrRotate(dx,coordinates.basis1)*coordinates.scale.y,pbrRotate(dy,coordinates.basis1)*coordinates.scale.y);
    if(role==1) {
        a.xy=pbrRotate(a.xy*2.0-1.0,vec2(coordinates.basis0.x,-coordinates.basis0.y))*.5+.5;
        b.xy=pbrRotate(b.xy*2.0-1.0,vec2(coordinates.basis1.x,-coordinates.basis1.y))*.5+.5;
    }
    return mix(a,b,coordinates.blend);
}

vec2 pbrWorldUV(vec3 N) {
    vec3 a = abs(N);
    if(a.y >= a.x && a.y >= a.z) return vWorld.xz / uRepeatMeters;
    if(a.x > a.z) return vec2(vWorld.z * sign(N.x), vWorld.y) / uRepeatMeters;
    return vec2(-vWorld.x * sign(N.z), vWorld.y) / uRepeatMeters;
}

vec3 pbrMappedNormal(vec3 N, vec2 uv, vec3 tangentNormal) {
    if(uWorldUV == 0 && abs(vTangent.w) > .5) {
        vec3 T = normalize(vTangent.xyz-N*dot(N,vTangent.xyz));
        return normalize(mat3(T,cross(N,T)*vTangent.w,N)*tangentNormal);
    }
    vec3 dp1 = dFdx(vWorld), dp2 = dFdy(vWorld);
    vec2 dt1 = dFdx(uv), dt2 = dFdy(uv);
    vec3 p2 = cross(dp2,N), p1 = cross(N,dp1);
    vec3 T = p2*dt1.x + p1*dt2.x;
    vec3 B = p2*dt1.y + p1*dt2.y;
    float inverseScale = inversesqrt(max(max(dot(T,T),dot(B,B)), 1e-10));
    return normalize(mat3(T*inverseScale,B*inverseScale,N)*tangentNormal);
}

vec3 shadePbr(float camDist, vec3 vd) {
    vec3 Ng = normalize(vNormal), V = vd / max(camDist,.001);
    vec2 uv = uWorldUV == 1 ? pbrWorldUV(Ng) : vUV;
    vec2 uvDx=dFdx(uv),uvDy=dFdy(uv);
    PbrUv coordinates=pbrCoordinates(uv);
    vec3 orm = pbrSample(uRoughMap,coordinates,uvDx,uvDy,2).rgb;
    float rough = clamp(orm.g, .08, 1.0), metal = clamp(orm.b, 0.0, 1.0);
    // Existing level colors supplied most of the old material's color. Retain a
    // restrained tint so the scanned albedo, rather than that legacy paint, leads.
    vec3 base = pbrSample(uTex,coordinates,uvDx,uvDy,0).rgb * uBaseColor * mix(vec3(1.0),vColor,.35);
    vec3 N = Ng;
    if(camDist < uNormalDist && uUseNormal == 1) {
        vec3 nm = pbrSample(uNormalMap,coordinates,uvDx,uvDy,1).xyz*2.0-1.0;
        if(uNormalRG == 1) nm.z = sqrt(max(1.0-dot(nm.xy,nm.xy),.001));
        N = pbrMappedNormal(Ng,uv,normalize(nm));
    }
    float shadow = shadowCalc(vWorld,Ng,camDist);
    float facing = smoothstep(0.0,.12,dot(Ng,uLightDir));
    vec3 sky = uAmbient * vec3(.98,1.01,1.06)*1.10;
    vec3 ground = uAmbient * vec3(1.04,1.00,.93)*.55;
    vec3 ambient = mix(ground,sky,N.y*.5+.5);
    vec3 f0 = mix(vec3(.04),base,metal);
    vec3 F = pbrFresnel(f0,max(dot(N,V),0.0));
    vec3 color = (base*(1.0-metal)*(1.0-F)*ambient + ambient*F*(1.0-rough*.65))*orm.r*vAmbientAO;
    if(uIblOn==1)color=(base*(1.0-metal)*(1.0-F)*iblDiffuse(N)+iblSpecular(N,V,f0,rough))*orm.r*vAmbientAO;
    color += pbrBrdf(base,metal,rough,N,V,uLightDir)*uLightColor*PBR_PI*shadow*facing;
#ifdef F_LIGHTS
    for(int i=0;i<uPointCount;i++) {
        vec3 d = uPointPos[i].xyz-vWorld;
        float distanceToLight = length(d);
        float attenuation = clamp(1.0-distanceToLight/uPointPos[i].w,0.0,1.0);
#ifdef F_FRAME_UBO
        vec3 lightColor=framePointColors[i].xyz;
#else
        vec3 lightColor=uPointColor[i];
#endif
        color += pbrBrdf(base,metal,rough,N,V,d/max(distanceToLight,.001))*lightColor*(PBR_PI*1.5*attenuation*attenuation);
    }
    if(uSpotI > .0) {
        vec3 d = uSpotPos-vWorld;
        float distanceToLight = length(d);
        vec3 L = d/max(distanceToLight,.001);
        float cone = smoothstep(.84,.955,dot(-L,uSpotDir));
        float attenuation = clamp(1.6-distanceToLight/28.0,0.0,1.0)/(1.0+.045*distanceToLight*distanceToLight);
        color += pbrBrdf(base,metal,rough,N,V,L)*vec3(1.0,.93,.78)*(PBR_PI*4.2*cone*attenuation*uSpotI);
    }
#endif
    float fd = camDist*uFogDensity*.60;
    float scatter = pow(max(dot(-V,uLightDir),0.0),5.0);
    color = mix(color,uFogColor+uLightColor*.10*scatter,clamp(1.0-exp(-fd*fd),0.0,.88));
    if(uTonemap == 1) color = pow(acesTM(color*1.15),vec3(.4545));
    return max(color,vec3(0.0));
}
