#version 330 core
uniform sampler2D uDepth;
uniform vec2 uRenderUv,uViewport,uProjectionScale,uDepthCoefficients;
uniform int uSamples;
uniform float uRadius,uStrength;
layout(location=0) out vec2 frag;
const vec2 kernel[16]=vec2[16](
    vec2(.32,0),vec2(-.34,.31),vec2(.05,-.57),vec2(.42,.55),
    vec2(-.78,-.14),vec2(.72,-.46),vec2(-.25,.93),vec2(-.48,-.91),
    vec2(.18,.20),vec2(-.12,-.35),vec2(.50,-.08),vec2(-.49,.38),
    vec2(.12,.72),vec2(.55,-.68),vec2(-.94,.02),vec2(.75,.64));
float depthAt(vec2 uv) {
    vec2 limit=.5/uViewport;
    float d=textureLod(uDepth,clamp(uv,limit,1.0-limit)*uRenderUv,0.0).r;
    return uDepthCoefficients.y/(d*2.0-1.0+uDepthCoefficients.x);
}
vec3 positionAt(vec2 uv) {
    float depth=depthAt(uv);
    return vec3((uv*2.0-1.0)*depth/uProjectionScale,-depth);
}
void main() {
    // gl_FragCoord addresses the smaller AO viewport; the source depth occupies
    // only uRenderUv of its allocated texture during dynamic resolution.
    vec2 aoViewport=vec2(textureSize(uDepth,0))*uRenderUv;
    vec2 uv=gl_FragCoord.xy/uViewport;
    if(textureLod(uDepth,uv*uRenderUv,0.0).r>=.999999){frag=vec2(1.0,60000.0);return;}
    vec3 p=positionAt(uv);
    if(-p.z>1000.0){frag=vec2(1.0,-p.z);return;}
    vec2 pixel=1.0/aoViewport;
    vec3 xp=positionAt(uv+vec2(pixel.x,0)),xm=positionAt(uv-vec2(pixel.x,0));
    vec3 yp=positionAt(uv+vec2(0,pixel.y)),ym=positionAt(uv-vec2(0,pixel.y));
    vec3 dx=abs(xp.z-p.z)<abs(xm.z-p.z)?xp-p:p-xm;
    vec3 dy=abs(yp.z-p.z)<abs(ym.z-p.z)?yp-p:p-ym;
    vec3 n=normalize(cross(dx,dy));
    if(n.z<0.0)n=-n;
    float noise=fract(dot(floor(gl_FragCoord.xy),vec2(.75487766,.56984029)));
    vec2 rotation=noise<.25?vec2(1,0):noise<.5?vec2(0,1):noise<.75?vec2(-1,0):vec2(0,-1);
    vec2 radiusUv=min(vec2(.22),uProjectionScale*uRadius/max(-p.z,.05)*.5);
    float obscured=0.0;
    for(int i=0;i<16;i++) {
        if(i>=uSamples)break;
        vec2 k=kernel[i];
        vec2 offset=vec2(k.x*rotation.x-k.y*rotation.y,k.x*rotation.y+k.y*rotation.x);
        vec2 at=uv+offset*radiusUv;
        if(any(lessThan(at,vec2(0)))||any(greaterThan(at,vec2(1))))continue;
        vec3 delta=positionAt(at)-p;float distance=length(delta);
        float falloff=max(0.0,1.0-distance/uRadius);
        obscured+=max(0.0,dot(n,delta)/max(distance,.001)-.08)*falloff*falloff;
    }
    frag=vec2(clamp(1.0-uStrength*obscured*3.5/float(uSamples),.25,1.0),-p.z);
}
