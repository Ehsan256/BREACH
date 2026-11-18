#version 330 core
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUV;
in vec3 vColor;
uniform sampler2D uTex;
uniform sampler2D uNormalMap;
uniform int uUseRough; // operator atlas, separate from packed weapon ORM
uniform int uUseTex;
uniform int uUseNormal;
uniform float uRough;
uniform float uMetal;     // 0 = no fake environment reflection (default); >0 = metal parts reflect a sky/ground gradient
uniform vec3 uBaseColor;
uniform vec3 uFlashPos;
uniform vec3 uFlashColor;
uniform float uFlashIntensity;
uniform float uLightScale;
uniform float uBlackout;
uniform int uTonemap;
uniform int uGlass;
uniform float uEmissive;
uniform vec3 uGlassCam;
uniform int uPhysicalMaterial;
uniform int uCamoAlbedo;
uniform int uNormalRG;
uniform sampler2D uRoughMap;
uniform vec3 uPbrLightDir,uPbrLightColor,uPbrAmbient;
uniform mat4 uViewToWorld;
#include "ibl.glsl"
#include "brdf.glsl"
out vec4 frag;

vec4 sampleViewSurface(sampler2D map, vec2 uv){
    if(uUseRough == 0) return texture(map, uv);
    vec2 tile = floor(clamp(uv, vec2(0.0), vec2(0.999999)) * 2.0);
    float repeatCount = tile.y > 0.5 && tile.x < 0.5 ? 8.0 : 3.0;
    vec2 start = tile * 0.5 + vec2(8.5 / 1024.0);
    const float span = 495.0 / 1024.0;
    vec2 tiled = start + fract((uv - start) / span * repeatCount) * span;
    return textureGrad(map, tiled, dFdx(uv) * repeatCount, dFdy(uv) * repeatCount);
}
vec3 viewSurfaceLinear(vec3 encoded){
    return mix(encoded / 12.92, pow((encoded + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), encoded));
}

