#pragma once

static const char* SCENE_VS = R"(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
layout(location=3) in vec3 aColor;
layout(location=4) in vec4 aTangent;
layout(location=5) in float aBakedAO;
layout(location=8) in vec4 aInst0;
layout(location=9) in vec4 aInst1;
layout(location=10) in vec4 aInst2;
layout(location=11) in vec4 aInst3;
uniform mat4 uVP;
uniform mat4 uModel;
uniform int uInstanced;   // Phase 7 enemy merge: instance matrix at 8..11
uniform int uPhysicalMaterial;
out vec3 vWorld;
out vec3 vNormal;
out vec2 vUV;
out vec3 vColor;
out vec4 vTangent;
out float vAmbientAO;
invariant gl_Position;   // must match SHADOW_VS exactly: the depth pre-pass relies on identical depth values
void main(){
    mat4 model = uInstanced != 0 ? mat4(aInst0, aInst1, aInst2, aInst3) : uModel;
    vec4 wp = model * vec4(aPos, 1.0);
    vWorld = wp.xyz;
    // inverse-transpose for rotation * non-uniform scale (keeps squashed spheres lit correctly)
    mat3 m3 = mat3(model);
    vec3 s2 = max(vec3(dot(m3[0],m3[0]), dot(m3[1],m3[1]), dot(m3[2],m3[2])), vec3(1e-8));
    vNormal = m3 * (aNormal / s2);
    vUV = aUV;
#ifdef F_PBR_VERTEX
    vAmbientAO = aBakedAO > 0.0 ? aBakedAO : 1.0;
    vColor = pow(max(aColor / vAmbientAO,vec3(0.0)),vec3(2.2));
    vTangent = vec4(m3*aTangent.xyz,aTangent.w*sign(determinant(m3)));
#else
    vColor = aColor;
    vAmbientAO = 1.0;
    vTangent = vec4(0.0);
#endif
    gl_Position = uVP * wp;
}
)";

static const char* SCENE_FS = R"(#version 330 core
// Variants: compileShaders() inserts #defines after this line.
//   F_NORMAL  world meshes: normal / roughness maps + micro detail      F_OPSURF  characters: skin / fabric break-up + face mask
//   F_LIGHTS  point lights + flashlight cone (dark maps only)
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUV;
in vec3 vColor;
uniform sampler2D uTex;
uniform sampler2DShadow uShadowMap;
uniform sampler2D uNormalMap;
uniform sampler2D uRoughMap;
uniform int uUseTex;
uniform int uUseNormal;
uniform int uUseRough;
uniform int uShadowOn;
uniform int uTonemap;
uniform int uThermal;       // aerial sensor, rendered with ordinary depth occlusion
uniform float uHeat;        // 0 cold world / corpse, 1 living body
uniform int uFaceMask;
uniform vec3 uBaseColor;
uniform vec3 uLightDir;      // normalised on the CPU
uniform vec3 uBounceDir;     // normalised on the CPU: normalize(-L.x, 0.15, -L.z)
uniform vec3 uLightColor;
uniform vec3 uAmbient;
uniform vec3 uViewPos;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uFogMax=.88; // Infection can fully hide geometry beyond its sight range.
uniform mat4 uShadowVP;
uniform float uShadowTexel;  // 1 / shadow map size
uniform float uShadowSpan;   // world metres across the shadow map (116 default / camera-fit span)
uniform float uShadowFit;    // 1: camera-fit shadow box (soften the box edge)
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
uniform int uShadowTaps;
uniform int uPointCount;
uniform vec4 uPointPos[12];
uniform vec3 uPointColor[12];
uniform float uEmissive;     // > 0: unlit additive pass (light pools / beams / cones baked in the vertex colour), fog-faded
uniform int uBakedMap;       // classic BSP surfaces contain their own illumination
uniform vec3 uSpotPos;       // flashlight: one cheap cone light (no shadow); uSpotI = 0 means off
uniform vec3 uSpotDir;
uniform float uSpotI,uSpotRange;
out vec4 frag;

