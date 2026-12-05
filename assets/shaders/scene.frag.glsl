#version 330 core
// Variants: compileShaders() inserts #defines after this line.
//   F_NORMAL  world meshes: normal / roughness maps + micro detail      F_OPSURF  characters: skin / fabric break-up + face mask
//   F_LIGHTS  point lights + flashlight cone (dark maps only)
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUV;
in vec3 vColor;
in vec4 vTangent;
in float vAmbientAO;
#include "frame_constants.glsl"
uniform sampler2D uTex;
uniform sampler2DShadow uShadowMap;
uniform sampler2D uNormalMap;
uniform sampler2D uRoughMap;
uniform float uFogMax=.88;
uniform int uPhysicalMaterial;
uniform int uLegacyShading;
uniform int uNormalRG;
uniform int uAntiTile;
uniform int uWorldUV;
uniform float uRepeatMeters;
uniform int uUseTex;
uniform int uUseNormal;
uniform int uUseRough;
uniform float uHeat;        // 0 cold world / corpse, 1 living body
uniform int uFaceMask;
uniform vec3 uBaseColor;
uniform vec3 uBounceDir;     // normalised on the CPU: normalize(-L.x, 0.15, -L.z)
uniform vec2 uShadowLod;     // distances where the tap count drops to 5 and 2
uniform float uNormalDist;   // bump mapping only within this distance
uniform float uDetailDist;   // micro detail only within this distance
uniform float uSpecular;
uniform float uRoughness;    // base roughness for untextured props and character material slots
uniform int uFaceProjection; // blend projected face into matching scalp skin
uniform int uFaceGlow;     // Knightmare face remains readable within its CPU-bounded range
uniform int uClothAtlas;    // bottom-left cloth region of the Knightmare atlas
uniform int uOperatorSurface; // 0 scene, 1 skin, 2 woven fabric, 3 webbing / leather
uniform float uDetail;
uniform float uEmissive;     // > 0: unlit additive pass (light pools / beams / cones baked in the vertex colour), fog-faded
uniform int uBakedMap;       // classic BSP surfaces contain their own illumination
#ifdef F_WEAPON_MATERIAL
uniform int uCamoAlbedo;
#endif
out vec4 frag;

float ign(vec2 p){ return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

// rotated poisson PCF on a hardware-compare shadow map (each tap is already a 2x2 bilinear PCF).
// NOTE: keep this exact structure (early returns, loop at function level, no temporaries around it): restructuring it into if/else with a
// result variable made the Intel UHD compiler generate a ~20 % slower scene shader.
#include "foliage_shadow_filter.glsl"

#ifdef F_NORMAL
// bump mapping without explicit tangents (uses screen-space derivatives)
vec3 perturbNormal(vec3 N, vec2 uv){
    if(uUseNormal == 0) return N;
    vec3 nm = texture(uNormalMap, uv).xyz * 2.0 - 1.0;
    nm.xy *= 0.75;
    vec3 dp1 = dFdx(vWorld);
    vec3 dp2 = dFdy(vWorld);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T,T), dot(B,B)) + 1e-8);
    return normalize(mat3(T * invmax, B * invmax, N) * nm);
}
#endif

