#version 330 core
in vec2 vUV;
flat in vec4 vParams;
flat in float vSeed;
uniform sampler2D uTex;
uniform int uCutout;
#include "foliage_alpha.glsl"
void main(){foliageCoverage(texture(uTex,vUV).a);}