float ign(vec2 p){ return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

// rotated poisson PCF on a hardware-compare shadow map (each tap is already a 2x2 bilinear PCF).
// NOTE: keep this exact structure (early returns, loop at function level, no temporaries around it): restructuring it into if/else with a
// result variable made the Intel UHD compiler generate a ~20 % slower scene shader.
float shadowCalc(vec3 wp, vec3 n, float camD){
    if(uShadowOn == 0) return 1.0;
    float ndl = clamp(dot(n, uLightDir), 0.0, 1.0);
    if(ndl <= 0.0) return 0.0;   // facing away from the sun: already unlit, skip the lookup
    float ts = uShadowTexel;
    float texelWorld = uShadowSpan * ts;
    // normal-offset bias: push the lookup off the surface in proportion to the texel footprint
    vec3 off = n * texelWorld * (1.1 + 2.4 * (1.0 - ndl));
    vec3 p = (uShadowVP * vec4(wp + off, 1.0)).xyz * 0.5 + 0.5;
    if(p.x < 0.002 || p.x > 0.998 || p.y < 0.002 || p.y > 0.998 || p.z > 1.0) return 1.0;
    float bias = 0.00018 + 0.00045 * (1.0 - ndl);
    float z = p.z - bias;
    // camera-fit box: fade the shadow out towards the box edge instead of a hard cut
    vec2 e2 = abs(p.xy * 2.0 - 1.0);
    float edge = uShadowFit * smoothstep(0.80, 0.98, max(e2.x, e2.y));
    const vec2 pd[12] = vec2[](
        vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696,  0.457), vec2(-0.203,  0.621),
        vec2( 0.962, -0.195), vec2( 0.473, -0.480), vec2( 0.519,  0.767), vec2( 0.185, -0.893),
        vec2( 0.507,  0.064), vec2( 0.896,  0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));
    float ang = ign(gl_FragCoord.xy) * 6.2831853;
    float cs = cos(ang), sn = sin(ang);
    mat2 rot = mat2(cs, sn, -sn, cs);
    float rad = 1.55;
    // fewer taps on lower quality and for distant pixels (shadow detail is invisible there)
    int taps = uShadowTaps;
    if(camD > uShadowLod.y) taps = min(taps, 2);
    else if(camD > uShadowLod.x) taps = min(taps, 5);
    if(taps <= 1) return mix(texture(uShadowMap, vec3(p.xy, z)), 1.0, edge);
    float sum = 0.0;
    for(int i = 0; i < taps; i++){
        vec2 o = rot * pd[i] * rad * ts;
        sum += texture(uShadowMap, vec3(p.xy + o, z));
    }
    return mix(sum / float(taps), 1.0, edge);
}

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
    vec2 uv = vUV;
    float ao = 1.0;
    float rough = clamp(uRoughness, 0.08, 1.0);
    bool matteCloth = uFaceProjection > 0 || (uClothAtlas == 1 && uv.x < 0.5 && uv.y > 0.68);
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
}
)";

static const char* SHADOW_VS = R"(#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uVP;
uniform mat4 uModel;
invariant gl_Position;
void main(){ vec4 wp = uModel * vec4(aPos, 1.0); gl_Position = uVP * wp; }
)";

static const char* SHADOW_FS = R"(#version 330 core
void main(){}
)";

static const char* VM_FS = R"(#version 330 core
in vec3 vWorld;
in vec3 vNormal;
in vec2 vUV;
in vec3 vColor;
uniform sampler2D uTex;
uniform sampler2D uNormalMap;
uniform sampler2D uRoughMap;
uniform int uUseTex;
uniform int uUseNormal;
uniform int uUseRough;    // 0 retains scalar weapon materials; 1 uses operator textile/leather roughness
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
uniform vec3 uGlassCam;
out vec4 frag;

