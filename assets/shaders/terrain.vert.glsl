#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=3) in vec3 aWeights;
layout(location=5) in float aRockWeight;
uniform mat4 uVP,uModel;
out vec3 vWorld,vNormal;
out vec4 vWeights;
invariant gl_Position;
void main() {
    vWorld=aPos;vNormal=aNormal;vWeights=vec4(aWeights,aRockWeight);
    vec4 wp=uModel*vec4(aPos,1.0);gl_Position=uVP*wp;
}
