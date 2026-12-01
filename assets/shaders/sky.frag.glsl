#version 330 core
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
uniform sampler2D uSkyNoise;
uniform int uSkyNoiseOn;
uniform vec2 uCloudTravel;
uniform int uIblCapture;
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
    // Four periodic octaves were baked once into a linear R8 texture. Both
    // cloud lighting samples remain unconditional for the Intel compiler.
    return uSkyNoiseOn==1?texture(uSkyNoise,p*(1.0/16.0)).r:.46875;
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
        vec2 cp = ray.xz / (ray.y + 0.20) * 1.15 + uCloudTravel*.85;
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
    if(uIblCapture==0 && md > 0.99890){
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
    // A probe includes a restrained ground hemisphere and sky radiance, while
    // the direct sun/moon disc is handled by the scene's BRDF light instead.
    if(uIblCapture==1 && ray.y<0.0){
        vec3 ground=mix(vec3(.12,.095,.065),vec3(.006,.009,.016),step(.5,uNight));
        frag=vec4(ground,1.0);return;
    }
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
        vec2 cp = ray.xz / (ray.y + 0.20) * 1.15 + uCloudTravel;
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
    if(uIblCapture==0 && sd > 0.8){       // far from the sun these terms are < 1e-4: skip the transcendentals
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