// Operator materials use four padded atlas quadrants. Repeat the actual source
// microdetail inside its own island, at clothing scale, without crossing into
// neighboring materials. Explicit derivatives prevent fract() seams from
// selecting a coarse mip. Other weapon materials retain their existing UVs.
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
    if(uGlass == 1){
        float facing = abs(dot(normalize(vNormal), normalize(uGlassCam-vWorld)));
        float edge = pow(1.0 - facing, 4.0);
        vec3 glass = mix(vec3(0.20, 0.48, 0.54), vec3(0.65, 0.82, 0.88), edge)*max(vColor,vec3(0));
        if(uTonemap == 1) glass = pow(glass, vec3(0.4545));
        frag = vec4(glass, 0.045 + edge * 0.12);
        return;
    }
    float ao = 1.0;
    if(uUseNormal == 1) ao = 0.55 + 0.45 * sampleViewSurface(uNormalMap, vUV).a;
    vec3 N = perturbNormal(normalize(vNormal), vUV);
    vec3 V = normalize(-vWorld);
    vec3 albedo = uBaseColor * vColor;
    float sm = 1.0;                       // specular / metal mask (albedo alpha of the handgun textures, 1 elsewhere)
    if(uUseTex == 1){
        vec4 tx = sampleViewSurface(uTex, vUV);
        // Generated image albedo is encoded sRGB; normal and roughness maps
        // contain linear data. Decode only these hand materials before light.
        albedo *= uUseRough == 1 ? viewSurfaceLinear(tx.rgb) : tx.rgb;
        sm = tx.a;
    }
    albedo *= mix(1.0, ao, 0.85);
    vec3 L = normalize(vec3(0.35, 0.80, 0.30));
    float ndl = max(dot(N,L), 0.0);
    vec3 skyA = vec3(0.20, 0.23, 0.31);
    vec3 grdA = vec3(0.14, 0.12, 0.10);
    vec3 col = albedo * (mix(grdA, skyA, N.y * 0.5 + 0.5) + vec3(1.10,0.94,0.76) * ndl * 1.0) * uLightScale;   // uLightScale: 1 by day, low at night / indoors
    vec3 H = normalize(L + V);
    float rough = uUseRough == 1 ? clamp(sampleViewSurface(uRoughMap, vUV).r, 0.08, 1.0) : uRough;
    // Sleeve fabric and glove leather share the atlas, but need distinct
    // highlights. Both reflect the scene light; neither emits a studio rim.
    bool operatorSurface = uUseRough == 1;
    bool sleeveCloth = operatorSurface && vUV.x < 0.5 && vUV.y >= 0.5;
    float expo = mix(220.0, 10.0, rough);
    float specular = pow(max(dot(N,H),0.0), expo) * (expo + 8.0) * 0.0398 * 0.14 * (0.3 + (1.0 - rough)) * sm;
    float highlight = operatorSurface ? (sleeveCloth ? 0.10 : 0.72) * ndl * uLightScale : mix(1.0,uLightScale,uBlackout);
    col += vec3(1.0,0.92,0.78) * specular * highlight;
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
    // Cloth retains a weak fiber sheen. Leather keeps a restrained neutral
    // grazing reflection controlled by its roughness map, so pads and seams
    // remain readable without the constant blue edge that looked like vinyl.
    if(operatorSurface) {
        vec3 grazing = sleeveCloth ? albedo * rough * 0.18
                                   : mix(grdA, skyA, N.y * 0.5 + 0.5) * (1.0 - rough) * 0.12;
        col += grazing * rim * uLightScale;
    } else col += vec3(0.32,0.40,0.58) * rim * 0.20 * mix(1.0,uLightScale,uBlackout);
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
)";

static const char* FULLSCREEN_VS = R"(#version 330 core
layout(location=0) in vec2 aPos;
out vec2 vUV;
void main(){ vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }
)";

static const char* BRIGHT_FS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uScene;
uniform vec2 uSrcScale;    // scene render rect / texture size (the scene target is allocated at the output size)
uniform vec2 uSrcTexel;    // 1 / texture size
uniform float uTap;        // tap offset in scene texels: 0.5 for a half-res target (2x2 box), 1.0 for quarter-res (4x4 box through bilinear)
uniform float uThreshold;
uniform float uKnee;
out vec4 frag;
void main(){
    // 4-tap box downsample (scene is full res, the first bloom level is half or quarter res) then soft-knee threshold
    vec2 uv = vUV * uSrcScale;
    vec2 t = uTap * uSrcTexel;
    vec3 c = texture(uScene, uv + vec2(-t.x, -t.y)).rgb + texture(uScene, uv + vec2(t.x, -t.y)).rgb
           + texture(uScene, uv + vec2(-t.x,  t.y)).rgb + texture(uScene, uv + vec2(t.x,  t.y)).rgb;
    c *= 0.25;
    c = min(c, vec3(24.0));
    float l = max(c.r, max(c.g, c.b));
    float soft = clamp(l - uThreshold + uKnee, 0.0, 2.0 * uKnee);
    soft = soft * soft / (4.0 * uKnee + 1e-4);
    float contrib = max(soft, l - uThreshold) / max(l, 1e-4);
    frag = vec4(c * contrib, 1.0);
}
)";

// dual-filter bloom (Bjorge): 5-tap downsample, 8-tap tent upsample; sources are sub-rects of larger targets, so taps are clamped to the rect
static const char* BLOOM_DOWN_FS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uSrcScale;    // source rect / source texture size
uniform vec2 uSrcTexel;    // 1 / source texture size
uniform vec2 uSrcMax;      // (rect - 0.5) / texture size
out vec4 frag;
vec3 tap(vec2 uv){ return texture(uTex, clamp(uv, 0.5 * uSrcTexel, uSrcMax)).rgb; }
void main(){
    vec2 uv = vUV * uSrcScale;
    vec2 o = uSrcTexel;
    vec3 s = tap(uv) * 4.0;
    s += tap(uv + vec2(-o.x, -o.y));
    s += tap(uv + vec2( o.x, -o.y));
    s += tap(uv + vec2(-o.x,  o.y));
    s += tap(uv + vec2( o.x,  o.y));
    frag = vec4(s * 0.125, 1.0);
}
)";

