#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
layout(location=3) in vec3 aWind;
layout(location=4) in vec4 aTangent;
layout(location=8) in vec4 iMatrix0;
layout(location=9) in vec4 iMatrix1;
layout(location=10) in vec4 iMatrix2;
layout(location=11) in vec4 iMatrix3;
layout(location=12) in vec4 iTintSeed;
layout(location=13) in vec4 iParams;
uniform int uInstanced;
uniform int uCutout;
uniform mat4 uModel,uVP;
uniform vec4 uTintSeed,uInstanceParams;
uniform float uTime,uPlantHeight;
uniform vec3 uWind;
out vec3 vWorld,vNormal,vTint;
out vec2 vUV;
out vec4 vTangent;
flat out vec4 vParams;
flat out float vSeed;
invariant gl_Position;
void main() {
    mat4 model=uInstanced==1?mat4(iMatrix0,iMatrix1,iMatrix2,iMatrix3):uModel;
    vec4 tint=uInstanced==1?iTintSeed:uTintSeed;
    vParams=uInstanced==1?iParams:uInstanceParams;vSeed=tint.w;
    vec3 local=aPos;
    float heightFraction=clamp(local.y/max(uPlantHeight,.001),0.0,1.0);
    local.x+=vParams.w*uPlantHeight*heightFraction*heightFraction;
    float bendSlope=aPos.y>0.0&&aPos.y<uPlantHeight?2.0*vParams.w*heightFraction:0.0;
    vec3 normal=aNormal;
    if(uCutout==1) {
        // Bend card normals toward the crown/tuft envelope. The source normal
        // map keeps leaf relief while the cluster no longer shades as flat paper.
        vec3 envelope=normalize(vec3(local.x,.35*max(uPlantHeight,.1),local.z));
        normal=normalize(mix(normal,envelope,.35));
    }
    normal.y-=bendSlope*normal.x;
    vec3 tangent=aTangent.xyz;tangent.x+=bendSlope*tangent.y;
    vec3 world=(model*vec4(local,1.0)).xyz;
    float phase=uTime*(1.3+.2*fract(tint.w))+dot(world.xz,vec2(.14,.23))+tint.w*6.283185;
    float sway=sin(phase)*.16*aWind.r+sin(phase*2.71+1.37)*.035*aWind.g;
    world+=uWind*(sway*vParams.z);
    mat3 m=mat3(model);
    vec3 scaleSquared=max(vec3(dot(m[0],m[0]),dot(m[1],m[1]),dot(m[2],m[2])),vec3(1e-8));
    vNormal=normalize(m*(normal/scaleSquared));
    vTangent=vec4(m*tangent,aTangent.w*sign(determinant(m)));
    vWorld=world;vUV=aUV;vTint=tint.rgb;
    gl_Position=uVP*vec4(world,1.0);
}