vec3 acesTM(vec3 x){
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

#if defined(F_NORMAL) && !defined(F_LEGACY_ONLY)
#include "pbr.glsl"
#endif

void main(){
    vec3 vd = uViewPos - vWorld;
    float camDist = length(vd);
    if(uThermal == 1){
        // Render heat on the actual visible surfaces, never as a wall-penetrating
        // outline. A stable directional relief preserves roofs, stairs and cover.
        vec3 n = normalize(vNormal);
        vec3 a = max(uBaseColor * vColor, vec3(0.0));
        if(uUseTex == 1) a *= texture(uTex, vUV).rgb;
        float luma = clamp(dot(a, vec3(.2126,.7152,.0722)), 0.0, 1.0);
        float relief = .48 + .30 * max(dot(n, normalize(vec3(.35,.85,.4))), 0.0);
        float heightShade = .92 + .08 * smoothstep(0.0, 10.0, vWorld.y);
        vec3 cold = mix(vec3(.024,.039,.054), vec3(.16,.205,.235), luma) * relief * heightShade;
        float rim = 1.0 - abs(dot(n, vd / max(camDist, .001)));
        vec3 hot = mix(vec3(.85,.018,.008), vec3(1.8,.16,.025), .28+.52*max(n.y,0.0)+.20*rim);
        vec3 sensor = mix(cold, hot, clamp(uHeat,0.0,1.0));
        if(uEmissive > 0.0) sensor += vec3(.32,.025,.008) * min(uEmissive,2.0);
        if(uTonemap == 1) sensor=pow(acesTM(sensor*1.15),vec3(.4545));
        frag=vec4(sensor,1.0);
        return;
    }
    if(uEmissive > 0.0){
        float efd = camDist * uFogDensity * 0.60;
        float efog = uFaceGlow == 1 ? 0.0 : clamp(1.0 - exp(-efd * efd), 0.0, uFogMax);
        frag = vec4(uBaseColor * vColor * (uEmissive * (1.0 - efog)), 1.0);
        return;
    }
#ifdef F_PBR_ONLY
    frag=vec4(shadePbr(camDist,vd),1.0);
    return;
#else
#if defined(F_NORMAL) && !defined(F_LEGACY_ONLY)
    if(uPhysicalMaterial == 1){ frag=vec4(shadePbr(camDist,vd),1.0); return; }
#endif
    vec2 uv = vUV;
    float ao = 1.0;
    float rough = clamp(uRoughness, 0.08, 1.0);
    bool matteCloth = uFaceProjection == 1 || (uClothAtlas == 1 && uv.x < 0.5 && uv.y > 0.68);
    if(matteCloth) rough = 0.98;
    vec3 Ng = normalize(vNormal);
    vec3 N = Ng;
#ifdef F_NORMAL
    if(uUseRough == 1){
        rough = clamp(texture(uRoughMap, uv).r, 0.08, 1.0);
    }
    if(uUseNormal == 1){
        ao = 0.45 + 0.55 * texture(uNormalMap, uv).a;
    }
    if(camDist < uNormalDist) N = perturbNormal(Ng, uv);
#endif
    vec3 albedo = uBaseColor * vColor;
#ifdef F_OPSURF
    if(uOperatorSurface > 0){
        // Fine material variation is shaded on the mesh, including its modeled facial planes.
        float grain = fract(sin(dot(floor(vWorld * 950.0), vec3(127.1,311.7,74.7))) * 43758.5453);
        if(uOperatorSurface == 1){
            albedo *= 0.96 + 0.08 * grain;
            rough = clamp(rough + (grain-0.5)*0.08, 0.5, 0.95);
        } else {
            float weave = sin(vUV.x*620.0)*sin(vUV.y*620.0);
            albedo *= 0.91 + 0.07*grain + 0.035*weave;
            rough = 0.90;
        }
    }
#endif
    if(uUseTex == 1){
        vec3 tx = texture(uTex, uv).rgb;
#ifdef F_OPSURF
        if(uOperatorSurface == 2) tx=vec3(0.50+dot(tx,vec3(.2126,.7152,.0722))*.95);
#endif
        albedo *= tx;
        if(uFaceProjection == 1) albedo = uBaseColor * mix(texture(uTex,vec2(.40+.15*uv.x,.06+.18*uv.y)).rgb,tx,smoothstep(0.0,1.0,vColor.r));
#ifdef F_NORMAL
        if(uDetail > 0.0 && camDist < uDetailDist){
            // micro-detail break-up so large flat faces stop reading as plastic
            vec2 duv = uv * 27.0;
            float d = texture(uTex, duv).g + texture(uTex, duv * 2.13 + 0.37).r;
            albedo *= (1.0 - uDetail * 0.20) + d * uDetail * 0.20;
            // very low-frequency tint wobble kills visible tiling
            float lf = texture(uTex, uv * 0.071 + 0.13).g;
            albedo *= 0.88 + 0.24 * lf;
        }
#endif
    }
    if(uBakedMap == 1){
        // Keep the source palette and baked shadows. The HDR post pipeline
        // expects linear values; its final gamma conversion restores these.
        frag = vec4(uTonemap == 1 ? albedo : pow(albedo,vec3(2.2)),1.0);
        return;
    }
    // fake contact occlusion: vertical surfaces darken toward the ground
    float vert = 1.0 - abs(Ng.y);
    albedo *= mix(1.0, mix(0.62, 1.0, smoothstep(0.0, 1.7, vWorld.y)), vert);

    vec3 V = vd / max(camDist, 1e-4);
    vec3 L = uLightDir;
    float ndlRaw = dot(N, L);
    float ndl = max(ndlRaw, 0.0);
    float sh = shadowCalc(vWorld, Ng, camDist);
    // do not light faces that point away from the sun in geometry even if the bump normal disagrees
    float geoFacing = smoothstep(0.0, 0.12, dot(Ng, L));
    float sunTerm = ndl * sh * geoFacing;

    // hemisphere ambient: cool sky from above, warm ground bounce from below
    float up = N.y * 0.5 + 0.5;
    vec3 skyAmb = uAmbient * vec3(0.98, 1.01, 1.06) * 1.10;
    vec3 grdAmb = uAmbient * vec3(1.04, 1.00, 0.93) * 0.55;
    vec3 hemi = mix(grdAmb, skyAmb, up);
    // warm sun bounce filling the side opposite the sun
    hemi += uLightColor * 0.065 * max(dot(N, uBounceDir), 0.0) * vec3(1.0, 0.95, 0.86);

    vec3 col = albedo * (hemi * ao + uLightColor * sunTerm);

    // ---- specular: normalised blinn-phong + fresnel, plus cheap sky reflection
    float gloss = 1.0 - rough;
    float F0 = 0.035 + uSpecular * 0.80;
    if(matteCloth) F0 = 0.006;
    vec3 H = normalize(L + V);
    float ndh = max(dot(N, H), 0.0);
    float vdh = max(dot(V, H), 0.0);
    float ndv = max(dot(N, V), 0.0);
    float expo = mix(260.0, 6.0, rough);
    float D = pow(ndh, expo) * (expo + 8.0) * 0.0398;
    float f1 = 1.0 - vdh; float f2 = f1 * f1;
    float Fh = F0 + (1.0 - F0) * (f2 * f2 * f1);
    col += uLightColor * D * Fh * 0.30 * sunTerm * (0.35 + gloss);
    vec3 R = reflect(-V, N);
    float g1 = 1.0 - ndv; float g2 = g1 * g1;
    float Fv = F0 + (1.0 - F0) * (g2 * g2 * g1);
    float rs = smoothstep(-0.15, 0.55, R.y);
    float rl = max(dot(R, L), 0.0);
    float r2 = rl * rl, r4 = r2 * r2, r8 = r4 * r4, r16 = r8 * r8;
    float sunGlint = r16 * r8;                       // ^24
    vec3 env = mix(grdAmb * 1.6, skyAmb * 1.9 + uFogColor * 0.35, rs) + uLightColor * sunGlint * 0.45 * sh;
    col += env * Fv * gloss * gloss * ao * 1.2 * (0.4 + 1.2 * uSpecular);

#ifdef F_LIGHTS
    if(uSpotI > 0.0){      // flashlight cone: soft edge, hot centre, inverse-square-ish falloff
        vec3 sdv = uSpotPos - vWorld;
        float sdist = length(sdv);
        vec3 Ls = sdv / max(sdist, 0.001);
        float cd = dot(-Ls, uSpotDir);
        float cone = smoothstep(.84,.955,cd);
        if(cone > 0.0){
            float satt = clamp(1.6 - sdist / 28.0, 0.0, 1.0) / (1.0 + 0.045 * sdist * sdist);
            float nlS = max(dot(N, Ls), 0.0);
            vec3 fc = vec3(1.0, 0.93, 0.78);
            float core = 1.0 + 0.7 * smoothstep(0.972, 0.996, cd);
            col += albedo * fc * (nlS * 0.85 + 0.15) * cone * core * satt * uSpotI * 4.2 * ao;
            vec3 Hs = normalize(Ls + V);
            col += fc * pow(max(dot(N, Hs), 0.0), mix(80.0, 10.0, rough)) * cone * satt * uSpotI * (matteCloth ? 0.008 : 0.3 + gloss * 0.5);
        }
    }
    for(int i=0; i<uPointCount; i++){
        vec3 d = uPointPos[i].xyz - vWorld;
        float dist = length(d);
        float r = uPointPos[i].w;
        float att = clamp(1.0 - dist / r, 0.0, 1.0);
        att *= att;
        if(att <= 0.0) continue;
        vec3 Lp = d / max(dist, 0.001);
        float nl = max(dot(N, Lp), 0.0);
        col += albedo * uPointColor[i] * nl * att * 1.5 * ao;
        vec3 Hp = normalize(Lp + V);
        col += uPointColor[i] * pow(max(dot(N,Hp),0.0), mix(90.0, 8.0, rough)) * att * F0 * (0.25 + gloss * 0.75);
    }
#endif

    // ---- distance fog (light), with a little forward scatter toward the sun
    float fd = camDist * uFogDensity * 0.60;
    float fog = 1.0 - exp(-fd * fd);
    float sa = max(dot(-V, L), 0.0);
    float sa2 = sa * sa;
    float sunAmt = sa2 * sa2 * sa;                   // ^5
    vec3 fogCol = uFogColor + uLightColor * 0.10 * sunAmt;
    col = mix(col, fogCol, clamp(fog, 0.0, uFogMax));

    float fa = 1.0;
#ifdef F_OPSURF
    if(uFaceMask == 1){
        vec2 lc = fract(uv * vec2(5.0, 4.0));
        float rr = length((lc - vec2(0.5)) * 2.0);
        fa = 1.0 - smoothstep(0.70, 0.96, rr);
        if(fa < 0.02) discard;
    }
#endif
    if(uTonemap == 1){
        col = acesTM(col * 1.15);
        col = pow(max(col, 0.0), vec3(0.4545));
    } else {
        col = max(col, 0.0);
    }
    frag = vec4(col, fa);
#endif
}