static const char* BLOOM_UP_FS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uSrcScale;
uniform vec2 uSrcTexel;
uniform vec2 uSrcMax;
uniform float uWeight;
out vec4 frag;
vec3 tap(vec2 uv){ return texture(uTex, clamp(uv, 0.5 * uSrcTexel, uSrcMax)).rgb; }
void main(){
    vec2 uv = vUV * uSrcScale;
    vec2 h = 0.5 * uSrcTexel;
    vec3 s = tap(uv + vec2(-2.0 * h.x, 0.0));
    s += tap(uv + vec2(-h.x,  h.y)) * 2.0;
    s += tap(uv + vec2(0.0,  2.0 * h.y));
    s += tap(uv + vec2( h.x,  h.y)) * 2.0;
    s += tap(uv + vec2( 2.0 * h.x, 0.0));
    s += tap(uv + vec2( h.x, -h.y)) * 2.0;
    s += tap(uv + vec2(0.0, -2.0 * h.y));
    s += tap(uv + vec2(-h.x, -h.y)) * 2.0;
    frag = vec4(s * (uWeight / 12.0), 1.0);
}
)";

// final upscale: bilinear fetch + contrast-adaptive sharpening (CAS / FSR1-RCAS style) on the already tonemapped render-resolution image
static const char* UPSCALE_FS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uScale;       // render rect / texture size
uniform vec2 uTexel;       // 1 / texture size
uniform vec2 uMax;         // (rect - 0.5) / texture size
uniform float uSharp;      // 0 = plain bilinear
out vec4 frag;
vec3 tap(vec2 uv){ return texture(uTex, clamp(uv, 0.5 * uTexel, uMax)).rgb; }
void main(){
    vec2 uv = vUV * uScale;
    vec3 c = tap(uv);
    vec3 n = tap(uv + vec2(0.0, -uTexel.y));
    vec3 s = tap(uv + vec2(0.0,  uTexel.y));
    vec3 w = tap(uv + vec2(-uTexel.x, 0.0));
    vec3 e = tap(uv + vec2( uTexel.x, 0.0));
    vec3 mn = min(min(min(n, s), min(w, e)), c);
    vec3 mx = max(max(max(n, s), max(w, e)), c);
    vec3 amp = sqrt(clamp(min(mn, 1.0 - mx) / max(mx, vec3(1e-3)), 0.0, 1.0));
    // Bound the negative neighbour weight to [-1/5, 0]. Multiplying amp
    // directly by strength lets 1 + 4*wgt cross zero on ordinary midtones,
    // producing coloured poles when resolution changes enable this pass.
    float strength = clamp(uSharp, 0.0, 1.0);
    vec3 wgt = -amp * strength / (8.0 - 3.0 * strength);
    vec3 col = (c + (n + s + w + e) * wgt) / (1.0 + 4.0 * wgt);
    frag = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)";

static const char* COMPOSITE_FS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform float uBloomAmount;
uniform float uExposure;
uniform float uTime;
uniform float uVignette;
uniform float uGrain;
uniform float uFxaa;      // 1 = FXAA on
uniform vec3 uGradeTint;
uniform vec2 uTexel;      // one scene texel in render-rect uv units (1 / render size)
uniform vec2 uSceneScale; // render rect / scene texture size (the scene target is allocated at the output size)
uniform vec2 uSceneMax;   // (render rect - 0.5) / scene texture size: taps never leave the rendered area
uniform vec2 uBloomScale; // bloom level-0 rect / texture size
uniform float uSat;
uniform float uContrast;
uniform float uSharp;     // contrast-adaptive sharpening of the (upscaled) image, taken from the FXAA neighbourhood: no extra pass or fetch
out vec4 frag;

vec3 aces(vec3 x){
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}
float luma(vec3 c){ return dot(c, vec3(0.299, 0.587, 0.114)); }

vec3 gBloom;   // bloom contribution at the pixel centre (smooth, reused for every FXAA tap)

vec3 sceneTap(vec2 uv){ return textureLod(uScene, min(uv * uSceneScale, uSceneMax), 0.0).rgb; }

