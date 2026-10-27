#pragma once

static const char* SCENE_VS = R"(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
layout(location=3) in vec3 aColor;
uniform mat4 uVP;
uniform mat4 uModel;
out vec3 vWorld;
out vec3 vNormal;
out vec2 vUV;
out vec3 vColor;
invariant gl_Position;   // must match SHADOW_VS exactly: the depth pre-pass relies on identical depth values
void main(){
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorld = wp.xyz;
    // inverse-transpose for rotation * non-uniform scale (keeps squashed spheres lit correctly)
    mat3 m3 = mat3(uModel);
    vec3 s2 = max(vec3(dot(m3[0],m3[0]), dot(m3[1],m3[1]), dot(m3[2],m3[2])), vec3(1e-8));
    vNormal = m3 * (aNormal / s2);
    vUV = aUV;
    vColor = aColor;
    gl_Position = uVP * wp;
}
)";

static const char* SCENE_FS = R"(#version 330 core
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
uniform int uFaceMask;
uniform vec3 uBaseColor;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbient;
uniform vec3 uViewPos;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform mat4 uShadowVP;
uniform float uSpecular;
uniform float uRoughness;    // base roughness for untextured props and character material slots
uniform int uOperatorSurface; // 0 scene, 1 skin, 2 woven fabric, 3 webbing / leather
uniform float uDetail;
uniform int uShadowTaps;
uniform int uPointCount;
uniform vec4 uPointPos[12];
uniform vec3 uPointColor[12];
uniform float uEmissive;     // > 0: unlit additive pass (light pools / beams / cones baked in the vertex colour), fog-faded
uniform vec3 uSpotPos;       // flashlight: one cheap cone light (no shadow); uSpotI = 0 means off
uniform vec3 uSpotDir;
uniform float uSpotI;
out vec4 frag;

float ign(vec2 p){ return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

// 12-tap rotated poisson PCF on a hardware-compare shadow map (each tap is already a 2x2 bilinear PCF)
float shadowCalc(vec3 wp, vec3 n){
    if(uShadowOn == 0) return 1.0;
    float ndl = clamp(dot(n, uLightDir), 0.0, 1.0);
    if(ndl <= 0.0) return 0.0;   // facing away from the sun: already unlit, skip the lookup
    vec2 ts = 1.0 / vec2(textureSize(uShadowMap, 0));
    float texelWorld = 116.0 * ts.x;
    // normal-offset bias: push the lookup off the surface in proportion to the texel footprint
    vec3 off = n * texelWorld * (1.1 + 2.4 * (1.0 - ndl));
    vec3 p = (uShadowVP * vec4(wp + off, 1.0)).xyz * 0.5 + 0.5;
    if(p.x < 0.002 || p.x > 0.998 || p.y < 0.002 || p.y > 0.998 || p.z > 1.0) return 1.0;
    float bias = 0.00018 + 0.00045 * (1.0 - ndl);
    float z = p.z - bias;
    const vec2 pd[12] = vec2[](
        vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696,  0.457), vec2(-0.203,  0.621),
        vec2( 0.962, -0.195), vec2( 0.473, -0.480), vec2( 0.519,  0.767), vec2( 0.185, -0.893),
        vec2( 0.507,  0.064), vec2( 0.896,  0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));
    float ang = ign(gl_FragCoord.xy) * 6.2831853;
    float cs = cos(ang), sn = sin(ang);
    mat2 rot = mat2(cs, sn, -sn, cs);
    float rad = 1.55;
    // fewer taps on lower quality and for distant pixels (shadow detail is invisible there)
    float camD = length(uViewPos - wp);
    int taps = uShadowTaps;
    if(camD > 55.0) taps = min(taps, 2);
    else if(camD > 28.0) taps = min(taps, 5);
    if(taps <= 1) return texture(uShadowMap, vec3(p.xy, z));
    float sum = 0.0;
    for(int i = 0; i < taps; i++){
        vec2 o = rot * pd[i] * rad * ts;
        sum += texture(uShadowMap, vec3(p.xy + o, z));
    }
    return sum / float(taps);
}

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

