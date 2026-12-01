// OpenGL 3.1+ API binding, not the GL 4.2 layout(binding=...) qualifier.
// https://wikis.khronos.org/opengl/GLAPI/glUniformBlockBinding
#ifdef F_FRAME_UBO
layout(std140) uniform BreachFrameConstants {
    vec4 frameLightDirection,frameLightColor,frameAmbient,frameViewTime,frameFog;
    mat4 frameShadowVP;
    vec4 frameShadowInfo;
    ivec4 frameFlags,frameCounts;
    vec4 framePointPositions[12],framePointColors[12];
    vec4 frameSpotPositionIntensity,frameSpotDirection;
    vec4 frameIblParameters,frameIblCoefficients[9];
    mat4 frameCascadeVP[4];
    vec4 frameCascadeRect[4],frameCascadeSample[4],frameCascadeSplits,frameCascadeForward;
};
#define uLightDir frameLightDirection.xyz
#define uLightColor frameLightColor.xyz
#define uAmbient frameAmbient.xyz
#define uViewPos frameViewTime.xyz
#define uTime frameViewTime.w
#define uFogColor frameFog.xyz
#define uFogDensity frameFog.w
#define uShadowVP frameShadowVP
#define uShadowTexel frameShadowInfo.x
#define uShadowSpan frameShadowInfo.y
#define uShadowFit frameShadowInfo.z
#define uShadowOn frameFlags.x
#define uShadowTaps frameFlags.y
#define uTonemap frameFlags.z
#define uThermal frameFlags.w
#define uPointCount frameCounts.x
#define uPointPos framePointPositions
#define uSpotPos frameSpotPositionIntensity.xyz
#define uSpotI frameSpotPositionIntensity.w
#define uSpotDir frameSpotDirection.xyz
#define uSpotRange frameSpotDirection.w
#define uIblOn frameCounts.y
#define uIblSpecular frameCounts.z
#define uIblGain frameIblParameters.x
#define uIblMaxLod frameIblParameters.y
#define uCascadeCount frameCounts.w
#define uCascadeVP frameCascadeVP
#define uCascadeRect frameCascadeRect
#define uCascadeSample frameCascadeSample
#define uCascadeSplits frameCascadeSplits
#define uCascadeForward frameCascadeForward.xyz
#else
uniform vec3 uLightDir,uLightColor,uAmbient,uViewPos,uFogColor;
uniform float uTime,uFogDensity;
uniform mat4 uShadowVP;
uniform float uShadowTexel,uShadowSpan,uShadowFit;
uniform int uShadowOn,uShadowTaps,uTonemap,uThermal,uPointCount;
uniform vec4 uPointPos[12];
uniform vec3 uPointColor[12],uSpotPos,uSpotDir;
uniform float uSpotI,uSpotRange;
uniform int uCascadeCount;
uniform mat4 uCascadeVP[4];
uniform vec4 uCascadeRect[4],uCascadeSample[4],uCascadeSplits;
uniform vec3 uCascadeForward;
#endif