// HDR -> graded display-referred (gamma space) colour
vec3 fetch(vec2 uv){
    vec3 c = sceneTap(uv) + gBloom;
    c *= uExposure * uGradeTint;
    c = aces(c);
    float l = luma(c);
    c = mix(vec3(l), c, uSat);
    c = clamp(c, 0.0, 1.0);
    c = mix(c, c * c * (3.0 - 2.0 * c), uContrast);
    c *= mix(vec3(0.965, 0.99, 1.04), vec3(1.04, 1.0, 0.95), smoothstep(0.15, 0.75, l));
    return pow(clamp(c, 0.0, 1.0), vec3(0.4545));
}

// cheap perceptual luma used only for edge detection / edge search (no colour grade, no pow)
float lfetch(vec2 uv){
    vec3 c = (sceneTap(uv) + gBloom) * uExposure;
    float l = dot(c, vec3(0.299, 0.587, 0.114));
    l = l * (2.51 * l + 0.03) / (l * (2.43 * l + 0.59) + 0.14);
    return sqrt(clamp(l, 0.0, 1.0));
}

vec3 fxaa(vec2 uv){
    float lM = lfetch(uv);
    float lN = lfetch(uv + vec2( 0.0, -1.0) * uTexel);
    float lS = lfetch(uv + vec2( 0.0,  1.0) * uTexel);
    float lW = lfetch(uv + vec2(-1.0,  0.0) * uTexel);
    float lE = lfetch(uv + vec2( 1.0,  0.0) * uTexel);
    float lMin = min(lM, min(min(lN, lS), min(lW, lE)));
    float lMax = max(lM, max(max(lN, lS), max(lW, lE)));
    float range = lMax - lMin;
    float sharpD = (lM - 0.25 * (lN + lS + lW + lE)) * uSharp * (1.0 - smoothstep(0.15, 0.50, range));
    if(range < max(0.0312, lMax * 0.125)) return clamp(fetch(uv) + sharpD, 0.0, 1.0);
    float lNW = lfetch(uv + vec2(-1.0, -1.0) * uTexel);
    float lNE = lfetch(uv + vec2( 1.0, -1.0) * uTexel);
    float lSW = lfetch(uv + vec2(-1.0,  1.0) * uTexel);
    float lSE = lfetch(uv + vec2( 1.0,  1.0) * uTexel);
    float edgeH = abs(-2.0 * lW + (lNW + lSW)) + abs(-2.0 * lM + (lN + lS)) * 2.0 + abs(-2.0 * lE + (lNE + lSE));
    float edgeV = abs(-2.0 * lN + (lNW + lNE)) + abs(-2.0 * lM + (lW + lE)) * 2.0 + abs(-2.0 * lS + (lSW + lSE));
    bool horz = edgeH >= edgeV;
    float l1 = horz ? lN : lW;
    float l2 = horz ? lS : lE;
    float g1 = l1 - lM, g2 = l2 - lM;
    bool is1 = abs(g1) >= abs(g2);
    float gradScaled = 0.25 * max(abs(g1), abs(g2));
    float stepLen = horz ? uTexel.y : uTexel.x;
    float lAvg;
    if(is1){ stepLen = -stepLen; lAvg = 0.5 * (l1 + lM); } else { lAvg = 0.5 * (l2 + lM); }
    vec2 cuv = uv;
    if(horz) cuv.y += stepLen * 0.5; else cuv.x += stepLen * 0.5;
    vec2 off = horz ? vec2(uTexel.x, 0.0) : vec2(0.0, uTexel.y);
    vec2 uv1 = cuv - off, uv2 = cuv + off;
    float e1 = lfetch(uv1) - lAvg;
    float e2 = lfetch(uv2) - lAvg;
    bool r1 = abs(e1) >= gradScaled, r2 = abs(e2) >= gradScaled;
    if(!r1) uv1 -= off;
    if(!r2) uv2 += off;
    if(!(r1 && r2)){
        for(int i = 2; i < 9; i++){
            if(!r1) e1 = lfetch(uv1) - lAvg;
            if(!r2) e2 = lfetch(uv2) - lAvg;
            r1 = abs(e1) >= gradScaled;
            r2 = abs(e2) >= gradScaled;
            float spd = (i < 5) ? 1.0 : (i < 7 ? 1.6 : 2.5);
            if(!r1) uv1 -= off * spd;
            if(!r2) uv2 += off * spd;
            if(r1 && r2) break;
        }
    }
    float d1 = horz ? (uv.x - uv1.x) : (uv.y - uv1.y);
    float d2 = horz ? (uv2.x - uv.x) : (uv2.y - uv.y);
    bool dir1 = d1 < d2;
    float dFin = min(d1, d2);
    float span = d1 + d2;
    float pixOff = -dFin / span + 0.5;
    bool mSmaller = lM < lAvg;
    bool correct = ((dir1 ? e1 : e2) < 0.0) != mSmaller;
    float finalOff = correct ? pixOff : 0.0;
    float lAll = (2.0 * (lN + lS + lW + lE) + lNW + lNE + lSW + lSE) * (1.0 / 12.0);
    float sub1 = clamp(abs(lAll - lM) / range, 0.0, 1.0);
    float sub2 = (-2.0 * sub1 + 3.0) * sub1 * sub1;
    finalOff = max(finalOff, sub2 * sub2 * 0.75);
    vec2 fuv = uv;
    if(horz) fuv.y += finalOff * stepLen; else fuv.x += finalOff * stepLen;
    return clamp(fetch(fuv) + sharpD, 0.0, 1.0);
}