vec3 acesTM(vec3 x){
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main(){
    if(uEmissive > 0.0){
        float ed = length(uViewPos - vWorld);
        float efd = ed * uFogDensity * 0.60;
        float efog = clamp(1.0 - exp(-efd * efd), 0.0, 0.88);
        frag = vec4(uBaseColor * vColor * (uEmissive * (1.0 - efog)), 1.0);
        return;
    }
    vec2 uv = vUV;
    float ao = 1.0;
    float rough = clamp(uRoughness, 0.08, 1.0);
    if(uUseRough == 1){
        rough = clamp(texture(uRoughMap, uv).r, 0.08, 1.0);
    }
    if(uUseNormal == 1){
        ao = 0.45 + 0.55 * texture(uNormalMap, uv).a;
    }
    vec3 Ng = normalize(vNormal);
    float camDist = length(uViewPos - vWorld);
    vec3 N = (camDist < 38.0) ? perturbNormal(Ng, uv) : Ng;
    vec3 albedo = uBaseColor * vColor;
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
    if(uUseTex == 1){
        vec3 tx = texture(uTex, uv).rgb;
        // The UI face sheet is uploaded as RGBA8; world PBR albedo is already decoded by its sRGB texture.
        if(uFaceMask == 1) tx = pow(tx, vec3(2.2));
        albedo *= tx;
        if(uDetail > 0.0 && camDist < 30.0){
            // micro-detail break-up so large flat faces stop reading as plastic
            vec2 duv = uv * 27.0;
            float d = texture(uTex, duv).g + texture(uTex, duv * 2.13 + 0.37).r;
            albedo *= (1.0 - uDetail * 0.20) + d * uDetail * 0.20;
            // very low-frequency tint wobble kills visible tiling
            float lf = texture(uTex, uv * 0.071 + 0.13).g;
            albedo *= 0.88 + 0.24 * lf;
        }
    }
    // fake contact occlusion: vertical surfaces darken toward the ground
    float vert = 1.0 - abs(Ng.y);
    albedo *= mix(1.0, mix(0.62, 1.0, smoothstep(0.0, 1.7, vWorld.y)), vert);

    vec3 V = normalize(uViewPos - vWorld);
    vec3 L = normalize(uLightDir);
    float ndlRaw = dot(N, L);
    float ndl = max(ndlRaw, 0.0);
    float sh = shadowCalc(vWorld, Ng);
    // do not light faces that point away from the sun in geometry even if the bump normal disagrees
    float geoFacing = smoothstep(0.0, 0.12, dot(Ng, L));
    float sunTerm = ndl * sh * geoFacing;

    // hemisphere ambient: cool sky from above, warm ground bounce from below
    float up = N.y * 0.5 + 0.5;
    vec3 skyAmb = uAmbient * vec3(0.98, 1.01, 1.06) * 1.10;
    vec3 grdAmb = uAmbient * vec3(1.04, 1.00, 0.93) * 0.55;
    vec3 hemi = mix(grdAmb, skyAmb, up);
    // warm sun bounce filling the side opposite the sun
    vec3 Lb = normalize(vec3(-L.x, 0.15, -L.z));
    hemi += uLightColor * 0.065 * max(dot(N, Lb), 0.0) * vec3(1.0, 0.95, 0.86);

    vec3 col = albedo * (hemi * ao + uLightColor * sunTerm);

    // ---- specular: normalised blinn-phong + fresnel, plus cheap sky reflection
    float gloss = 1.0 - rough;
    float F0 = 0.035 + uSpecular * 0.80;
    vec3 H = normalize(L + V);
    float ndh = max(dot(N, H), 0.0);
    float vdh = max(dot(V, H), 0.0);
    float ndv = max(dot(N, V), 0.0);
    float expo = mix(260.0, 6.0, rough);
    float D = pow(ndh, expo) * (expo + 8.0) * 0.0398;
    float Fh = F0 + (1.0 - F0) * pow(1.0 - vdh, 5.0);
    col += uLightColor * D * Fh * 0.30 * sunTerm * (0.35 + gloss);
    vec3 R = reflect(-V, N);
    float Fv = F0 + (1.0 - F0) * pow(1.0 - ndv, 5.0);
    float rs = smoothstep(-0.15, 0.55, R.y);
    float sunGlint = pow(max(dot(R, L), 0.0), 24.0);
    vec3 env = mix(grdAmb * 1.6, skyAmb * 1.9 + uFogColor * 0.35, rs) + uLightColor * sunGlint * 0.45 * sh;
    col += env * Fv * gloss * gloss * ao * 1.2 * (0.4 + 1.2 * uSpecular);

    if(uSpotI > 0.0){      // flashlight cone: soft edge, hot centre, inverse-square-ish falloff
        vec3 sdv = uSpotPos - vWorld;
        float sdist = length(sdv);
        vec3 Ls = sdv / max(sdist, 0.001);
        float cd = dot(-Ls, uSpotDir);
        float cone = smoothstep(0.84, 0.955, cd);
        if(cone > 0.0){
            float satt = clamp(1.6 - sdist / 28.0, 0.0, 1.0) / (1.0 + 0.045 * sdist * sdist);
            float nlS = max(dot(N, Ls), 0.0);
            vec3 fc = vec3(1.0, 0.93, 0.78);
            float core = 1.0 + 0.7 * smoothstep(0.972, 0.996, cd);
            col += albedo * fc * (nlS * 0.85 + 0.15) * cone * core * satt * uSpotI * 4.2 * ao;
            vec3 Hs = normalize(Ls + V);
            col += fc * pow(max(dot(N, Hs), 0.0), mix(80.0, 10.0, rough)) * cone * satt * uSpotI * (0.3 + gloss * 0.5);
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

    // ---- distance fog (light), with a little forward scatter toward the sun
    vec3 vd = uViewPos - vWorld;
    float dist = length(vd);
    float fd = dist * uFogDensity * 0.60;
    float fog = 1.0 - exp(-fd * fd);
    float sunAmt = pow(max(dot(-vd / max(dist, 1e-4), L), 0.0), 5.0);
    vec3 fogCol = uFogColor + uLightColor * 0.10 * sunAmt;
    col = mix(col, fogCol, clamp(fog, 0.0, 0.88));

    if(uFaceMask == 1){
        vec2 lc = fract(uv * vec2(5.0, 4.0));
        vec2 t = (lc - vec2(0.085, 0.040)) / vec2(0.860, 0.725);
        float ex = smoothstep(0.0, 0.16, t.x) * (1.0 - smoothstep(0.84, 1.0, t.x));
        float ey = smoothstep(0.0, 0.12, t.y) * (1.0 - smoothstep(0.88, 1.0, t.y));
        float a = ex * ey;
        if(a < 0.02) discard;
        if(uTonemap == 1) col = acesTM(col * 1.15);
        frag = vec4(pow(max(col, 0.0), vec3(uTonemap == 1 ? 0.4545 : 1.0)), a);
        return;
    }
    if(uTonemap == 1) col = acesTM(col * 1.15);
    frag = vec4(pow(max(col, 0.0), vec3(uTonemap == 1 ? 0.4545 : 1.0)), 1.0);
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
uniform int uUseTex;
uniform int uUseNormal;
uniform float uRough;
uniform vec3 uBaseColor;
uniform vec3 uFlashPos;
uniform vec3 uFlashColor;
uniform float uFlashIntensity;
uniform float uLightScale;
uniform int uTonemap;
uniform int uGlass;
out vec4 frag;

vec3 perturbNormal(vec3 N, vec2 uv){
    if(uUseNormal == 0) return N;
    vec3 nm = texture(uNormalMap, uv).xyz * 2.0 - 1.0;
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
        float facing = abs(dot(normalize(vNormal), normalize(-vWorld)));
        float edge = pow(1.0 - facing, 4.0);
        vec3 glass = mix(vec3(0.20, 0.48, 0.54), vec3(0.65, 0.82, 0.88), edge);
        if(uTonemap == 1) glass = pow(glass, vec3(0.4545));
        frag = vec4(glass, 0.045 + edge * 0.12);
        return;
    }
    float ao = 1.0;
    if(uUseNormal == 1) ao = 0.55 + 0.45 * texture(uNormalMap, vUV).a;
    vec3 N = perturbNormal(normalize(vNormal), vUV);
    vec3 V = normalize(-vWorld);
    vec3 albedo = uBaseColor * vColor;
    if(uUseTex == 1) albedo *= texture(uTex, vUV).rgb;
    albedo *= mix(1.0, ao, 0.85);
    vec3 L = normalize(vec3(0.35, 0.80, 0.30));
    float ndl = max(dot(N,L), 0.0);
    vec3 skyA = vec3(0.20, 0.23, 0.31);
    vec3 grdA = vec3(0.14, 0.12, 0.10);
    vec3 col = albedo * (mix(grdA, skyA, N.y * 0.5 + 0.5) + vec3(1.10,0.94,0.76) * ndl * 1.0) * uLightScale;   // uLightScale: 1 by day, low at night / indoors
    vec3 H = normalize(L + V);
    float rough = uRough;
    float expo = mix(220.0, 10.0, rough);
    col += vec3(1.0,0.92,0.78) * pow(max(dot(N,H),0.0), expo) * (expo + 8.0) * 0.0398 * 0.14 * (0.3 + (1.0 - rough));
    float rim = pow(1.0 - max(dot(N,V),0.0), 3.0);
    col += vec3(0.32,0.40,0.58) * rim * 0.20;
    if(uFlashIntensity > 0.0){
        vec3 d = uFlashPos - vWorld;
        float dist = length(d);
        float att = clamp(1.0 - dist / 2.4, 0.0, 1.0);
        att *= att;
        col += albedo * uFlashColor * att * uFlashIntensity * 0.55;
        col += uFlashColor * att * uFlashIntensity * 0.10;
    }
    if(uTonemap == 1) col = acesTM(col * 1.15);
    frag = vec4(pow(max(col, 0.0), vec3(uTonemap == 1 ? 0.4545 : 1.0)), 1.0);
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
uniform float uThreshold;
uniform float uKnee;
out vec4 frag;
void main(){
    // 4-tap box downsample (scene is full res, bloom is half res) then soft-knee threshold
    vec2 t = 0.5 / vec2(textureSize(uScene, 0));
    vec3 c = texture(uScene, vUV + vec2(-t.x, -t.y)).rgb + texture(uScene, vUV + vec2(t.x, -t.y)).rgb
           + texture(uScene, vUV + vec2(-t.x,  t.y)).rgb + texture(uScene, vUV + vec2(t.x,  t.y)).rgb;
    c *= 0.25;
    c = min(c, vec3(24.0));
    float l = max(c.r, max(c.g, c.b));
    float soft = clamp(l - uThreshold + uKnee, 0.0, 2.0 * uKnee);
    soft = soft * soft / (4.0 * uKnee + 1e-4);
    float contrib = max(soft, l - uThreshold) / max(l, 1e-4);
    frag = vec4(c * contrib, 1.0);
}
)";

static const char* BLUR_FS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
uniform vec2 uDir;      // texel-sized step direction
out vec4 frag;
void main(){
    float w[5] = float[](0.227027, 0.194594, 0.121621, 0.054054, 0.016216);
    vec3 sum = texture(uTex, vUV).rgb * w[0];
    for(int i=1;i<5;i++){
        vec2 o = uDir * float(i) * 1.35;
        sum += texture(uTex, vUV + o).rgb * w[i];
        sum += texture(uTex, vUV - o).rgb * w[i];
    }
    frag = vec4(sum, 1.0);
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
uniform vec2 uTexel;
uniform float uSat;
uniform float uContrast;
out vec4 frag;

vec3 aces(vec3 x){
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}
float luma(vec3 c){ return dot(c, vec3(0.299, 0.587, 0.114)); }

vec3 gBloom;   // bloom contribution at the pixel centre (smooth, reused for every FXAA tap)

// HDR -> graded display-referred (gamma space) colour
vec3 fetch(vec2 uv){
    vec3 c = textureLod(uScene, uv, 0.0).rgb + gBloom;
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
    vec3 c = (textureLod(uScene, uv, 0.0).rgb + gBloom) * uExposure;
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
    if(range < max(0.0312, lMax * 0.125)) return fetch(uv);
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
    return fetch(fuv);
}

void main(){
    gBloom = texture(uBloom, vUV).rgb * uBloomAmount;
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
        float d2 = fb2((cp + uSunDir.xz * 0.12) * 1.25);
        float light = clamp(0.55 + (d - d2) * 5.0, 0.0, 1.0);
        vec3 cc = mix(vec3(0.020, 0.030, 0.062), vec3(0.14, 0.18, 0.30), light) + vec3(0.25, 0.30, 0.45) * pow(md, 14.0) * 0.5;
        col = mix(col, cc, cov * smoothstep(0.015, 0.22, ray.y) * 0.85);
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

void main(){
    vec3 ray = normalize(uCamForward + uCamRight * vNDC.x * uTanHalfFov * uAspect + uCamUp * vNDC.y * uTanHalfFov);
    if(uNight > 0.5){
        vec3 nc = nightSky(ray);
        if(uTonemap == 1) nc = acesTM(nc * 1.15);
        frag = vec4(pow(max(nc, 0.0), vec3(uTonemap == 1 ? 0.4545 : 1.0)), 1.0);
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
        float d2 = fb2((cp + uSunDir.xz * 0.12) * 1.25);
        float light = clamp(0.62 + (d - d2) * 5.0, 0.0, 1.0);
        vec3 cLit = mix(vec3(1.0), sunTint, 0.55) * 1.05;
        vec3 cShade = mix(zen * 1.9 + vec3(0.18), hor, 0.35);
        vec3 cc = mix(cShade, cLit, light);
        cc += sunTint * pow(sd, 10.0) * 0.55 * (1.0 - cov * 0.5);   // silver lining near the sun
        float fade = smoothstep(0.015, 0.22, ray.y);
        col = mix(col, cc, cov * fade * 0.92);
    }

    // sun: soft halo + core + hard disc (HDR so bloom picks it up)
    col += sunTint * pow(sd, 48.0) * 0.95;
    col += sunTint * pow(sd, 700.0) * 2.4;
    col += sunTint * 14.0 * smoothstep(0.99955, 0.99985, sd);

    // below the horizon and the last sliver above it blend to the fog colour (== hor)
    col = mix(hor, col, smoothstep(-0.02, 0.025, ray.y));

    if(uTonemap == 1) col = acesTM(col * 1.15);
    frag = vec4(pow(max(col, 0.0), vec3(uTonemap == 1 ? 0.4545 : 1.0)), 1.0);
}
)";