vec3 perturbNormal(vec3 N, vec2 uv){
    if(uUseNormal == 0) return N;
    vec3 nm = sampleViewSurface(uNormalMap, uv).xyz * 2.0 - 1.0;
    if(uNormalRG == 1) nm.z=sqrt(max(1.0-dot(nm.xy,nm.xy),.001));
    nm.xy *= 0.75;
    vec3 dp1 = dFdx(vWorld), dp2 = dFdy(vWorld);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T,T), dot(B,B)) + 1e-8);
    return normalize(mat3(T * invmax, B * invmax, N) * nm);
}
vec3 acesTM(vec3 x){
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main(){
    if(uEmissive>0.0){
        vec3 glow=uBaseColor*vColor*uEmissive;
        if(uTonemap==1)glow=pow(acesTM(glow),vec3(.4545));
        frag=vec4(glow,1.0);return;
    }
    if(uGlass == 1){
        float facing = abs(dot(normalize(vNormal), normalize(uGlassCam-vWorld)));
        float edge = pow(1.0 - facing, 4.0);
        vec3 glass = mix(vec3(0.20, 0.48, 0.54), vec3(0.65, 0.82, 0.88), edge)*max(vColor,vec3(0));
        if(uTonemap == 1) glass = pow(glass, vec3(0.4545));
        frag = vec4(glass, 0.045 + edge * 0.12);
        return;
    }
    if(uUseRough == 1){
        vec3 N=perturbNormal(normalize(vNormal),vUV),V=normalize(-vWorld);
        vec3 base=uBaseColor*vColor;
        if(uUseTex==1)base*=viewSurfaceLinear(sampleViewSurface(uTex,vUV).rgb);
        float rough=clamp(sampleViewSurface(uRoughMap,vUV).r,.08,.97);
        bool cloth=vUV.x<.5&&vUV.y>=.5;
        vec3 worldN=normalize(mat3(uViewToWorld)*N),worldV=normalize(mat3(uViewToWorld)*V);
        vec3 f0=vec3(cloth?.018:.04),F=pbrFresnel(f0,max(dot(N,V),0.0));
        vec3 ambient=uPbrAmbient*mix(vec3(.62,.58,.53),vec3(1,1.03,1.10),worldN.y*.5+.5);
        vec3 col=base*(1.0-F)*ambient+ambient*F*(1.0-rough*.65);
        if(uIblOn==1)col=base*(1.0-F)*iblDiffuse(worldN)+iblSpecular(worldN,worldV,f0,rough);
        col+=pbrBrdf(base,0.0,rough,N,V,normalize(uPbrLightDir))*uPbrLightColor*PBR_PI;
        if(uFlashIntensity>0.0){
            vec3 delta=uFlashPos-vWorld;float d=length(delta),att=clamp(1.0-d/2.4,0.0,1.0);
            col+=pbrBrdf(base,0.0,rough,N,V,delta/max(d,.001))*uFlashColor*(PBR_PI*att*att*uFlashIntensity*2.0);
        }
        if(uTonemap==1)col=pow(acesTM(col*1.15),vec3(.4545));
        frag=vec4(max(col,vec3(0)),1);return;
    }
    if(uPhysicalMaterial == 1){
        vec3 N=perturbNormal(normalize(vNormal),vUV), V=normalize(-vWorld);
        vec3 base=pow(max(uBaseColor*vColor,vec3(0)),vec3(2.2));
        if(uUseTex == 1){vec3 finish=texture(uTex,vUV).rgb;if(uCamoAlbedo == 1)finish=pow(max(finish,vec3(0)),vec3(2.2));base*=finish;}
        vec3 orm=texture(uRoughMap,vUV).rgb;
        float rough=clamp(orm.g,.08,.97), metal=clamp(orm.b,0.0,1.0);
        vec3 worldN=normalize(mat3(uViewToWorld)*N),worldV=normalize(mat3(uViewToWorld)*V);
        vec3 f0=mix(vec3(.04),base,metal),F=pbrFresnel(f0,max(dot(N,V),0.0));
        vec3 ambient=uPbrAmbient*mix(vec3(.62,.58,.53),vec3(1.0,1.03,1.10),worldN.y*.5+.5);
        vec3 col=(base*(1.0-metal)*(1.0-F)*ambient+ambient*F*(1.0-rough*.65))*orm.r;
        if(uIblOn == 1)col=(base*(1.0-metal)*(1.0-F)*iblDiffuse(worldN)+iblSpecular(worldN,worldV,f0,rough))*orm.r;
        col+=pbrBrdf(base,metal,rough,N,V,normalize(uPbrLightDir))*uPbrLightColor*PBR_PI;
        // Small camera-side fill keeps the close gun readable in map shade.
        col+=pbrBrdf(base,metal,rough,N,V,normalize(vec3(-.45,.35,.75)))*uPbrAmbient*(PBR_PI*.45);
        if(uFlashIntensity > 0.0){
            vec3 delta=uFlashPos-vWorld;float distanceToLight=length(delta);
            float attenuation=clamp(1.0-distanceToLight/2.4,0.0,1.0);
            col+=pbrBrdf(base,metal,rough,N,V,delta/max(distanceToLight,.001))*uFlashColor*(PBR_PI*attenuation*attenuation*uFlashIntensity*2.0);
        }
        if(uTonemap == 1)col=pow(acesTM(col*1.15),vec3(.4545));
        frag=vec4(max(col,vec3(0)),1);return;
    }
    float ao = 1.0;
    if(uUseNormal == 1) ao = 0.55 + 0.45 * texture(uNormalMap, vUV).a;
    vec3 N = perturbNormal(normalize(vNormal), vUV);
    vec3 V = normalize(-vWorld);
    vec3 albedo = uBaseColor * vColor;
    float sm = 1.0;                       // specular / metal mask (albedo alpha of the handgun textures, 1 elsewhere)
    if(uUseTex == 1){ vec4 tx = texture(uTex, vUV); albedo *= tx.rgb; sm = tx.a; }
    albedo *= mix(1.0, ao, 0.85);
    vec3 L = normalize(vec3(0.35, 0.80, 0.30));
    float ndl = max(dot(N,L), 0.0);
    vec3 skyA = vec3(0.20, 0.23, 0.31);
    vec3 grdA = vec3(0.14, 0.12, 0.10);
    vec3 col = albedo * (mix(grdA, skyA, N.y * 0.5 + 0.5) + vec3(1.10,0.94,0.76) * ndl * 1.0) * uLightScale;   // uLightScale: 1 by day, low at night / indoors
    vec3 H = normalize(L + V);
    float rough = uRough;
    float expo = mix(220.0, 10.0, rough);
    col += vec3(1.0,0.92,0.78) * pow(max(dot(N,H),0.0), expo) * (expo + 8.0) * 0.0398 * 0.14 * (0.3 + (1.0 - rough)) * sm * mix(1.0,uLightScale,uBlackout);
    if(uMetal > 0.0){
        vec3 R = reflect(-V, N);
        float up = smoothstep(-0.25, 0.55, R.y);
        vec3 env = mix(vec3(0.07,0.065,0.06), vec3(0.50,0.60,0.78), up);
        env += vec3(0.55,0.48,0.38) * pow(max(dot(R, L), 0.0), 14.0 + 40.0 * (1.0 - rough));      // sun glint
        env *= 0.75 + 0.5 * smoothstep(0.0, 0.18, abs(R.y - 0.06));                                  // dark horizon band: gives flat panels contrast
        env += vec3(0.80,0.84,0.92) * smoothstep(0.55, 0.9, R.x * 0.8 + R.y * 0.5) * smoothstep(0.1, 0.5, R.y + 0.3) * (1.0 - rough);   // soft-box strip
        float fres = 0.55 + 0.45 * pow(1.0 - max(dot(N,V),0.0), 3.0);
        float mk = clamp(uMetal * sm * (1.0 - rough * 0.55), 0.0, 1.0);
        col = mix(col, albedo * env * 1.25 * fres * uLightScale, mk * 0.75);
    }
    float rim = pow(1.0 - max(dot(N,V),0.0), 3.0);
    col += vec3(0.32,0.40,0.58) * rim * 0.20 * mix(1.0,uLightScale,uBlackout);
    if(uFlashIntensity > 0.0){
        vec3 d = uFlashPos - vWorld;
        float dist = length(d);
        float att = clamp(1.0 - dist / 2.4, 0.0, 1.0);
        att *= att;
        col += albedo * uFlashColor * att * uFlashIntensity * 0.55;
        col += uFlashColor * att * uFlashIntensity * 0.10;
    }
    if(uTonemap == 1) col = pow(acesTM(col * 1.15), vec3(0.4545));
    frag = vec4(max(col, 0.0), 1.0);
}