void main(){
    gBloom = texture(uBloom, vUV * uBloomScale).rgb * uBloomAmount;
    vec3 c = (uFxaa > 0.5) ? fxaa(vUV) : fetch(vUV);
    float vig = smoothstep(1.28, 0.28, length(vUV - 0.5) * 1.55);
    c *= mix(1.0, vig, uVignette);
    // triangular dither (kills banding in the sky gradient) + optional film grain
    vec2 gp = gl_FragCoord.xy;
    float n1 = fract(sin(dot(gp + uTime * 17.0, vec2(12.9898, 78.233))) * 43758.5453);
    float n2 = fract(sin(dot(gp + 7.7 + uTime * 11.0, vec2(39.3468, 11.135))) * 24634.6345);
    c += (n1 + n2 - 1.0) * (1.2 / 255.0 + uGrain);
    frag = vec4(c, 1.0);
}
)";

static const char* SKY_VS = R"(#version 330 core
layout(location=0) in vec2 aPos;
out vec2 vNDC;
void main(){ vNDC = aPos; gl_Position = vec4(aPos, 1.0, 1.0); }
)";

static const char* SKY_FS = R"(#version 330 core
in vec2 vNDC;
uniform vec3 uCamRight;
uniform vec3 uCamUp;
uniform vec3 uCamForward;
uniform float uTanHalfFov;
uniform float uAspect;
uniform float uTime;
uniform vec3 uSunDir;
uniform int uTonemap;
uniform float uNight;
uniform float uKingdom;
uniform float uBlackout;
uniform int uThermal;
uniform int uClassic;
uniform sampler2D uClassicSky;
out vec4 frag;

float hash21(vec2 p){
    p = fract(p * vec2(123.34, 345.45));
    p += dot(p, p + 34.345);
    return fract(p.x * p.y);
}
float nz2(vec2 p){
    vec2 i = floor(p), f = fract(p);
    f = f*f*(3.0-2.0*f);
    float a = hash21(i);
    float b = hash21(i + vec2(1,0));
    float c = hash21(i + vec2(0,1));
    float d = hash21(i + vec2(1,1));
    return mix(mix(a,b,f.x), mix(c,d,f.x), f.y);
}
float fb2(vec2 p){
    float s = 0.0, a = 0.5;
    for(int i=0;i<4;i++){ s += nz2(p)*a; p = p * 2.03 + vec2(1.7, 9.2); a *= 0.5; }
    return s;
}
vec3 acesTM(vec3 x){
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// palette keyed on sun elevation: 0.30 golden afternoon, 0.58 hot clear day, 0.80 cool bright morning
void palette(float e, out vec3 hor, out vec3 mid, out vec3 zen, out vec3 sunTint){
    vec3 hA = vec3(0.80, 0.52, 0.34), mA = vec3(0.36, 0.40, 0.58), zA = vec3(0.08, 0.17, 0.44), sA = vec3(1.00, 0.70, 0.42);
    vec3 hB = vec3(0.82, 0.70, 0.52), mB = vec3(0.40, 0.56, 0.80), zB = vec3(0.10, 0.27, 0.66), sB = vec3(1.00, 0.88, 0.66);
    vec3 hC = vec3(0.58, 0.68, 0.78), mC = vec3(0.34, 0.50, 0.72), zC = vec3(0.12, 0.26, 0.56), sC = vec3(1.00, 0.95, 0.85);
    float kb = smoothstep(0.30, 0.58, e);
    float kc = smoothstep(0.58, 0.80, e);
    hor = mix(mix(hA, hB, kb), hC, kc);
    mid = mix(mix(mA, mB, kb), mC, kc);
    zen = mix(mix(zA, zB, kb), zC, kc);
    sunTint = mix(mix(sA, sB, kb), sC, kc);
}

// ---- night variant (uNight > 0.5): dark blue gradient, stars, a moon at uSunDir, thin moonlit clouds
float hash31(vec3 p){ return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
vec3 nightSky(vec3 ray){
    vec3 horN = vec3(0.050, 0.072, 0.130), midN = vec3(0.018, 0.032, 0.078), zenN = vec3(0.004, 0.009, 0.032);
    float h = max(ray.y, 0.0);
    vec3 col = mix(horN, midN, smoothstep(0.0, 0.30, h));
    col = mix(col, zenN, smoothstep(0.18, 0.95, pow(h, 0.8)));
    float md = max(dot(ray, uSunDir), 0.0);
    col += vec3(0.10, 0.15, 0.28) * pow(md, 8.0) * 0.5 + vec3(0.30, 0.38, 0.55) * pow(md, 120.0) * 0.45;   // moon glow
    // stars: jittered point per cell of a 3D grid over the sphere, twinkling
    vec3 q = ray * 72.0;
    vec3 id = floor(q);
    vec3 f = fract(q) - 0.5;
    float hs = hash31(id);
    if(hs > 0.962){
        vec3 jit = vec3(hash31(id + 3.1), hash31(id + 7.7), hash31(id + 11.3)) - 0.5;
        float d = length(f - jit * 0.55);
        float tw = 0.65 + 0.35 * sin(uTime * (1.5 + 3.0 * hash31(id + 5.0)) + hs * 60.0);
        float br = 0.5 + 2.4 * pow((hs - 0.962) / 0.038, 3.0);
        vec3 sc = mix(vec3(0.75, 0.85, 1.0), vec3(1.0, 0.92, 0.80), hash31(id + 9.0));
        col += sc * br * tw * smoothstep(0.13, 0.0, d) * smoothstep(0.02, 0.28, ray.y);
    }
    // thin clouds, lit from the moon side
    if(ray.y > 0.015){
        vec2 cp = ray.xz / (ray.y + 0.20) * 1.15 + vec2(uTime * 0.010, uTime * 0.003);
        float d = fb2(cp * 1.25);
        float cov = smoothstep(0.56, 0.80, d);
        {      // (a cov>0 branch here miscompiled on Intel UHD: polygonal cloud artefacts, so both noise evaluations stay unconditional)
            float d2 = fb2((cp + uSunDir.xz * 0.12) * 1.25);
            float light = clamp(0.55 + (d - d2) * 5.0, 0.0, 1.0);
            vec3 cc = mix(vec3(0.020, 0.030, 0.062), vec3(0.14, 0.18, 0.30), light) + vec3(0.25, 0.30, 0.45) * pow(md, 14.0) * 0.5;
            col = mix(col, cc, cov * smoothstep(0.015, 0.22, ray.y) * 0.85);
        }
    }
    // moon disc with faint maria (HDR so bloom lifts it)
    if(md > 0.99890){
        vec3 up0 = abs(uSunDir.y) > 0.95 ? vec3(1, 0, 0) : vec3(0, 1, 0);
        vec3 mx = normalize(cross(uSunDir, up0));
        vec3 my = cross(mx, uSunDir);
        vec2 mp = vec2(dot(ray, mx), dot(ray, my)) * 380.0;
        float mar = fb2(mp * 1.6 + 4.0);
        float disc = smoothstep(0.99890, 0.99915, md);
        vec3 mc = mix(vec3(0.62, 0.68, 0.80), vec3(1.0, 0.98, 0.92), smoothstep(0.35, 0.65, mar)) * 2.6;
        col = mix(col, mc, disc);
    }
    return mix(horN, col, smoothstep(-0.02, 0.025, ray.y));
}

vec3 blackoutSky(vec3 daylight,vec3 ray){
    // A nearly black, cool horizon gives roofs a subtle outline. No artificial
    // sun, moon or weather flash survives the blackout transition.
    vec3 dark=mix(vec3(.002,.0035,.006),vec3(.0005,.001,.0025),smoothstep(0.0,.75,max(ray.y,0.0)));
    return mix(daylight,dark,clamp(uBlackout,0.0,1.0));
}

void main(){
    vec3 ray = normalize(uCamForward + uCamRight * vNDC.x * uTanHalfFov * uAspect + uCamUp * vNDC.y * uTanHalfFov);
    if(uThermal == 1){
        vec3 cold=mix(vec3(.008,.015,.024),vec3(.025,.042,.060),1.0-max(ray.y,0.0));
        frag=vec4(uTonemap==1?pow(acesTM(cold*1.15),vec3(.4545)):cold,1.0);return;
    }
    if(uClassic == 1){
        vec3 q=vec3(ray.x,-ray.z,ray.y),a=abs(q);
        vec2 st;float face;
        if(a.x>=a.y && a.x>=a.z){
            face=q.x>0.0?0.0:1.0;st=vec2(q.x>0.0?-q.y:q.y,q.z)/a.x;
        }else if(a.y>=a.z){
            face=q.y>0.0?2.0:3.0;st=vec2(q.y>0.0?q.x:-q.x,q.z)/a.y;
        }else{
            face=q.z>0.0?4.0:5.0;st=vec2(-q.y,q.z>0.0?-q.x:q.x)/a.z;
        }
        vec2 uv=vec2((face*260.0+2.0+(st.x*.5+.5)*256.0)/1560.0,(2.0+(.5-st.y*.5)*256.0)/260.0);
        vec3 col=texture(uClassicSky,uv).rgb;
        frag=vec4(uTonemap==1?col:pow(col,vec3(2.2)),1.0);return;
    }
    if(uNight > 0.5){
        vec3 nc = nightSky(ray);
        if(uKingdom > 0.0){
            float h=max(ray.y,0.0);
            vec3 amber=mix(vec3(.32,.15,.055),vec3(.052,.021,.078),smoothstep(0.0,.65,h));
            float glow=max(0.0,dot(nc,vec3(.2126,.7152,.0722))-.025);
            amber+=vec3(1.0,.76,.36)*glow*.48;
            nc=mix(nc,amber,clamp(uKingdom,0.0,1.0));
        }
        nc=blackoutSky(nc,ray);
        if(uTonemap == 1) nc = pow(acesTM(nc * 1.15), vec3(0.4545));
        frag = vec4(max(nc, 0.0), 1.0);
        return;
    }
    vec3 hor, mid, zen, sunTint;
    palette(clamp(uSunDir.y, 0.0, 1.0), hor, mid, zen, sunTint);

    float h = max(ray.y, 0.0);
    vec3 col = mix(hor, mid, smoothstep(0.0, 0.30, h));
    col = mix(col, zen, smoothstep(0.18, 0.95, pow(h, 0.8)));
    // brighter / warmer sky dome toward the sun (Rayleigh-ish)
    float sd = max(dot(ray, uSunDir), 0.0);
    col += sunTint * pow(sd, 6.0) * 0.20 * (1.0 - 0.6 * h);

    // clouds on a high plane (only above the horizon)
    if(ray.y > 0.015){
        vec2 cp = ray.xz / (ray.y + 0.20) * 1.15 + vec2(uTime * 0.012, uTime * 0.004);
        float d = fb2(cp * 1.25);
        float cov = smoothstep(0.50, 0.74, d);
        {      // (a cov>0 branch here miscompiled on Intel UHD: polygonal cloud artefacts, so both noise evaluations stay unconditional)
            float d2 = fb2((cp + uSunDir.xz * 0.12) * 1.25);
            float light = clamp(0.62 + (d - d2) * 5.0, 0.0, 1.0);
            vec3 cLit = mix(vec3(1.0), sunTint, 0.55) * 1.05;
            vec3 cShade = mix(zen * 1.9 + vec3(0.18), hor, 0.35);
            vec3 cc = mix(cShade, cLit, light);
            cc += sunTint * pow(sd, 10.0) * 0.55 * (1.0 - cov * 0.5);   // silver lining near the sun
            float fade = smoothstep(0.015, 0.22, ray.y);
            col = mix(col, cc, cov * fade * 0.92);
        }
    }

    // sun: soft halo + core + hard disc (HDR so bloom picks it up)
    if(sd > 0.8){       // far from the sun these terms are < 1e-4: skip the transcendentals
        col += sunTint * pow(sd, 48.0) * 0.95;
        col += sunTint * pow(sd, 700.0) * 2.4;
        col += sunTint * 14.0 * smoothstep(0.99955, 0.99985, sd);
    }

    // below the horizon and the last sliver above it blend to the fog colour (== hor)
    col = mix(hor, col, smoothstep(-0.02, 0.025, ray.y));
    col = blackoutSky(col,ray);

    if(uTonemap == 1) col = pow(acesTM(col * 1.15), vec3(0.4545));
    frag = vec4(max(col, 0.0), 1.0);
}
)";
